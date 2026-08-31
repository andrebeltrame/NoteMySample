#include "Theme.h"

namespace nms::theme
{

juce::Font monoFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                          height,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font uiFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> bounds, float corner)
{
    g.setColour (panel);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (panelEdge);
    g.drawRoundedRectangle (bounds.reduced (0.5f), corner, 1.0f);
}

void drawCaption (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area)
{
    g.setColour (textDim);
    g.setFont (uiFont (10.0f, true));
    g.drawText (text.toUpperCase(), area, juce::Justification::centredLeft, false);
}

//==============================================================================
ButtonLookAndFeel::ButtonLookAndFeel()
{
    setColour (juce::TextButton::textColourOffId, textSecondary);
    setColour (juce::TextButton::textColourOnId, background);
}

void ButtonLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour&, bool isHighlighted, bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto on = button.getToggleState();

    auto fill = on ? accent : panel;

    if (isDown)
        fill = fill.brighter (0.15f);
    else if (isHighlighted)
        fill = fill.brighter (0.07f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (on ? accent : panelEdge);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}

void ButtonLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                        bool, bool)
{
    g.setColour (button.getToggleState() ? background : textSecondary);
    g.setFont (uiFont (10.0f, true));
    g.drawText (button.getButtonText().toUpperCase(), button.getLocalBounds(),
                juce::Justification::centred, false);
}

} // namespace nms::theme
