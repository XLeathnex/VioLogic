// ViolinMIDI core - audio in, MIDI out.
//
// Engine::process() is real-time safe after prepare(): no allocation, no locks,
// provided the output list has enough capacity reserved (see kMaxEventsPerHop).
#pragma once

#include "ArtifactGate.h"
#include "AudioGuards.h"    // 2.3
#include "AutoScale.h"      // 2.4
#include "Biquad.h"
#include "InputFilter.h"
#include "BleedGuard.h"     // 2.3
#include "ChordTracker.h"
#include "DoubleString.h"   // 2.2
#include "EffectRack.h"
#include "Harmonizer.h"
#include "Intonation.h"     // 2.4
#include "MpeOutput.h"
#include "MidiEffects.h"
#include "NoteTracker.h"
#include "OctaveShifter.h"  // 2.2
#include "OutputStage.h"
#include "PiezoEq.h"         // 2.4
#include "PitchDetector.h"
#include "StringTone.h"      // 2.4
#include "SpscRing.h"
#include "Types.h"

#include <vector>

namespace vm
{

/** Optional non-overlapping outputs, each numSamples long. Individual
    pointers may be null. Bus order: Solo Dry, Solo Wet, Harmony Dry, Harmony Wet. */
struct AudioBuses
{
    float* left[4] {};
    float* right[4] {};
};

class Engine
{
public:
    /** What the user interface shows. */
    struct Meter
    {
        float levelDb     = -120.0f;
        float clarity     = 0.0f;
        float pitch       = 0.0f;   ///< detected pitch, fractional MIDI note
        float outputPitch = 0.0f;   ///< pitch the instrument is asked to play
        int   note        = -1;     ///< MIDI note being sent or -1
        bool  voiced      = false;
        bool  active      = false;  ///< a note is being sent
        bool  held        = false;  ///< ...kept by the pentatonic sustain
        int   triadCount  = 0;      ///< notes sounding on the harmony channel
        int   triad[scale::kMaxVoices] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
        int   frozenNote  = -1;     ///< the note kept by the solo freeze or -1

        // 2.1: the chord in force (external chords), also while the detection is off
        int   chordRoot = -1, chordQuality = 0, chordBass = -1;   ///< chord::Chord; root -1 = none
        int   chordScaleRoot = 0, chordScaleType = 0, keyTonic = 0;
        bool  chordActive = false;  ///< a chord was committed since the last reset
        uint32_t chordKeys[4] = {}; ///< held keys of the chord keyboard, bit n = key n (display)
        // 2.1: new strokes the camera's bow cue helped with (NoteTracker B3/B4); counts up
        unsigned bowStrokes = 0;
        // 2.2 beta (doubleString): the second note sounding on the main channel, or -1
        int   note2 = -1;
        float pitch2 = 0.0f;
        // 2.2: the audio harmonizer's input after its trim reached full scale since the app last looked (clip LED)
        bool  harmonyClip = false;
        // 2.2, for the timeline: what was held back in this hop, and the voices of the audio harmonizer
        bool  harmonyFrozen = false;    ///< acknowledgment of the latest Step
        bool  harmonyPending = false;   ///< still waiting for a simultaneous bow stroke
        unsigned harmonyStep = 0;
        float artifactReduction = 0.0f;
        float audioHarmTargetRatio = 0;  ///< first shifted voice, 1 for unison alone
        bool audioHarmJumpHoldActive = false;
        bool bleedRejected = false;
        bool  jumpBlocked = false;  ///< the jump guard keeps a leap back (NoteTracker)
        bool  glissHeld = false;    ///< the glissando lock keeps the harmony on the last attacked note (OutputStage)
        int   audioVoiceCount = 0;  ///< voices the audio harmonizer plays now (0 while it is off)
        float audioVoice[scale::kMaxVoices] = {};   ///< their pitches, fractional MIDI notes
        // 2.3, the timeline's layers: green where the audio harmonizer plays, orange where MIDI is
        // sent (after the MIDI-Hauptstimme / MIDI-Harmonien switches), red where nothing is sent
        // although the level is above the In threshold (silentWhy says why)
        bool  midiOut = false;
        bool  audioOut = false;
        Silent silentWhy = Silent::none;
        // 2.4: the open-string suppression (BleedGuard), logged per hop in the diagnosis ring
        bool  bleedDecay = false;      ///< OpenStringDecayActive: a left open string still rings within its decay window
        float bleedOpenHz = 0.0f;      ///< DetectedFOpen, Hz (0 = none)
        float bleedSumHz = 0.0f;       ///< DetectedFSum, Hz (0 = no spectral search this hop)
        float bleedTargetHz = 0.0f;    ///< CalculatedFTarget = fsum - fopen, Hz
        bool  bleedTargetOk = false;   ///< ... passed the cross-check
        // 2.4: the intonation display (target note, vibrato-free deviation), Intonation::pack(); 0 = none
        uint64_t tune = 0;
        // 2.4: Auto-Scale (harmonySource == AutoScale): the key the harmony uses now; root -1 = not in use
        int   autoRoot = -1, autoMode = 0;   ///< 0 = C .. 11; scale::kScales index
        float autoConfidence = 0.0f;         ///< 0 .. 1
        bool  autoLocked = false;            ///< "Lock Scale"
        int   autoNotes = 0;                 ///< notes in the analysis window
        // 2.4: the string and position the note is played on (StringToneEstimator; only while the audio
        // harmonizer runs) and the string-brightness index the piezo EQ follows
        int   toneOpen = -1;        ///< open note of the estimated string, -1 = none
        int   tonePosition = 0;     ///< 1, 3 or 5 (higher); 0 = none
        float toneIndex = 0.5f;     ///< 0 low string / warm .. 1 E string / sharp
        bool  toneSpectral = false; ///< decided with both calibrated fingerprints (else from pitch and context)
    };

    /** One row per analysis hop, for tests, offline analysis and the calibration's telemetry
        (2.1). Plain data: it travels through an SpscRing. */
    struct TraceRow
    {
        double timeSec = 0.0;
        bool   voiced = false;
        float  pitch = 0.0f, clarity = 0.0f, levelDb = -120.0f;
        bool   active = false;
        int    note = -1;
        // 2.1
        long long hop = 0;           ///< hops since prepare()
        float  hintClarity = 0.0f;   ///< NoteTracker::Input::hintClarity
        bool   octaveDoubt = false;  ///< NoteTracker::Input::octaveDoubt
        int    stageNote = -1;       ///< the main note after the output stage, -1 = none
        float  outputPitch = 0.0f;   ///< the pitch the instrument is asked to play
    };

    /** The tracker emits at most this many events per analysis hop. */
    static constexpr int kMaxEventsPerHop = 10;

    /** A harmony freeze armed before the note starts looping after this much live tone (or at the note's end). */
    static constexpr double kFreezeLeadInSec = 0.25;

    /** After the output stage (key filter, harmony, freeze, MPE). */
    static constexpr int kMaxOutputEventsPerHop = OutputStage::maxEventsFor (kMaxEventsPerHop) + 20 + MidiEffects::extraEvents;

    /** "All notes off" (controller 123) on every channel these settings send
        notes on. For the panic button and the master switch. */
    static void appendAllNotesOff (const Settings& settings, int sampleOffset, MidiEventList& out);

    /** Drop voicing (Settings::dropVoicing), for the audio harmonizer: in a
        chord of three notes or more (the violin and at least two voices) whose
        root is A4 or higher, the highest voice above the violin sounds an
        octave lower - a viola or cello register under the melody instead of a
        cluster high above it. Not if it would land on the violin itself or on
        another voice. */
    static void applyDropVoicing (Harmonizer::Frame& frame, int root, const Settings& settings) noexcept;

    void prepare (double sampleRate);

    /** Clears the audio history without sending MIDI. */
    void reset();

    /** Processes one block of mono input. Events are appended to `out`.

        `left` and `right` (both or neither) receive the sound output: the
        harmony voices played with the violin's own tone (Settings::audioHarmony),
        silence otherwise. They must not overlap the input. With buses,
        both return the wet stereo mix and can be omitted together. */
    void process (const float* input, int numSamples, const Settings& settings, MidiEventList& out,
                  float* left = nullptr, float* right = nullptr, AudioBuses* buses = nullptr);

    /** Ends the sounding note and returns the controllers to neutral. */
    void shutdown (MidiEventList& out);

    const Meter& meter() const noexcept       { return currentMeter; }
    double internalSampleRate() const noexcept { return fs; }
    int    hopSize() const noexcept            { return hop; }
    /** What the audio harmonizer was told at the last hop (for tests). */
    const Harmonizer::Frame& harmonizerFrame() const noexcept { return frame; }
    int    decimation() const noexcept         { return decim; }

    /** Upper bound for the number of events one process() call can produce. */
    int maxEventsFor (int numSamples) const noexcept;

    void setTrace (std::vector<TraceRow>* destination) noexcept { trace = destination; }

    //==========================================================================
    // 2.1, all on the thread that calls process(), before it

    /** MIDI from the chord keyboard (any channel), applied now (ChordTracker::midi). */
    void chordInput (const MidiEvent* events, int count) noexcept;
    /** Every key and the pedal up (the input went away); a latched chord stays. */
    void chordKeysUp() noexcept        { chords.keysUp(); }
    /** Forget keys, chord and key context; the start key applies again. */
    void chordReset() noexcept         { chords.reset(); }
    const ChordTracker& chordTracker() const noexcept   { return chords; }

    /** The calibration's live telemetry: one TraceRow per hop into this ring, or none (null).
        Wait-free; a row that does not fit is counted in telemetryDrops(). */
    void setTelemetry (SpscRing<TraceRow>* ring) noexcept   { telemetry = ring; }
    unsigned telemetryDrops() const noexcept                { return telemetryDropped; }
    /** Analysis hops since prepare(). */
    long long hops() const noexcept                          { return hopCount; }

    /** The camera announces a change of bow now (NoteTracker::Input::bowCue, with
        Settings::bowAssist); it stays until changed. */
    void setBowCue (bool announced) noexcept                 { bowCue = announced; }

    // 2.3: the diagnosis recording (diag::Recorder). Called on the thread of process() after every
    // analysis hop, with the meter of that hop complete (audio voices and the timeline's layers too)
    // and the input sample of this process() call the hop ended on. Null (the default): nothing.
    struct HopTap
    {
        virtual ~HopTap() = default;
        virtual void hop (int offset, const Meter& meter) noexcept = 0;
    };
    void setHopTap (HopTap* tap) noexcept                    { hopTap = tap; }

    // 2.2: seconds spent in the audio harmonizer since prepare() (the performance view's CPU
    // figures); two clock reads per hop while it runs
    double harmonizerSeconds() const noexcept                { return harmonizerSec; }
    /** 2.2 beta: the double-string analysis (for tests and tools). */
    const DoubleString& doubleString() const noexcept        { return doubles; }
    /** 2.3: the open-string bleed suppression (Settings::bleedSuppression; for tests and tools). */
    const BleedGuard& bleedGuard() const noexcept            { return bleed; }
    /** 2.4: the intonation meter (for tests and tools). */
    const Intonation& intonation() const noexcept            { return tuner; }
    /** 2.4: the key the intonation display's just targets are counted in (Settings::harmonySource). */
    Intonation::Key intonationKey (const Settings& s) const noexcept;
    /** 2.4: Auto-Scale (for tests and tools). */
    const AutoScale& autoScale() const noexcept              { return autoKey; }
    /** 2.4: the string / position estimate and the piezo EQ on the audio output (for tests and tools). */
    const StringToneEstimator& stringTone() const noexcept   { return toneEst; }
    const PiezoEq& piezoEq() const noexcept                  { return piezo; }

private:
    void configure (const Settings& s);
    void analyseHop (const Settings& s, int offset, MidiEventList& out);
    static Settings effective (const Settings& s) noexcept;
    void updateHarmonizerFrame (const Settings& s) noexcept;
    void silenceOutput (const Settings& s, int offset, MidiEventList& out);
    void fillChordMeter() noexcept;
    void pushTrace (const PitchDetector::Result& r, const NoteTracker::Input& in, float levelDb);
    void tuneHop (const Settings& s, bool voiced, float pitch, float levelDb) noexcept;   // 2.4
    // 2.2 beta: the second string, after the output stage (DoubleString)
    void doubleHop (const Settings& s);
    // 2.4: Auto-Scale. It hears the tracker's notes before the key filter; the output stage (and
    // through its chord the audio voices) gets the key it found as keyRoot / scaleMode.
    void autoScaleHop (const Settings& s, float levelDb) noexcept;
    const Settings& keyed (const Settings& s) noexcept;
    void fillAutoMeter (const Settings& s) noexcept;
    AutoScale autoKey;
    Settings keyedSettings;
    bool autoOn = false;
    bool autoChosen = false, autoWasChosen = false;   // the user's choice (double-string mode switches it off for a while)
    int  autoStartRoot = -1, autoStartMode = -1;   // the start key it began from

    double fsIn = 48000.0, fs = 48000.0;
    int decim = 1, decimPhase = 0;
    int hop = 64, hopFill = 0;
    long long hopCount = 0;

    InputFilter preFilter;
    Biquad lowpassA, lowpassB, highpass;
    std::vector<float> hopBuffer;

    PitchDetector detector;
    BleedGuard bleed;                // 2.3: Settings::bleedSuppression; nothing of it runs while that is off
    NoteTracker tracker;
    OutputStage stage;

    // the harmony as sound
    Harmonizer harmonizer;
    Harmonizer::Frame frame;         // what the harmonizer is told at the next hop boundary
    bool  harmonizerOn = false;
    bool  frameFrozen = false;
    float frozenPitch = 60.0f;       // the played pitch when the harmony was frozen
    int   lastRoot = -1;             // the last root the harmony was built on
    int   liveHops = 0;              // hops the harmonizer has been sent live voices in a row
    // 2.3: step freezing (Chord Freeze)
    int   toneHops = 0;              // hops the tone played now has sounded (a new note or attack starts anew)
    int   toneNote = -1;             // the tracker's note of that tone
    unsigned toneAttack = 0;         // the tracker's attack count of that tone
    unsigned frozenTakes = 0;        // OutputStage::freezeTakes() at the last frame
    bool takePending = false;        // 2.3: a take of the stage not yet looped (waits while the tracker holds a leap)
    bool stageWasFrozen = false;     // 2.3: OutputStage::harmonyFrozen() at the last frame
    bool heldMute = false;           // 2.3: "Ganz sicher" muted the note when the tracker let it go (certainMutes)
    unsigned refreezes = 0;          // Harmonizer::Frame::refreeze
    MidiEventList hopEvents;      // what the tracker produced in one hop
    MpeOutput mpeOutput;
    MidiEffects midiEffects;
    MidiEventList fxEvents;
    MidiEventList logicalEvents;  // R12: one hop, before Lower Zone channel assignment
    bool mpeActive = false;
    Settings lastSettings;
    bool wasEnabled = true;
    Meter currentMeter;
    std::vector<TraceRow>* trace = nullptr;

    // 2.4: the intonation display, once per hop on the detected pitch
    Intonation tuner;
    unsigned tuneAttacks = 0;        // NoteTracker::attacks() at the last hop

    // 2.1
    ChordTracker chords;
    SpscRing<TraceRow>* telemetry = nullptr;
    unsigned telemetryDropped = 0;
    bool bowCue = false;
    uint32_t lastRevoices = 0;       // OutputStage::revoiceCount() at the last harmonizer frame
    double harmonizerSec = 0.0;      // 2.2: harmonizerSeconds()

    // 2.2 beta: two strings at once (Settings::doubleString); nothing of it runs while that is off
    DoubleString doubles;
    long long doubleLastHop = -2;    // the last hop the analysis ran in (a gap resets it)
    long long doubleNoteHop = 0, doubleSettleHops = 150;   // since when the tracker holds doubleNote
    int doubleNote = -1;
    OctaveShifter octaves;           // the audio voices in that mode: whole octaves of everything played
    bool octaveOn = false;

    // 2.2: the notes the audio voices aim at: the stage's chord, taken at once (it holds through the
    // jump guard and, with Settings::glissLock, through a slide: OutputStage::harmonyHeld(), the one
    // hold decision for MIDI and audio). trackSlide only finds where the pitch rests (vibrato).
    void  audioAnchorReset() noexcept;
    void  trackSlide (float pitch, bool restart) noexcept;
    void  fillAudioMeter (bool audio) noexcept;
    void  fillOutputMeter (const Settings& s) noexcept;   // 2.3: midiOut, audioOut, silentWhy
    void  tapHop (const Settings& s, int offset, bool audio, bool octaveAudio) noexcept;   // 2.3: the diagnosis recording
    HopTap* hopTap = nullptr;                             // 2.3
    // 2.4: the audio voices and the dry violin through the piezo EQ (in chunks of eqBuffer); the detection
    // keeps the raw input. toneEst follows the raw input while the audio harmonizer runs.
    void  renderVoices (bool octaveAudio, const float* input, float* left, float* right, int offset,
                        int numSamples, const Settings& s, AudioBuses* buses) noexcept;
    // The rack sees only the wet buses. Its two inputs and both dry taps
    // are independent of any physical device routing.
    void  mixBuses (const float* input, const float* wet, float* left, float* right, int offset,
                    int count, const Settings& s, AudioBuses* buses) noexcept;
    FxRack rack;
    Biquad soloCut;
    std::vector<float> soloL, soloR, harmL, harmR;
    float soloLevel = 1, soloHz = 0, soloMix = 0, harmonyMix = 0, soloMonitor = 0;
    float soloPitch = 60.0f;
    bool splitOutput = false, firstMix = true;
    StringToneEstimator toneEst;
    PiezoEq piezo;
    std::vector<float> eqBuffer, gatedBuffer;
    ArtifactGate artifact;
    bool artifactOn = false;
    int   audioRoot = -1;
    int   audioCount = 0;
    int   audioNotes[scale::kMaxVoices] = {};
    unsigned audioAttacks = 0;
    float lastTracked = 0.0f;
    float slideFast = 0.0f, slideCentre = 0.0f, plateauPitch = 0.0f, stillRef = 0.0f;
    int   movingHops = 0, stillHops = 0;
    bool  sliding = false, glissLocked = false;
    float lockBend = 0.0f;
    float vibWeight = 0.0f;                  // 2.2: share of the coupled vibrato while locked (0 while sliding)
    // 2.2: switching double-string mode while the audio harmony sounds: the outgoing processor plays
    // on for a short crossfade (no click); its output goes through these buffers (allocated in prepare)
    // 2.3: the input pitch the audio voices are measured from (AudioPitchGuard), the pitch smoothing
    // of their correction (Settings::harmonyPitchSmoothing) and "Ganz sicher" (CertainGate)
    void  updateCertainGate (const Settings& s) noexcept;
    bool  certainMutes (const Settings& s) const noexcept;   // 2.3: Double-String octave voices under "Ganz sicher"
    NoteTracker::Input hopInput;             // the detector's estimate at the last hop
    AudioPitchGuard heardGuard;
    float corrSmooth = 0.0f;
    bool  corrValid = false;
    CertainGate certain;
    bool  certainGating = false;             // the timeline's Silent::uncertain
    std::vector<float> fadeL, fadeR;
    int  modeFadePos = 0, modeFadeLen = 0;   // modeFadePos < modeFadeLen: a crossfade runs
    bool fadeFromOctaves = false;            // the outgoing processor: OctaveShifter (else Harmonizer)

    // 2.2: the MIDI outputs (Settings::midiMain "MIDI-Hauptstimme", midiHarmony "MIDI-Harmonien").
    // At the end of process() (and shutdown()) the events of a switched-off output are dropped:
    //  - main voice: midiChannel; with mpe channel 1 and every member channel except the harmony
    //    channel while the harmony is on. Harmony: triadChannel (with mpe only while triad is on).
    //  - harmony on the main channel (no mpe, triadChannel == midiChannel): a note-on of one of the
    //    stage's harmony notes counts as harmony, every other note as main voice; bend and
    //    controllers there pass while either output is on.
    //  - a note-off passes while its note sounds at the receiver (it went out) or its output is on;
    //    registered-parameter controllers (6, 38, 98-101), all notes/sound off and other channels always pass.
    // Switched off: the notes of that output sounding at the receiver end at once (note-offs at the
    // start of the block, no stuck notes). Switched on again: the bend, channel pressure and
    // controllers it missed are sent first; its notes come with the next note-on.
    void  filterMidiOutputs (const Settings& s, size_t from, MidiEventList& out);
    int   companionIndex (int note) const noexcept;
    int   midiOutputOf (const Settings& s, int channel, int note) const noexcept;   // 1 main, 2 harmony, 0 other
    bool  midiChannelOn (const Settings& s, int channel, bool mainOn, bool harmonyOn) const noexcept;
    void  midiOutputsReset() noexcept;
    static constexpr int kOutCtl = 122;          // controllers 0..119, then channel pressure, then bend
    uint8_t outNote[16][128] = {};               // who made a note sound at the receiver: 0 none, 1 main, 2 harmony
    uint8_t outCompanion[16][128] = {};          // one-based voice index at note-on
    unsigned mutedVoices = 0;
    int16_t outWant[16][kOutCtl] = {};           // the last value the engine produced, -1 none
    int16_t outSent[16][kOutCtl] = {};           // the last value that went out, -1 none
    bool  outMainWas = true, outHarmonyWas = true;

    // configuration cache
    bool   configured = false;
    int    cfgLowest = -1, cfgHighest = -1;
    float  cfgA4 = 0.0f, cfgGainDb = 1.0e9f;
    Response cfgResponse = Response::Normal;
    double gain = 1.0;
};

} // namespace vm
