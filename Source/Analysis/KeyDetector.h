#pragma once

#include "AnalysisTypes.h"

#include <array>
#include <vector>

namespace nms
{

/** Estimates key and scale from a long-term chroma average.

    Uses Krumhansl-Schmuckler profile correlation for major and minor, extended
    with profiles for the modes that actually turn up in electronic music
    (dorian, phrygian, harmonic minor and phrygian dominant especially).

    Because the modes are rotations of the same pitch set, the tonic weighting is
    what separates them and the result is genuinely ambiguous on short material.
    The detector therefore reports a confidence derived from the gap to the
    runner-up, and keeps the alternatives available so the UI can show that a
    "C Major" reading is really a toss-up with "A Minor".
*/
class KeyDetector
{
public:
    KeyDetector();

    void reset();

    /** Folds one analysis frame into the running average. */
    void accumulate (const Chroma& chroma, float weight = 1.0f);

    /** Re-scores the running average.  Cheap enough to call every UI frame. */
    KeyResult estimate() const;

    /** Best few readings, strongest first. */
    std::vector<KeyResult> estimateRanked (int maxResults = 3) const;

    const Chroma& getAverageChroma() const noexcept { return averaged; }

    /** How much material has been folded in; the UI greys the key out until
        there is enough to be meaningful. */
    float getObservationWeight() const noexcept { return totalWeight; }

private:
    void buildProfiles();

    struct Profile
    {
        ScaleType scale = ScaleType::major;
        std::array<float, kNumPitchClasses> weights {};
        float prior = 0.0f;
    };

    std::vector<Profile> profiles;
    Chroma accumulator {};
    Chroma averaged {};
    float totalWeight = 0.0f;
};

} // namespace nms
