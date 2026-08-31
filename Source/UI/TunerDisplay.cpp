#include "TunerDisplay.h"

#include "../Analysis/MusicNames.h"
#include "Theme.h"

namespace nms
{

void TunerDisplay::setNote (const DetectedNote& newNote, bool preferFlats, bool hasSignal)
{
    note = newNote;
    flats = preferFlats;
    active = hasSignal && newNote.midi >= 0;

    const auto target = active ? juce::jlimit (-50.0f, 50.0f, newNote.cents) : 0.0f;
    displayedCents += (target - displayedCents) * 0.25f;

    repaint();
}

void TunerDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    theme::drawPanel (g, bounds);

    auto area = getLocalBounds().reduced (14, 10);

    theme::drawCaption (g, "Note", area.removeFromTop (14));

    // --- note name -----------------------------------------------------------
    auto nameArea = area.removeFromTop (58);

    if (! active)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (46.0f, true));
        g.drawText ("--", nameArea, juce::Justification::centredLeft, false);

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.0f));
        g.drawText ("waiting for audio", area.removeFromTop (18),
                    juce::Justification::centredLeft, false);
        return;
    }

    const auto pitchName = pitchClassName (pitchClass (note.midi), flats);
    const auto octave = juce::String (octaveForMidi (note.midi));

    g.setColour (theme::textPrimary);
    g.setFont (theme::uiFont (46.0f, true));
    const auto nameWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), pitchName);
    g.drawText (pitchName, nameArea.removeFromLeft (nameWidth + 4),
                juce::Justification::centredLeft, false);

    g.setColour (theme::textSecondary);
    g.setFont (theme::uiFont (24.0f));
    g.drawText (octave, nameArea.removeFromLeft (26), juce::Justification::centredLeft, false);

    // --- frequency and cents -------------------------------------------------
    const auto cents = juce::roundToInt (note.cents);
    const auto inTune = std::abs (cents) <= 6;

    g.setColour (inTune ? theme::accent : theme::accentWarm);
    g.setFont (theme::monoFont (22.0f, true));
    g.drawText ((cents > 0 ? "+" : "") + juce::String (cents) + " ct",
                nameArea, juce::Justification::centredRight, false);

    auto infoArea = area.removeFromTop (16);
    g.setColour (theme::textSecondary);
    g.setFont (theme::monoFont (11.0f));
    g.drawText (juce::String (note.hz, 2) + " Hz", infoArea,
                juce::Justification::centredLeft, false);

    if (std::abs (tuningOffsetCents) >= 8.0f)
    {
        // The whole take is off A=440; say so, because that changes what the
        // user should do about it (retune the sampler, not the single note).
        const auto reference = 440.0 * std::pow (2.0, tuningOffsetCents / 1200.0);
        g.setColour (theme::accentWarm);
        g.drawText ("ref A=" + juce::String (reference, 1) + " Hz", infoArea,
                    juce::Justification::centredRight, false);
    }

    // --- cents meter ---------------------------------------------------------
    area.removeFromTop (8);
    auto meter = area.removeFromTop (18).toFloat();

    g.setColour (theme::meterTrack);
    g.fillRoundedRectangle (meter, 3.0f);

    const auto centre = meter.getCentreX();

    // Gridlines every 10 cents give the eye something to measure against.
    for (int c = -50; c <= 50; c += 10)
    {
        const auto x = centre + (c / 50.0f) * meter.getWidth() * 0.5f;
        const auto isCentre = (c == 0);
        g.setColour (isCentre ? theme::textSecondary : theme::panelEdge);
        g.fillRect (x - 0.5f, meter.getY() + (isCentre ? 1.0f : 5.0f),
                    1.0f, meter.getHeight() - (isCentre ? 2.0f : 10.0f));
    }

    const auto x = centre + (displayedCents / 50.0f) * meter.getWidth() * 0.5f;
    const auto barLeft = juce::jmin (centre, x);
    const auto barWidth = std::abs (x - centre);

    g.setColour ((inTune ? theme::accent : theme::accentWarm).withAlpha (0.35f));
    g.fillRect (barLeft, meter.getY() + 2.0f, juce::jmax (barWidth, 1.0f), meter.getHeight() - 4.0f);

    g.setColour (inTune ? theme::accent : theme::accentWarm);
    g.fillRoundedRectangle (x - 1.5f, meter.getY(), 3.0f, meter.getHeight(), 1.5f);

    auto scaleLabels = area.removeFromTop (12);
    g.setColour (theme::textDim);
    g.setFont (theme::monoFont (9.0f));
    g.drawText ("-50", scaleLabels, juce::Justification::centredLeft, false);
    g.drawText ("0", scaleLabels, juce::Justification::centred, false);
    g.drawText ("+50", scaleLabels, juce::Justification::centredRight, false);
}

} // namespace nms
