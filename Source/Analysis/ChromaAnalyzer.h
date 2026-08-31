#pragma once

#include "AnalysisTypes.h"
#include "Fft.h"

#include <memory>

namespace nms
{

/** Turns a window of audio into a pitch salience curve, a chroma vector and a
    short list of the notes that are actually sounding.

    The path is: Hann window -> FFT -> log compression above the noise floor ->
    parabolic peak picking -> harmonic summation onto a semitone grid ->
    iterative subtraction to strip harmonic ghosts.

    Plain bin-folding chroma (the textbook approach) smears the harmonics of a
    pad across the octave and reliably reports a major third that is not being
    played.  Harmonic summation costs a little more but is what makes the
    detector usable on the sustained, harmonically dense material this plugin is
    aimed at.
*/
class ChromaAnalyzer
{
public:
    ChromaAnalyzer (int fftOrder = 13);

    void prepare (double sampleRate);
    void reset();

    /** Analyses one window of `getWindowSize()` mono samples. */
    void process (const float* samples);

    int getWindowSize() const noexcept { return fft.getSize(); }

    const Chroma& getChroma() const noexcept { return chroma; }

    /** Salience per MIDI note, indexed [kMinMidi, kMaxMidi]. */
    const std::vector<float>& getPitchSalience() const noexcept { return salience; }

    const std::vector<DetectedNote>& getNotes() const noexcept { return notes; }

    /** Deviation of the material from 12-TET at A=440, in cents (-50..+50). */
    float getTuningOffsetCents() const noexcept { return tuningOffsetCents; }

    /** RMS of the last analysed window. */
    float getRms() const noexcept { return rms; }

private:
    struct Peak
    {
        float midi = 0.0f;   // fractional MIDI note number
        float magnitude = 0.0f;
    };

    void findPeaks();
    void compressSpectrum();
    void buildSalience();
    void extractNotes();
    void buildChroma();
    void updateTuning();

    Fft fft;
    double sampleRate = 44100.0;

    std::vector<float> window;
    std::vector<float> windowed;
    std::vector<float> magnitudes;
    std::vector<float> compressed;
    std::vector<float> sortScratch;
    std::vector<Peak>  peaks;
    std::vector<float> salience;
    std::vector<float> residual;      // working copy used by the note extractor
    std::vector<DetectedNote> notes;

    Chroma chroma {};
    float noiseFloor = 0.0f;
    float tuningOffsetCents = 0.0f;
    float tuningAccumSin = 0.0f, tuningAccumCos = 0.0f;
    float rms = 0.0f;

    static constexpr int   kNumHarmonics = 8;
    static constexpr int   kMaxNotes = 6;
    static constexpr float kPeakToleranceSemitones = 0.7f;
    static constexpr float kRawChromaBlend = 0.15f;
    /** Residual salience below this is harmonic debris, not a played note. */
    static constexpr float kNoteThreshold = 0.25f;
};

} // namespace nms
