#pragma once

#include "../Analysis/AnalysisTypes.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace nms
{

/** Chord, notes, key and scale, stacked in one panel.

    Everything here carries a confidence bar rather than a bare answer.  On a
    two-second atmo there often is no single right key, and a readout that hides
    that is worse than one that admits it.
*/
class ReadoutPanel final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;

    void setSnapshot (const AnalysisSnapshot&, bool preferFlats);

private:
    /** Draws one caption/value/confidence row and returns what is left of the
        area below it. */
    juce::Rectangle<int> drawRow (juce::Graphics&, juce::Rectangle<int> area,
                                  const juce::String& caption, const juce::String& value,
                                  juce::Colour valueColour, float confidence, float valueHeight);

    AnalysisSnapshot snapshot;
    bool flats = false;
};

} // namespace nms
