#include "ChordDetector.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace nms
{

namespace
{
    struct TemplateSpec
    {
        ChordQuality quality;
        std::vector<std::pair<int, float>> degrees;   // semitone from root, weight
        float bias;
    };

    /** Degree weights: root and third carry the identity, the fifth confirms it,
        sevenths colour it and ninths are almost decoration.  The bias term is a
        prior — triads are far more common than ninth chords in the material this
        plugin analyses, so a ninth chord has to earn its extra note. */
    const std::vector<TemplateSpec>& specs()
    {
        static const std::vector<TemplateSpec> s
        {
            { ChordQuality::single,          { { 0, 1.0f } },                                                              -0.02f },
            { ChordQuality::fifth,           { { 0, 1.0f }, { 7, 0.9f } },                                                  0.005f },
            { ChordQuality::major,           { { 0, 1.0f }, { 4, 1.0f }, { 7, 0.9f } },                                     0.030f },
            { ChordQuality::minor,           { { 0, 1.0f }, { 3, 1.0f }, { 7, 0.9f } },                                     0.030f },
            { ChordQuality::sus2,            { { 0, 1.0f }, { 2, 0.9f }, { 7, 0.9f } },                                     0.005f },
            { ChordQuality::sus4,            { { 0, 1.0f }, { 5, 0.9f }, { 7, 0.9f } },                                     0.005f },
            { ChordQuality::diminished,      { { 0, 1.0f }, { 3, 1.0f }, { 6, 0.9f } },                                    -0.005f },
            { ChordQuality::augmented,       { { 0, 1.0f }, { 4, 1.0f }, { 8, 0.9f } },                                    -0.015f },
            { ChordQuality::major6,          { { 0, 1.0f }, { 4, 1.0f }, { 7, 0.9f }, { 9, 0.7f } },                       -0.010f },
            { ChordQuality::minor6,          { { 0, 1.0f }, { 3, 1.0f }, { 7, 0.9f }, { 9, 0.7f } },                       -0.010f },
            { ChordQuality::dominant7,       { { 0, 1.0f }, { 4, 1.0f }, { 7, 0.9f }, { 10, 0.8f } },                       0.010f },
            { ChordQuality::major7,          { { 0, 1.0f }, { 4, 1.0f }, { 7, 0.9f }, { 11, 0.8f } },                       0.010f },
            { ChordQuality::minor7,          { { 0, 1.0f }, { 3, 1.0f }, { 7, 0.9f }, { 10, 0.8f } },                       0.010f },
            { ChordQuality::minorMajor7,     { { 0, 1.0f }, { 3, 1.0f }, { 7, 0.9f }, { 11, 0.8f } },                      -0.020f },
            { ChordQuality::halfDiminished7, { { 0, 1.0f }, { 3, 1.0f }, { 6, 0.9f }, { 10, 0.8f } },                      -0.010f },
            { ChordQuality::diminished7,     { { 0, 1.0f }, { 3, 1.0f }, { 6, 0.9f }, { 9, 0.8f } },                       -0.020f },
            { ChordQuality::add9,            { { 0, 1.0f }, { 2, 0.6f }, { 4, 1.0f }, { 7, 0.9f } },                       -0.015f },
            { ChordQuality::major9,          { { 0, 1.0f }, { 2, 0.6f }, { 4, 1.0f }, { 7, 0.9f }, { 11, 0.8f } },         -0.020f },
            { ChordQuality::minor9,          { { 0, 1.0f }, { 2, 0.6f }, { 3, 1.0f }, { 7, 0.9f }, { 10, 0.8f } },         -0.020f },
            { ChordQuality::dominant9,       { { 0, 1.0f }, { 2, 0.6f }, { 4, 1.0f }, { 7, 0.9f }, { 10, 0.8f } },         -0.020f },
        };

        return s;
    }
}

ChordDetector::ChordDetector()
{
    buildTemplates();
}

void ChordDetector::buildTemplates()
{
    templates.clear();

    for (const auto& spec : specs())
    {
        Template t;
        t.quality = spec.quality;
        t.bias = spec.bias;
        t.numTones = static_cast<int> (spec.degrees.size());
        t.weights.fill (0.0f);

        for (const auto& [semitone, weight] : spec.degrees)
            t.weights[static_cast<size_t> (pitchClass (semitone))] = weight;

        auto norm = 0.0f;

        for (auto w : t.weights)
            norm += w * w;

        norm = std::sqrt (norm);

        if (norm > 0.0f)
            for (auto& w : t.weights)
                w /= norm;

        templates.push_back (t);
    }
}

void ChordDetector::reset()
{
    current = {};
    currentScore = 0.0f;
    stableFrames = 0;
}

ChordResult ChordDetector::match (const Chroma& chroma, int bassPc, int numActive) const
{
    // Normalise to unit length so the score is a cosine similarity and is
    // independent of how loud the sample happens to be.
    auto norm = 0.0f;

    for (auto c : chroma)
        norm += c * c;

    norm = std::sqrt (norm);

    ChordResult result;

    if (norm < 1.0e-6f)
        return result;

    Chroma unit {};

    for (size_t i = 0; i < chroma.size(); ++i)
        unit[i] = chroma[i] / norm;

    float bestScore = -1.0f;

    for (const auto& t : templates)
    {
        // A single detected pitch cannot support a four-note chord; refusing to
        // guess is more useful than confidently naming a chord that is not there.
        if (numActive > 0 && t.numTones > numActive + 1)
            continue;

        for (int root = 0; root < kNumPitchClasses; ++root)
        {
            float score = 0.0f;

            for (int i = 0; i < kNumPitchClasses; ++i)
                score += unit[static_cast<size_t> (pitchClass (root + i))]
                       * t.weights[static_cast<size_t> (i)];

            score += t.bias;

            // Nudge towards roots that agree with the bass note: in real music
            // the bass is the strongest single cue for the root.
            if (bassPc >= 0 && pitchClass (bassPc) == root)
                score += 0.03f;

            if (score > bestScore)
            {
                bestScore = score;
                result.root = root;
                result.quality = t.quality;
            }
        }
    }

    result.confidence = std::clamp (bestScore, 0.0f, 1.0f);
    result.bass = bassPc;

    return result;
}

ChordResult ChordDetector::process (const Chroma& chroma, int bassPc, int numActive)
{
    const auto candidate = match (chroma, bassPc, numActive);

    if (candidate.root < 0 || candidate.confidence < kMinConfidence)
    {
        if (++stableFrames > 12)
        {
            current = {};
            currentScore = 0.0f;
        }

        return current;
    }

    const auto sameChord = candidate.root == current.root
                        && candidate.quality == current.quality;

    if (sameChord)
    {
        currentScore = 0.7f * currentScore + 0.3f * candidate.confidence;
        current.confidence = currentScore;
        current.bass = candidate.bass;
        stableFrames = 0;
        return current;
    }

    // A challenger has to be clearly better before the readout changes, so the
    // display does not flicker between, say, Am7 and C6 on every frame.
    if (candidate.confidence > currentScore + kSwitchMargin || current.root < 0)
    {
        current = candidate;
        currentScore = candidate.confidence;
        stableFrames = 0;
    }
    else
    {
        currentScore = 0.9f * currentScore;
    }

    return current;
}

} // namespace nms
