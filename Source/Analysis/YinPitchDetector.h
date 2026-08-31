#pragma once

#include "AnalysisTypes.h"

#include <vector>

namespace nms
{

/** YIN fundamental-frequency estimator (de Cheveigne & Kawahara, 2002).

    The spectral path in ChromaAnalyzer is good at *which* notes are present;
    it is limited to about a third of a semitone in absolute accuracy because of
    the FFT bin width.  YIN works in the time domain and resolves a steady tone
    to a couple of cents, which is exactly what is needed to tell a listener that
    their "C3 pad" is really a B2 seventeen cents sharp.

    Applied only when the material is close to monophonic; the `aperiodicity`
    output says how much to trust it.
*/
class YinPitchDetector
{
public:
    void prepare (double sampleRate, int windowSize);
    void reset();

    /** Returns the fundamental in Hz, or 0 if no periodicity was found. */
    float process (const float* samples);

    /** 0 == perfectly periodic, 1 == noise.  Below ~0.2 the estimate is solid. */
    float getAperiodicity() const noexcept { return aperiodicity; }

private:
    void difference (const float* samples);
    void cumulativeMeanNormalise();
    int  absoluteThreshold() const;
    float parabolicInterpolation (int tau) const;

    double sampleRate = 44100.0;
    int windowSize = 4096;
    int maxTau = 2048;

    std::vector<float> diff;
    float aperiodicity = 1.0f;

    static constexpr float kThreshold = 0.15f;
    static constexpr float kMinHz = 27.0f;    // A0
    static constexpr float kMaxHz = 2100.0f;  // C7
};

} // namespace nms
