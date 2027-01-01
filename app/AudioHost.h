// Connects the audio interface to the engine and the engine to the virtual MIDI port.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "AudioHostParts.h"
#include "Diagnosis.h"   // 2.3
#include "Engine.h"
#include "OutputRouting.h"
#include "VmpPort.h"
#include "SpscRing.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

class AudioHost final : public juce::AudioIODeviceCallback
{
public:
    /** What the window shows; a snapshot taken from the audio thread. */
    struct Meters
    {
        float levelDb = -120.0f;     ///< level of the filtered signal, as the engine sees it
        float inputRms = 0.0f;
        float inputPeak = 0.0f;      ///< highest raw input sample since the last snapshot
        float clarity = 0.0f;
        float pitch = 0.0f;          ///< detected pitch, fractional MIDI note
        float outputPitch = 0.0f;    ///< pitch the instrument is asked to play
        int   note = -1;             ///< sounding MIDI note or -1
        bool  voiced = false;
        bool  active = false;
        bool  held = false;          ///< the note is kept by the pentatonic sustain
        int   triadCount = 0;        ///< notes sounding on the harmony channel
        int   triad[vm::scale::kMaxVoices] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
        int   frozenNote = -1;       ///< the note kept by the solo freeze or -1
        bool  running = false;       ///< the audio device is delivering blocks
        bool  hasInput = false;      ///< the device has at least one active input channel
        double sampleRate = 0.0;
        int   blockSize = 0;
        unsigned int midiMessages = 0; ///< messages sent so far

        // --- 2.1
        float levelMinDb = -120.0f;  ///< lowest level since the last snapshot (the display's min/max band)
        float levelMaxDb = -120.0f;  ///< highest level since the last snapshot
        unsigned bowStrokes = 0;     ///< new strokes the camera's bow cue made so far (counts up, not reset)
        int   chordRoot = -1, chordQuality = 0, chordBass = -1;   ///< the chord in force, root -1 = none
        int   chordScaleRoot = 0, chordScaleType = 0, keyTonic = 0;
        bool  chordActive = false;   ///< a chord was committed since the last reset
        uint32_t chordKeys[4] = {};  ///< held keys of the chord keyboard, bit n = key n

        // --- 2.2: the timeline and the performance view
        int   note2 = -1;            ///< the second note (double-string beta) or -1
        float pitch2 = 0.0f;
        uint64_t harmonyStepState = 0;
        float artifactReduction = 0.0f;
        bool  jumpBlocked = false;   ///< the jump guard held a leap back since the last snapshot
        bool  glissHeld = false;     ///< the glissando lock held the harmony since the last snapshot
        int   audioVoiceCount = 0;   ///< voices of the audio harmonizer
        float audioVoice[vm::scale::kMaxVoices] = {};   ///< their pitches, fractional MIDI notes
        // --- 2.2
        bool  harmonyClip = false;   ///< the harmonizer's input (after its trim) clipped since the last snapshot
        bool  hasOutput = false;     ///< 2.2: the device has an active output channel (the calibration's examples)
        // --- 2.3: the timeline's layers, each since the last snapshot
        bool  midiOut = false;       ///< MIDI was sent
        bool  audioOut = false;      ///< the audio harmonizer played
        vm::Silent silentWhy = vm::Silent::none;   ///< the latest reason nothing was sent above the In threshold
        // --- 2.4: the intonation display, vm::Intonation::pack() of the last hop (0 = none)
        uint64_t tune = 0;
        // --- 2.4: Auto-Scale (Engine::Meter): the key the harmony uses, root -1 = not in use
        int   autoRoot = -1, autoMode = 0;
        float autoConfidence = 0.0f;
        bool  autoLocked = false;
        // --- 2.4: the piezo EQ's string / position estimate (Engine::Meter::tone*), the latest
        int   toneOpen = -1;
        int   tonePosition = 0;
        float toneIndex = 0.5f;
        bool  toneSpectral = false;
    };

    /** 2.2: what the audio callback costs, for the performance view. Totals since the device
        started (the window takes differences); the peak since the last call. */
    struct Load
    {
        double callbackSec = 0.0;    ///< time spent in the callback
        double engineSec = 0.0;      ///< ...of it in the engine (detection and harmonizer)
        double harmonizerSec = 0.0;  ///< ...of that in the audio harmonizer
        double audioSec = 0.0;       ///< audio time the callbacks covered (their budget)
        float  peak = 0.0f;          ///< the highest callback time / its budget since the last call
        unsigned dropouts = 0;       ///< callbacks over their budget, or one or more missing (a gap)
    };
    Load takeLoad() noexcept;

    AudioHost();
    ~AudioHost() override;

    /** Creates the virtual MIDI port other applications see. Message thread only. */
    bool openMidiPort (const juce::String& name);
    bool hasMidiPort() const noexcept { return midiOut != nullptr; }

    // The VMP worker may still submit during its destructor; keep the monitor alive until it joins.
    vm::tx::Monitor midiTx;
    VmpPort vmpPort { midiTx };
    void setSettings (const vm::Settings& s) noexcept;
    void setBuses (const routing::Matrix& m) noexcept { busCode.store (m.pack()); }
    void setBlackHoleSelected (bool selected) noexcept
    {
        if (selected || wetRequired())
            vmpPort.dry.store (false);
        blackHoleSelected.store (selected);
    }
    bool wetRequired() const noexcept { return blackHoleSelected.load() || blackHoleOpen.load(); }

    /** Sends a controller on the main channel at the next audio block (channel 1
        with MPE). Per slot only the newest value waits: meant for a slow source
        such as the camera (slot 0: its X axis, slot 1: its Y axis), from the
        message thread. */
    static constexpr int kControllerSlots = 2;
    void sendController (int slot, int number, int value) noexcept
    {
        if (slot >= 0 && slot < kControllerSlots)
            pendingController[slot].store (((number & 0x7F) << 8) | (value & 0x7F));
    }

    /** 2.2: drops controller values not yet sent (a camera axis got a new target). */
    void clearControllers() noexcept
    {
        for (auto& slot : pendingController)
            slot.store (-1);
    }

    /** Ends the sounding note and resets the controllers at the next audio block. */
    void requestAllNotesOff() noexcept { panic.store (true); }

    /** Takes a snapshot for the display and resets the input peak (2.1: and the level min/max).
        Destructive: exactly one call per timer tick, handed to everything that shows it
        (critique 2.6). */
    Meters takeMeters() noexcept;

    //==========================================================================
    // 2.1: external chords (ChordInput, one producer: the MIDI thread)

    /** MIDI thread: a message from the chord keyboard. Dropped when the queue is full (the keys
        are then released at the next block). Never blocks. */
    void pushChordMidi (const uint8_t* data, int size) noexcept;
    /** Any thread: every key and the pedal up at the next block; a latched chord stays. */
    void requestChordKeysUp() noexcept   { chordKeysUp.store (true); }
    /** Any thread: "Akkord zuruecksetzen" at the next block. */
    void requestChordReset() noexcept    { chordReset.store (true); }

    //==========================================================================
    // 2.1: the calibration's capture

    /** The rings the calibration reads. Created on the message thread at the first call (about
        4.6 MB) and kept until the host is destroyed, so the audio thread never sees a freed one. */
    struct Capture
    {
        vm::SpscRing<float> audio { 1u << 20 };                   ///< raw input, first channel, before the gain
        vm::SpscRing<vm::calib::BlockStamp> stamps { 1u << 13 };  ///< one per block, pushed after its samples
        vm::SpscRing<vm::Engine::TraceRow> hops { 1u << 14 };     ///< the engine's telemetry, 21 s at 750 hops/s
        std::atomic<uint64_t> lostSamples { 0 };                  ///< could not be pushed
    };
    /** Message thread. */
    Capture& capture();
    /** Message thread: the audio thread starts filling the rings; its stamps carry `generation`. */
    void armCapture (uint32_t generation) noexcept;
    /** Message thread: it stops. */
    void disarmCapture() noexcept;
    /** +1 at every audioDeviceAboutToStart (a take that spans a restart is interrupted). */
    uint32_t deviceGeneration() const noexcept   { return devGeneration.load(); }

    //==========================================================================
    // 2.1: the camera's bow cue

    /** Written by the camera queue (a cam::packCue word), read once per chunk by the audio thread. */
    std::atomic<uint64_t>& bowCueSlot() noexcept   { return bowCue; }

    //==========================================================================
    // 2.2: a one-shot sound on the main output (the calibration's examples)

    /** The longest one-shot in samples (about 5 s at 192 kHz); longer sounds are cut. */
    static constexpr int kOneShotMax = 1 << 20;
    /** Message thread: plays these samples (mono) once over the main output, mixed in after the
        engine, whether the harmonizer is on or not. A sound still playing stops first. The samples
        are copied into a buffer the host keeps (allocated at the first call). */
    void playOneShot (const float* samples, int count);
    /** Message thread: stops the sound; when it returns, the audio thread no longer reads it. */
    void stopOneShot() noexcept;
    /** The sound has not ended yet. */
    bool oneShotPlaying() const noexcept   { return shotData.load() != nullptr; }
    /** 2.2: the running device has an output channel the one-shot can play on. */
    bool hasOutput() const noexcept        { return mRunning.load() && mHasOutput.load(); }

    juce::String lastError() const;

    //==========================================================================
    // 2.3: the diagnosis recording (switch, status, "Diagnose speichern ..."): message thread
    DiagnosisRecorder& diagnosis() noexcept   { return diag; }

    //==========================================================================
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String& errorMessage) override;

private:
    void send (const vm::MidiEventList& list) noexcept;

    std::atomic<uint64_t> busCode { 0 };
    std::atomic<float> mInputRms { 0 };
    routing::BusMixer busMixer;
    std::array<std::vector<float>, 8> busAudio;
    vm::Engine engine;
    vm::MidiEventList events;
    std::vector<float> silence, outLeft, outRight;   // one chunk each
    std::unique_ptr<juce::MidiOutput> midiOut;

    // Settings: written by the window, read by the audio thread. The audio
    // thread only ever tries the lock and otherwise keeps what it has, so it
    // never waits; the window holds it for the length of one copy.
    juce::SpinLock settingsLock;
    vm::Settings sharedSettings;     // guarded by settingsLock
    vm::Settings audioSettings;      // the audio thread's own copy
    std::atomic<bool> blackHoleSelected { false }, blackHoleOpen { false };
    uint32_t sharedVersion = 0;      // 2.3: the diagnosis recording's version of sharedSettings (guarded by settingsLock)
    uint32_t audioVersion = 0;       // 2.3: ... of audioSettings
    std::atomic<bool>  panic { false };
    std::atomic<int>   pendingController[kControllerSlots] { { -1 }, { -1 } };   // number << 8 | value, -1 = none

    // meters: written by the audio thread, read by the window
    std::atomic<float> mLevelDb { -120.0f }, mInputPeak { 0.0f }, mClarity { 0.0f };
    std::atomic<float> mPitch { 0.0f }, mOutputPitch { 0.0f };
    std::atomic<int>   mNote { -1 }, mBlockSize { 0 };
    std::atomic<int>   mTriadCount { 0 }, mFrozenNote { -1 };
    std::atomic<int>   mTriad[vm::scale::kMaxVoices];
    std::atomic<bool>  mVoiced { false }, mActive { false }, mHeld { false }, mRunning { false }, mHasInput { false };
    std::atomic<uint64_t> mHarmonyStepState { 0 };
    std::atomic<float> mArtifactReduction { 0.0f };
    std::atomic<double> mSampleRate { 0.0 };
    std::atomic<unsigned int> mMidiMessages { 0 };

    mutable juce::CriticalSection errorLock;
    juce::String errorText;

    // 2.1
    std::atomic<bool> chordKeysUp { false }, chordReset { false };
    std::unique_ptr<Capture> cap;                  // message thread; kept until the host goes
    std::atomic<uint32_t> devGeneration { 0 };
    std::atomic<uint64_t> bowCue { 0 };
    static_assert (std::atomic<uint64_t>::is_always_lock_free, "the bow cue is read on the audio thread");

    // the chord keyboard: MIDI thread -> audio thread (critique 2.15: one tested ring)
    static constexpr int kChordChunk = 256;
    vm::SpscRing<vm::MidiEvent> chordQueue { 1024 };
    std::atomic<bool> chordOverflow { false };     // a message was dropped: the keys go up at the next block
    vm::MidiEvent chordChunk[kChordChunk];         // audio thread

    // the calibration's capture: arm/disarm on the message thread, filled by the audio thread
    std::atomic<Capture*> capLive { nullptr };     // null while disarmed
    std::atomic<uint32_t> capGeneration { 0 };
    long long capCounter = 0;                      // audio thread: input samples since the device started

    // the camera's bow cue: when a chunk was heard
    double inputLatencySec = 0.0;                  // set in audioDeviceAboutToStart, read by the audio thread

    // 2.2: the one-shot sound: the message thread fills shotBuffer while shotData is null, the
    // audio thread mixes from shotData and clears it at the end (no lock, no allocation there)
    std::unique_ptr<float[]> shotBuffer;           // message thread; kept until the host goes
    std::atomic<const float*> shotData { nullptr };
    std::atomic<int> shotLength { 0 }, shotPos { 0 };
    std::atomic<bool> shotReading { false };       // the audio thread is inside its mix
    std::atomic<bool> mHasOutput { false };        // 2.2: the callback has an output channel
    void mixOneShot (float* left, float* right, int numSamples) noexcept;

    // meters (2.1)
    hostparts::LevelRange levelRange;              // the display's min/max band
    std::atomic<unsigned> mBowStrokes { 0 };
    std::atomic<bool> mHarmonyClip { false };   // 2.2: latched until takeMeters()
    std::atomic<uint32_t> mChord { hostparts::packChord (hostparts::ChordFields()) };
    std::atomic<uint32_t> mChordKeys[4] { { 0 }, { 0 }, { 0 }, { 0 } };

    // 2.2: the timeline's fields (the flags stay set until the window takes them) and the load
    std::atomic<int>   mNote2 { -1 }, mAudioVoiceCount { 0 };
    std::atomic<int>   mToneOpen { -1 }, mTonePosition { 0 };   // 2.4
    std::atomic<float> mToneIndex { 0.5f };
    std::atomic<bool>  mToneSpectral { false };
    std::atomic<float> mPitch2 { 0.0f };
    std::atomic<float> mAudioVoice[vm::scale::kMaxVoices];
    std::atomic<bool>  mJumpBlocked { false }, mGlissHeld { false };
    std::atomic<bool>  mMidiOut { false }, mAudioOut { false };   // 2.3, latched until takeMeters()
    std::atomic<int>   mSilentWhy { 0 };                          // 2.3: vm::Silent, latched until takeMeters()
    std::atomic<uint64_t> mTune { 0 };                            // 2.4: vm::Intonation::pack(), one word: never torn
    std::atomic<uint32_t> mAutoKey { 15u };                      // 2.4: Auto-Scale, packed (AudioHost.cpp)
    std::atomic<double> mCallbackSec { 0.0 }, mEngineSec { 0.0 }, mHarmonizerSec { 0.0 }, mAudioSec { 0.0 };
    std::atomic<float> mLoadPeak { 0.0f };
    std::atomic<unsigned> mDropouts { 0 };
    double lastCallbackStart = -1.0;               // audio thread: the previous callback, -1 after a start
    double callbackTotal = 0.0, engineTotal = 0.0, audioTotal = 0.0;   // audio thread

    // 2.3: the diagnosis recording; diagWriter is its recorder during a callback (null otherwise)
    DiagnosisRecorder diag;
    vm::diag::Recorder* diagWriter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioHost)
};
