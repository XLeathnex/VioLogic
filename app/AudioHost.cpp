#include "AudioHost.h"

#include "CameraBow.h"
#include "OutputRouting.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <thread>

namespace
{
    // Blocks are processed in pieces of this size and the MIDI of each piece is
    // sent before the next one is analysed: a note found at the start of a large
    // block does not wait for the rest of it. It also bounds the event list, so
    // it never has to grow on the audio thread.
    constexpr int kChunk = 256;
    constexpr size_t kEventCapacity = 4096;
}

AudioHost::AudioHost()
{
    events.reserve (kEventCapacity);
    silence.assign ((size_t) kChunk, 0.0f);
    outLeft.assign ((size_t) kChunk, 0.0f);
    for (auto& channel : busAudio) channel.resize (kChunk);
    outRight.assign ((size_t) kChunk, 0.0f);
    for (auto& note : mTriad)
        note.store (-1);
    for (auto& voice : mAudioVoice)   // 2.2
        voice.store (0.0f);

    // 2.3: switching the diagnosis recording on gives the settings in force a version
    diag.onVersion = [this] (uint32_t version)
    {
        const juce::SpinLock::ScopedLockType lock (settingsLock);
        sharedVersion = version;
    };
}

AudioHost::~AudioHost() = default;

bool AudioHost::openMidiPort (const juce::String& name)
{
    // A virtual source: MainStage, Logic and others list it like a keyboard.
    midiOut = juce::MidiOutput::createNewDevice (name);

    // One harmless message now, while no audio is running: the port sets up
    // its internal buffers here instead of on the audio thread later.
    if (midiOut != nullptr)
        midiOut->sendMessageNow (juce::MidiMessage::pitchWheel (1, 8192));

    if (midiOut != nullptr)
        diag.setMidiPortName (name);   // 2.3
    return midiOut != nullptr;
}

void AudioHost::setSettings (const vm::Settings& s) noexcept
{
    const uint32_t version = diag.noteSettings (s);   // 2.3: outside the lock (it compares text)
    const juce::SpinLock::ScopedLockType lock (settingsLock);
    sharedSettings = s;
    sharedVersion = version;   // 2.3
}

AudioHost::Meters AudioHost::takeMeters() noexcept
{
    Meters m;
    m.levelDb = mLevelDb.load();
    m.inputRms = mInputRms.load();
    m.inputPeak = mInputPeak.exchange (0.0f);
    m.clarity = mClarity.load();
    m.pitch = mPitch.load();
    m.outputPitch = mOutputPitch.load();
    m.note = mNote.load();
    m.voiced = mVoiced.load();
    m.active = mActive.load();
    m.held = mHeld.load();
    m.triadCount = juce::jlimit (0, vm::scale::kMaxVoices, mTriadCount.load());
    for (int i = 0; i < vm::scale::kMaxVoices; ++i)
        m.triad[i] = i < m.triadCount ? mTriad[i].load() : -1;
    m.frozenNote = mFrozenNote.load();
    m.running = mRunning.load();
    m.hasInput = mHasInput.load();
    m.hasOutput = mHasOutput.load();   // 2.2
    m.sampleRate = mSampleRate.load();
    m.blockSize = mBlockSize.load();
    m.midiMessages = mMidiMessages.load();

    // 2.1
    levelRange.take (m.levelDb, m.levelMinDb, m.levelMaxDb);
    m.bowStrokes = mBowStrokes.load();
    const hostparts::ChordFields chord = hostparts::unpackChord (mChord.load());
    m.chordRoot = chord.root;
    m.chordQuality = chord.quality;
    m.chordBass = chord.bass;
    m.chordScaleRoot = chord.scaleRoot;
    m.chordScaleType = chord.scaleType;
    m.keyTonic = chord.keyTonic;
    m.chordActive = chord.active;
    for (int i = 0; i < 4; ++i)
        m.chordKeys[i] = mChordKeys[i].load();

    // 2.2
    m.harmonyStepState = mHarmonyStepState.load();
    m.soloStepState = mSoloStepState.load();
    m.artifactReduction = mArtifactReduction.load();
    m.jumpBlocked = mJumpBlocked.exchange (false);
    m.glissHeld = mGlissHeld.exchange (false);
    m.midiOut = mMidiOut.exchange (false);   // 2.3
    m.audioOut = mAudioOut.exchange (false);
    m.silentWhy = (vm::Silent) mSilentWhy.exchange (0);
    m.tune = mTune.load();   // 2.4
    m.audioVoiceCount = juce::jlimit (0, vm::scale::kMaxVoices, mAudioVoiceCount.load());
    for (int i = 0; i < m.audioVoiceCount; ++i)
        m.audioVoice[i] = mAudioVoice[i].load();
    m.harmonyClip = mHarmonyClip.exchange (false);   // 2.2: the clip lamp
    {
        // 2.4: Auto-Scale, root (4 bits, 15 = none) | mode << 4 | confidence in % << 8 | locked << 16
        const uint32_t k = mAutoKey.load();
        m.autoRoot = (k & 15u) < 12u ? (int) (k & 15u) : -1;
        m.autoMode = (int) ((k >> 4) & 15u);
        m.autoConfidence = (float) ((k >> 8) & 127u) * 0.01f;
        m.autoLocked = ((k >> 16) & 1u) != 0;
    }
    m.toneOpen = mToneOpen.load();                   // 2.4: the piezo EQ's string / position
    m.tonePosition = mTonePosition.load();
    m.toneIndex = mToneIndex.load();
    m.toneSpectral = mToneSpectral.load();
    return m;
}

AudioHost::Load AudioHost::takeLoad() noexcept
{
    Load l;
    l.callbackSec = mCallbackSec.load();
    l.engineSec = mEngineSec.load();
    l.harmonizerSec = mHarmonizerSec.load();
    l.audioSec = mAudioSec.load();
    l.peak = mLoadPeak.exchange (0.0f);
    l.dropouts = mDropouts.load();
    return l;
}

//==============================================================================
void AudioHost::pushChordMidi (const uint8_t* data, int size) noexcept
{
    vm::MidiEvent e;
    if (! hostparts::chordEvent (data, size, e))
        return;
    if (! chordQueue.push (&e, 1))
        chordOverflow.store (true);
}

AudioHost::Capture& AudioHost::capture()
{
    if (cap == nullptr)
        cap = std::make_unique<Capture>();
    return *cap;
}

void AudioHost::armCapture (uint32_t generation) noexcept
{
    if (cap == nullptr)
    {
        try
        {
            cap = std::make_unique<Capture>();
        }
        catch (const std::bad_alloc&)
        {
            return;   // no memory for the rings: nothing is captured
        }
    }
    capGeneration.store (generation, std::memory_order_release);
    capLive.store (cap.get(), std::memory_order_release);
}

void AudioHost::disarmCapture() noexcept
{
    capLive.store (nullptr, std::memory_order_release);
}

juce::String AudioHost::lastError() const
{
    const juce::ScopedLock lock (errorLock);
    return errorText;
}

//==============================================================================
void AudioHost::send (const vm::MidiEventList& list) noexcept
{
    if (list.empty())
        return;

    if (diagWriter != nullptr)   // 2.3: the diagnosis recording, at the samples the engine gave them
        diagWriter->sent (list.data(), list.size());

    if (midiOut != nullptr)
        for (const vm::MidiEvent& e : list)
            midiTx.submitShort (vm::tx::Port::standard, e.bytes, e.size, [&]
            {
                midiOut->sendMessageNow (e.size == 2 ? juce::MidiMessage ((int) e.bytes[0], (int) e.bytes[1])
                                                     : juce::MidiMessage ((int) e.bytes[0], (int) e.bytes[1], (int) e.bytes[2]));
            });

    mMidiMessages.fetch_add ((unsigned int) list.size());
}

void AudioHost::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                  float* const* outputChannelData, int numOutputChannels,
                                                  int numSamples, const juce::AudioIODeviceCallbackContext& context)
{
    const juce::ScopedNoDenormals noDenormals;
    const double callbackSec = juce::Time::getMillisecondCounterHiRes() * 0.001;   // the camera's clock too
    double engineSec = 0.0;   // 2.2: the time in engine.process() in this callback

    // Silence first. Sound only goes out while the audio harmonizer is on (below).
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    float* firstOut = nullptr;
    float* secondOut = nullptr;
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] == nullptr)
            continue;
        if (firstOut == nullptr)        firstOut = outputChannelData[ch];
        else if (secondOut == nullptr)  secondOut = outputChannelData[ch];
    }

    // The first active input channel carries the violin.
    const float* input = nullptr;
    for (int ch = 0; ch < numInputChannels && input == nullptr; ++ch)
        input = inputChannelData[ch];

    mHasInput.store (input != nullptr);
    {
        const juce::SpinLock::ScopedTryLockType lock (settingsLock);
        if (lock.isLocked())
        {
            audioSettings = sharedSettings;
            audioVersion = sharedVersion;   // 2.3
        }
    }
    // Protect both dry paths even if a stale UI update arrived during
    // a restart. Leave the user's other outputs and preset untouched.
    const auto buses = routing::Matrix::unpack (busCode.load());
    const bool wetOnly = wetRequired();
    std::optional<vm::Settings> wetSettings;
    if (wetOnly && ! buses.enabled && audioSettings.rendersAudio() && ! audioSettings.dryKill)
    {
        wetSettings.emplace (audioSettings);
        wetSettings->dryKill = true;
    }
    const vm::Settings& settings = wetSettings ? *wetSettings : audioSettings;

    // 2.3: the diagnosis recording (null while it is off): every chunk's input and output, every
    // hop's meter (the engine's tap) and every MIDI message sent (send()), on one sample count
    diagWriter = diag.enter();
    engine.setHopTap (diagWriter);
    const int64_t diagStart = diagWriter != nullptr ? diagWriter->recorded() : 0;
    if (diagWriter != nullptr)
    {
        diagWriter->setSettingsVersion (audioVersion);
        if (const int started = diag.takeStart(); started >= 0)
            diagWriter->mark (vm::diag::Event::deviceStart, (uint32_t) started);
    }

    // 2.1, the chord keyboard: flags first, then what came in since the last block, applied now.
    // A dropped message (the queue was full: no blocks came for a long time) releases every key,
    // and what waits in the queue is from before the drop and incomplete, so it goes too.
    const bool overflow = chordOverflow.exchange (false);
    if (overflow)
        chordQueue.discard (chordQueue.available());
    if (chordKeysUp.exchange (false) || overflow)
        engine.chordKeysUp();
    if (chordReset.exchange (false))
        engine.chordReset();
    for (size_t n = chordQueue.pop (chordChunk, (size_t) kChordChunk); n > 0;
         n = chordQueue.pop (chordChunk, (size_t) kChordChunk))
        engine.chordInput (chordChunk, (int) n);

    // 2.1, the calibration's telemetry: one TraceRow per hop while it captures.
    Capture* const live = capLive.load (std::memory_order_acquire);
    engine.setTelemetry (live != nullptr ? &live->hops : nullptr);

    if (panic.exchange (false))
    {
        vmpPort.reset();
        events.clear();
        engine.shutdown (events);

        vm::Engine::appendAllNotesOff (settings, 0, events);
        send (events);
    }

    // Controllers from a slow source (the camera's two axes).
    events.clear();
    // 2.2: while the main voice's MIDI is closed (MIDI-Hauptstimme or Erkennung off) the newest value
    // waits in its slot and goes out in the first block with the gate open, so the receiver never
    // keeps a stale controller after the switch comes back on
    for (auto& slot : pendingController)
    {
        if (! (settings.enabled && settings.midiMain))
            continue;
        if (const int packed = slot.exchange (-1); packed >= 0)
        {
            vm::MidiEvent e;
            e.size = 3;
            e.bytes[0] = (uint8_t) (0xB0 | (settings.mpe ? 0 : juce::jlimit (1, 16, settings.midiChannel) - 1));
            e.bytes[1] = (uint8_t) ((packed >> 8) & 0x7F);
            e.bytes[2] = (uint8_t) (packed & 0x7F);
            events.push_back (e);
        }
    }
    send (events);
    if (! events.empty()) vmpPort.capture (engine, settings, events, 0.0);

    const bool sound = settings.rendersAudio() && firstOut != nullptr;

    // 2.1, the camera's bow cue: the window it announced, compared with when each chunk was heard.
    const uint64_t cue = bowCue.load (std::memory_order_acquire);
    const double rate = mSampleRate.load (std::memory_order_relaxed);

    double energy = 0;
    float peak = 0.0f;
    for (int offset = 0; offset < numSamples; offset += kChunk)
    {
        const int n = std::min (kChunk, numSamples - offset);
        const float* block = input != nullptr ? input + offset : silence.data();

        const double heard = hostparts::heardSec (callbackSec, inputLatencySec, numSamples, offset, n, rate);
        engine.setBowCue (settings.bowAssist && cam::cueContains (cue, heard));

        if (input != nullptr)
        {
            for (int i = 0; i < n; ++i) energy += (double) block[i] * block[i];
            const auto range = juce::FloatVectorOperations::findMinAndMax (block, n);
            peak = std::max (peak, std::max (std::abs (range.getStart()), std::abs (range.getEnd())));
        }

        if (diagWriter != nullptr)   // 2.3
            diagWriter->beginChunk (block, n);

        events.clear();
        const double engineStart = juce::Time::getMillisecondCounterHiRes();   // 2.2
        if (sound && buses.enabled)
        {
            vm::AudioBuses taps {};
            const float* src[8];
            for (size_t j = 0; j < busAudio.size(); ++j)
            {
                float* data = busAudio[j].data();
                std::fill_n (data, n, 0.0f);
                src[j] = data;
                (j % 2 == 0 ? taps.left : taps.right)[j / 2] = data;
            }
            engine.process (block, n, settings, events, outLeft.data(), outRight.data(), &taps);
            busMixer.mix (buses, src, outputChannelData, numOutputChannels, offset, n);
        }
        else if (sound)
        {
            engine.process (block, n, settings, events, outLeft.data(), outRight.data());

            if (secondOut != nullptr)
            {
                juce::FloatVectorOperations::copy (firstOut + offset, outLeft.data(), n);
                juce::FloatVectorOperations::copy (secondOut + offset, outRight.data(), n);
            }
            else
            {
                // one output channel: both sides, at the level a centred sound would have
                juce::FloatVectorOperations::copyWithMultiply (firstOut + offset, outLeft.data(), 0.5f, n);
                juce::FloatVectorOperations::addWithMultiply (firstOut + offset, outRight.data(), 0.5f, n);
            }
        }
        else
        {
            engine.process (block, n, settings, events);
            // The VMP monitor bypasses the engine's solo bus. Respect the
            // same phase guard even while the audio chord bus is muted.
            if (! buses.enabled && ! wetOnly && ! settings.audioSoloBlocked() && vmpPort.dry.load()
                && settings.enabled && firstOut != nullptr && input != nullptr && live == nullptr)
                for (int i = 0; i < n; ++i)
                {
                    const float x = std::isfinite (block[i]) ? std::clamp (block[i], -1.0f, 1.0f) : 0.0f;
                    firstOut[offset + i] = x;
                    if (secondOut != nullptr) secondOut[offset + i] = x;
                }
        }
        engineSec += (juce::Time::getMillisecondCounterHiRes() - engineStart) * 0.001;   // 2.2
        send (events);
        vmpPort.capture (engine, settings, events, n / rate);
        if (diagWriter != nullptr)   // 2.3: what the harmonizer played (silence while it is off)
            diagWriter->endChunk (sound ? outLeft.data() : nullptr, sound ? outRight.data() : nullptr);
        levelRange.note (engine.meter().levelDb);
    }

    // 2.1, the calibration's capture: this block's raw input (first channel, before the gain),
    // then its stamp, which the capture thread reads first.
    if (live != nullptr && input != nullptr)
    {
        if (live->audio.freeSpace() >= (size_t) numSamples && live->stamps.freeSpace() >= 1)
        {
            live->audio.push (input, (size_t) numSamples);
            vm::calib::BlockStamp stamp;
            stamp.firstSample = capCounter;
            stamp.frames = numSamples;
            stamp.hopsAfter = engine.hops();
            stamp.hostTimeNs = context.hostTimeNs != nullptr ? *context.hostTimeNs : 0;
            stamp.generation = capGeneration.load (std::memory_order_acquire);
            live->stamps.push (&stamp, 1);
        }
        else
        {
            live->lostSamples.fetch_add ((uint64_t) numSamples, std::memory_order_relaxed);
        }
    }
    capCounter += numSamples;

    // Opening all hardware channels for the matrix must not send examples to an unused pair.
    const auto example = buses.enabled ? busMixer.exampleOutputs (buses, outputChannelData, numOutputChannels)
                                       : std::array<float*, 2> { firstOut, secondOut };
    mixOneShot (example[0], example[1], numSamples);
    mHasOutput.store (example[0] != nullptr);

    mInputRms.store (std::isfinite (energy) && numSamples > 0 ? (float) std::sqrt (energy / numSamples) : 0);
    if (peak > mInputPeak.load())
        mInputPeak.store (peak);

    const vm::Engine::Meter& meter = engine.meter();
    mLevelDb.store (meter.levelDb);
    mClarity.store (meter.clarity);
    mPitch.store (meter.pitch);
    mOutputPitch.store (meter.outputPitch);
    mNote.store (meter.note);
    mVoiced.store (meter.voiced);
    mActive.store (meter.active);
    mHeld.store (meter.held);
    for (int i = 0; i < vm::scale::kMaxVoices; ++i)
        mTriad[i].store (meter.triad[i]);
    mTriadCount.store (meter.triadCount);
    mSoloStepState.store (((uint64_t) meter.soloStep << 1) | ((meter.frozenNote >= 0 || meter.soloPending) ? 1u : 0u));
    mHarmonyStepState.store (((uint64_t) meter.harmonyStep << 1) | ((meter.harmonyFrozen || meter.harmonyPending) ? 1u : 0u));
    mArtifactReduction.store (meter.artifactReduction);
    mFrozenNote.store (meter.frozenNote);

    // 2.1
    mBowStrokes.store (meter.bowStrokes);
    hostparts::ChordFields chord;
    chord.root = meter.chordRoot;
    chord.quality = meter.chordQuality;
    chord.bass = meter.chordBass;
    chord.scaleRoot = meter.chordScaleRoot;
    chord.scaleType = meter.chordScaleType;
    chord.keyTonic = meter.keyTonic;
    chord.active = meter.chordActive;
    mChord.store (hostparts::packChord (chord));
    for (int i = 0; i < 4; ++i)
        mChordKeys[i].store (meter.chordKeys[i]);

    // 2.2: the timeline's fields; the two flags stay set until takeMeters()
    if (meter.jumpBlocked)
        mJumpBlocked.store (true);
    if (meter.glissHeld)
        mGlissHeld.store (true);
    if (meter.midiOut)   // 2.3: the timeline's layers, latched until takeMeters()
        mMidiOut.store (true);
    if (meter.audioOut)
        mAudioOut.store (true);
    if (meter.silentWhy != vm::Silent::none)
        mSilentWhy.store ((int) meter.silentWhy);
    mTune.store (meter.tune);   // 2.4
    const int voices = juce::jlimit (0, vm::scale::kMaxVoices, meter.audioVoiceCount);
    for (int i = 0; i < voices; ++i)
        mAudioVoice[i].store (meter.audioVoice[i]);
    mAudioVoiceCount.store (voices);
    if (meter.harmonyClip)   // 2.2: the clip lamp, latched until takeMeters()
        mHarmonyClip.store (true);
    mAutoKey.store ((meter.autoRoot >= 0 && meter.autoRoot < 12 ? (uint32_t) meter.autoRoot : 15u)   // 2.4: Auto-Scale
                    | ((uint32_t) juce::jlimit (0, 15, meter.autoMode) << 4)
                    | ((uint32_t) juce::jlimit (0, 100, juce::roundToInt (meter.autoConfidence * 100.0f)) << 8)
                    | ((meter.autoLocked ? 1u : 0u) << 16));
    mToneOpen.store (meter.toneOpen);   // 2.4
    mTonePosition.store (meter.tonePosition);
    mToneIndex.store (meter.toneIndex);
    mToneSpectral.store (meter.toneSpectral);

    // 2.2: the load. A callback longer than the audio it carries, or one that comes so late that
    // at least one is missing, is a dropout (not in the first half second, while the device settles).
    if (rate > 0.0 && numSamples > 0)
    {
        const double budget = (double) numSamples / rate;
        const double spent = juce::Time::getMillisecondCounterHiRes() * 0.001 - callbackSec;
        const bool late = lastCallbackStart >= 0.0 && callbackSec - lastCallbackStart > 1.9 * budget + 0.0015;
        if ((spent > budget || late) && audioTotal > 0.5)
        {
            mDropouts.fetch_add (1);
            if (diagWriter != nullptr)   // 2.3: on the timecode, at this callback's first sample
                diagWriter->mark (vm::diag::Event::dropout, late ? 1u : 2u, diagStart);
        }
        lastCallbackStart = callbackSec;

        callbackTotal += spent;
        engineTotal += engineSec;
        audioTotal += budget;
        mCallbackSec.store (callbackTotal);
        mEngineSec.store (engineTotal);
        mHarmonizerSec.store (engine.harmonizerSeconds());
        mAudioSec.store (audioTotal);
        const float load = (float) (spent / budget);
        if (load > mLoadPeak.load())
            mLoadPeak.store (load);
    }

    // 2.3: the recorder may be freed once the callback has left it
    engine.setHopTap (nullptr);
    diagWriter = nullptr;
    diag.leave();
}

//==============================================================================
// 2.2: the one-shot sound

void AudioHost::playOneShot (const float* samples, int count)
{
    stopOneShot();
    if (samples == nullptr || count <= 0)
        return;
    if (shotBuffer == nullptr)
        shotBuffer = std::make_unique<float[]> ((size_t) kOneShotMax);
    const int n = std::min (count, kOneShotMax);
    std::copy (samples, samples + n, shotBuffer.get());
    shotLength.store (n);
    shotPos.store (0);
    shotData.store (shotBuffer.get());
}

void AudioHost::stopOneShot() noexcept
{
    shotData.store (nullptr);
    // the audio thread may still be inside its mix with the old pointer: wait for that block
    while (shotReading.load())
        std::this_thread::yield();
}

void AudioHost::mixOneShot (float* left, float* right, int numSamples) noexcept
{
    shotReading.store (true);
    if (const float* data = shotData.load())
    {
        if (! left)
        {
            // A disconnected example must not resume later on a new assignment.
            shotData.compare_exchange_strong (data, nullptr);
            shotReading.store (false);
            return;
        }
        const int pos = shotPos.load (std::memory_order_relaxed);
        const int n = std::max (0, std::min (numSamples, shotLength.load (std::memory_order_relaxed) - pos));
        if (right != nullptr)
        {
            juce::FloatVectorOperations::add (left, data + pos, n);
            juce::FloatVectorOperations::add (right, data + pos, n);
        }
        else
            juce::FloatVectorOperations::add (left, data + pos, n);
        shotPos.store (pos + n, std::memory_order_relaxed);
        if (pos + n >= shotLength.load (std::memory_order_relaxed))
            shotData.compare_exchange_strong (data, nullptr);
    }
    shotReading.store (false);
}

void AudioHost::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    // CoreAudio names a split duplex device after its output. Its callback
    // can start before the message thread sees an automatic device change.
    blackHoleOpen.store (device != nullptr && ! device->getActiveOutputChannels().isZero()
                         && routing::blackHole (device->getName().toStdString()));
    if (wetRequired())
        vmpPort.dry.store (false);
    const double sampleRate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
    const auto activeMask = device != nullptr ? device->getActiveOutputChannels().getBitRangeAsInt (0, 16) : 0xffff;
    busMixer.prepare (sampleRate, (uint32_t) activeMask);
    engine.prepare (sampleRate);
    // Room for the worst case of one chunk at this rate, so the list never grows on the audio thread.
    events.clear();
    events.reserve (std::max (kEventCapacity, (size_t) engine.maxEventsFor (kChunk) + 64));

    // 2.1: a take of the calibration that spans this restart is interrupted; the camera's
    // bow cue needs to know how late the input arrives.
    devGeneration.fetch_add (1);
    capCounter = 0;
    inputLatencySec = device != nullptr && sampleRate > 0.0
                        ? std::max (0.0, (double) device->getInputLatencyInSamples() / sampleRate)
                        : 0.0;

    mSampleRate.store (sampleRate);
    mBlockSize.store (device != nullptr ? device->getCurrentBufferSizeSamples() : 0);

    // 2.3: the diagnosis recording goes on at the same rate (the start is marked), else starts anew
    {
        juce::String inputName;
        if (device != nullptr)
        {
            const auto names = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();
            for (int ch = 0; ch < names.size() && inputName.isEmpty(); ++ch)
                if (active[ch])
                    inputName = names[ch];
        }
        diag.deviceStarting (sampleRate, engine.hopSize() * engine.decimation(),
                             device != nullptr ? device->getCurrentBufferSizeSamples() : 0,
                             device != nullptr ? device->getName() + (inputName.isNotEmpty() ? " / " + inputName : juce::String()) : juce::String(),
                             device != nullptr ? device->getName() : juce::String());
    }

    // 2.2: the load counts from here (engine.prepare() started the harmonizer's time at 0)
    lastCallbackStart = -1.0;
    callbackTotal = engineTotal = audioTotal = 0.0;
    mCallbackSec.store (0.0);
    mEngineSec.store (0.0);
    mHarmonizerSec.store (0.0);
    mAudioSec.store (0.0);
    mDropouts.store (0);
    mRunning.store (true);

    const juce::ScopedLock lock (errorLock);
    errorText.clear();
}

void AudioHost::audioDeviceStopped()
{
    blackHoleOpen.store (false);
    vmpPort.reset();
    // No more audio blocks arrive, so this is the only thread using the port now.
    events.clear();
    engine.shutdown (events);
    send (events);

    mRunning.store (false);
    mHasOutput.store (false);   // 2.2
    mActive.store (false);
    mHeld.store (false);
    mTriadCount.store (0);
    mArtifactReduction.store (0.0f);
    mHarmonyStepState.store (0);
    mSoloStepState.store (0);
    mFrozenNote.store (-1);
    mVoiced.store (false);
    mNote.store (-1);
    mLevelDb.store (-120.0f);
    mTune.store (0);   // 2.4: no frozen intonation reading
}

void AudioHost::audioDeviceError (const juce::String& errorMessage)
{
    const juce::ScopedLock lock (errorLock);
    errorText = errorMessage;
}
