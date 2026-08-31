// Standalone checks for the analysis layer.  No JUCE, no audio device: the whole
// DSP chain is fed synthetic material so that a regression in the detectors
// shows up as a failing assertion instead of a wrong note name in a DAW.

#include "../Source/Analysis/AnalysisEngine.h"
#include "../Source/Analysis/Fft.h"
#include "../Source/Analysis/MusicNames.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace nms;

namespace
{
    int failures = 0;
    int checks = 0;

    void check (bool condition, const std::string& what)
    {
        ++checks;

        if (! condition)
        {
            ++failures;
            std::printf ("  FAIL  %s\n", what.c_str());
        }
        else
        {
            std::printf ("  ok    %s\n", what.c_str());
        }
    }

    constexpr double kPi = 3.14159265358979323846;
    constexpr double kSampleRate = 44100.0;

    /** A band-limited sawtooth-ish tone: enough harmonics to look like a real
        synth voice rather than a bare sine. */
    void addTone (std::vector<float>& buffer, double hz, double amplitude, int numHarmonics = 8)
    {
        for (size_t i = 0; i < buffer.size(); ++i)
        {
            double sample = 0.0;

            for (int h = 1; h <= numHarmonics; ++h)
            {
                const auto f = hz * h;

                if (f > kSampleRate * 0.45)
                    break;

                sample += std::sin (2.0 * kPi * f * i / kSampleRate) / h;
            }

            buffer[i] += static_cast<float> (sample * amplitude);
        }
    }

    std::vector<float> makeBuffer (double seconds)
    {
        return std::vector<float> (static_cast<size_t> (seconds * kSampleRate), 0.0f);
    }

    AnalysisSnapshot runEngine (const std::vector<float>& buffer, AnalysisEngine& engine)
    {
        engine.prepare (kSampleRate);
        engine.feed (buffer.data(), static_cast<int> (buffer.size()));
        return engine.getSnapshot();
    }

    //==========================================================================

    void testFft()
    {
        std::printf ("FFT\n");

        constexpr int order = 8;
        Fft fft (order);
        const auto n = fft.getSize();

        std::vector<float> input (static_cast<size_t> (n));
        const auto binOfInterest = 17;

        for (int i = 0; i < n; ++i)
            input[static_cast<size_t> (i)] =
                static_cast<float> (std::cos (2.0 * kPi * binOfInterest * i / n));

        std::vector<float> mags (static_cast<size_t> (fft.getNumBins()));
        fft.magnitudeSpectrum (input.data(), mags.data());

        int peakBin = 0;

        for (int i = 0; i < fft.getNumBins(); ++i)
            if (mags[static_cast<size_t> (i)] > mags[static_cast<size_t> (peakBin)])
                peakBin = i;

        check (peakBin == binOfInterest, "pure cosine peaks in its own bin");
        check (std::abs (mags[static_cast<size_t> (binOfInterest)] - n / 2.0f) < n * 0.01f,
               "peak magnitude matches N/2");
    }

    void testYin()
    {
        std::printf ("YIN\n");

        YinPitchDetector yin;
        yin.prepare (kSampleRate, 4096);

        for (double hz : { 55.0, 110.0, 220.0, 440.0, 880.0 })
        {
            auto buffer = makeBuffer (0.2);
            addTone (buffer, hz, 0.3);

            const auto detected = yin.process (buffer.data());
            const auto cents = 1200.0 * std::log2 (detected / hz);

            check (std::abs (cents) < 5.0,
                   "YIN locks " + std::to_string ((int) hz) + " Hz within 5 cents (got "
                       + std::to_string (detected) + " Hz)");
        }
    }

    void testSingleNote()
    {
        std::printf ("Single note detection\n");

        struct Case { double hz; int midi; const char* name; };

        // A0 through C6, covering the range a sub bass or an airy pad lives in.
        const std::vector<Case> cases
        {
            { hzFromMidi (33), 33, "A0" },
            { hzFromMidi (45), 45, "A1" },
            { hzFromMidi (57), 57, "A2" },
            { hzFromMidi (60), 60, "C3" },
            { hzFromMidi (69), 69, "A3" },
            { hzFromMidi (75), 75, "D#3" },
        };

        for (const auto& c : cases)
        {
            auto buffer = makeBuffer (1.0);
            addTone (buffer, c.hz, 0.3);

            AnalysisEngine engine;
            const auto snap = runEngine (buffer, engine);

            check (snap.dominant.midi == c.midi,
                   std::string ("detects ") + c.name + " (got "
                       + midiNoteName (snap.dominant.midi) + ")");
        }
    }

    void testDetunedNote()
    {
        std::printf ("Detuned material\n");

        // A "C3" sample that is really 40 cents flat: the note should still read
        // C3 and the cents readout should say how far off it is.
        const auto hz = hzFromMidi (60.0 - 0.40);

        auto buffer = makeBuffer (1.0);
        addTone (buffer, hz, 0.3);

        AnalysisEngine engine;
        const auto snap = runEngine (buffer, engine);

        check (snap.dominant.midi == 60, "40-cent-flat C3 still reads as C3");
        check (std::abs (snap.dominant.cents + 40.0f) < 8.0f,
               "cents readout is about -40 (got " + std::to_string (snap.dominant.cents) + ")");

        // The whole take sits 40 cents low, so the global tuning estimate should
        // notice, which is the cue that the sample pack is not at A=440.
        check (std::abs (snap.tuningOffsetCents + 40.0f) < 12.0f,
               "global tuning offset is about -40 cents (got "
                   + std::to_string (snap.tuningOffsetCents) + ")");
    }

    void testChords()
    {
        std::printf ("Chord detection\n");

        struct Case
        {
            const char* label;
            std::vector<int> midiNotes;
            int expectedRoot;
            ChordQuality expectedQuality;
        };

        const std::vector<Case> cases
        {
            { "C major",      { 48, 52, 55 },         0,  ChordQuality::major },
            { "A minor",      { 45, 48, 52 },         9,  ChordQuality::minor },
            { "F major",      { 41, 45, 48 },         5,  ChordQuality::major },
            { "G7",           { 43, 47, 50, 53 },     7,  ChordQuality::dominant7 },
            { "D minor 7",    { 50, 53, 57, 60 },     2,  ChordQuality::minor7 },
            { "Cmaj7",        { 48, 52, 55, 59 },     0,  ChordQuality::major7 },
            { "F# minor",     { 42, 45, 49 },         6,  ChordQuality::minor },
            { "Bb major",     { 46, 50, 53 },        10,  ChordQuality::major },
            { "Csus4",        { 48, 53, 55 },         0,  ChordQuality::sus4 },
            { "E power",      { 40, 47 },             4,  ChordQuality::fifth },
        };

        for (const auto& c : cases)
        {
            auto buffer = makeBuffer (1.5);

            for (auto midi : c.midiNotes)
                addTone (buffer, hzFromMidi (midi), 0.25 / c.midiNotes.size() * 3.0);

            AnalysisEngine engine;
            const auto snap = runEngine (buffer, engine);

            const auto got = chordName (snap.chord);
            const auto rootOk = snap.chord.root == c.expectedRoot;
            const auto qualityOk = snap.chord.quality == c.expectedQuality;

            check (rootOk && qualityOk,
                   std::string (c.label) + " -> " + got);
        }
    }

    void testKey()
    {
        std::printf ("Key detection\n");

        struct Case
        {
            const char* label;
            std::vector<std::vector<int>> progression;
            int expectedTonic;
            std::vector<ScaleType> acceptableScales;
        };

        const std::vector<Case> cases
        {
            { "C major progression",
              { { 48, 52, 55 }, { 41, 45, 48 }, { 43, 47, 50 }, { 48, 52, 55 } },
              0, { ScaleType::major } },

            { "A minor progression",
              { { 45, 48, 52 }, { 41, 45, 48 }, { 43, 47, 50 }, { 45, 48, 52 } },
              9, { ScaleType::minor, ScaleType::dorian } },

            { "F# minor progression",
              { { 42, 45, 49 }, { 38, 42, 45 }, { 40, 44, 47 }, { 42, 45, 49 } },
              6, { ScaleType::minor, ScaleType::dorian, ScaleType::phrygian } },
        };

        for (const auto& c : cases)
        {
            AnalysisEngine engine;
            engine.prepare (kSampleRate);

            for (const auto& chord : c.progression)
            {
                auto buffer = makeBuffer (1.0);

                for (auto midi : chord)
                    addTone (buffer, hzFromMidi (midi), 0.25);

                engine.feed (buffer.data(), static_cast<int> (buffer.size()));
            }

            const auto& snap = engine.getSnapshot();

            const auto tonicOk = snap.key.tonic == c.expectedTonic;
            auto scaleOk = false;

            for (auto s : c.acceptableScales)
                scaleOk = scaleOk || snap.key.scale == s;

            check (tonicOk && scaleOk,
                   std::string (c.label) + " -> " + keyName (snap.key));
        }
    }

    void testTimeline()
    {
        std::printf ("Chord timeline\n");

        AnalysisEngine engine;
        engine.prepare (kSampleRate);

        const std::vector<std::vector<int>> progression
            { { 48, 52, 55 }, { 45, 48, 52 }, { 41, 45, 48 }, { 43, 47, 50 } };

        double ppq = 0.0;

        for (const auto& chord : progression)
        {
            auto buffer = makeBuffer (2.0);   // one bar at 120 bpm

            for (auto midi : chord)
                addTone (buffer, hzFromMidi (midi), 0.25);

            engine.setTransport (true, ppq, 4, ppq * 0.5);
            engine.feed (buffer.data(), static_cast<int> (buffer.size()));
            ppq += 4.0;
        }

        // Flush the final bar.
        engine.setTransport (true, ppq, 4, ppq * 0.5);

        const auto& timeline = engine.getTimeline();

        check (timeline.size() >= 3,
               "bar changes produce timeline entries (got " + std::to_string (timeline.size()) + ")");

        std::string rendered;

        for (const auto& entry : timeline)
            rendered += chordName (entry.chord) + " ";

        std::printf ("        timeline: %s\n", rendered.c_str());
    }

    void testSilence()
    {
        std::printf ("Silence handling\n");

        auto buffer = makeBuffer (1.0);

        AnalysisEngine engine;
        const auto snap = runEngine (buffer, engine);

        check (! snap.hasSignal, "silence reports no signal");
        check (snap.chord.root < 0, "silence reports no chord");
    }

    void testNaming()
    {
        std::printf ("Naming\n");

        check (midiNoteName (60) == "C3", "MIDI 60 is C3 in Live's numbering");
        check (midiNoteName (69) == "A3", "MIDI 69 is A3 (an octave above middle C)");
        check (pitchClassName (10, true) == "Bb", "flat spelling available");
        check (pitchClassName (10, false) == "A#", "sharp spelling available");

        ChordResult slash;
        slash.root = 5;
        slash.quality = ChordQuality::major7;
        slash.bass = 9;
        check (chordName (slash) == "Fmaj7/A", "slash chords render (got " + chordName (slash) + ")");

        KeyResult key;
        key.tonic = 6;
        key.scale = ScaleType::minor;
        check (keyName (key) == "F# Minor", "key renders");
        check (scaleDegrees (key).size() == 7, "scale has seven degrees");
    }
}

int main()
{
    testFft();
    testYin();
    testNaming();
    testSingleNote();
    testDetunedNote();
    testChords();
    testKey();
    testTimeline();
    testSilence();

    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
