#include "ReadoutPanel.h"

#include "../Analysis/MusicNames.h"
#include "Theme.h"

namespace nms
{

void ReadoutPanel::setSnapshot (const AnalysisSnapshot& s, bool preferFlats)
{
    snapshot = s;
    flats = preferFlats;
    repaint();
}

juce::Rectangle<int> ReadoutPanel::drawRow (juce::Graphics& g, juce::Rectangle<int> area,
                                            const juce::String& caption, const juce::String& value,
                                            juce::Colour valueColour, float confidence,
                                            float valueHeight)
{
    theme::drawCaption (g, caption, area.removeFromTop (13));

    auto valueArea = area.removeFromTop (static_cast<int> (valueHeight) + 4);

    g.setColour (valueColour);
    g.setFont (theme::uiFont (valueHeight, true));
    g.drawText (value, valueArea, juce::Justification::centredLeft, false);

    if (confidence >= 0.0f)
    {
        // Kept short and left-aligned so it reads as a meter rather than as an
        // underline beneath the value.
        auto bar = area.removeFromTop (3).withWidth (juce::jmin (area.getWidth(), 130)).toFloat();
        g.setColour (theme::meterTrack);
        g.fillRoundedRectangle (bar, 1.5f);

        auto filled = bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, confidence));
        g.setColour (valueColour.withAlpha (0.7f));
        g.fillRoundedRectangle (filled, 1.5f);
    }

    return area;
}

void ReadoutPanel::paint (juce::Graphics& g)
{
    theme::drawPanel (g, getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (14, 10);

    // --- chord ---------------------------------------------------------------
    {
        const auto hasChord = snapshot.hasSignal && snapshot.chord.root >= 0;
        const auto name = hasChord ? chordName (snapshot.chord, flats) : juce::String ("--");

        area = drawRow (g, area, "Chord", name,
                        hasChord ? theme::textPrimary : theme::textDim,
                        hasChord ? snapshot.chord.confidence : -1.0f, 28.0f);
        area.removeFromTop (6);
    }

    // --- notes ---------------------------------------------------------------
    {
        juce::StringArray names;

        for (int i = 0; i < snapshot.numNotes; ++i)
        {
            const auto& n = snapshot.notes[static_cast<size_t> (i)];

            if (n.strength >= 0.35f)
                names.add (midiNoteName (n.midi, flats));
        }

        const auto hasNotes = snapshot.hasSignal && ! names.isEmpty();

        area = drawRow (g, area, "Notes",
                        hasNotes ? names.joinIntoString ("  ") : juce::String ("--"),
                        hasNotes ? theme::textSecondary : theme::textDim, -1.0f, 15.0f);
        area.removeFromTop (6);
    }

    // --- key and scale -------------------------------------------------------
    {
        const auto hasKey = snapshot.key.tonic >= 0;

        area = drawRow (g, area, "Key / Scale",
                        hasKey ? keyName (snapshot.key, flats) : juce::String ("--"),
                        hasKey ? theme::accentCool : theme::textDim,
                        hasKey ? snapshot.key.confidence : -1.0f, 20.0f);

        if (hasKey)
        {
            juce::StringArray degrees;

            for (auto pc : scaleDegrees (snapshot.key))
                degrees.add (pitchClassName (pc, flats));

            area.removeFromTop (3);
            g.setColour (theme::textDim);
            g.setFont (theme::monoFont (10.0f));
            g.drawText (degrees.joinIntoString (" "), area.removeFromTop (13),
                        juce::Justification::centredLeft, false);
        }
    }
}

} // namespace nms
