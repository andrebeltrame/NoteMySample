#include "ChromaDisplay.h"

#include "../Analysis/MusicNames.h"
#include "Theme.h"

#include <algorithm>

namespace nms
{

void ChromaDisplay::setSnapshot (const AnalysisSnapshot& s, bool preferFlats)
{
    // Ease the bars towards the new values so the display reads as a level
    // meter rather than a strobe.
    for (size_t i = 0; i < live.size(); ++i)
        live[i] += (s.chroma[i] - live[i]) * 0.35f;

    average = s.longTermChroma;
    flats = preferFlats;
    root = s.chord.root;

    highlighted.clear();

    for (int i = 0; i < s.numNotes; ++i)
        if (s.notes[static_cast<size_t> (i)].strength >= 0.35f)
            highlighted.push_back (pitchClass (s.notes[static_cast<size_t> (i)].midi));

    inScale = scaleDegrees (s.key);

    repaint();
}

void ChromaDisplay::paint (juce::Graphics& g)
{
    theme::drawPanel (g, getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (12, 8);
    theme::drawCaption (g, "Pitch classes", area.removeFromTop (13));

    auto labels = area.removeFromBottom (13);
    area.removeFromBottom (3);

    const auto slotWidth = area.getWidth() / 12.0f;

    for (int pc = 0; pc < 12; ++pc)
    {
        const auto x = area.getX() + pc * slotWidth;
        auto slot = juce::Rectangle<float> (x, static_cast<float> (area.getY()),
                                            slotWidth, static_cast<float> (area.getHeight()))
                        .reduced (slotWidth * 0.16f, 0.0f);

        const auto isChordTone = std::find (highlighted.begin(), highlighted.end(), pc)
                              != highlighted.end();
        const auto isScaleTone = std::find (inScale.begin(), inScale.end(), pc) != inScale.end();

        g.setColour (theme::meterTrack);
        g.fillRoundedRectangle (slot, 2.0f);

        // Long-term average as a faint outline behind the live bar.
        const auto avgHeight = slot.getHeight() * juce::jlimit (0.0f, 1.0f, average[static_cast<size_t> (pc)]);

        if (avgHeight > 1.0f)
        {
            g.setColour (theme::accentCool.withAlpha (0.20f));
            g.fillRoundedRectangle (slot.withTop (slot.getBottom() - avgHeight), 2.0f);
        }

        const auto height = slot.getHeight() * juce::jlimit (0.0f, 1.0f, live[static_cast<size_t> (pc)]);

        if (height > 1.0f)
        {
            auto colour = theme::textDim;

            if (pc == root)
                colour = theme::accent;
            else if (isChordTone)
                colour = theme::accent.withRotatedHue (0.02f).withMultipliedBrightness (0.85f);
            else if (isScaleTone)
                colour = theme::accentCool.withMultipliedBrightness (0.8f);

            g.setColour (colour);
            g.fillRoundedRectangle (slot.withTop (slot.getBottom() - height), 2.0f);
        }

        auto labelSlot = juce::Rectangle<int> (juce::roundToInt (x), labels.getY(),
                                               juce::roundToInt (slotWidth), labels.getHeight());

        g.setColour (pc == root ? theme::accent
                                : (isChordTone ? theme::textSecondary : theme::textDim));
        g.setFont (theme::monoFont (9.5f, pc == root));
        g.drawText (pitchClassName (pc, flats), labelSlot, juce::Justification::centred, false);
    }
}

} // namespace nms
