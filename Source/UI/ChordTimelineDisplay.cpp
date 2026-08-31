#include "ChordTimelineDisplay.h"

#include "../Analysis/MusicNames.h"
#include "Theme.h"

namespace nms
{

void ChordTimelineDisplay::setEntries (const std::vector<TimelineEntry>& newEntries, bool preferFlats)
{
    if (newEntries.size() == entries.size() && flats == preferFlats
        && (entries.empty()
            || (entries.back().chord.root == newEntries.back().chord.root
                && entries.back().chord.quality == newEntries.back().chord.quality)))
        return;

    entries = newEntries;
    flats = preferFlats;
    repaint();
}

void ChordTimelineDisplay::paint (juce::Graphics& g)
{
    theme::drawPanel (g, getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (12, 8);
    theme::drawCaption (g, "Progression", area.removeFromTop (13));
    area.removeFromTop (2);

    if (entries.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (11.0f));
        g.drawText ("play the sample to build the progression", area,
                    juce::Justification::centredLeft, false);
        return;
    }

    constexpr int cellWidth = 62;
    const auto maxCells = juce::jmax (1, area.getWidth() / cellWidth);
    const auto first = juce::jmax (0, static_cast<int> (entries.size()) - maxCells);

    auto x = area.getX();

    for (auto i = static_cast<size_t> (first); i < entries.size(); ++i)
    {
        const auto& entry = entries[i];
        const auto isNewest = (i + 1 == entries.size());

        auto cell = juce::Rectangle<int> (x, area.getY(), cellWidth - 4, area.getHeight());

        g.setColour (isNewest ? theme::accent.withAlpha (0.16f) : theme::meterTrack.withAlpha (0.6f));
        g.fillRoundedRectangle (cell.toFloat(), 3.0f);

        auto text = cell.reduced (4, 2);

        if (entry.barNumber >= 0)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::monoFont (8.5f));
            g.drawText ("bar " + juce::String (entry.barNumber + 1), text.removeFromTop (10),
                        juce::Justification::centredLeft, false);
        }

        g.setColour (isNewest ? theme::accent : theme::textSecondary);
        g.setFont (theme::uiFont (15.0f, isNewest));
        g.drawText (chordName (entry.chord, flats), text, juce::Justification::centredLeft, false);

        x += cellWidth;
    }
}

} // namespace nms
