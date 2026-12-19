// ViolinMIDI core - the harmony as sound.
//
// The harmony voices that go out as MIDI can also be played with the violin's
// own tone: this class shifts the pitch of the incoming sound, one copy per
// voice, and mixes the copies (and, unless told otherwise, the violin itself)
// to a stereo output.
//
// The violin plays one note at a time and the engine already knows its period,
// so the shifting works on single periods of the tone rather than on a
// spectrum of the whole signal. That keeps the delay to about two periods and
// lets the resonance of the body stay where it is while the pitch moves.
//
// Plain C++17 without dependencies, like the rest of core/. Real-time safe
// after prepare(): process() and setFrame() do not allocate, lock or log.
#pragma once

#include "Scale.h"
#include "Types.h"

#include <memory>

namespace vm
{

class Harmonizer
{
public:
    static constexpr int kMaxVoices = scale::kMaxVoices;

    /** What is known at one analysis hop (about every 1.3 ms). */
    struct Frame
    {
        bool  sounding = false;       ///< the violin plays a note whose pitch is known
        float periodSamples = 0.0f;   ///< its period in input samples, valid while sounding
        int   voiceCount = 0;
        float semitones[kMaxVoices] = {};  ///< each voice's distance from the tone being played right now, fractional
        bool  frozen = false;         ///< "harmony freeze": keep playing the voices from the tone as it was when
                                      ///< this became true, whatever comes in; `semitones` then refer to that tone
        unsigned attack = 0;          ///< 2.1: counts the violin's new attacks; a change while sounding starts the
                                      ///< voices anew (a new stroke on the same note), crossfading into a new layer
        bool  revoice = false;        ///< 2.1: the voices moved because the chord did (OutputStage R9d), not the
                                      ///< melody: the same number of voices glides in place. An attack wins.
        bool  root = false;           ///< 2.2: the unison is part of the harmony (Settings::rootInHarmony): the
                                      ///< violin itself, unprocessed, joins the voices in the wet sum (only with
                                      ///< dryKill; otherwise it is already there). Not counted in `semitones`.
        // 2.3: step freezing (Chord Freeze)
        float trackPeriod = 0.0f;     ///< while frozen: the period of the tone played now (0 = none); the analysis
                                      ///< follows it, so a new take loops the tone as it is (the level stays the frozen tone's)
        unsigned refreeze = 0;        ///< counts new takes: a change while frozen loops the tone as it is now with these
                                      ///< `semitones` (from `periodSamples`, now that tone's), crossfading from the old chord
        bool  mute = false;           ///< 2.3: "Ganz sicher": the pitch is in doubt; the live voices fade out within
                                      ///< a few ms (what still rings on too) and none start until it is false again.
                                      ///< The marks keep following the tone; the root (Frame::root) is not affected.
        int   frozenRootVoice = -1;   ///< index in semitones of the included root when it is a frozen grain stream
    };

    Harmonizer();
    ~Harmonizer();

    /** Allocates everything. `sampleRate` is the rate of the audio interface. */
    void prepare (double sampleRate);

    /** Silence, nothing remembered. */
    void reset() noexcept;

    /** The state from now on. Called between process() calls, on the same thread. */
    void setFrame (const Frame&) noexcept;

    /** `input` is the violin (mono). `left`/`right` receive the output and must
        not overlap the input. Any number of samples.

        Uses from Settings: formantCurve, hiCutCurve (2.2: both read for every
        voice at its own target pitch), harmonyLevelCurve (at the pitch being
        played, on top of harmonyGainDb), harmonyTrimDb (the voices and the
        root, not the dry), ensemble, stereoSpread, harmonyGainDb, dryKill, overlapMs,
        releaseMs, harmonyOffsetAudio and harmonyOffset (attenuate shifted voices only).
        (audioHarmony, vibratoCoupling, dropVoicing, rootInHarmony
        and glissLock are the caller's business: it decides whether to call
        this at all and where the voices lie.)

        Output = the violin unchanged and undelayed in the centre (left out
        with dryKill) + the wet sum (the voices, and with Frame::root and
        dryKill the violin as the root), through a soft limiter that leaves
        everything below about -3 dBFS alone. */
    void process (const float* input, float* left, float* right, int numSamples, const Settings&) noexcept;

    /** Same rendering, also writes the limited harmony-only stereo send
        (including the root if it belongs to the harmony). All outputs distinct. */
    void processWithHarmonySend (const float* input, float* left, float* right, int numSamples,
                                 const Settings&, float* sendLeft, float* sendRight) noexcept;

    /** 2.2: the trimmed input, the wet sum or the output (dry + wet) reached full scale within the last ~300 ms (clip LED). */
    bool clipping() const noexcept;

    /** 2.2: voices (grain streams) computed in the last block, for tests and the CPU check. */
    int computedVoices() const noexcept;

    /** How far the voices lag behind the input at the given period, in samples,
        before the ensemble delay (Settings::ensemble adds 8..22 ms at 1). */
    int latencySamples (float periodSamples) const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace vm
