// Renders the plugin editor to a PNG without a host.
//
// Feeds the processor a synthetic passage, lets the analysis thread catch up,
// then paints the editor straight into an image.  Useful for checking a layout
// change on a machine with no DAW, and it is where the README screenshot comes
// from.
//
// Usage: nms_preview [output.png]

#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include "../Source/Analysis/MusicNames.h"

#include <cmath>
#include <cstdio>

namespace
{
    constexpr double kSampleRate = 44100.0;
    constexpr int kBlockSize = 512;
    constexpr double kPi = 3.14159265358979323846;

    /** A soft, harmonically rich voice -- roughly what a pad looks like to the
        analyser, which is the material the plugin is aimed at. */
    void renderChord (juce::AudioBuffer<float>& buffer, const juce::Array<int>& midiNotes,
                      double startPhaseSeconds)
    {
        buffer.clear();

        for (auto midi : midiNotes)
        {
            const auto hz = nms::hzFromMidi (midi);

            for (int h = 1; h <= 6; ++h)
            {
                const auto partial = hz * h;

                if (partial > kSampleRate * 0.45)
                    break;

                const auto gain = 0.16f / (h * midiNotes.size());

                for (int i = 0; i < buffer.getNumSamples(); ++i)
                {
                    const auto t = startPhaseSeconds + i / kSampleRate;
                    const auto sample = static_cast<float> (std::sin (2.0 * kPi * partial * t) * gain);

                    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                        buffer.addSample (ch, i, sample);
                }
            }
        }
    }
}

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File output (argc > 1 ? juce::String (argv[1])
                                      : juce::File::getCurrentWorkingDirectory()
                                            .getChildFile ("preview.png").getFullPathName());

    NoteMySampleAudioProcessor processor;
    processor.prepareToPlay (kSampleRate, kBlockSize);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setBounds (0, 0, editor->getWidth(), editor->getHeight());

    // Four bars at 120 bpm, voiced low and wide the way a pad usually is.
    const juce::Array<juce::Array<int>> progression
    {
        juce::Array<int> { 42, 45, 49, 52 },   // F#m7
        juce::Array<int> { 38, 42, 45, 49 },   // Dmaj7
        juce::Array<int> { 45, 49, 52, 56 },   // Amaj7
        juce::Array<int> { 40, 44, 47, 51 },   // Emaj7
    };

    juce::AudioBuffer<float> block (2, kBlockSize);
    juce::MidiBuffer midi;

    double seconds = 0.0;
    double ppq = 0.0;

    for (const auto& chord : progression)
    {
        const auto blocksPerBar = static_cast<int> (2.0 * kSampleRate / kBlockSize);

        for (int i = 0; i < blocksPerBar; ++i)
        {
            renderChord (block, chord, seconds);
            processor.processBlock (block, midi);
            seconds += kBlockSize / kSampleRate;

            // Let the analysis thread drain and the editor's timer fire.
            if ((i % 16) == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (4);
        }

        ppq += 4.0;
    }

    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);

    juce::Image image (juce::Image::ARGB, editor->getWidth(), editor->getHeight(), true);
    {
        juce::Graphics g (image);
        editor->paintEntireComponent (g, true);
    }

    juce::PNGImageFormat png;
    output.deleteFile();

    if (auto stream = output.createOutputStream())
    {
        if (! png.writeImageToStream (image, *stream))
        {
            std::fprintf (stderr, "failed to encode %s\n", output.getFullPathName().toRawUTF8());
            return 1;
        }
    }
    else
    {
        std::fprintf (stderr, "could not open %s for writing\n", output.getFullPathName().toRawUTF8());
        return 1;
    }

    const auto snapshot = processor.getSnapshot();

    std::printf ("wrote %s\n", output.getFullPathName().toRawUTF8());
    std::printf ("note  %s\nchord %s\nkey   %s\n",
                 nms::midiNoteName (snapshot.dominant.midi).c_str(),
                 nms::chordName (snapshot.chord).c_str(),
                 nms::keyName (snapshot.key).c_str());

    editor.reset();
    return 0;
}
