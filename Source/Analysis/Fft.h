#pragma once

#include <vector>

namespace nms
{

/** A small, self-contained radix-2 FFT.

    The analysis layer deliberately avoids depending on JUCE so that it can be
    compiled and unit-tested on its own (see Tests/).  The transform sizes we
    use are small enough that a textbook Cooley-Tukey implementation is not a
    bottleneck: at 44.1 kHz we run one 8192-point transform every ~23 ms.
*/
class Fft
{
public:
    explicit Fft (int order);

    int getSize() const noexcept { return size; }
    int getNumBins() const noexcept { return size / 2 + 1; }

    /** Transforms `size` real samples and writes `size/2 + 1` magnitudes. */
    void magnitudeSpectrum (const float* input, float* magnitudesOut) const;

private:
    void transform (std::vector<float>& re, std::vector<float>& im) const;

    int order = 0;
    int size = 0;
    std::vector<float> cosTable, sinTable;
    std::vector<int> bitReversal;
    mutable std::vector<float> scratchRe, scratchIm;
};

} // namespace nms
