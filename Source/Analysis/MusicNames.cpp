#include "MusicNames.h"

#include <array>

namespace nms
{

namespace
{
    const std::array<const char*, 12> kSharpNames
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    const std::array<const char*, 12> kFlatNames
        { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
}

std::string pitchClassName (int pc, bool preferFlats)
{
    if (pc < 0)
        return "--";

    pc = pitchClass (pc);
    return preferFlats ? kFlatNames[static_cast<size_t> (pc)]
                       : kSharpNames[static_cast<size_t> (pc)];
}

int octaveForMidi (int midi)
{
    // Live (and most sampler UIs) call MIDI 60 "C3".
    return midi / 12 - 2;
}

std::string midiNoteName (int midi, bool preferFlats)
{
    if (midi < 0)
        return "--";

    return pitchClassName (pitchClass (midi), preferFlats) + std::to_string (octaveForMidi (midi));
}

std::string chordQualitySuffix (ChordQuality q)
{
    switch (q)
    {
        case ChordQuality::single:          return "";
        case ChordQuality::fifth:           return "5";
        case ChordQuality::major:           return "";
        case ChordQuality::minor:           return "m";
        case ChordQuality::sus2:            return "sus2";
        case ChordQuality::sus4:            return "sus4";
        case ChordQuality::diminished:      return "dim";
        case ChordQuality::augmented:       return "aug";
        case ChordQuality::major6:          return "6";
        case ChordQuality::minor6:          return "m6";
        case ChordQuality::dominant7:       return "7";
        case ChordQuality::major7:          return "maj7";
        case ChordQuality::minor7:          return "m7";
        case ChordQuality::minorMajor7:     return "mMaj7";
        case ChordQuality::halfDiminished7: return "m7b5";
        case ChordQuality::diminished7:     return "dim7";
        case ChordQuality::add9:            return "add9";
        case ChordQuality::major9:          return "maj9";
        case ChordQuality::minor9:          return "m9";
        case ChordQuality::dominant9:       return "9";
        default:                            return "";
    }
}

std::string chordName (const ChordResult& chord, bool preferFlats)
{
    if (chord.root < 0 || chord.quality == ChordQuality::none)
        return "--";

    auto name = pitchClassName (chord.root, preferFlats) + chordQualitySuffix (chord.quality);

    if (chord.bass >= 0 && pitchClass (chord.bass) != pitchClass (chord.root))
        name += "/" + pitchClassName (chord.bass, preferFlats);

    return name;
}

std::string scaleName (ScaleType s)
{
    switch (s)
    {
        case ScaleType::major:            return "Major";
        case ScaleType::minor:            return "Minor";
        case ScaleType::dorian:           return "Dorian";
        case ScaleType::phrygian:         return "Phrygian";
        case ScaleType::lydian:           return "Lydian";
        case ScaleType::mixolydian:       return "Mixolydian";
        case ScaleType::locrian:          return "Locrian";
        case ScaleType::harmonicMinor:    return "Harmonic Minor";
        case ScaleType::melodicMinor:     return "Melodic Minor";
        case ScaleType::phrygianDominant: return "Phrygian Dominant";
        default:                          return "--";
    }
}

std::string keyName (const KeyResult& key, bool preferFlats)
{
    if (key.tonic < 0)
        return "--";

    return pitchClassName (key.tonic, preferFlats) + " " + scaleName (key.scale);
}

bool keyPrefersFlats (const KeyResult& key)
{
    if (key.tonic < 0)
        return false;

    const auto tonic = pitchClass (key.tonic);

    const auto isMinorish = key.scale != ScaleType::major
                         && key.scale != ScaleType::lydian
                         && key.scale != ScaleType::mixolydian;

    // Flat keys on the circle of fifths: F, Bb, Eb, Ab, Db, Gb for major-ish
    // keys, and their relative minors a minor third below.
    if (! isMinorish)
        return tonic == 5 || tonic == 10 || tonic == 3 || tonic == 8 || tonic == 1 || tonic == 6;

    return tonic == 2 || tonic == 7 || tonic == 0 || tonic == 5 || tonic == 10 || tonic == 3;
}

std::vector<int> scaleDegrees (const KeyResult& key)
{
    if (key.tonic < 0)
        return {};

    static const std::array<std::vector<int>, static_cast<size_t> (ScaleType::numScales)> intervals
    {{
        { 0, 2, 4, 5, 7, 9, 11 },   // major
        { 0, 2, 3, 5, 7, 8, 10 },   // natural minor
        { 0, 2, 3, 5, 7, 9, 10 },   // dorian
        { 0, 1, 3, 5, 7, 8, 10 },   // phrygian
        { 0, 2, 4, 6, 7, 9, 11 },   // lydian
        { 0, 2, 4, 5, 7, 9, 10 },   // mixolydian
        { 0, 1, 3, 5, 6, 8, 10 },   // locrian
        { 0, 2, 3, 5, 7, 8, 11 },   // harmonic minor
        { 0, 2, 3, 5, 7, 9, 11 },   // melodic minor
        { 0, 1, 4, 5, 7, 8, 10 },   // phrygian dominant
    }};

    std::vector<int> result;

    for (auto interval : intervals[static_cast<size_t> (key.scale)])
        result.push_back (pitchClass (key.tonic + interval));

    return result;
}

} // namespace nms
