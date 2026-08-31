#include "ChromaAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace nms
{

namespace
{
    constexpr float kPi = 3.14159265358979323846f;

    /** Weight of the h-th harmonic when summing salience.  A gentle roll-off
        keeps bright, harmonically rich pads from scoring their own overtones as
        separate fundamentals. */
    inline float harmonicWeight (int h) noexcept
    {
        return 1.0f / std::pow (static_cast<float> (h), 0.85f);
    }
}

ChromaAnalyzer::ChromaAnalyzer (int fftOrder)
    : fft (fftOrder)
{
    const auto n = fft.getSize();

    window.resize (static_cast<size_t> (n));

    for (int i = 0; i < n; ++i)
        window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (2.0f * kPi * i / (n - 1)));

    windowed.resize (static_cast<size_t> (n));
    magnitudes.resize (static_cast<size_t> (fft.getNumBins()));
    compressed.resize (static_cast<size_t> (fft.getNumBins()));
    sortScratch.resize (static_cast<size_t> (fft.getNumBins()));
    salience.resize (static_cast<size_t> (kMaxMidi - kMinMidi + 1));
    residual.resize (salience.size());
    peaks.reserve (256);
    notes.reserve (kMaxNotes);
}

void ChromaAnalyzer::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    reset();
}

void ChromaAnalyzer::reset()
{
    std::fill (magnitudes.begin(), magnitudes.end(), 0.0f);
    std::fill (compressed.begin(), compressed.end(), 0.0f);
    noiseFloor = 0.0f;
    std::fill (salience.begin(), salience.end(), 0.0f);
    chroma.fill (0.0f);
    peaks.clear();
    notes.clear();
    tuningOffsetCents = 0.0f;
    tuningAccumSin = tuningAccumCos = 0.0f;
    rms = 0.0f;
}

void ChromaAnalyzer::process (const float* samples)
{
    const auto n = fft.getSize();

    double sumSquares = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const auto s = samples[i];
        sumSquares += static_cast<double> (s) * s;
        windowed[static_cast<size_t> (i)] = s * window[static_cast<size_t> (i)];
    }

    rms = static_cast<float> (std::sqrt (sumSquares / n));

    fft.magnitudeSpectrum (windowed.data(), magnitudes.data());

    compressSpectrum();
    findPeaks();
    updateTuning();
    buildSalience();
    extractNotes();

    buildChroma();
}

/** Folding the raw salience curve into twelve bins is the obvious way to build a
    chroma vector, and it is also why so many chord detectors report a seventh
    that nobody played: the seventh partial of any note lands within a third of a
    semitone of its minor seventh, and the fifth partial lands on its major
    third.  Building the chroma from the notes that survived harmonic
    subtraction removes those ghosts at the source.  A small amount of the raw
    salience is mixed back in so that a quiet voice which did not make the
    six-note cut still nudges the chord match. */
void ChromaAnalyzer::buildChroma()
{
    chroma.fill (0.0f);

    for (const auto& note : notes)
        chroma[static_cast<size_t> (pitchClass (note.midi))] += note.strength;

    Chroma raw {};

    for (int midi = kMinMidi; midi <= kMaxMidi; ++midi)
        raw[static_cast<size_t> (pitchClass (midi))] += salience[static_cast<size_t> (midi - kMinMidi)];

    const auto rawPeak = *std::max_element (raw.begin(), raw.end());

    if (rawPeak > 0.0f)
        for (size_t i = 0; i < chroma.size(); ++i)
            chroma[i] += kRawChromaBlend * raw[i] / rawPeak;

    const auto peak = *std::max_element (chroma.begin(), chroma.end());

    if (peak > 0.0f)
        for (auto& c : chroma)
            c /= peak;
}

/** Compresses the magnitude spectrum onto a log scale above an estimated noise
    floor.

    An earlier version used constant-Q adaptive whitening here, and it was
    quietly wrong: a neighbourhood that is constant in octaves spans four times
    as many FFT bins at 800 Hz as it does at 200 Hz, so dividing by the mean of
    that neighbourhood scaled the result with the bin count and made every high
    partial look stronger than the fundamental that produced it.  A C-E-G triad
    came out as G, three octaves up.

    A log compression has no such width dependence.  It still solves the problem
    whitening was there for -- a partial 40 dB down keeps two thirds of the
    weight of the fundamental instead of one hundredth, so a bass-heavy pad no
    longer collapses to its root -- and the transform is monotonic, so peak
    positions are untouched.
*/
void ChromaAnalyzer::compressSpectrum()
{
    const auto numBins = fft.getNumBins();

    const auto spectrumPeak = *std::max_element (magnitudes.begin(), magnitudes.end());

    if (spectrumPeak <= 0.0f)
    {
        std::fill (compressed.begin(), compressed.end(), 0.0f);
        noiseFloor = 0.0f;
        return;
    }

    // The median bin is a robust stand-in for the noise floor: partials occupy a
    // small minority of the bins, so they cannot drag it up.  Clamped so that a
    // synthetic signal with a numerically-zero floor still gets a sane scale.
    sortScratch.assign (magnitudes.begin(), magnitudes.begin() + numBins);
    const auto middle = sortScratch.begin() + numBins / 2;
    std::nth_element (sortScratch.begin(), middle, sortScratch.end());
    const auto median = *middle;

    const auto floorLevel = std::max (median, spectrumPeak * 1.0e-4f);

    for (int i = 0; i < numBins; ++i)
        compressed[static_cast<size_t> (i)] =
            std::log1p (magnitudes[static_cast<size_t> (i)] / floorLevel);

    noiseFloor = std::log1p (median / floorLevel);
}

void ChromaAnalyzer::findPeaks()
{
    peaks.clear();

    const auto numBins = fft.getNumBins();
    const auto binWidth = sampleRate / fft.getSize();

    const auto lowestBin  = std::max (2, static_cast<int> (hzFromMidi (kMinMidi - 1) / binWidth));
    const auto highestBin = std::min (numBins - 2,
                                      static_cast<int> (hzFromMidi (kMaxMidi + 24) / binWidth));

    if (lowestBin >= highestBin)
        return;

    float maxValue = 0.0f;

    for (int i = lowestBin; i <= highestBin; ++i)
        maxValue = std::max (maxValue, compressed[static_cast<size_t> (i)]);

    if (maxValue <= 0.0f)
        return;

    // Sit the threshold a fixed fraction of the way from the noise floor up to
    // the strongest partial, so it adapts to the recording rather than to an
    // absolute level.
    const auto threshold = std::max (noiseFloor, 0.0f)
                         + 0.25f * (maxValue - std::max (noiseFloor, 0.0f));

    for (int i = lowestBin; i <= highestBin; ++i)
    {
        const auto a = compressed[static_cast<size_t> (i - 1)];
        const auto b = compressed[static_cast<size_t> (i)];
        const auto c = compressed[static_cast<size_t> (i + 1)];

        if (b <= a || b < c || b < threshold)
            continue;

        // Parabolic interpolation on a log-magnitude spectrum is the standard
        // trick for sub-bin frequency accuracy, and it is what lets us report
        // cents rather than just a note name.
        const auto denom = a - 2.0f * b + c;
        const auto delta = denom != 0.0f ? 0.5f * (a - c) / denom : 0.0f;
        const auto freq = (i + std::clamp (delta, -0.5f, 0.5f)) * binWidth;

        if (freq <= 0.0)
            continue;

        Peak p;
        p.midi = static_cast<float> (midiFromHz (freq));
        p.magnitude = std::max (b - 0.25f * (a - c) * delta, 0.0f);
        peaks.push_back (p);
    }

    // Beyond the strongest hundred or so peaks the tail is noise, and keeping it
    // only slows the salience loop down.
    if (peaks.size() > 120)
    {
        std::partial_sort (peaks.begin(), peaks.begin() + 120, peaks.end(),
                           [] (const Peak& x, const Peak& y) { return x.magnitude > y.magnitude; });
        peaks.resize (120);
        std::sort (peaks.begin(), peaks.end(),
                   [] (const Peak& x, const Peak& y) { return x.midi < y.midi; });
    }
}

/** Estimates how far the material sits from A=440 by treating each peak's
    fractional semitone offset as a unit vector on a circle and taking the
    magnitude-weighted circular mean.  A sample pack tuned to 432 Hz, or a tape
    source running slow, shows up here instead of corrupting the note readout. */
void ChromaAnalyzer::updateTuning()
{
    float sumSin = 0.0f, sumCos = 0.0f;

    for (const auto& p : peaks)
    {
        // Only mid-range partials: very low peaks are imprecise, very high ones
        // drift because of instrument inharmonicity.
        if (p.midi < 40.0f || p.midi > 95.0f)
            continue;

        const auto frac = p.midi - std::round (p.midi);         // -0.5 .. +0.5
        const auto angle = 2.0f * kPi * frac;                    // full circle per semitone
        sumSin += p.magnitude * std::sin (angle);
        sumCos += p.magnitude * std::cos (angle);
    }

    // Slow leaky integration: tuning is a property of the sample, not the frame.
    constexpr float decay = 0.97f;
    tuningAccumSin = tuningAccumSin * decay + sumSin;
    tuningAccumCos = tuningAccumCos * decay + sumCos;

    if (std::abs (tuningAccumSin) + std::abs (tuningAccumCos) > 1.0e-6f)
    {
        const auto angle = std::atan2 (tuningAccumSin, tuningAccumCos);
        tuningOffsetCents = angle / (2.0f * kPi) * 100.0f;
    }
}

void ChromaAnalyzer::buildSalience()
{
    std::fill (salience.begin(), salience.end(), 0.0f);

    if (peaks.empty())
        return;

    // The peaks are sorted by MIDI, so each harmonic lookup is a binary search.
    for (int midi = kMinMidi; midi <= kMaxMidi; ++midi)
    {
        float score = 0.0f;

        for (int h = 1; h <= kNumHarmonics; ++h)
        {
            const auto targetMidi = midi + 12.0f * std::log2 (static_cast<float> (h));

            if (targetMidi > kMaxMidi + 24.0f)
                break;

            const auto lo = std::lower_bound (peaks.begin(), peaks.end(),
                                              targetMidi - kPeakToleranceSemitones,
                                              [] (const Peak& p, float v) { return p.midi < v; });

            float best = 0.0f;

            for (auto it = lo; it != peaks.end() && it->midi <= targetMidi + kPeakToleranceSemitones; ++it)
            {
                const auto delta = std::abs (it->midi - targetMidi) / kPeakToleranceSemitones;
                const auto kernel = 1.0f - delta * delta;      // smooth, zero at the edge
                best = std::max (best, it->magnitude * kernel);
            }

            score += harmonicWeight (h) * best;
        }

        salience[static_cast<size_t> (midi - kMinMidi)] = score;
    }

    const auto maxSalience = *std::max_element (salience.begin(), salience.end());

    if (maxSalience > 0.0f)
        for (auto& s : salience)
            s /= maxSalience;
}

/** Iteratively picks the strongest salience peak and removes the harmonic
    pattern it explains, so that the octave and twelfth of a note are not
    reported as extra notes. */
void ChromaAnalyzer::extractNotes()
{
    notes.clear();
    residual = salience;

    const auto span = static_cast<int> (residual.size());

    for (int n = 0; n < kMaxNotes; ++n)
    {
        auto it = std::max_element (residual.begin(), residual.end());

        if (it == residual.end() || *it < kNoteThreshold)
            break;

        const auto index = static_cast<int> (std::distance (residual.begin(), it));
        const auto midi = kMinMidi + index;
        const auto strength = *it;

        // Harmonic summation has a mirror-image failure to the one the
        // subtraction below fixes: a candidate an octave (or a twelfth) *below*
        // a real note matches every second (or third) partial of it, so it picks
        // up a respectable score without being played.  A genuinely doubled
        // octave scores nearly as high as its partner because its own odd
        // partials are there too, so the strength ratio separates the two cases.
        auto isSubHarmonicGhost = false;

        for (const auto& found : notes)
        {
            const auto interval = found.midi - midi;

            if ((interval == 12 || interval == 19 || interval == 24 || interval == 28)
                && strength < found.strength * 0.85f)
            {
                isSubHarmonicGhost = true;
                break;
            }
        }

        if (isSubHarmonicGhost)
        {
            *it = 0.0f;
            --n;                // this attempt did not cost us a note slot
            continue;
        }

        // Recover the precise frequency from the peak nearest this fundamental.
        float bestMag = 0.0f;
        float bestMidi = static_cast<float> (midi);

        for (const auto& p : peaks)
            if (std::abs (p.midi - midi) < 0.6f && p.magnitude > bestMag)
            {
                bestMag = p.magnitude;
                bestMidi = p.midi;
            }

        DetectedNote note;
        note.midi = midi;
        note.cents = std::clamp ((bestMidi - static_cast<float> (midi)) * 100.0f, -50.0f, 50.0f);
        note.hz = static_cast<float> (hzFromMidi (bestMidi));
        note.strength = strength;
        notes.push_back (note);

        // Subtract this note and the partials it accounts for.
        for (int h = 1; h <= kNumHarmonics; ++h)
        {
            const auto harmonicMidi = midi + 12.0 * std::log2 (static_cast<double> (h));
            const auto centre = static_cast<int> (std::round (harmonicMidi));

            for (int d = -1; d <= 1; ++d)
            {
                const auto idx = centre - kMinMidi + d;

                if (idx < 0 || idx >= span)
                    continue;

                const auto attenuation = (d == 0 ? 1.0f : 0.5f) * harmonicWeight (h) * strength;
                residual[static_cast<size_t> (idx)] =
                    std::max (0.0f, residual[static_cast<size_t> (idx)] - attenuation);
            }
        }
    }

    std::sort (notes.begin(), notes.end(),
               [] (const DetectedNote& a, const DetectedNote& b) { return a.midi < b.midi; });
}

} // namespace nms
