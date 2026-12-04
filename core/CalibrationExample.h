// ViolinMIDI core - calibration (2.2): the sound examples of the wizard. A small
// string-like synth (band-limited saw, gentle low-pass, bow-like attack and
// release, slight vibrato on stopped notes) plays what a step asks for: its
// notes on the instrument's strings (4 to 7, down to B-flat 1), its playing
// style and its dynamics. No audio files; plain C++, deterministic.
//
// The app renders an example on the message thread into a buffer it keeps and
// plays it once over the main output (AudioHost::playOneShot).
#pragma once

#include "Calibration.h"

#include <vector>

namespace vm
{
namespace calib
{

/** One note (or double stop) of an example. */
struct ExampleNote
{
    float  note = 0.0f, note2 = 0.0f;   ///< MIDI notes; note2 > 0: a double stop
    double on = 0.0, off = 0.0;         ///< seconds
    float  level = 0.3f;                ///< peak amplitude of one voice (the dynamics)
    float  attackSec = 0.04f, releaseSec = 0.1f;
    float  vibratoCents = 0.0f;         ///< 0 on open strings
    bool   slurToNext = false;          ///< legato: the next note follows in the same bow, gliding
};

struct ExamplePlan
{
    std::vector<ExampleNote> notes;
    double seconds = 0.0;
};

/** What the example of a take plays. Empty for the quiet take. */
ExamplePlan examplePlan (const TakeId&, const Instrument&);

/** The example's length in samples at this rate (0: none). At most kExampleMaxSec (2.2: 4.5 s, the
    runs up and down twice). */
constexpr double kExampleMaxSec = 4.5;
int exampleLength (const TakeId&, const Instrument&, double sampleRate);

/** Renders the example into `out` (mono, `capacity` samples); returns the samples written (cut
    at the capacity). The peak stays at kExamplePeak. Not for the audio thread (it builds the plan). */
constexpr float kExamplePeak = 0.35f;
int renderExample (const TakeId&, const Instrument&, double sampleRate, float* out, int capacity);
/** The same for a plan of one's own (tests). */
int renderPlan (const ExamplePlan&, double sampleRate, float* out, int capacity);

} // namespace calib
} // namespace vm
