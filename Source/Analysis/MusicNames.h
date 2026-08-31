#pragma once

#include "AnalysisTypes.h"

#include <string>

namespace nms
{

/** Name of a pitch class, e.g. 3 -> "D#" or "Eb". */
std::string pitchClassName (int pc, bool preferFlats = false);

/** Name of a MIDI note including its octave, e.g. 60 -> "C3" (Ableton numbering,
    where middle C is C3). */
std::string midiNoteName (int midi, bool preferFlats = false);

/** Octave number the way Ableton Live labels it. */
int octaveForMidi (int midi);

/** "maj7", "m7b5", ... */
std::string chordQualitySuffix (ChordQuality q);

/** Full chord label including root and any slash bass, e.g. "Fmaj7/A". */
std::string chordName (const ChordResult& chord, bool preferFlats = false);

/** "Major", "Dorian", "Harmonic Minor", ... */
std::string scaleName (ScaleType s);

/** Compact key label, e.g. "F# Minor". */
std::string keyName (const KeyResult& key, bool preferFlats = false);

/** Whether a key is conventionally written with flats (F, Bb, Eb ... and their
    relative minors).  Used so the readout says "Bb" and not "A#". */
bool keyPrefersFlats (const KeyResult& key);

/** The pitch classes belonging to a scale, in ascending order from the tonic. */
std::vector<int> scaleDegrees (const KeyResult& key);

} // namespace nms
