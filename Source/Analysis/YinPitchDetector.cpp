#include "YinPitchDetector.h"

#include <algorithm>
#include <cmath>

namespace nms
{

void YinPitchDetector::prepare (double newSampleRate, int newWindowSize)
{
    sampleRate = newSampleRate;
    windowSize = newWindowSize;
    maxTau = std::min (windowSize / 2, static_cast<int> (sampleRate / kMinHz));
    diff.assign (static_cast<size_t> (maxTau), 0.0f);
    reset();
}

void YinPitchDetector::reset()
{
    std::fill (diff.begin(), diff.end(), 0.0f);
    aperiodicity = 1.0f;
}

void YinPitchDetector::difference (const float* samples)
{
    const auto frames = windowSize - maxTau;

    for (int tau = 0; tau < maxTau; ++tau)
    {
        double sum = 0.0;

        for (int i = 0; i < frames; ++i)
        {
            const auto d = static_cast<double> (samples[i]) - samples[i + tau];
            sum += d * d;
        }

        diff[static_cast<size_t> (tau)] = static_cast<float> (sum);
    }
}

void YinPitchDetector::cumulativeMeanNormalise()
{
    diff[0] = 1.0f;
    double running = 0.0;

    for (int tau = 1; tau < maxTau; ++tau)
    {
        running += diff[static_cast<size_t> (tau)];
        diff[static_cast<size_t> (tau)] = running > 0.0
            ? static_cast<float> (diff[static_cast<size_t> (tau)] * tau / running)
            : 1.0f;
    }
}

int YinPitchDetector::absoluteThreshold() const
{
    const auto minTau = std::max (2, static_cast<int> (sampleRate / kMaxHz));

    for (int tau = minTau; tau < maxTau - 1; ++tau)
    {
        if (diff[static_cast<size_t> (tau)] < kThreshold)
        {
            // Walk to the local minimum of this dip.
            while (tau + 1 < maxTau
                   && diff[static_cast<size_t> (tau + 1)] < diff[static_cast<size_t> (tau)])
                ++tau;

            return tau;
        }
    }

    // Nothing crossed the threshold: fall back to the global minimum so that a
    // marginally periodic pad still yields something, flagged by a high
    // aperiodicity value.
    const auto it = std::min_element (diff.begin() + minTau, diff.begin() + maxTau);
    return static_cast<int> (std::distance (diff.begin(), it));
}

float YinPitchDetector::parabolicInterpolation (int tau) const
{
    if (tau <= 0 || tau >= maxTau - 1)
        return static_cast<float> (tau);

    const auto a = diff[static_cast<size_t> (tau - 1)];
    const auto b = diff[static_cast<size_t> (tau)];
    const auto c = diff[static_cast<size_t> (tau + 1)];
    const auto denom = a - 2.0f * b + c;

    if (std::abs (denom) < 1.0e-12f)
        return static_cast<float> (tau);

    return static_cast<float> (tau) + 0.5f * (a - c) / denom;
}

float YinPitchDetector::process (const float* samples)
{
    if (maxTau < 4)
        return 0.0f;

    difference (samples);
    cumulativeMeanNormalise();

    const auto tau = absoluteThreshold();

    if (tau <= 0)
    {
        aperiodicity = 1.0f;
        return 0.0f;
    }

    aperiodicity = std::clamp (diff[static_cast<size_t> (tau)], 0.0f, 1.0f);

    const auto refined = parabolicInterpolation (tau);

    if (refined <= 0.0f)
        return 0.0f;

    const auto hz = static_cast<float> (sampleRate / refined);

    return (hz >= kMinHz && hz <= kMaxHz) ? hz : 0.0f;
}

} // namespace nms
