#pragma once

#include "../Analysis/AnalysisTypes.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace nms
{

/** The headline readout: which note the sample actually is, and how far it sits
    from that note.

    The cents scale is the whole point of the plugin.  A pad labelled "Cmin_pad"
    that reads C3 -38 cents is not a C sample -- it was pitched from something
    else, and dropping it next to an in-tune C will beat.  So the deviation gets
    the same visual weight as the note name itself.
*/
class TunerDisplay final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;

    void setNote (const DetectedNote& note, bool preferFlats, bool hasSignal);
    void setTuningOffset (float cents) { tuningOffsetCents = cents; }

private:
    DetectedNote note;
    bool flats = false;
    bool active = false;
    float tuningOffsetCents = 0.0f;

    // Smoothed purely for display: the underlying estimate is already stable,
    // but a needle that snaps between frames is hard to read.
    float displayedCents = 0.0f;
};

} // namespace nms
