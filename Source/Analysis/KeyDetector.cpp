#include "KeyDetector.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace nms
{

namespace
{
    /** Pearson correlation between two 12-element vectors. */
    float correlation (const std::array<float, kNumPitchClasses>& a,
                       const std::array<float, kNumPitchClasses>& b,
                       int rotation)
    {
        float meanA = 0.0f, meanB = 0.0f;

        for (int i = 0; i < kNumPitchClasses; ++i)
        {
            meanA += a[static_cast<size_t> (pitchClass (i + rotation))];
            meanB += b[static_cast<size_t> (i)];
        }

        meanA /= kNumPitchClasses;
        meanB /= kNumPitchClasses;

        float num = 0.0f, denomA = 0.0f, denomB = 0.0f;

        for (int i = 0; i < kNumPitchClasses; ++i)
        {
            const auto da = a[static_cast<size_t> (pitchClass (i + rotation))] - meanA;
            const auto db = b[static_cast<size_t> (i)] - meanB;
            num += da * db;
            denomA += da * da;
            denomB += db * db;
        }

        const auto denom = std::sqrt (denomA * denomB);
        return denom > 1.0e-9f ? num / denom : 0.0f;
    }
}

KeyDetector::KeyDetector()
{
    buildProfiles();
    reset();
}

void KeyDetector::buildProfiles()
{
    profiles.clear();

    auto add = [this] (ScaleType scale, std::array<float, kNumPitchClasses> w, float prior)
    {
        Profile p;
        p.scale = scale;
        p.weights = w;
        p.prior = prior;
        profiles.push_back (p);
    };

    // Krumhansl-Kessler probe-tone ratings; still the best-behaved profiles for
    // the two common cases.
    add (ScaleType::major,
         { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f },
         0.030f);

    add (ScaleType::minor,
         { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f },
         0.030f);

    // Modal profiles: tonic and fifth anchor the tonality, the third places it
    // major or minor, and the characteristic degree of the mode is raised so it
    // can outscore the parent scale when it is genuinely present.
    //          C     C#    D     D#    E     F     F#    G     G#    A     A#    B
    add (ScaleType::dorian,
         { 6.10f, 1.60f, 3.30f, 4.60f, 1.70f, 3.30f, 1.60f, 4.60f, 1.70f, 3.90f, 3.40f, 1.70f },
         0.0f);

    add (ScaleType::phrygian,
         { 6.10f, 4.00f, 1.60f, 4.60f, 1.70f, 3.30f, 1.60f, 4.60f, 3.30f, 1.70f, 3.40f, 1.70f },
         0.0f);

    add (ScaleType::lydian,
         { 6.10f, 1.60f, 3.30f, 1.70f, 4.30f, 1.70f, 3.90f, 4.60f, 1.60f, 3.30f, 1.70f, 3.40f },
         -0.005f);

    add (ScaleType::mixolydian,
         { 6.10f, 1.60f, 3.30f, 1.70f, 4.30f, 3.30f, 1.60f, 4.60f, 1.70f, 3.30f, 3.90f, 1.70f },
         0.0f);

    add (ScaleType::locrian,
         { 6.10f, 3.60f, 1.60f, 4.30f, 1.70f, 3.20f, 4.20f, 1.60f, 3.20f, 1.70f, 3.30f, 1.70f },
         -0.030f);

    add (ScaleType::harmonicMinor,
         { 6.10f, 1.60f, 3.30f, 4.60f, 1.70f, 3.30f, 1.60f, 4.60f, 3.30f, 1.70f, 1.60f, 3.90f },
         -0.005f);

    add (ScaleType::melodicMinor,
         { 6.10f, 1.60f, 3.30f, 4.60f, 1.70f, 3.30f, 1.60f, 4.60f, 1.70f, 3.30f, 1.60f, 3.80f },
         -0.015f);

    add (ScaleType::phrygianDominant,
         { 6.10f, 4.00f, 1.60f, 1.70f, 4.40f, 3.30f, 1.60f, 4.60f, 3.30f, 1.70f, 3.30f, 1.70f },
         -0.005f);
}

void KeyDetector::reset()
{
    accumulator.fill (0.0f);
    averaged.fill (0.0f);
    totalWeight = 0.0f;
}

void KeyDetector::accumulate (const Chroma& chroma, float weight)
{
    if (weight <= 0.0f)
        return;

    for (size_t i = 0; i < chroma.size(); ++i)
        accumulator[i] += chroma[i] * weight;

    totalWeight += weight;

    const auto peak = *std::max_element (accumulator.begin(), accumulator.end());

    if (peak > 0.0f)
        for (size_t i = 0; i < averaged.size(); ++i)
            averaged[i] = accumulator[i] / peak;
    else
        averaged = accumulator;
}

std::vector<KeyResult> KeyDetector::estimateRanked (int maxResults) const
{
    std::vector<KeyResult> ranked;

    if (totalWeight <= 0.0f)
        return ranked;

    ranked.reserve (profiles.size() * kNumPitchClasses);

    for (const auto& profile : profiles)
    {
        for (int tonic = 0; tonic < kNumPitchClasses; ++tonic)
        {
            KeyResult r;
            r.tonic = tonic;
            r.scale = profile.scale;
            r.confidence = correlation (averaged, profile.weights, tonic) + profile.prior;
            ranked.push_back (r);
        }
    }

    std::sort (ranked.begin(), ranked.end(),
               [] (const KeyResult& a, const KeyResult& b) { return a.confidence > b.confidence; });

    if (static_cast<int> (ranked.size()) > maxResults)
        ranked.resize (static_cast<size_t> (maxResults));

    return ranked;
}

KeyResult KeyDetector::estimate() const
{
    const auto ranked = estimateRanked (4);

    if (ranked.empty())
        return {};

    auto best = ranked.front();

    // Turn the raw correlation into something a user can read as a confidence.
    // A high correlation with a distant runner-up is a firm answer; a high
    // correlation with a close runner-up (the classic relative-major/minor tie)
    // is not, and should be shown as such.
    auto runnerUp = 0.0f;

    for (size_t i = 1; i < ranked.size(); ++i)
    {
        if (ranked[i].tonic == best.tonic && ranked[i].scale == best.scale)
            continue;

        runnerUp = ranked[i].confidence;
        break;
    }

    const auto strength = std::clamp ((best.confidence - 0.2f) / 0.7f, 0.0f, 1.0f);
    const auto margin = std::clamp ((best.confidence - runnerUp) / 0.25f, 0.0f, 1.0f);

    best.confidence = std::clamp (0.45f * strength + 0.55f * margin, 0.0f, 1.0f);

    return best;
}

} // namespace nms
