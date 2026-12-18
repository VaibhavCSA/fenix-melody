// FENIX Melody musical engine. Plain C++17, no JUCE, so it can be tested on its own.
#pragma once
#include <array>
#include <string>
#include <vector>

namespace fm {

constexpr int kSteps = 64;        // 4 bars of 16th notes
constexpr int kBars = 4;
constexpr int kIdeas = 8;

struct Mood {
    const char* name; unsigned colour; const char* feel;
    std::vector<int> onsets; int base, leap, dir; double chordTone; const char* why;
};
struct Scale { const char* name; std::vector<int> notes, chordParent, progression; };
struct Chord { std::string name; std::vector<int> pcs, midi; };
struct Note  { int step; double len; int midi; bool operator== (const Note& o) const { return step == o.step && midi == o.midi && ! (len < o.len || len > o.len); } };
using Notes = std::vector<Note>;
using Chords = std::array<Chord, kBars>;

const std::vector<Mood>& moods();
const std::vector<Scale>& scales();
const char* noteName (int pitchClass);

// Diatonic chords for a key (root 0 = C) and scale index.
Chords harmony (int root, int scale);

// Everything that decides one idea. Starred ideas store this, so they can follow a key change.
struct Recipe { int mood = 0, other = 1; double blend = 0; int set = 1, vary = 0; };

Notes compose (const Recipe&, int slot, int root, int scale, const Chords&);

// Eight different ideas. starred[i] (may be null) overrides the recipe in slot i.
std::array<Notes, kIdeas> composeSet (const Recipe& current, const std::array<int, kIdeas>& vary,
                                      const std::array<const Recipe*, kIdeas>& starred,
                                      int root, int scale, const Chords&);

// ---- Chord MIDI drop-in ----
struct InputNote { double startBeat, lengthBeats; int midi; };
struct Analysis { Chords chords; int root = 9, scale = 1; };
// Reads up to 4 bars (4/4) of chords and picks a major or natural minor key. False if there are no notes.
bool analyseChords (const std::vector<InputNote>&, Analysis&);

} // namespace fm
