#pragma once

#include "../Analysis/AnalysisTypes.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace nms
{

/** The chord sequence as it went by, newest on the right.

    When the host is playing, each cell is one bar and carries its bar number, so
    a loop can be transcribed straight off the strip.  With no transport running
    -- a one-shot dragged onto a track, or a sample previewed in the browser --
    cells are cut whenever the chord changes instead.
*/
class ChordTimelineDisplay final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;

    void setEntries (const std::vector<TimelineEntry>&, bool preferFlats);

private:
    std::vector<TimelineEntry> entries;
    bool flats = false;
};

} // namespace nms
