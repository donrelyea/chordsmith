#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Music-theory model, phrase generation, and the data the synth and MIDI
// exporter share. Pure C++17: no JUCE types, so the unit tests and the
// headless renderer can link it on their own.

namespace chordsmith {

enum class ScaleType : int {
    Major = 0,
    NaturalMinor,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    Aeolian,
    HarmonicMinor,
    MelodicMinor,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    PhrygianDominant,
    MixolydianFlat6,
    HarmonicMajor,
    WholeTone,
    Count
};

enum class Quality : int {
    Major = 0,
    Minor,
    Dim,
    Aug,
    Sus2,
    Sus4,
    Maj7,
    Min7,
    Dom7,
    Min7b5,
    Dim7,
    Maj9,
    Min9,
    Dom9,
    Add9,
    Six,
    Min6,
    Power,
    Dom7Sus4,
    MinMaj7,
    Add11,
    Count
};

enum class Genre : int {
    Rock = 0,
    Synthwave,
    Cinematic,
    Edm,
    Ambient,
    PopPunk,
    Count
};

enum class ChordRhythm : int {
    Sustained = 0,
    Pulsing8ths,
    Arpeggio,
    RockStabs,
    Count
};

enum class BassStyle : int {
    Roots = 0,
    RootFifth,
    Octave,
    Walking,
    Pulsing8ths,
    Syncopated,
    Count
};

enum class Contour : int {
    Arch = 0,
    Ascending,
    Descending,
    Wave,
    Count
};

enum class SoundId : int {
    AcousticGuitar = 0,
    ElectricClean,
    ElectricDriven,
    Piano,
    Pad,
    SawPoly,
    SynthBass,
    SimpleBass,
    Count
};

enum class Part : int {
    Chords = 0,
    Bass,
    Melody,
    Drums,
    All
};

enum class GenerateMode : int {
    Full = 0,
    Melody,
    Bass,
    OneChord
};

struct NoteEvent {
    int pitch = 60;
    double startBeat = 0;
    double durationBeats = 1;
    int velocity = 100;

    bool operator== (const NoteEvent& o) const
    {
        return pitch == o.pitch && startBeat == o.startBeat && durationBeats == o.durationBeats
               && velocity == o.velocity;
    }
};

struct Chord {
    int root = 0;
    Quality quality = Quality::Major;
    int bass = 0;
    bool locked = false;
    double startBeat = 0;
    double lengthBeats = 4;
    std::vector<int> voicing;
    std::string symbol;
    std::string roman;
};

struct Settings {
    int keyRoot = 0;
    ScaleType scale = ScaleType::Major;
    int bars = 8;
    int chordsPerBar = 1;
    float complexity = 0.35f;
    float spread = 0.35f;
    Genre genre = Genre::Rock;
    uint32_t seed = 1;
    float swing = 0.f;
    float density = 0.45f;
    Contour contour = Contour::Arch;
    int melodyLow = 60;
    int melodyHigh = 81;
    BassStyle bass = BassStyle::RootFifth;
    ChordRhythm rhythm = ChordRhythm::Pulsing8ths;
    bool drums = true;
    float bpm = 120.f;
    SoundId chordSound = SoundId::Piano;
    SoundId bassSound = SoundId::SimpleBass;
    SoundId melodySound = SoundId::SawPoly;
    int voicingLow = 48;
    int voicingHigh = 76;
    bool melodyLocked = false;
    bool bassLocked = false;
};

struct Phrase {
    Settings settings;
    std::vector<Chord> chords;
    std::vector<NoteEvent> chordNotes;
    std::vector<NoteEvent> bassNotes;
    std::vector<NoteEvent> melodyNotes;
    std::vector<NoteEvent> drumNotes;
};

const char* scaleName (ScaleType);
const char* genreName (Genre);
const char* soundName (SoundId);
const char* rhythmName (ChordRhythm);
const char* bassStyleName (BassStyle);
const char* contourName (Contour);
const char* partName (Part);

int scaleLength (ScaleType);
bool scaleIntervals (ScaleType, int* out, int cap);
std::vector<int> scalePitchClasses (ScaleType, int keyRoot);
bool scaleContainsPc (ScaleType, int keyRoot, int pitchClass);
bool scaleContainsNote (ScaleType, int keyRoot, int midiNote);

std::vector<int> chordIntervals (Quality);
std::vector<int> chordPitchClasses (int root, Quality);
Quality diatonicTriad (ScaleType, int degreeIndex);
Quality diatonicSeventh (ScaleType, int degreeIndex);

std::string chordSymbol (int root, Quality, int bass, int keyRoot, ScaleType);
std::string romanNumeral (int root, Quality, int keyRoot, ScaleType);

std::vector<int> voiceLead (const std::vector<int>& previous, int root, Quality, int low, int high, float spread);

double swungBeat (double beat, float swing);

Settings presetSettings (Genre);
Settings sanitize (Settings);

Phrase generatePhrase (Settings settings,
                       const Phrase* existing,
                       GenerateMode mode = GenerateMode::Full,
                       int chordIndex = -1,
                       uint32_t salt = 0);

double phraseLengthBeats (const Settings&);

std::vector<uint8_t> writeMidi (const Phrase&, Part part);

} // namespace chordsmith
