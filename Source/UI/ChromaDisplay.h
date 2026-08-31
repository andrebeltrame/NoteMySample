#pragma once

#include "../Analysis/AnalysisTypes.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace nms
{

/** Twelve bars, one per pitch class.

    Solid bars are the current window, the outline behind them is the running
    average for the whole take.  Seeing both at once is what tells you whether a
    chord reading is momentary or is the sample's actual harmonic centre.
*/
class ChromaDisplay final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;

    void setSnapshot (const AnalysisSnapshot&, bool preferFlats);

private:
    Chroma live {};
    Chroma average {};
    std::vector<int> highlighted;   // chord tones
    std::vector<int> inScale;
    int root = -1;
    bool flats = false;
};

} // namespace nms
