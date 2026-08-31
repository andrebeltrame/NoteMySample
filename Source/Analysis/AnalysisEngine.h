#pragma once

#include "AnalysisTypes.h"
#include "ChordDetector.h"
#include "ChromaAnalyzer.h"
#include "KeyDetector.h"
#include "YinPitchDetector.h"

#include <deque>
#include <vector>

namespace nms
{

/** Drives the whole analysis chain over a mono stream.

    Deliberately free of any JUCE dependency: the plugin feeds it from a
    background thread (the FFT and YIN passes are far too expensive for
    processBlock), and Tests/ feeds it synthetic signals.  Ownership of thread
    safety sits with the caller, which is why the plugin copies snapshots under
    a lock rather than the engine trying to be lock-free.
*/
class AnalysisEngine
{
public:
    AnalysisEngine();

    void prepare (double sampleRate);
    void reset();

    /** Position information from the host, used to cut the chord timeline at bar
        lines.  Call before feed(); harmless to call with isPlaying == false. */
    void setTransport (bool isPlaying, double ppqPosition, int timeSigNumerator, double timeSeconds);

    /** Appends mono samples and runs an analysis pass every hop. */
    void feed (const float* mono, int numSamples);

    const AnalysisSnapshot& getSnapshot() const noexcept { return snapshot; }
    const std::deque<TimelineEntry>& getTimeline() const noexcept { return timeline; }

    /** Freezes the readout without clearing what has been learned. */
    void setHold (bool shouldHold) noexcept { held = shouldHold; }
    bool isHeld() const noexcept { return held; }

    int getWindowSize() const noexcept { return analyzer.getWindowSize(); }
    int getHopSize() const noexcept { return hopSize; }

    static constexpr size_t kMaxTimelineEntries = 64;

private:
    void analyseWindow();
    void closeSegment (bool force);

    ChromaAnalyzer analyzer;
    YinPitchDetector yin;
    ChordDetector chordDetector;
    KeyDetector keyDetector;

    double sampleRate = 44100.0;
    int hopSize = 2048;

    std::vector<float> ring;
    size_t writePos = 0;
    size_t samplesSinceAnalysis = 0;
    size_t samplesSeen = 0;
    std::vector<float> frame;      // contiguous copy of the newest window

    AnalysisSnapshot snapshot;
    std::deque<TimelineEntry> timeline;

    // Segmentation state.
    Chroma segmentChroma {};
    float segmentWeight = 0.0f;
    int64_t currentBar = -1;
    double currentTimeSeconds = 0.0;
    double lastPpq = -1.0;
    bool transportPlaying = false;
    int timeSigNumerator = 4;

    ChordResult lastEmittedChord;
    int framesSinceEmit = 0;

    float smoothedLevel = 0.0f;
    bool held = false;

    /** Below this RMS the input is treated as silence; analysing it only fills
        the key estimate with noise. */
    static constexpr float kSilenceRms = 0.0004f;   // about -68 dBFS
};

} // namespace nms
