#pragma once

#include "PluginProcessor.h"
#include "UI/ChordTimelineDisplay.h"
#include "UI/ChromaDisplay.h"
#include "UI/ReadoutPanel.h"
#include "UI/Theme.h"
#include "UI/TunerDisplay.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One window, everything on it.

    There is no settings page and no secondary view by design: the plugin is
    meant to be dropped after a sampler, glanced at, and left alone.  The only
    two controls are Hold (stop following the audio) and Reset (forget the key
    estimate), because those are the only two things a user actually needs to do
    while reading it.
*/
class NoteMySampleAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                               private juce::Timer
{
public:
    explicit NoteMySampleAudioProcessorEditor (NoteMySampleAudioProcessor&);
    ~NoteMySampleAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    NoteMySampleAudioProcessor& processorRef;

    nms::theme::ButtonLookAndFeel buttonLookAndFeel;

    nms::TunerDisplay tuner;
    nms::ReadoutPanel readout;
    nms::ChromaDisplay chroma;
    nms::ChordTimelineDisplay timeline;

    juce::TextButton holdButton { "Hold" };
    juce::TextButton resetButton { "Reset" };

    float displayedLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoteMySampleAudioProcessorEditor)
};
