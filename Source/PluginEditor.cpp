#include "PluginEditor.h"

#include "Analysis/MusicNames.h"

//==============================================================================
NoteMySampleAudioProcessorEditor::NoteMySampleAudioProcessorEditor (NoteMySampleAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    addAndMakeVisible (tuner);
    addAndMakeVisible (readout);
    addAndMakeVisible (chroma);
    addAndMakeVisible (timeline);

    holdButton.setLookAndFeel (&buttonLookAndFeel);
    holdButton.setClickingTogglesState (true);
    holdButton.setToggleState (processorRef.isHeld(), juce::dontSendNotification);
    holdButton.setTooltip ("Freeze the readout without losing what has been analysed");
    holdButton.onClick = [this] { processorRef.setHold (holdButton.getToggleState()); };
    addAndMakeVisible (holdButton);

    resetButton.setLookAndFeel (&buttonLookAndFeel);
    resetButton.setTooltip ("Forget the key estimate and the progression, and start again");
    resetButton.onClick = [this] { processorRef.resetAnalysis(); };
    addAndMakeVisible (resetButton);

    setSize (640, 400);
    startTimerHz (30);
}

NoteMySampleAudioProcessorEditor::~NoteMySampleAudioProcessorEditor()
{
    holdButton.setLookAndFeel (nullptr);
    resetButton.setLookAndFeel (nullptr);
}

//==============================================================================
void NoteMySampleAudioProcessorEditor::timerCallback()
{
    const auto snapshot = processorRef.getSnapshot();

    // Spelling follows the detected key, so a track in Eb minor reads "Bb" and
    // not "A#".  Falling back to sharps when there is no key yet matches what
    // most sample packs and DAWs do.
    const auto flats = nms::keyPrefersFlats (snapshot.key);

    tuner.setTuningOffset (snapshot.tuningOffsetCents);
    tuner.setNote (snapshot.dominant, flats, snapshot.hasSignal);
    readout.setSnapshot (snapshot, flats);
    chroma.setSnapshot (snapshot, flats);
    timeline.setEntries (processorRef.getTimeline(), flats);

    const auto target = snapshot.hasSignal ? snapshot.level : 0.0f;
    displayedLevel += (target - displayedLevel) * (target > displayedLevel ? 0.6f : 0.12f);
    repaint (getLocalBounds().removeFromTop (34));
}

//==============================================================================
void NoteMySampleAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (nms::theme::background);

    auto header = getLocalBounds().removeFromTop (34).reduced (16, 0);

    g.setColour (nms::theme::textPrimary);
    g.setFont (nms::theme::uiFont (13.0f, true));
    g.drawText ("NOTE MY SAMPLE", header.removeFromLeft (150),
                juce::Justification::centredLeft, false);

    // Input level, right of the buttons: without it a silent readout looks
    // broken rather than simply unfed.
    auto meter = header.removeFromRight (56).withSizeKeepingCentre (56, 4);
    g.setColour (nms::theme::meterTrack);
    g.fillRoundedRectangle (meter.toFloat(), 2.0f);

    if (displayedLevel > 0.001f)
    {
        g.setColour (nms::theme::accent.withAlpha (0.8f));
        g.fillRoundedRectangle (meter.toFloat().withWidth (meter.getWidth() * displayedLevel), 2.0f);
    }
}

void NoteMySampleAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    auto header = area.removeFromTop (34).reduced (16, 6);
    header.removeFromRight (64);                       // room for the level meter
    resetButton.setBounds (header.removeFromRight (54));
    header.removeFromRight (6);
    holdButton.setBounds (header.removeFromRight (46));

    area.reduce (12, 0);
    area.removeFromBottom (12);

    timeline.setBounds (area.removeFromBottom (62));
    area.removeFromBottom (10);

    chroma.setBounds (area.removeFromBottom (100));
    area.removeFromBottom (10);

    // Tuner on the left, the rest of the readout on the right.
    const auto tunerWidth = juce::roundToInt (area.getWidth() * 0.46f);
    tuner.setBounds (area.removeFromLeft (tunerWidth));
    area.removeFromLeft (10);
    readout.setBounds (area);
}
