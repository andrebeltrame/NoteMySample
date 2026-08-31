// Scans a VST3 bundle the way a host does, and instantiates it.
//
// Written to answer a specific question: does packing the Windows and Linux
// payloads into one bundle break plugin discovery?  A host walks the plug-in
// folder looking for bundles, and the merged bundle contains a nested file
// literally named NoteMySample.vst3 (the Windows DLL), which a naive scanner
// could mistake for a second plug-in.
//
// Usage: nms_scan <path to .vst3 bundle or containing folder>

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc < 2)
    {
        std::fprintf (stderr, "usage: nms_scan <path>\n");
        return 2;
    }

    const juce::File target { juce::String (argv[1]) };
    juce::VST3PluginFormat format;

    // 1. Directory search: what a host's plug-in scan actually does.
    const auto folder = target.existsAsFile() || target.isDirectory()
                            ? target.getParentDirectory()
                            : target;

    juce::FileSearchPath searchPath (folder.getFullPathName());
    const auto candidates = format.searchPathsForPlugins (searchPath, true, true);

    std::printf ("scan of %s\n", folder.getFullPathName().toRawUTF8());
    std::printf ("  candidates: %d\n", candidates.size());

    for (const auto& c : candidates)
        std::printf ("    %s\n", c.toRawUTF8());

    // 2. Identify the bundle itself.
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, target.getFullPathName());

    std::printf ("\ndescriptions in %s: %d\n",
                 target.getFileName().toRawUTF8(), found.size());

    for (const auto* d : found)
        std::printf ("    name=%s  vendor=%s  category=%s  isInstrument=%d  uid=%s\n",
                     d->name.toRawUTF8(),
                     d->manufacturerName.toRawUTF8(),
                     d->category.toRawUTF8(),
                     static_cast<int> (d->isInstrument),
                     d->createIdentifierString().toRawUTF8());

    if (found.isEmpty())
    {
        std::printf ("\nFAILED: the bundle yielded no plug-in descriptions\n");
        return 1;
    }

    // 3. Instantiate it, which is where a spec violation would surface.
    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());

    juce::String error;
    auto instance = formats.createPluginInstance (*found[0], 44100.0, 512, error);

    if (instance == nullptr)
    {
        std::printf ("\nFAILED to instantiate: %s\n", error.toRawUTF8());
        return 1;
    }

    std::printf ("\ninstantiated OK\n");
    std::printf ("    name          %s\n", instance->getName().toRawUTF8());
    std::printf ("    inputs        %d\n", instance->getTotalNumInputChannels());
    std::printf ("    outputs       %d\n", instance->getTotalNumOutputChannels());
    std::printf ("    parameters    %d\n", instance->getParameters().size());
    std::printf ("    has editor    %d\n", static_cast<int> (instance->hasEditor()));
    std::printf ("    latency       %d\n", instance->getLatencySamples());

    instance->prepareToPlay (44100.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    buffer.clear();
    juce::MidiBuffer midi;
    instance->processBlock (buffer, midi);
    instance->releaseResources();

    std::printf ("    processed a block without crashing\n");

    instance.reset();
    return 0;
}
