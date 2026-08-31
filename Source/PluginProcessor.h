#pragma once

#include "Analysis/AnalysisEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
/** NoteMySample: an analysis-only effect.

    Audio passes through bit-for-bit; everything interesting happens on a
    background thread.  processBlock does nothing but downmix to mono and push
    into a lock-free FIFO, because an 8192-point FFT plus a YIN pass every hop is
    far more work than an audio callback can afford, and dropping it there would
    show up as clicks in the user's track.
*/
class NoteMySampleAudioProcessor final : public juce::AudioProcessor
{
public:
    NoteMySampleAudioProcessor();
    ~NoteMySampleAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    /** Copies the latest analysis for the editor.  Safe to call from the message
        thread; blocks the analysis thread for the duration of a struct copy. */
    nms::AnalysisSnapshot getSnapshot() const;

    /** Copies the chord timeline for the editor. */
    std::vector<nms::TimelineEntry> getTimeline() const;

    /** Clears everything the engine has learned -- key estimate included. */
    void resetAnalysis();

    void setHold (bool shouldHold);
    bool isHeld() const noexcept { return holdRequested.load(); }

private:
    //==========================================================================
    /** Drains the FIFO and runs the analysis chain. */
    class AnalysisThread final : public juce::Thread
    {
    public:
        explicit AnalysisThread (NoteMySampleAudioProcessor& o)
            : juce::Thread ("NoteMySample analysis"), owner (o) {}

        void run() override;

    private:
        NoteMySampleAudioProcessor& owner;
    };

    void pushToFifo (const float* mono, int numSamples);
    int  popFromFifo (float* destination, int maxSamples);

    nms::AnalysisEngine engine;
    AnalysisThread analysisThread { *this };

    mutable juce::CriticalSection resultLock;
    nms::AnalysisSnapshot latestSnapshot;
    std::vector<nms::TimelineEntry> latestTimeline;

    juce::AbstractFifo fifo { 1 };
    juce::AudioBuffer<float> fifoBuffer;
    juce::AudioBuffer<float> monoScratch;
    std::vector<float> drainScratch;

    // Transport, sampled on the audio thread and consumed by the analysis thread.
    std::atomic<bool>   transportPlaying { false };
    std::atomic<double> transportPpq { 0.0 };
    std::atomic<int>    transportNumerator { 4 };
    std::atomic<double> transportSeconds { 0.0 };

    std::atomic<bool> holdRequested { false };
    std::atomic<bool> resetRequested { false };

    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoteMySampleAudioProcessor)
};
