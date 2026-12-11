// The instrument list. To add a sound, add a row here (and raise kNumSounds).
#pragma once

namespace med {

enum Kind { Sustain, Pluck, BassKind, DrumKind };
enum Knob { Low, Mid, High, Harmonics, VibDepth, VibRate, Glide, Attack, Release, Bright,
            Noise, Spread, ReverbMix, DelayMix, Feedback, Master, NumKnobs };

struct Sound {
    const char* name;
    const char* category;
    Kind kind;
    int unison;                    // players per octave: 1 or 2
    float detune;                  // cents between them
    float odd, even, roll;         // overtone shape
    float highpass, f1, db1, f2, db2;  // body resonances
    float decay;                   // seconds, plucked and bass sounds
    float scoop;                   // slide into the note, semitones
    float gain;
    bool legato;
    float k[NumKnobs];
};

constexpr int kNumSounds = 14;
const Sound kSounds[kNumSounds] = {
 // name              category   kind      uni det  odd   even  roll   hp   f1    db1    f2    db2  dec  scoop gain legato
 //   low   mid  high  harm vib rate glide att  rel  brt   noise spread rev   dly   fb   master
 {"Oriental Violins", "STRINGS", Sustain,  2,  5, 1.0f, 1.0f, 0.00f, 110,  300,  3.5f, 3100, -4.5f, 0,   0.20f, 1.00f, true,
  {0.70f, 1.0f, 0.35f, 0.68f, 11, 5.4f,  85,  90, 280, 0.52f, 0.08f, 0.60f, 0.34f, 0.18f, 0.30f, 1.0f}},
 {"Solo Violin",      "STRINGS", Sustain,  1,  0, 1.0f, 1.0f, 0.00f, 180,  460,  4.0f, 2600,  3.0f, 0,   0.35f, 1.50f, true,
  {0.00f, 1.0f, 0.00f, 0.74f, 20, 5.7f,  95,  60, 200, 0.58f, 0.12f, 0.30f, 0.30f, 0.16f, 0.28f, 1.0f}},
 {"String Pad",       "STRINGS", Sustain,  2, 12, 1.0f, 0.8f, 0.05f,  90,  500,  2.0f, 2500, -3.0f, 0,   0.00f, 0.90f, false,
  {0.60f, 1.0f, 0.30f, 0.55f,  6, 4.5f,   0, 350, 900, 0.40f, 0.02f, 1.00f, 0.50f, 0.15f, 0.30f, 1.0f}},
 {"Oud",              "PLUCKED", Pluck,    2,  3, 1.0f, 0.8f, 0.04f,  80,  220,  5.0f, 1200,  2.0f, 1.3f, 0.00f, 1.60f, false,
  {0.18f, 1.0f, 0.00f, 0.78f,  4, 5.0f,  30,   2, 220, 0.45f, 0.05f, 0.30f, 0.22f, 0.10f, 0.25f, 1.0f}},
 {"Qanun",            "PLUCKED", Pluck,    2,  7, 1.0f, 0.9f, 0.00f, 200,  900,  3.0f, 3200,  4.0f, 1.1f, 0.00f, 1.40f, false,
  {0.00f, 1.0f, 0.35f, 0.82f,  0, 5.0f,   0,   2, 600, 0.72f, 0.02f, 0.70f, 0.32f, 0.18f, 0.30f, 1.0f}},
 {"Bouzouki",         "PLUCKED", Pluck,    2,  9, 1.0f, 1.0f, 0.00f, 130,  450,  4.0f, 2300,  4.0f, 0.9f, 0.00f, 1.45f, false,
  {0.00f, 1.0f, 0.25f, 0.84f,  5, 5.5f,  20,   2, 180, 0.66f, 0.03f, 0.60f, 0.20f, 0.18f, 0.30f, 1.0f}},
 {"Ney",              "WINDS",   Sustain,  1,  0, 0.5f, 0.6f, 0.35f, 220,  900,  3.0f, 2400,  2.0f, 0,   0.60f, 1.60f, true,
  {0.00f, 1.0f, 0.00f, 0.42f, 18, 4.8f, 110,  90, 220, 0.55f, 0.75f, 0.20f, 0.40f, 0.22f, 0.32f, 1.0f}},
 {"Clarinet",         "WINDS",   Sustain,  1,  0, 1.5f, 0.15f,0.02f, 130,  700,  2.0f, 1700,  3.0f, 0,   0.70f, 1.45f, true,
  {0.00f, 1.0f, 0.00f, 0.74f, 17, 5.8f,  70,  25, 150, 0.55f, 0.10f, 0.20f, 0.26f, 0.20f, 0.30f, 1.0f}},
 {"Zurna",            "WINDS",   Sustain,  2,  6, 1.0f, 0.8f, 0.00f, 300, 1400,  7.0f, 3000,  3.0f, 0,   0.80f, 1.50f, true,
  {0.00f, 1.0f, 0.00f, 0.90f, 22, 6.2f,  55,  15, 120, 0.68f, 0.12f, 0.30f, 0.24f, 0.18f, 0.28f, 1.0f}},
 {"Accordion",        "KEYS",    Sustain,  2, 14, 1.2f, 0.6f, 0.02f, 150,  800,  2.0f, 2200,  2.0f, 0,   0.00f, 0.95f, false,
  {0.30f, 1.0f, 0.20f, 0.75f,  4, 5.0f,   0,  30, 120, 0.55f, 0.03f, 0.70f, 0.22f, 0.10f, 0.25f, 1.0f}},
 {"Balkan Lead",      "KEYS",    Sustain,  2,  8, 1.4f, 0.45f,0.00f, 160,  750,  3.0f, 1600,  6.0f, 0,   0.70f, 1.00f, true,
  {0.00f, 1.0f, 0.22f, 0.70f, 16, 6.0f,  55,  12, 140, 0.58f, 0.04f, 0.45f, 0.26f, 0.26f, 0.35f, 1.0f}},
 {"Oriental Bass",    "BASS",    BassKind, 1,  0, 1.0f, 1.0f, 0.35f,  30,   90,  3.0f,  900,  2.0f, 0.2f, 0.00f, 2.20f, true,
  {0.00f, 1.0f, 0.00f, 0.70f,  0, 5.0f,  35,   4,  90, 0.50f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.0f}},
 {"Deep Sub",         "BASS",    BassKind, 1,  0, 1.0f, 0.5f, 0.80f,  25,   60,  2.0f,  400, -2.0f, 0.6f, 0.00f, 2.00f, true,
  {0.00f, 1.0f, 0.00f, 0.30f,  0, 5.0f,  80,   6, 160, 0.35f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.0f}},
 {"Drum Kit",         "DRUMS",   DrumKind, 1,  0, 1.0f, 1.0f, 0.00f,  30,  100,  0.0f, 1000,  0.0f, 0,   0.00f, 1.00f, false,
  {0.00f, 1.0f, 0.00f, 0.00f,  0, 5.0f,   0,   4,  90, 0.50f, 0.00f, 0.00f, 0.14f, 0.00f, 0.30f, 1.0f}},
};

constexpr int kBassSound = 11, kDrumSound = 13;

} // namespace med
