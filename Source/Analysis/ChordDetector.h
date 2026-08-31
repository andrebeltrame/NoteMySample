#pragma once

#include "AnalysisTypes.h"

#include <vector>

namespace nms
{

/** Matches a chroma vector against a dictionary of chord templates.

    Two details matter more than the template list itself:

    - Weighted templates.  A root and third identify a chord; a ninth barely
      does.  Weighting the degrees stops a plain C major from being reported as
      Cmaj9 because a stray D crept into the chroma.

    - Hysteresis.  Frame-by-frame the winner flickers between neighbouring
      shapes.  The detector keeps the previous chord unless a challenger beats
      it by a clear margin, which is what makes the readout stable enough to
      read while a pad sustains.
*/
class ChordDetector
{
public:
    ChordDetector();

    void reset();

    /** @param chroma     current, normalised pitch-class energies
        @param bassPc     pitch class of the lowest sounding note, or -1
        @param numActive  how many distinct notes the analyser found  */
    ChordResult process (const Chroma& chroma, int bassPc, int numActive);

    /** One-shot match with no smoothing; used by the per-bar timeline and tests. */
    ChordResult match (const Chroma& chroma, int bassPc, int numActive) const;

private:
    struct Template
    {
        ChordQuality quality = ChordQuality::none;
        Chroma weights {};    // unit length, root at index 0
        float bias = 0.0f;    // preference for common shapes, added to the score
        int numTones = 0;
    };

    void buildTemplates();

    std::vector<Template> templates;

    ChordResult current;
    float currentScore = 0.0f;
    int stableFrames = 0;

    static constexpr float kSwitchMargin = 0.04f;
    static constexpr float kMinConfidence = 0.55f;
};

} // namespace nms
