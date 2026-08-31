#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace nms::theme
{

// A deliberately narrow palette: this is a meter that sits next to a sampler,
// so it should read at a glance and never compete with the DAW's own chrome.
inline const juce::Colour background   { 0xff14161a };
inline const juce::Colour panel        { 0xff1c1f26 };
inline const juce::Colour panelEdge    { 0xff2a2f3a };
inline const juce::Colour textPrimary  { 0xfff2f4f8 };
inline const juce::Colour textSecondary{ 0xff8b93a3 };
inline const juce::Colour textDim      { 0xff5a6272 };
inline const juce::Colour accent       { 0xff5ad1a0 };   // in tune / confident
inline const juce::Colour accentWarm   { 0xffe8b04b };   // out of tune / unsure
inline const juce::Colour accentCool   { 0xff5aa8d1 };   // key and scale
inline const juce::Colour meterTrack   { 0xff262b34 };

juce::Font monoFont (float height, bool bold = false);
juce::Font uiFont (float height, bool bold = false);

/** Rounded panel with a hairline edge, used for every block in the editor. */
void drawPanel (juce::Graphics& g, juce::Rectangle<float> bounds, float corner = 6.0f);

/** Small uppercase caption used to label each readout. */
void drawCaption (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area);

/** Flat toggle button styled to match the panels. */
class ButtonLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ButtonLookAndFeel();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool isHighlighted, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool isHighlighted, bool isDown) override;
};

} // namespace nms::theme
