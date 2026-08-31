#include "AnalysisEngine.h"

#include <algorithm>
#include <cmath>

namespace nms
{

AnalysisEngine::AnalysisEngine()
{
    ring.assign (static_cast<size_t> (analyzer.getWindowSize()), 0.0f);
    frame.assign (static_cast<size_t> (analyzer.getWindowSize()), 0.0f);
}

void AnalysisEngine::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    analyzer.prepare (sampleRate);

    // A quarter-window hop gives roughly 20 analysis frames a second at 44.1 kHz,
    // which is fast enough to follow a chord change and slow enough to leave the
    // background thread mostly idle.
    hopSize = std::max (256, analyzer.getWindowSize() / 4);

    yin.prepare (sampleRate, std::min (4096, analyzer.getWindowSize()));

    reset();
}

void AnalysisEngine::reset()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    writePos = 0;
    samplesSinceAnalysis = 0;
    samplesSeen = 0;

    analyzer.reset();
    yin.reset();
    chordDetector.reset();
    keyDetector.reset();

    snapshot = {};
    timeline.clear();

    segmentChroma.fill (0.0f);
    segmentWeight = 0.0f;
    currentBar = -1;
    lastPpq = -1.0;
    lastEmittedChord = {};
    framesSinceEmit = 0;
    smoothedLevel = 0.0f;
}

void AnalysisEngine::setTransport (bool isPlaying, double ppqPosition, int numerator, double timeSeconds)
{
    transportPlaying = isPlaying;
    timeSigNumerator = numerator > 0 ? numerator : 4;
    currentTimeSeconds = timeSeconds;

    if (! isPlaying)
    {
        lastPpq = -1.0;
        return;
    }

    const auto bar = static_cast<int64_t> (std::floor (ppqPosition / timeSigNumerator));

    // A backwards jump means the user relocated the playhead; start over rather
    // than stitching two unrelated stretches of music into one segment.
    if (lastPpq >= 0.0 && ppqPosition < lastPpq - 1.0e-6)
    {
        segmentChroma.fill (0.0f);
        segmentWeight = 0.0f;
        currentBar = bar;
    }
    else if (currentBar >= 0 && bar != currentBar)
    {
        closeSegment (true);
        currentBar = bar;
    }
    else if (currentBar < 0)
    {
        currentBar = bar;
    }

    lastPpq = ppqPosition;
}

void AnalysisEngine::feed (const float* mono, int numSamples)
{
    if (held || numSamples <= 0)
        return;

    const auto windowSize = static_cast<size_t> (analyzer.getWindowSize());

    for (int i = 0; i < numSamples; ++i)
    {
        ring[writePos] = mono[i];
        writePos = (writePos + 1) % windowSize;
        ++samplesSinceAnalysis;
        ++samplesSeen;

        if (samplesSinceAnalysis >= static_cast<size_t> (hopSize)
            && samplesSeen >= windowSize)
        {
            samplesSinceAnalysis = 0;

            // Unwrap the ring into a contiguous, chronologically ordered window.
            for (size_t j = 0; j < windowSize; ++j)
                frame[j] = ring[(writePos + j) % windowSize];

            analyseWindow();
        }
    }
}

void AnalysisEngine::analyseWindow()
{
    analyzer.process (frame.data());

    const auto rms = analyzer.getRms();
    smoothedLevel = std::max (rms, smoothedLevel * 0.85f);
    snapshot.level = std::clamp (smoothedLevel * 4.0f, 0.0f, 1.0f);

    if (rms < kSilenceRms)
    {
        snapshot.hasSignal = false;

        // Let the chord readout decay to nothing during silence, but keep the
        // key: it is a property of the whole take, not of this instant.
        snapshot.chord = chordDetector.process (Chroma {}, -1, 0);
        closeSegment (false);
        return;
    }

    snapshot.hasSignal = true;
    snapshot.chroma = analyzer.getChroma();
    snapshot.tuningOffsetCents = analyzer.getTuningOffsetCents();

    const auto& notes = analyzer.getNotes();
    snapshot.numNotes = std::min (static_cast<int> (notes.size()),
                                  static_cast<int> (snapshot.notes.size()));

    for (int i = 0; i < snapshot.numNotes; ++i)
        snapshot.notes[static_cast<size_t> (i)] = notes[static_cast<size_t> (i)];

    // Bass note: the lowest pitch that is genuinely carrying weight.  Used both
    // for slash-chord naming and to bias the chord root, so the bar is set high
    // deliberately -- naming an inversion off a marginal low partial is worse
    // than not naming one at all.
    int bassPc = -1;

    for (int i = 0; i < snapshot.numNotes; ++i)
    {
        if (snapshot.notes[static_cast<size_t> (i)].strength > 0.5f)
        {
            bassPc = pitchClass (snapshot.notes[static_cast<size_t> (i)].midi);
            break;
        }
    }

    snapshot.chord = chordDetector.process (snapshot.chroma, bassPc, snapshot.numNotes);

    // Headline pitch: the one note to put in front of the user.
    //
    // On a single-note sample that is simply the strongest pitch.  On a chord it
    // is not: the loudest partial of an Emaj7 pad is as likely to be the G# as
    // the E, and answering "G#" to "what note is this pad" is the exact mistake
    // this plugin exists to stop people making.  So once a chord has been
    // identified, the headline follows its root, taken from the lowest octave
    // the root is actually sounding in.
    DetectedNote dominant;

    for (int i = 0; i < snapshot.numNotes; ++i)
        if (snapshot.notes[static_cast<size_t> (i)].strength > dominant.strength)
            dominant = snapshot.notes[static_cast<size_t> (i)];

    if (snapshot.numNotes >= 3 && snapshot.chord.root >= 0)
    {
        for (int i = 0; i < snapshot.numNotes; ++i)
        {
            const auto& n = snapshot.notes[static_cast<size_t> (i)];

            if (pitchClass (n.midi) == pitchClass (snapshot.chord.root) && n.strength > 0.3f)
            {
                dominant = n;
                break;
            }
        }
    }

    // YIN only earns its keep on near-monophonic material.  On a four-note pad
    // it locks onto whatever beating pattern the partials happen to form, so
    // the spectral estimate is the safer one there.
    if (snapshot.numNotes <= 2)
    {
        const auto yinHz = yin.process (frame.data());

        if (yinHz > 0.0f && yin.getAperiodicity() < 0.30f)
        {
            const auto yinMidi = midiFromHz (yinHz);
            const auto nearest = static_cast<int> (std::round (yinMidi));

            // Trust YIN only when it agrees with the spectrum about the note, so
            // an octave error in either method cannot slip through.
            if (dominant.midi < 0 || nearest == dominant.midi)
            {
                dominant.midi = nearest;
                dominant.hz = yinHz;
                dominant.cents = static_cast<float> ((yinMidi - nearest) * 100.0);
                dominant.strength = std::max (dominant.strength, 1.0f - yin.getAperiodicity());
            }
        }
    }

    snapshot.dominant = dominant;

    const auto weight = std::clamp (rms * 20.0f, 0.05f, 1.0f);
    keyDetector.accumulate (snapshot.chroma, weight);
    snapshot.key = keyDetector.estimate();
    snapshot.longTermChroma = keyDetector.getAverageChroma();

    for (size_t i = 0; i < segmentChroma.size(); ++i)
        segmentChroma[i] += snapshot.chroma[i] * weight;

    segmentWeight += weight;
    ++framesSinceEmit;

    // With no transport to follow, cut a new timeline entry whenever the chord
    // settles on something different.  This is what makes the plugin useful on a
    // one-shot dragged straight onto a track.
    if (! transportPlaying
        && snapshot.chord.root >= 0
        && (snapshot.chord.root != lastEmittedChord.root
            || snapshot.chord.quality != lastEmittedChord.quality)
        && framesSinceEmit > 6)
    {
        closeSegment (true);
    }
}

void AnalysisEngine::closeSegment (bool force)
{
    if (! force || segmentWeight <= 0.0f)
    {
        if (force)
        {
            segmentChroma.fill (0.0f);
            segmentWeight = 0.0f;
        }

        return;
    }

    Chroma normalised {};
    auto peak = 0.0f;

    for (auto c : segmentChroma)
        peak = std::max (peak, c);

    if (peak > 0.0f)
        for (size_t i = 0; i < normalised.size(); ++i)
            normalised[i] = segmentChroma[i] / peak;

    // Re-match on the segment average rather than reusing the smoothed live
    // chord: a whole bar of evidence beats one frame of it.
    auto chord = chordDetector.match (normalised, -1, 4);

    if (chord.root >= 0 && chord.confidence >= 0.55f)
    {
        TimelineEntry entry;
        entry.chord = chord;
        entry.barNumber = transportPlaying ? currentBar : -1;
        entry.timeSeconds = currentTimeSeconds;

        // Collapse an immediate repeat into the entry already there; a pad held
        // over four bars should read as one chord, not four.
        if (! timeline.empty()
            && timeline.back().chord.root == chord.root
            && timeline.back().chord.quality == chord.quality)
        {
            timeline.back().chord.confidence =
                std::max (timeline.back().chord.confidence, chord.confidence);
        }
        else
        {
            timeline.push_back (entry);

            while (timeline.size() > kMaxTimelineEntries)
                timeline.pop_front();
        }

        lastEmittedChord = chord;
        framesSinceEmit = 0;
    }

    segmentChroma.fill (0.0f);
    segmentWeight = 0.0f;
}

} // namespace nms
