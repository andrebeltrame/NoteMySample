#include "Fft.h"

#include <cmath>

namespace nms
{

Fft::Fft (int orderIn)
    : order (orderIn), size (1 << orderIn)
{
    cosTable.resize (static_cast<size_t> (size / 2));
    sinTable.resize (static_cast<size_t> (size / 2));

    for (int i = 0; i < size / 2; ++i)
    {
        const auto angle = -2.0 * 3.14159265358979323846 * i / size;
        cosTable[static_cast<size_t> (i)] = static_cast<float> (std::cos (angle));
        sinTable[static_cast<size_t> (i)] = static_cast<float> (std::sin (angle));
    }

    bitReversal.resize (static_cast<size_t> (size));

    for (int i = 0; i < size; ++i)
    {
        int reversed = 0;

        for (int bit = 0; bit < order; ++bit)
            if ((i & (1 << bit)) != 0)
                reversed |= 1 << (order - 1 - bit);

        bitReversal[static_cast<size_t> (i)] = reversed;
    }

    scratchRe.resize (static_cast<size_t> (size));
    scratchIm.resize (static_cast<size_t> (size));
}

void Fft::transform (std::vector<float>& re, std::vector<float>& im) const
{
    for (int i = 0; i < size; ++i)
    {
        const auto j = bitReversal[static_cast<size_t> (i)];

        if (j > i)
        {
            std::swap (re[static_cast<size_t> (i)], re[static_cast<size_t> (j)]);
            std::swap (im[static_cast<size_t> (i)], im[static_cast<size_t> (j)]);
        }
    }

    for (int len = 2; len <= size; len <<= 1)
    {
        const auto half = len / 2;
        const auto step = size / len;

        for (int i = 0; i < size; i += len)
        {
            for (int j = 0; j < half; ++j)
            {
                const auto tw = static_cast<size_t> (j * step);
                const auto wr = cosTable[tw];
                const auto wi = sinTable[tw];

                const auto a = static_cast<size_t> (i + j);
                const auto b = static_cast<size_t> (i + j + half);

                const auto tr = re[b] * wr - im[b] * wi;
                const auto ti = re[b] * wi + im[b] * wr;

                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

void Fft::magnitudeSpectrum (const float* input, float* magnitudesOut) const
{
    for (int i = 0; i < size; ++i)
    {
        scratchRe[static_cast<size_t> (i)] = input[i];
        scratchIm[static_cast<size_t> (i)] = 0.0f;
    }

    transform (scratchRe, scratchIm);

    for (int i = 0; i < getNumBins(); ++i)
    {
        const auto r = scratchRe[static_cast<size_t> (i)];
        const auto m = scratchIm[static_cast<size_t> (i)];
        magnitudesOut[i] = std::sqrt (r * r + m * m);
    }
}

} // namespace nms
