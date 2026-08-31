#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nms
{

/** Number of pitch classes in 12-TET. */
inline constexpr int kNumPitchClasses = 12;

/** A 12-element pitch-class energy vector (index 0 == C). */
using Chroma = std::array<float, kNumPitchClasses>;

/** Lowest / highest MIDI note the analyser considers (A0 .. C8). */
inline constexpr int kMinMidi = 21;
inline constexpr int kMaxMidi = 108;

//==============================================================================
// Pitch <-> frequency helpers.  `a4` lets the caller compensate for samples that
// were recorded at a non-440 Hz reference (very common in old hardware sample
// packs).
//==============================================================================

inline double hzFromMidi (double midi, double a4 = 440.0) noexcept
{
    return a4 * std::pow (2.0, (midi - 69.0) / 12.0);
}

inline double midiFromHz (double hz, double a4 = 440.0) noexcept
{
    return 69.0 + 12.0 * std::log2 (hz / a4);
}

/** Wraps any integer into [0, 12). */
inline int pitchClass (int midi) noexcept
{
    return ((midi % kNumPitchClasses) + kNumPitchClasses) % kNumPitchClasses;
}

//==============================================================================

/** A single pitch the analyser believes is sounding right now. */
struct DetectedNote
{
    int    midi     = -1;    // nearest 12-TET note number
    float  cents    = 0.0f;  // deviation from that note, -50..+50
    float  hz       = 0.0f;  // measured fundamental
    float  strength = 0.0f;  // 0..1, relative to the strongest note in the frame
};

/** Chord qualities the detector knows about.  Ordered roughly by how common they
    are in electronic music so that ties resolve towards the simpler shape. */
enum class ChordQuality
{
    none = 0,
    single,      // one pitch only
    fifth,       // power chord (no third)
    major,
    minor,
    sus2,
    sus4,
    diminished,
    augmented,
    major6,
    minor6,
    dominant7,
    major7,
    minor7,
    minorMajor7,
    halfDiminished7,
    diminished7,
    add9,
    major9,
    minor9,
    dominant9,
    numQualities
};

struct ChordResult
{
    int          root       = -1;                     // pitch class, -1 == unknown
    int          bass       = -1;                     // pitch class of the lowest note
    ChordQuality quality    = ChordQuality::none;
    float        confidence = 0.0f;                   // 0..1
};

/** Scale / mode families the key detector scores. */
enum class ScaleType
{
    major = 0,
    minor,           // natural minor / aeolian
    dorian,
    phrygian,
    lydian,
    mixolydian,
    locrian,
    harmonicMinor,
    melodicMinor,
    phrygianDominant,
    numScales
};

struct KeyResult
{
    int       tonic      = -1;                        // pitch class, -1 == unknown
    ScaleType scale      = ScaleType::major;
    float     confidence = 0.0f;                      // 0..1
};

/** One chord observed over a musical span (a bar, or a free-running segment). */
struct TimelineEntry
{
    ChordResult chord;
    int64_t     barNumber = -1;   // -1 when the host was not playing
    double      timeSeconds = 0.0;
};

//==============================================================================

/** Everything the editor needs to draw a frame.  Produced by AnalysisEngine on
    the audio thread's helper and consumed by the UI; kept trivially copyable so
    it can be passed through a simple double buffer. */
struct AnalysisSnapshot
{
    Chroma chroma {};                 // normalised 0..1, current window
    Chroma longTermChroma {};         // normalised 0..1, whole-take average

    DetectedNote dominant;            // the single most prominent pitch
    std::array<DetectedNote, 6> notes {};
    int          numNotes = 0;

    ChordResult chord;
    KeyResult   key;

    float tuningOffsetCents = 0.0f;   // global deviation of the material from A=440
    float level             = 0.0f;   // 0..1 smoothed input level
    bool  hasSignal         = false;
};

} // namespace nms
