// ViolinMIDI core - shared types.
// Plain C++17, no dependencies, so the same code runs in the app and in the tests.
#pragma once

#include "Curve.h"
#include "Scale.h"
#include "StringTone.h"   // 2.4: tone::Print

#include <cstdint>
#include <vector>

namespace vm
{

/** How pitch movement inside a note is sent to the instrument. */
enum class BendMode : int
{
    Continuous = 0, ///< pitch bend follows the string exactly (slides and vibrato)
    Smoothed   = 1, ///< slides are sent, vibrato is filtered out
    Quantized  = 2  ///< no pitch bend, every semitone reached becomes a new note
};

/** How bow loudness is sent to the instrument. */
enum class DynamicsMode : int
{
    Continuous   = 0, ///< velocity plus running expression (CC11)
    VelocityOnly = 1, ///< velocity from the level at the start of the note
    Fixed        = 2  ///< every note with the same velocity
};

/** Trade-off between response time and certainty. */
enum class Response : int
{
    Fast    = 0,
    Normal  = 1,
    Safe    = 2,
    Certain = 3   ///< 2.3 "Ganz sicher": output only once the pitch is locked with very high confidence; silent while in doubt
};

/** 2.3: why nothing is sent although the level is above the In threshold (the timeline's red band). */
enum class Silent : uint8_t
{
    none        = 0,  ///< something is sent, or the level is below the In threshold
    noPitch     = 1,  ///< no clear pitch was found
    jumpGuard   = 2,  ///< the jump guard holds a leap back
    octaveGuard = 3,  ///< the octave guards (attack, sustain) hold a note back
    keyFilter   = 4,  ///< "Nur Töne der Tonart" / "Nur Pentatonik-Töne": not a note of the key
    uncertain   = 5,  ///< "Ganz sicher": not yet locked with enough confidence
    bleed       = 6,  ///< the open-string bleed suppression masked a ringing open string
    other       = 7,  ///< legacy recordings only
    outsideRange,     ///< outside the instrument's pitch range
    weakPitch,        ///< valid period, below the onset clarity threshold
    onsetGate,        ///< post-note gate still closed
    repeatGuard,      ///< possible re-trigger of a decaying note or its overtone
    confirming,       ///< waiting for consecutive estimates of the same pitch
    betweenNotes,     ///< quantized onset waiting for the nearest semitone
    release,          ///< level fell too far below the note's own peak
    bridgeEnded,      ///< the gap in tracking outlasted the bridge
    freezePending,    ///< Step is waiting for its first note
    noVoices,         ///< no active voice on the enabled outputs
    noPeriod,         ///< no valid period for the audio transposition
    audioMuted,       ///< harmony bus switched off or muted at slot 1
    noAudio           ///< no audio render target
};

/** How the harmony voices are derived from the played note (see Scale.h). */
enum class HarmonyMode : int
{
    Diatonic  = 0, ///< counted in steps of the key: major, minor or diminished as the degree demands
    Chromatic = 1  ///< always the same semitone distances
};

/** 2.6: chord palette, stored by index independently of the original voicing matrix. */
enum class SmartChord : int { Triad, Sus2, Sus4, Seventh, Ninth, Add9, Power, Count };
enum class SmartRole : int { Root, Top, Automatic, Third, Fifth, Count };

/** Which controller carries the bow loudness (DynamicsMode::Continuous). */
enum class DynamicsTarget : int
{
    Expression       = 0, ///< CC 11
    ModWheel         = 1, ///< CC 1
    Breath           = 2, ///< CC 2
    ModAndExpression = 3  ///< CC 1 and CC 11 with the same value
};

/** Velocity from the way a note begins (plucked or bowed). */
enum class Articulation : int
{
    Off    = 0, ///< velocity from the level only, as before
    Gentle = 1, ///< half way between Off and Strong
    Strong = 2  ///< steep start 95..127, soft start 45..65
};

/** Where the harmony takes its key from (OutputStage R9). */
enum class HarmonySource : int
{
    FixedKey       = 0, ///< keyRoot / scaleMode, as in 2.0
    ExternalChords = 1, ///< the chords of a MIDI keyboard (ChordTracker)
    AutoScale      = 2  ///< 2.4: the key and scale found in the notes just played ("Auto-Scale")
};

/** 2.4: what the calibration measured of one string of the Geigen-Preset (index 0 = its lowest string). */
struct StringCal
{
    float openHz  = 0.0f;   ///< exact pitch of the open string, 0 = not measured
    float decayMs = 0.0f;   ///< how long the open string rings after the bow leaves it (falls 40 dB), 0 = not measured
};
constexpr int kMaxStrings = 7;

/** How the voices follow external chords (OutputStage R9). */
enum class ChordMode : int
{
    Pentatonic = 0, ///< "Nur Pentatonik": the voices snap to the chord's pentatonic
    Diatonic   = 1, ///< "Diatonisch": the voices are counted in the scale of the chord
    HybridA    = 2, ///< chord tones if the played note is one, decided when the harmony starts
    HybridB    = 3  ///< as A; a non-chord tone that stays for hybridLockMs snaps the voices to chord tones
};

// Rack types are persistent IDs. Append new entries immediately before Count.
enum class FxType : uint8_t
{
    Empty, Distortion, Fuzz, Phaser, Flanger, Delay, AutoWah, EQ, Compressor,
    Gate, Notch, Chorus, Hall, Grains, Body, Count
};

struct FxSlot
{
    FxType type = FxType::Empty;
    bool enabled = false, as = true, ah = true, ms = false, mh = false;
    uint8_t id = 0; // the DSP state travels with a dragged effect
    float mix = 1.0f;
    float params[7] {};
};
static_assert (sizeof (FxSlot) <= 40, "Keep the rack cheap to publish");

struct Settings
{
    BendMode     bendMode       = BendMode::Continuous;
    DynamicsMode dynamics       = DynamicsMode::Continuous;
    Response     response       = Response::Normal;
    float        bendRangeSemis = 2.0f;   ///< must match the instrument's pitch-bend range, 0.1 .. 96
    float        vibratoSmoothing = 0.5f; ///< Smoothed mode: 0 = none .. 1 = strongest (0.5 = 180 ms window)
    float        inputGainDb    = 0.0f;
    float        gateDb         = -45.0f; ///< "in": a note may start above this level, RMS dBFS after gain
    float        gateOffDb      = -51.0f; ///< "out": a note ends below this level; never above gateDb
    int          lowestNote     = 34;     ///< B-flat 1, lowest string of a 7-string violin
    int          highestNote    = 105;    ///< A7
    float        a4Hz           = 440.0f;
    int          fixedVelocity  = 100;
    int          midiChannel    = 1;      ///< 1..16; not used while mpe is on
    bool         enabled        = true;   ///< master switch: off ends every note and sends nothing

    // --- protection against octave errors (NoteTracker)
    bool         octaveAttackGuard  = true;  ///< at the start of a note: wait if the octave below is possible
    float        octaveAttackMs     = 50.0f; ///< how long to wait at most, 0 .. 60
    bool         octaveSustainGuard = true;  ///< inside a note: a jump of an octave must last before it is believed
    float        octaveSustainMs    = 11.0f; ///< how long it must last, 0 .. 100

    // --- playing aids (NoteTracker)
    bool         jumpGuard          = false; ///< a wide leap right after a note has started must last before it is believed
    int          jumpIntervalSemis  = 7;     ///< "wide" starts here, 5 .. 24 semitones
    float        jumpWindowMs       = 80.0f; ///< how long after the start of a note the guard watches, 10 .. 200
    float        jumpLockMs         = 50.0f; ///< how long the leap must last, 20 .. 150
    float        bridgeMs           = 30.0f; ///< a note survives this long without a detectable pitch while the level stays above gateOffDb, 0 .. 200

    // --- the camera announces changes of bow (NoteTracker, Input::bowCue). Set by the app, not stored.
    bool         bowAssist          = false; ///< a softer level dip may be a new stroke while the camera says so
    float        bowCueDipDb        = 4.5f;  ///< ... this deep, 3 .. 8 dB (otherwise 9 dB)


    // 3.0: the first explicit rack edit migrates 2.7 sends to insert slots.
    bool         rackEnabled = false;
    FxSlot       rack[4] {};

    // --- 2.6: one diffuse space for the harmony and the granular send, Sound-Preset
    // 3.0: detector only. The pre-filter must never colour the dry violin.
    bool preHighPass = false, preLowPass = false, preNotch = false;
    float preHighHz = 58, preLowHz = 9200, preNotchHz = 50, preNotchQ = 12;
    bool         hallEnabled    = false;
    bool         fxAudioSolo    = false;
    bool         fxAudioHarmony = true;
    bool         fxMidiSolo     = false;
    bool         fxMidiHarmony  = false;
    float        grainDucking   = 0.0f;     ///< 0 .. 1, independent of hall ducking
    // In a pre-3.0 preset the direct monitor followed audioHarmony. The
    // global wet-only switch (including a send-only device) still wins.
    bool soloEnabled() const noexcept
    {
        return ! dryKill && ! audioSoloBlocked() && (audioSolo || (! soloExplicit && audioHarmony));
    }
    bool rendersAudio() const noexcept
    {
        return audioHarmony || soloEnabled() || (! audioSoloBlocked() && ! rackEnabled && fxAudioSolo && (hallEnabled || crazyGrains));
    }
    float        hallDecaySec   = 2.0f;     ///< RT60, 0.5 .. 8 seconds
    float        hallMix        = 0.25f;     ///< 0 .. 1
    float        hallPreDelayMs = 12.0f;    ///< 0 .. 100 milliseconds
    float        hallHighCutHz  = 6500.0f;  ///< 1000 .. 16000, damping in the feedback paths
    float        hallDiffusion  = 0.85f;    ///< 0 .. 1
    float        hallLowCutHz   = 150.0f;   ///< 100 .. 300
    float        hallDucking    = 0.0f;     ///< lower the return while the voices play, 0 .. 1
    bool         crazyGrains    = false;
    int          grainMode      = 0;        ///< 0 Microloop, 1 Grains, 2 Granular, 3 Multidelay, 4 Spiegel
    float        grainTimeMs    = 120.0f;   ///< 15 .. 500
    float        grainRepeat    = 0.35f;    ///< repetitions or feedback, 0 .. 1
    float        grainMix       = 0.35f;    ///< 0 .. 1
    float        grainSpace     = 0.0f;     ///< send to the shared reverb, 0 .. 1
    float        grainActivity  = 0.25f;    ///< density, pitch, pan and trigger rate, 0 .. 1
    bool         grainOctaves   = false;    ///< preserve all pitch classes in a changing scale

    // --- loudness
    Articulation   articulation       = Articulation::Off;
    DynamicsTarget dynamicsTarget     = DynamicsTarget::Expression;
    float          dynamicsSmoothingMs = 0.0f; ///< extra smoothing of the controller, 0 .. 150

    // --- key (see Scale.h and OutputStage.h)
    bool         keyFilter      = false;  ///< only notes of the key are started
    int          keyRoot        = 0;      ///< 0 = C .. 11 = B
    int          scaleMode      = 0;      ///< index into scale::kScales, 0 .. scale::kScaleCount - 1
    bool         pentatonic     = false;  ///< with keyFilter: only the five pentatonic notes of the scale's family
    bool         pentaFilter    = false;  ///< melody: only the pentatonic of the key (fixed) or of the chord (external)
    bool         pentaSustain   = false;  ///< "Ton halten", with keyFilter or pentaFilter: hold the last valid note through foreign ones (2.0: only with a scale of fewer than seven notes)

    // --- harmony from external chords (ChordTracker, OutputStage R9)
    HarmonySource harmonySource = HarmonySource::FixedKey;
    ChordMode    chordMode      = ChordMode::HybridA;
    float        hybridLockMs   = 330.0f; ///< Hybrid B, 150 .. 1000

    // --- the chord keyboard: app-wide, not in presets; set by the app from AppSettings (like `enabled`)
    int          chordSplit     = 60;     ///< keys below this note make the chord (60 = C4, middle C), 24 .. 96
    bool         chordWholeKeyboard = false;
    bool         chordLatch     = true;   ///< the last chord stays after all keys and the pedal are up

    // --- harmony voices on a second channel (the names date from when it was a triad only)
    bool         triad          = false;  ///< harmony on
    int          triadChannel   = 2;      ///< 1..16
    int          voicing        = 0;      ///< index into scale::kVoicings, 0 .. scale::kVoicingCount - 1 (kFreeVoicing: "Total Free Voicing")
    HarmonyMode  harmonyMode    = HarmonyMode::Diatonic;
    bool         voicingEdited  = false;  ///< voices were added to or taken away from the preset voicing: voicingVoices holds them ("FV")
    uint64_t     voicingVoices  = scale::presetMask (0); ///< with voicingEdited: the voices of the preset voicing as played
    uint64_t     freeVoicing    = scale::maskBit (0) | scale::maskBit (4) | scale::maskBit (7); ///< Total Free Voicing; both masks: bit (semitones + 24) for -24 .. +24, at most 10 set
    float        harmonyOffset  = 0.0f;   ///< harmony softer than the played note: -0.5 .. 0 (velocity and dynamics controllers are scaled by 1 + this)

    // --- 2.6: Smart Voicing (R11), all part of the sound preset
    bool         smartVoicing     = false;
    SmartChord   smartChord       = SmartChord::Triad;
    SmartRole    smartRole        = SmartRole::Root;
    bool         smartSus2        = false;
    bool         smartSus4        = false;
    bool         smartSeventh     = false;
    bool         smartNinth       = false;
    bool         smartAdd9        = false;
    int          smartColour      = 66;    ///< 0 .. 100, straight to jazzy
    int          smartLow         = 0;     ///< MIDI range of companion voices
    int          smartHigh        = 127;
    bool         smartBass        = false; ///< root in bass, even with voice leading
    bool         smartLeading     = true;
    bool         smartDrop2       = false;
    bool         smartDynamics    = false;
    float        smartThresholdDb = -24.0f; ///< RMS after input gain, -60 .. 0 dBFS

    // --- the harmony as sound: the violin's own tone, shifted (Harmonizer)
    bool         audioHarmony   = false;
    // 3.0: independent monitor, fixed rack slot and the shifted voices.
    bool         audioSolo      = false;
    bool         soloExplicit   = false;
    bool         slot1Enabled   = true; // bypass retains AS/AH assignments
    bool         slot1AS        = true;
    bool         slot1AH        = true;
    bool         harmonizerB    = false;    ///< false = original 2.7 voicing and artefact gate
    float        slot1Mix       = 1.0f;     ///< 0 .. 1, Solo bypass / harmony return level
    float        voiceGainDb[scale::kMaxVoices] {};  ///< -60 (mute) .. +6 dB, shifted voices only
    float        voicePan[scale::kMaxVoices] {};     ///< -1 .. +1 relative to the stereo spread
    bool         voiceMute[scale::kMaxVoices] {};
    bool voiceSilent (int index) const noexcept { return voiceMute[index] || voiceGainDb[index] <= -60.0f; }
    // Bypassing a curve keeps its calibrated points intact.
    bool         formantEnabled = true;
    bool         hiCutEnabled = true;
    bool         levelCurveEnabled = true;
    Curve        formantCurve   = curve::defaultFormant(); ///< over the played pitch: share of the body resonance the voices keep (1: it stays where it is, 0: it moves with the pitch)
    Curve        hiCutCurve     = curve::defaultHiCut();   ///< over the played pitch: cut-off in Hz of the low-pass (12 dB/oct) on the voices only
    bool         dropVoicing    = true;     ///< chords of three notes or more, played from A4 up: the highest voice an octave lower
    float        ensemble       = 1.0f;     ///< ensemble decoupling, 0 .. 1: micro-delay, slow detune and its own place for every voice
    float        vibratoCoupling = 1.0f;    ///< how much of the player's vibrato the voices follow, 0 .. 1
    float        stereoSpread   = 0.35f;    ///< voices spread left and right, 0 .. 1 (0.35: +-35 %)
    float        harmonyGainDb  = 0.0f;     ///< level of the voices, -60 (treated as off) .. +6
    bool         dryKill        = false;    ///< the violin's own sound is left out of the output

    // --- 2.2: harmony switches and the harmonizer's own level (OutputStage, Engine, Harmonizer)
    bool         rootInHarmony  = true;     ///< played note on the MIDI chord channel (also audio before 3.1)
    // 3.1: the first explicit route or offset edit separates the two channels.
    // Until then the 3.0 voicing, monitor and shared offset remain intact.
    bool         splitChordChannels = false;
    bool         audioChordsWithSolo = false;
    float        audioChordsOffset = 0.0f;   ///< -0.5 .. 0, never applied to the unison
    bool midiIncludesSolo() const noexcept;
    bool audioIncludesSolo() const noexcept
    {
        return splitChordChannels ? audioChordsWithSolo
                                  : midiIncludesSolo() && (dryKill || (soloExplicit && ! audioSolo));
    }
    bool audioSoloBlocked() const noexcept { return splitChordChannels && audioChordsWithSolo; }
    float audioOffset() const noexcept
    {
        return splitChordChannels ? (audioChordsWithSolo ? audioChordsOffset : 0.0f) : harmonyOffset;
    }
    void splitChords (bool editingMidi = false) noexcept
    {
        if (splitChordChannels) return;
        // A dormant 3.0 chord lane never locked the solo monitor. Keep it
        // available when only a MIDI control changes during migration.
        audioChordsWithSolo = audioIncludesSolo() && (! editingMidi || (triad && audioHarmony));
        rootInHarmony = midiIncludesSolo();
        audioChordsOffset = harmonyOffset;
        splitChordChannels = true;
    }
    // On a shared channel with MIDI Solo muted the played note belongs
    // to the chord. Only that track may start, freeze and release it.
    bool chordOwnsShared() const noexcept
    {
        return splitChordChannels && rootInHarmony && triad && midiHarmony && ! midiMain
            && ! mpe && midiChannel == triadChannel;
    }
    bool         glissLock      = false;    ///< "Glissando-Sperre": a slide without a new bow stroke leaves the harmony (MIDI and audio) on the last attacked note
    float        harmonyTrimDb  = 0.0f;     ///< input trim of the audio harmonizer, -24 .. +12 dB (inputGainDb only reaches the analysis)
    Curve        harmonyLevelCurve = curve::flat (0.0f); ///< over the played pitch: level of the voices in dB on top of harmonyGainDb, -24 .. +12; the calibration fills it per string


    // --- 2.3
    bool         bleedSuppression = false;  ///< "Leersaiten-Dämpfung": a ringing open string is masked once a new note starts on another pitch (detection for MIDI and audio)
    float        harmonyPitchSmoothing = 0.0f; ///< "Tonhöhen-Glättung" of the audio harmonizer, 0 .. 1 (0 = minimum slew)

    // --- 2.4: open-string suppression (BleedGuard; only with bleedSuppression on)
    float        bleedStrength  = 0.75f;    ///< "Open-String Suppression Strength", 0 .. 1: depth of the comb on the open string and weight of the sum-frequency extraction
    float        bleedWindowMs  = 900.0f;   ///< "Open-String Decay Window", 100 .. 2500 ms, scaled per string by stringCal[].decayMs
    int          bleedRetrigger = 1;        ///< "Re-Trigger Sensitivity": 0 Low, 1 Medium, 2 High (how soft a new stroke on the open string itself may be to lift the suppression)
    StringCal    stringCal[kMaxStrings];    ///< Geigen-Preset: the open strings as the calibration measured them (none measured: the nominal tuning from a4Hz); per absolute string, index 0 = B-flat 1 .. 6 = E5
    tone::Print  stringTone[kMaxStrings][tone::kPositions];   ///< 2.4 Geigen-Preset: the spectral fingerprint per string in the 1st / 3rd position (calibration)

    // --- 2.4: adaptive piezo EQ, on the audio output only (dry and harmonizer voices); the detection keeps the raw signal
    float        piezoTame      = 0.65f;    ///< "Piezo Harshness Tame", 0 .. 1 (0 = off): bell cut 2.8 .. 4.2 kHz up to -9 dB and the air shelf from 6.5 kHz up to -6 dB, by the string-brightness index
    float        lowPresenceDb  = 2.0f;     ///< "Low-String Presence", 0 .. +6 dB (0 = off): peak at 1.8 .. 2.8 kHz, inverse to the string-brightness index

    // --- 2.4: Auto-Scale (harmonySource == AutoScale)
    float        autoScaleConfidence = 0.6f; ///< how sure the key finder must be before the harmony follows a new key, 0.3 .. 0.95
    int          autoScaleNotes = 12;        ///< notes in the analysis window, 8 .. 16
    bool         autoScaleLock  = false;     ///< "Lock Scale": the key found stays. Not stored (like the freezes).

    // --- MPE: every note on its own channel 2..16, bend range 48 (OutputStage)
    bool         mpe            = false;
    bool         mpeLower       = false;    ///< 2.6: each harmony note also owns a member (legacy presets retain R6)
    bool         mpeTimbre      = false;    ///< 2.6: optional spectral centroid on CC74 in the Lower Zone
    bool lowerZone() const noexcept { return mpe && mpeLower; }

    // --- 2.2: the MIDI outputs (Engine: dropped at the end of process(); the audio harmonizer runs either way)
    bool         midiMain       = true;     ///< "MIDI-Hauptstimme": notes, bend and controllers of the main voice (midiChannel, with mpe channel 1 and the member channels)
    bool         midiHarmony    = true;     ///< "MIDI-Harmonien": the harmony channel (triadChannel)

    // --- 2.6: per sound, independent of the live freeze and of the input device
    bool         freezeSoloStepMode = false;
    float        freezeSoloGraceMs = 100.0f;
    bool         freezeStepMode = false;
    float        freezeGraceMs  = 100.0f;   ///< Step: let an almost simultaneous bow attack catch up
    bool         artifactGate = false;
    bool         artifactRumble = false;
    float        artifactStrength = 0.75f;
    float        artifactThreshold = 0.55f;

    // --- freeze: what sounds on that track stays, nothing new is sent there (OutputStage). Not stored.
    bool         freezeSolo     = false;
    bool         freezeHarmony  = false;
    // 2.3 (Chord Freeze, step freezing): a change of this count while freezeHarmony stays on
    // replaces the frozen chord with the one played now (OutputStage R7f). Not stored.
    unsigned     freezeHarmonyStep = 0;
    unsigned     freezeSoloStep = 0;       ///< Independent Solo Step counter (R7h), never persisted.
};

inline bool smartActive (const Settings& s) noexcept
{
    return s.smartVoicing && s.harmonySource != HarmonySource::ExternalChords;
}

/** The voices of the harmony as a template (see scale::voices): the Total Free
    Voicing's own, those of a preset voicing that were edited, or else the
    preset's own. */
inline uint64_t voicingMask (const Settings& s) noexcept
{
    const int v = scale::clampVoicing (s.voicing);
    if (v == scale::kFreeVoicing)
        return s.freeVoicing;
    return s.voicingEdited ? s.voicingVoices : scale::presetMask (v);
}

inline bool Settings::midiIncludesSolo() const noexcept
{
    // In a 3.0 preset the old root switch only permitted a unison
    // already in the voicing. An offset edit must not add another voice.
    return rootInHarmony && (splitChordChannels || smartActive (*this)
        || (scale::cleanFreeMask (voicingMask (*this)) & scale::maskBit (0)) != 0);
}

/** A preset voicing whose voices differ from its own ("Dreiklang FV"). */
inline bool voicingModified (const Settings& s) noexcept
{
    const int v = scale::clampVoicing (s.voicing);
    return v != scale::kFreeVoicing && s.voicingEdited && scale::cleanFreeMask (s.voicingVoices) != scale::presetMask (v);
}

/** Limits used when sizing buffers; settings are clamped to these. */
constexpr int   kAbsLowestNote  = 28;   // E1, 41.2 Hz
constexpr int   kAbsHighestNote = 108;  // C8
constexpr float kMinA4Hz        = 400.0f;
constexpr float kMaxA4Hz        = 480.0f;

struct MidiEvent
{
    int     sampleOffset = 0; ///< position inside the processed block
    uint8_t size         = 3; ///< number of valid bytes
    uint8_t bytes[3]     = { 0, 0, 0 };
    bool    harmony      = false; ///< Local routing only: a Lower Zone member currently belongs to the harmony.
    bool    particle     = false; ///< Local ownership of generated notes, never sent on the wire.
};

using MidiEventList = std::vector<MidiEvent>;

} // namespace vm
