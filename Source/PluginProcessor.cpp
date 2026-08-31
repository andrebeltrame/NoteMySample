#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
NoteMySampleAudioProcessor::NoteMySampleAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

NoteMySampleAudioProcessor::~NoteMySampleAudioProcessor()
{
    analysisThread.stopThread (2000);
}

//==============================================================================
void NoteMySampleAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    analysisThread.stopThread (2000);

    currentSampleRate = sampleRate;
    engine.prepare (sampleRate);

    // Room for several analysis windows so a burst of large blocks, or a moment
    // of scheduler starvation on the analysis thread, cannot force the audio
    // thread to drop samples.
    const auto capacity = juce::nextPowerOfTwo (
        juce::jmax (engine.getWindowSize() * 4, samplesPerBlock * 8, 1 << 15));

    fifoBuffer.setSize (1, capacity);
    fifoBuffer.clear();
    fifo.setTotalSize (capacity);
    fifo.reset();

    // Generously sized so that a host handing us a larger block than it
    // advertised is handled by chunking rather than by allocating on the audio
    // thread.
    monoScratch.setSize (1, juce::jmax (samplesPerBlock * 2, 8192));
    drainScratch.assign (static_cast<size_t> (engine.getHopSize() * 4), 0.0f);

    {
        const juce::ScopedLock sl (resultLock);
        latestSnapshot = {};
        latestTimeline.clear();
    }

    analysisThread.startThread (juce::Thread::Priority::low);
}

void NoteMySampleAudioProcessor::releaseResources()
{
    analysisThread.stopThread (2000);
}

bool NoteMySampleAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Audio is passed through untouched, so the layouts have to match.
    return in == out;
}

//==============================================================================
void NoteMySampleAudioProcessor::pushToFifo (const float* mono, int numSamples)
{
    const auto scope = fifo.write (numSamples);

    if (scope.blockSize1 > 0)
        fifoBuffer.copyFrom (0, scope.startIndex1, mono, scope.blockSize1);

    if (scope.blockSize2 > 0)
        fifoBuffer.copyFrom (0, scope.startIndex2, mono + scope.blockSize1, scope.blockSize2);

    // If the FIFO was full the surplus is simply dropped: the analysis gets a
    // slightly shorter view of the audio, which is far better than making the
    // audio thread wait.
}

int NoteMySampleAudioProcessor::popFromFifo (float* destination, int maxSamples)
{
    const auto available = juce::jmin (maxSamples, fifo.getNumReady());

    if (available <= 0)
        return 0;

    const auto scope = fifo.read (available);
    const auto* source = fifoBuffer.getReadPointer (0);

    if (scope.blockSize1 > 0)
        std::memcpy (destination, source + scope.startIndex1,
                     sizeof (float) * static_cast<size_t> (scope.blockSize1));

    if (scope.blockSize2 > 0)
        std::memcpy (destination + scope.blockSize1, source + scope.startIndex2,
                     sizeof (float) * static_cast<size_t> (scope.blockSize2));

    return available;
}

void NoteMySampleAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, numSamples);

    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (auto* transport = getPlayHead())
    {
        if (const auto position = transport->getPosition())
        {
            transportPlaying.store (position->getIsPlaying());

            if (const auto ppq = position->getPpqPosition())
                transportPpq.store (*ppq);

            if (const auto sig = position->getTimeSignature())
                transportNumerator.store (sig->numerator);

            if (const auto seconds = position->getTimeInSeconds())
                transportSeconds.store (*seconds);
        }
    }

    auto* mono = monoScratch.getWritePointer (0);
    const auto chunkSize = monoScratch.getNumSamples();

    if (chunkSize <= 0)
        return;

    for (int offset = 0; offset < numSamples; offset += chunkSize)
    {
        const auto count = juce::jmin (chunkSize, numSamples - offset);

        juce::FloatVectorOperations::copy (mono, buffer.getReadPointer (0, offset), count);

        for (int ch = 1; ch < numChannels; ++ch)
            juce::FloatVectorOperations::add (mono, buffer.getReadPointer (ch, offset), count);

        if (numChannels > 1)
            juce::FloatVectorOperations::multiply (mono, 1.0f / static_cast<float> (numChannels), count);

        pushToFifo (mono, count);
    }

    // The buffer itself is left exactly as it arrived -- this is a meter, not an
    // effect, and it sits in the middle of the user's chain.
}

//==============================================================================
void NoteMySampleAudioProcessor::AnalysisThread::run()
{
    while (! threadShouldExit())
    {
        if (owner.resetRequested.exchange (false))
        {
            owner.engine.reset();

            const juce::ScopedLock sl (owner.resultLock);
            owner.latestSnapshot = {};
            owner.latestTimeline.clear();
        }

        owner.engine.setHold (owner.holdRequested.load());

        owner.engine.setTransport (owner.transportPlaying.load(),
                                   owner.transportPpq.load(),
                                   owner.transportNumerator.load(),
                                   owner.transportSeconds.load());

        auto didWork = false;

        for (;;)
        {
            const auto read = owner.popFromFifo (owner.drainScratch.data(),
                                                 static_cast<int> (owner.drainScratch.size()));

            if (read <= 0)
                break;

            owner.engine.feed (owner.drainScratch.data(), read);
            didWork = true;
        }

        if (didWork)
        {
            const juce::ScopedLock sl (owner.resultLock);
            owner.latestSnapshot = owner.engine.getSnapshot();
            owner.latestTimeline.assign (owner.engine.getTimeline().begin(),
                                         owner.engine.getTimeline().end());
        }

        // Roughly a block's worth of audio at a time; the FIFO absorbs the rest.
        wait (10);
    }
}

//==============================================================================
nms::AnalysisSnapshot NoteMySampleAudioProcessor::getSnapshot() const
{
    const juce::ScopedLock sl (resultLock);
    return latestSnapshot;
}

std::vector<nms::TimelineEntry> NoteMySampleAudioProcessor::getTimeline() const
{
    const juce::ScopedLock sl (resultLock);
    return latestTimeline;
}

void NoteMySampleAudioProcessor::resetAnalysis()
{
    resetRequested.store (true);
    analysisThread.notify();
}

void NoteMySampleAudioProcessor::setHold (bool shouldHold)
{
    holdRequested.store (shouldHold);
}

//==============================================================================
void NoteMySampleAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("NoteMySample");
    state.setProperty ("hold", holdRequested.load(), nullptr);

    juce::MemoryOutputStream stream (destData, false);
    state.writeToStream (stream);
}

void NoteMySampleAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const auto state = juce::ValueTree::readFromData (data, static_cast<size_t> (sizeInBytes));

    if (state.isValid() && state.hasType ("NoteMySample"))
        holdRequested.store (static_cast<bool> (state.getProperty ("hold", false)));
}

//==============================================================================
juce::AudioProcessorEditor* NoteMySampleAudioProcessor::createEditor()
{
    return new NoteMySampleAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoteMySampleAudioProcessor();
}
