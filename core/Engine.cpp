#include "Engine.h"
#include "HarmonizerMix.h"
#include "Calibration.h"   // 2.2: calib::Instrument, the open strings

#include <algorithm>
#include <chrono>
#include <cmath>
#include <type_traits>

namespace vm
{

namespace
{
    constexpr double kLowpassHz = 5000.0;        // bow hiss above this carries no pitch
    constexpr double kLevelWindowSec = 0.005;
    constexpr float  kRangeMarginSemis = 1.2f;   // search a little beyond the note range
    constexpr float  kIdleSkipDb = 18.0f;        // this far below the gate nothing can start
    constexpr float  kMpeBendRange = 48.0f;      // what MPE instruments expect on the member channels
    constexpr int    kDropFromNote = 69;         // drop voicing: from A4 up, the A and E string

    // 2.2: the audio voices' targets (Engine::updateHarmonizerFrame)
    constexpr float  kStepSemis = 0.3f;          // the tracked pitch moving this far in one hop: a step to a new note (as GlissDetector)
    constexpr float  kSlideSemis = 0.5f;         // a slide: this far from the last stable note ...
    constexpr double kSlideMs = 60.0;            // ... after moving continuously for at least this long
    constexpr float  kPlateauBand = 0.15f;       // a stable note: the pitch centre stays this close ...
    constexpr double kPlateauMs = 50.0;          // ... for this long
    constexpr double kSlideFastMs = 10.0, kSlideCentreMs = 60.0;   // pitch smoothing of the slide detector
    constexpr double kRestCentreMs = 200.0;      // the centre of a resting note (vibrato reference while locked)
    constexpr double kLockBendMs = 80.0;         // glissando lock: the voices settle on their notes over about this
    constexpr float  kVibratoSemis = 0.6f;       // glissando lock: the coupled vibrato moves the voices at most this far,
    constexpr double kVibratoRampMs = 60.0;      // ... and comes and goes over this (a rest found, a slide again)
    constexpr double kModeFadeMs = 20.0;         // double-string mode switched mid-note: crossfade of the two processors
    // 2.3: Tonhöhen-Glättung (Settings::harmonyPitchSmoothing)
    constexpr double kPitchSmoothMaxMs = 150.0;  // the time constant at 100 %
    constexpr float  kPitchSmoothResetSemis = 1.0f;   // a larger move of the correction is a new note, taken at once


    inline double noteToHz (double note, double a4) noexcept
    {
        return a4 * std::pow (2.0, (note - 69.0) / 12.0);
    }

    inline float hzToNote (double hz, double a4) noexcept
    {
        return (float) (69.0 + 12.0 * std::log2 (hz / a4));
    }

    /** Exactly `a != b`, written so that it does not read as an accidental float comparison. */
    inline bool differs (float a, float b) noexcept { return ! (a <= b && a >= b); }
}

// The calibration's telemetry ring copies rows as plain memory.
static_assert (std::is_trivially_copyable_v<Engine::TraceRow>);

void Engine::chordInput (const MidiEvent* events, int count) noexcept
{
    for (int i = 0; i < count; ++i)
        chords.midi (events[i]);
}

void Engine::prepare (double sampleRate)
{
    fsIn = sampleRate > 1000.0 ? sampleRate : 48000.0;

    // Work at 44.1/48 kHz. Higher rates only add cost, not pitch information.
    decim = std::max (1, (int) std::lround (fsIn / 48000.0));
    fs = fsIn / (double) decim;
    decimPhase = 0;

    // About 1.4 ms between analyses.
    hop = std::max (16, (int) std::lround (fs / 750.0));
    hopBuffer.assign ((size_t) hop, 0.0f);
    hopFill = 0;
    hopCount = 0;

    // Fourth-order Butterworth low-pass, also the anti-alias filter when decimating.
    const double cutoff = std::min (kLowpassHz, 0.4 * fs);
    preFilter.prepare (fsIn);
    lowpassA.setLowpass (fsIn, cutoff, 0.54119610);
    lowpassB.setLowpass (fsIn, cutoff, 1.30656296);
    lowpassA.reset();
    lowpassB.reset();
    highpass.reset();

    const float absMinHz = (float) noteToHz ((double) kAbsLowestNote - kRangeMarginSemis, kMinA4Hz);
    const float absMaxHz = (float) noteToHz ((double) kAbsHighestNote + kRangeMarginSemis, kMaxA4Hz);
    detector.prepare (fs, absMinHz, absMaxHz, hop);   // 2.2: one cached correlation block per hop
    bleed.prepare (fs, hop, absMinHz, absMaxHz);      // 2.3
    tracker.prepare (fs / (double) hop);
    stage.prepare (fs / (double) hop);
    chords.prepare (fs / (double) hop);   // timing only: the chord and its key stay
    tuner.prepare (fs / (double) hop);    // 2.4
    autoKey.prepare (fs / (double) hop);  // 2.4: the key found stays
    autoKey.forgetNote();
    lastRevoices = stage.revoiceCount();
    harmonizer.prepare (fsIn);
    harmonizerSec = 0.0;   // 2.2
    harmonizerOn = false;
    frame = Harmonizer::Frame();
    frameFrozen = false;
    lastRoot = -1;
    liveHops = 0;
    toneHops = 0;   // 2.3
    takePending = false;
    stageWasFrozen = false;
    heldMute = false;
    toneNote = -1;
    // 2.2 beta: allocated here, run only in double-string mode
    doubles.prepare (fs);
    doubleSettleHops = (long long) std::ceil (0.2 * fs / hop);   // the analysis window and a little
    octaves.prepare (fsIn);
    octaveOn = false;
    audioAnchorReset();   // 2.2
    toneEst.prepare (fsIn);   // 2.4: string / position estimate and the piezo EQ
    piezo.prepare (fsIn);
    eqBuffer.assign (512, 0.0f);
    gatedBuffer.assign (eqBuffer.size(), 0.0f);
    soloL.assign (eqBuffer.size(), 0.0f);
    soloR.assign (eqBuffer.size(), 0.0f);
    harmL.assign (eqBuffer.size(), 0.0f);
    harmR.assign (eqBuffer.size(), 0.0f);
    rack.prepare (fsIn);
    soloCut.reset();
    firstMix = true;
    splitOutput = false;
    artifact.prepare (fsIn);
    artifactOn = false;
    fadeL.assign (512, 0.0f);   // 2.2: the double-string mode crossfade
    fadeR.assign (512, 0.0f);
    modeFadePos = modeFadeLen = 0;
    midiOutputsReset();   // 2.2
    mpeOutput.prepare (fs);
    midiEffects.reset();
    mpeActive = false;
    lastSettings = Settings();
    logicalEvents.reserve (kMaxOutputEventsPerHop + DoubleString::kMaxEventsPerHop + 256);
    fxEvents.reserve (kMaxOutputEventsPerHop + DoubleString::kMaxEventsPerHop + 256);
    hopEvents.clear();
    hopEvents.reserve (64);
    wasEnabled = true;

    configured = false;
    currentMeter = Meter();
}

void Engine::reset()
{
    lowpassA.reset();
    lowpassB.reset();
    highpass.reset();
    detector.reset();
    bleed.reset();   // 2.3
    tracker.reset();
    stage.reset();
    mpeOutput.reset();
    midiEffects.reset();
    mpeActive = false;
    midiOutputsReset();
    lastSettings = Settings();
    lastRevoices = stage.revoiceCount();
    doubles.reset();   // 2.2
    tuner.reset();     // 2.4
    autoKey.forgetNote();   // 2.4: the key found stays
    toneEst.reset();   // 2.4
    piezo.reset();
    artifact.reset();
    rack.reset();
    soloCut.reset();
    firstMix = true;
    hopFill = 0;
    decimPhase = 0;
    currentMeter = Meter();
}

int Engine::maxEventsFor (int numSamples) const noexcept
{
    const int hops = numSamples / std::max (1, hop * decim) + 2;
    // R12: include fan-out, output switches (up to 16 x 5 controllers and
    // the sounding notes including particles) and the old route's final offs.
    return MpeOutput::maxEventsFor (hops * (kMaxOutputEventsPerHop + DoubleString::kMaxEventsPerHop) + 256);
}

void Engine::configure (const Settings& s)
{
    const int lowest  = std::min (std::max (s.lowestNote, kAbsLowestNote), kAbsHighestNote - 12);
    const int highest = std::min (std::max (s.highestNote, lowest + 12), kAbsHighestNote);
    const float a4    = std::min (std::max (s.a4Hz, kMinA4Hz), kMaxA4Hz);

    if (! configured || differs (s.inputGainDb, cfgGainDb))
    {
        cfgGainDb = s.inputGainDb;
        gain = std::pow (10.0, (double) std::min (std::max (s.inputGainDb, -60.0f), 60.0f) / 20.0);
    }

    if (configured && lowest == cfgLowest && highest == cfgHighest && ! differs (a4, cfgA4) && s.response == cfgResponse)
        return;

    cfgLowest = lowest;
    cfgHighest = highest;
    cfgA4 = a4;
    cfgResponse = s.response;
    configured = true;

    detector.setRange ((float) noteToHz ((double) lowest - kRangeMarginSemis, a4),
                       (float) noteToHz ((double) highest + kRangeMarginSemis, a4));

    // 2.2: the open strings the lowest note implies (in fifths, E on top), for the
    // detector's check against a neighbouring string sounding along
    {
        const calib::Instrument instrument = calib::Instrument::fromLowestNote (lowest);
        float openHz[calib::kMaxStrings] = {};
        for (int i = 0; i < instrument.strings; ++i)
            openHz[i] = (float) noteToHz ((double) instrument.open[i], a4);
        detector.setOpenStrings (openHz, instrument.strings);
    }

    switch (s.response)
    {
        case Response::Fast:   detector.setWindow (0.80f, 2.5f); break;
        case Response::Normal: detector.setWindow (1.00f, 3.0f); break;
        case Response::Safe:
        case Response::Certain: detector.setWindow (1.25f, 4.0f); break;   // 2.3
    }

    // Rumble, bow handling and the strings below the range are kept out.
    highpass.setHighpass (fs, 0.6 * noteToHz ((double) lowest, a4), 0.70710678);
    bleed.configure (detector, lowest, a4, highest);   // 2.3: the same search, the instrument's open strings (2.4: and range)
}

Settings Engine::effective (const Settings& s) noexcept
{
    Settings e = s;
    if (e.mpe)
        e.bendRangeSemis = kMpeBendRange;
    if (e.lowerZone())
        e.triadChannel = 1; // logical only: R6 never allocates channel 1 to a melody
    // 2.2 beta: double-string mode plays only octave voices, without the jump guard
    if (e.doubleString)
        e = DoubleString::restrict (e);
    if (! e.slot1Enabled)
        e.slot1AS = e.slot1AH = false;
    if (e.rendersAudio())
        e.dryKill = ! e.soloEnabled();   // the 2.7 solo send is still return only
    return e;
}

void Engine::process (const float* input, int numSamples, const Settings& userSettings, MidiEventList& out,
                      float* left, float* right, AudioBuses* buses)
{
    const Settings settings = effective (userSettings);
    const bool lower = settings.lowerZone();
    if (lower != lastSettings.lowerZone())
    {
        // A frozen note or particle may still own a channel in the previous
        // routing. End it there before assigning any new members.
        if (configured)
            shutdown (out);
        stage.reset();
        midiOutputsReset();
    }
    if (lower && ! mpeActive && settings.enabled)
    {
        mpeOutput.start (out);
        mpeActive = true;
    }
    autoChosen = userSettings.harmonySource == HarmonySource::AutoScale;   // 2.4: double-string mode keeps the key found
    configure (settings);
    if (settings.bleedSuppression)
        bleed.setOptions (settings);   // 2.4: strength, window, re-trigger, the calibrated open strings
    const bool voicesChanged = settings.audioHarmony != lastSettings.audioHarmony;
    lastSettings = settings;

    // The sound output: between two analyses the harmonizer runs with what the
    // last analysis found; the new state takes effect right after its hop.
    const bool hasOutput = left != nullptr && right != nullptr;
    const bool audio = (hasOutput || buses != nullptr) && settings.rendersAudio() && settings.enabled;
    // The original stereo path includes the 2.7 shared sends and limiter.
    // A monitor/rack edit or a router request opts into isolated outputs.
    const bool split = audio && (buses || settings.rackEnabled || settings.soloExplicit || settings.audioSolo
                                 || ! settings.slot1AS || ! settings.slot1AH || settings.slot1Mix < 1.0f);
    if (split != splitOutput)
    {
        rack.reset();
        soloCut.reset();
        firstMix = true;
        soloPitch = 60.0f;
        splitOutput = split;
    }
    const bool filter = audio && settings.artifactGate;
    if (filter != artifactOn)
    {
        artifact.reset();
        currentMeter.artifactReduction = 0;
        artifactOn = filter;
    }
    const bool audioBefore = harmonizerOn;   // 2.2
    if (audio != harmonizerOn || (audio && voicesChanged))
    {
        harmonizer.reset();
        frame = Harmonizer::Frame();
        frameFrozen = false;   // 2.3: a freeze goes through the lead-in again (tone to loop)
        liveHops = 0;
        takePending = false;
        stageWasFrozen = false;
        harmonizerOn = audio;
        if (octaveOn && voicesChanged)
            octaves.reset();
        audioAnchorReset();   // 2.2
        piezo.reset();        // 2.4
    }

    // 2.2 beta: in double-string mode the audio voices are octaves of the whole signal (OctaveShifter)
    const bool octaveAudio = audio && settings.doubleString;
    if (octaveAudio != octaveOn)
    {
        // 2.2: only the incoming processor starts from silence; while the audio harmony stays on, the
        // outgoing one plays on and is crossfaded out (a toggle mid-note must not click)
        if (octaveAudio)
            octaves.reset();
        else
        {
            harmonizer.reset();
            frameFrozen = false;   // 2.3
            liveHops = 0;
            takePending = false;
            stageWasFrozen = false;
            audioAnchorReset();
        }
        frame = Harmonizer::Frame();
        fadeFromOctaves = octaveOn;
        modeFadePos = 0;
        modeFadeLen = audio && audioBefore ? std::max (1, (int) std::lround (kModeFadeMs * 0.001 * fsIn)) : 0;
        octaveOn = octaveAudio;
    }

    if (hasOutput && ! audio)
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
    }
    if (buses && ! audio)
        for (int i = 0; i < 4; ++i)
        {
            if (buses->left[i]) std::fill_n (buses->left[i], numSamples, 0.0f);
            if (buses->right[i]) std::fill_n (buses->right[i], numSamples, 0.0f);
        }

    int spanStart = 0;

    preFilter.configure (settings);
    const double toneHopSec = (double) hop / fs;   // 2.4

    for (int i = 0; i < numSamples; ++i)
    {
        toneEst.push (input[i]);   // 2.4: the raw input
        double x = (double) input[i] * gain;
        if (! (std::abs (x) < 1.0e6)) // also rejects NaN and infinity
            x = 0.0;

        x = lowpassB.process (lowpassA.process (preFilter.process (x)));

        if (++decimPhase < decim)
            continue;
        decimPhase = 0;

        hopBuffer[(size_t) hopFill] = (float) highpass.process (x);

        if (++hopFill == hop)
        {
            hopFill = 0;
            logicalEvents.clear();
            analyseHop (settings, i, logicalEvents);
            filterMidiOutputs (settings, 0, logicalEvents);
            fxEvents.clear();
            midiEffects.hop (logicalEvents, settings, fs / hop, tracker.isActive(), i, lower ? fxEvents : out);
            if (lower && mpeActive)
                mpeOutput.hop (fxEvents, settings, stage, hopBuffer.data(), hop, currentMeter.levelDb, i, out);

            // 2.4: string, position and brightness of the note, while the audio harmonizer runs (the piezo
            // EQ and its display); nothing of it otherwise
            if (audio)
            {
                toneEst.hop (settings, tracker.isActive(), tracker.note(), tracker.trackedPitch(), tracker.attacks(), toneHopSec);
                currentMeter.toneOpen = toneEst.openNote();
                currentMeter.tonePosition = toneEst.position();
                currentMeter.toneIndex = toneEst.index();
                currentMeter.toneSpectral = toneEst.usesPrints();
            }
            else
            {
                currentMeter.toneOpen = -1;
                currentMeter.tonePosition = 0;
                currentMeter.toneSpectral = false;
            }

            if (octaveAudio)   // 2.2
            {
                const auto started = std::chrono::steady_clock::now();   // 2.2: harmonizerSeconds(), the OctaveShifter too
                renderVoices (true, input, left, right, spanStart, i + 1 - spanStart, settings, buses);
                spanStart = i + 1;
                octaves.setState (DoubleString::octaveShifts (settings), DoubleString::rootVoice (settings),
                                  settings.audioHarmony && stage.isSounding() && (tracker.isActive() || currentMeter.levelDb >= settings.gateOffDb),
                                  tracker.isActive() ? tracker.trackedPitch() : (float) std::max (stage.note(), 0),
                                  doubles.pitch2());
                octaves.setFrozen (settings.audioHarmony && stage.harmonyFrozen(), stage.freezeTakes());   // 2.2: the stage's freeze (R7); 2.3: its takes
                octaves.setMuted (certainMutes (settings));   // 2.3: "Ganz sicher" here too (5 ms, the violin stays)
                harmonizerSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
            }
            else if (audio)
            {
                const auto started = std::chrono::steady_clock::now();   // 2.2: harmonizerSeconds(), the frame too
                renderVoices (false, input, left, right, spanStart, i + 1 - spanStart, settings, buses);
                spanStart = i + 1;
                if (settings.audioHarmony)
                    updateHarmonizerFrame (settings);
                harmonizer.setFrame (frame);
                harmonizerSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
            }

            if (filter)
            {
                artifact.update (hopInput.clarity, hopInput.voiced, tracker.wantsHint(),
                                 tracker.trackedPitch(), currentMeter.audioHarmJumpHoldActive);
                currentMeter.artifactReduction = currentMeter.levelDb > settings.gateOffDb ? artifact.activity() : 0;
            }

            if (hopTap != nullptr)   // 2.3: the diagnosis recording
                tapHop (settings, i, audio, octaveAudio);
        }
    }

    if (audio && spanStart < numSamples)
    {
        const auto started = std::chrono::steady_clock::now();
        renderVoices (octaveAudio, input, left, right, spanStart, numSamples - spanStart, settings, buses);
        harmonizerSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
    }
    else if (! audio)
    {
        modeFadePos = modeFadeLen;   // 2.2: nothing to fade from while the audio harmony is off
    }

    if (! octaveAudio)   // 2.2: the double-string path fills its own voices in analyseHop
        fillAudioMeter (audio);
    else
        currentMeter.harmonyClip = octaves.clipping();   // 2.2: trimmed input or output at full scale, held 300 ms

    fillOutputMeter (settings);   // 2.3
}

// 2.4: the audio voices and the dry violin (Harmonizer or, in double-string mode, OctaveShifter) get the
// input through the piezo EQ, in chunks of eqBuffer; every sample passes the EQ once, in order. The EQ
// follows the string-brightness index; the detection above keeps the raw input.
void Engine::renderVoices (bool octaveAudio, const float* input, float* left, float* right, int offset,
                           int numSamples, const Settings& s, AudioBuses* buses) noexcept
{
    const int chunk = std::max (1, (int) eqBuffer.size());
    for (int at = offset; at < offset + numSamples; at += chunk)
    {
        const int n = std::min (chunk, offset + numSamples - at);
        auto* l = splitOutput ? harmL.data() : left + at;
        auto* r = splitOutput ? harmR.data() : right + at;
        piezo.process (input + at, eqBuffer.data(), n, toneEst.index(), s);
        const float* wet = eqBuffer.data();
        if (artifactOn)
        {
            artifact.process (wet, gatedBuffer.data(), n, s, (float) noteToHz (cfgLowest, cfgA4));
            wet = gatedBuffer.data();
        }
        if (splitOutput && ! s.audioHarmony)
        {
            std::fill_n (l, n, 0.0f);
            std::fill_n (r, n, 0.0f);
        }
        else if (octaveAudio)
            octaves.process (wet, l, r, n, s, eqBuffer.data(), splitOutput);
        else
            harmonizer.process (wet, l, r, n, s, eqBuffer.data(), splitOutput);

        // Both sides of a mid-note Double switch hear the very same EQ,
        // filtered wet input and unfiltered dry input, with no second FFT.
        if (modeFadePos < modeFadeLen)
        {
            const int count = std::min (n, modeFadeLen - modeFadePos);
            if (fadeFromOctaves)
                octaves.process (wet, fadeL.data(), fadeR.data(), count, s, eqBuffer.data(), splitOutput);
            else
                harmonizer.process (wet, fadeL.data(), fadeR.data(), count, s, eqBuffer.data(), splitOutput);
            for (int k = 0; k < count; ++k)
            {
                const float f = (float) (++modeFadePos) / (float) modeFadeLen;
                l[k] = l[k] * f + fadeL[(size_t) k] * (1.0f - f);
                r[k] = r[k] * f + fadeR[(size_t) k] * (1.0f - f);
            }
        }
        if (splitOutput)
            mixBuses (input, wet, left, right, at, n, s, buses);
    }
}

void Engine::mixBuses (const float* input, const float* wet, float* left, float* right, int offset,
                       int count, const Settings& s, AudioBuses* buses) noexcept
{
    const auto write = [buses] (int bus, int pos, float l, float r)
    {
        if (! buses)
            return;
        if (buses->left[bus])  buses->left[bus][pos] = l;
        if (buses->right[bus]) buses->right[bus][pos] = r;
    };
    const bool solo = s.soloEnabled();
    const bool send = ! s.rackEnabled && s.fxAudioSolo && (s.hallEnabled || s.crazyGrains);
    const float monitor = solo || send ? 1.0f : 0.0f;
    const float mix = std::isfinite (s.slot1Mix) ? std::clamp (s.slot1Mix, 0.0f, 1.0f) : 1.0f;
    const float as = s.slot1AS ? mix : 0.0f;
    const float ah = s.slot1AH && s.audioHarmony ? mix : 0.0f;
    if (firstMix)
    {
        soloMix = as;
        harmonyMix = ah;
        soloMonitor = monitor;
    }

    // Keep the last pitch through a release. The direct solo never goes
    // through a pitch shifter or formant correction, even during Freeze.
    const bool shape = monitor > 0 || soloMonitor > 0;
    float target = 1.0f;
    if (shape)
    {
        if (tracker.isActive())
            soloPitch = tracker.trackedPitch();
        const auto level = curve::sanitised (s.harmonyLevelCurve, curve::kLevelLowDb, curve::kLevelHighDb, curve::defaultLevel());
        const auto high = curve::sanitised (s.hiCutCurve, curve::kHiCutLowHz, curve::kHiCutHighHz, curve::defaultHiCut());
        const float cutoff = std::min ((float) (0.45 * fsIn), curve::hiCutAt (high, soloPitch));
        target = std::pow (10.0f, curve::levelDbAt (level, soloPitch) * 0.05f);
        if (firstMix || soloMonitor <= 0)
        {
            soloLevel = target;
            soloHz = cutoff;
            soloCut.reset();
        }
        soloHz += (cutoff - soloHz) * (float) -std::expm1 (-count / (0.025 * fsIn));
        soloCut.setLowpass (fsIn, soloHz, 0.70710678);
    }
    firstMix = false;
    const float smooth = (float) -std::expm1 (-1.0 / (0.005 * fsIn));
    const float step = (float) (1.0 / (0.010 * fsIn));
    const auto ramp = [step] (float value, float to)
    {
        return value < to ? std::min (to, value + step) : std::max (to, value - step);
    };
    for (int i = 0; i < count; ++i)
    {
        const float raw = input[offset + i];
        const float dry = std::abs (raw) < 1.0e6f && std::isfinite (gain) ? (float) (raw * gain) : 0.0f;
        write (0, offset + i, solo ? dry : 0, solo ? dry : 0);
        soloMonitor = ramp (soloMonitor, monitor);
        soloMix = ramp (soloMix, as);
        harmonyMix = ramp (harmonyMix, ah);
        float tone = 0;
        if (shape)
        {
            soloLevel += (target - soloLevel) * smooth;
            const float sample = std::abs (wet[i]) < 1.0e6f ? wet[i] : 0.0f;
            const float shaped = (float) (soloCut.process (sample) * gain * soloLevel);
            tone = std::isfinite (shaped) ? dry * (1 - soloMix) + shaped * soloMix : dry;
        }
        soloL[i] = soloR[i] = tone * soloMonitor;
        harmL[i] *= harmonyMix;
        harmR[i] *= harmonyMix;
        write (2, offset + i, harmL[i], harmR[i]);
    }
    rack.process (soloL.data(), soloR.data(), harmL.data(), harmR.data(), count, s);
    for (int i = 0; i < count; ++i)
    {
        const int pos = offset + i;
        write (1, pos, soloL[i], soloR[i]);
        write (3, pos, harmL[i], harmR[i]);
        // The wet paths can be individually safe but exceed full scale
        // together. A smooth knee with unit slope at its start and shared
        // gain protects the stereo pair without moving the panorama.
        // Leave the four taps untouched for the independent device mixer.
        float l = soloL[i] + harmL[i], r = soloR[i] + harmR[i];
        if (! std::isfinite (l) || ! std::isfinite (r)) l = r = 0;
        const float peak = std::max (std::abs (l), std::abs (r));
        if (peak > .93f)
        {
            constexpr float headroom = .058f;
            const float over = peak - .93f;
            const float trim = (.93f + headroom * (over / (headroom + over))) / peak;
            l *= trim;
            r *= trim;
        }
        if (left) left[pos] = l;
        if (right) right[pos] = r;
    }
}

// 2.3: the diagnosis recording gets every hop's meter complete. The audio voices and the layers are
// otherwise filled at the end of process(); filling them here too changes nothing there (the same
// state, the same result).
void Engine::tapHop (const Settings& s, int offset, bool audio, bool octaveAudio) noexcept
{
    if (! octaveAudio)
        fillAudioMeter (audio);
    fillOutputMeter (s);
    hopTap->hop (offset, currentMeter);
}

// 2.3: the timeline's layers. Red (silentWhy) only where an output is wanted and the level is above
// the In threshold, yet nothing sounds; the first reason that applies is reported.
void Engine::fillOutputMeter (const Settings& s) noexcept
{
    const bool mainOut = s.midiMain && (currentMeter.active || currentMeter.note2 >= 0);
    const bool harmonyOut = s.midiHarmony && currentMeter.triadCount > 0;
    currentMeter.midiOut = s.enabled && (mainOut || harmonyOut);
    const bool soloSend = s.soloEnabled() || (! s.rackEnabled && s.fxAudioSolo && (s.hallEnabled || s.crazyGrains));
    const bool harmonySend = s.audioHarmony && s.slot1AH && s.slot1Mix > 0.0f;
    currentMeter.audioOut = s.enabled && harmonizerOn && ((harmonySend && currentMeter.audioVoiceCount > 0)
                                || (soloSend && tracker.isActive()));
    currentMeter.silentWhy = Silent::none;
    const bool wanted = s.enabled && (s.midiMain || (s.midiHarmony && s.triad) || s.rendersAudio());
    if (! wanted || currentMeter.midiOut || currentMeter.audioOut || currentMeter.levelDb < s.gateDb)
        return;
    if (currentMeter.bleedRejected)
        currentMeter.silentWhy = Silent::bleed;
    else if (currentMeter.jumpBlocked)
        currentMeter.silentWhy = Silent::jumpGuard;
    else if (stage.noteFiltered())   // 2.3: "Nur Töne der Tonart" / pentatonic filter holds the note back
        currentMeter.silentWhy = Silent::keyFilter;
    else if (certainGating)   // 2.3
        currentMeter.silentWhy = Silent::uncertain;
    else if (tracker.silentWhy() != Silent::none)
        currentMeter.silentWhy = tracker.silentWhy();
    else if (! currentMeter.voiced)
        currentMeter.silentWhy = Silent::noPitch;
    else if (tracker.octaveHeld())
        currentMeter.silentWhy = Silent::octaveGuard;
    else if (stage.waitingForStep())
        currentMeter.silentWhy = Silent::freezePending;
    else if (s.rendersAudio() && ! harmonizerOn)
        currentMeter.silentWhy = Silent::noAudio;
    else if (s.audioHarmony && ! harmonySend)
        currentMeter.silentWhy = Silent::audioMuted;
    else if (harmonizerOn && frame.sounding && ! (frame.periodSamples > 0.0f))
        currentMeter.silentWhy = Silent::noPeriod;
    else
        currentMeter.silentWhy = Silent::noVoices;
}

// 2.2: the clip LED and the voices of the audio harmonizer, for the display (0 while it is off)
void Engine::fillAudioMeter (bool audio) noexcept
{
    currentMeter.harmonyClip = audio && harmonizer.clipping();
    currentMeter.audioHarmTargetRatio = audio && frame.sounding
        ? (frame.voiceCount > 0 ? std::exp2 (frame.semitones[0] / 12.0f) : (frame.root ? 1.0f : 0.0f)) : 0.0f;
    if (! audio)
        currentMeter.audioHarmJumpHoldActive = false;
    currentMeter.audioVoiceCount = 0;
    if (! audio || ! frame.sounding || frame.mute || ! (frame.periodSamples > 0.0f)
        || ! lastSettings.slot1AH || lastSettings.slot1Mix <= 0 || lastSettings.harmonyGainDb <= -60)
        return;
    const float played = hzToNote (fsIn / (double) frame.periodSamples, cfgA4);
    int n = 0;
    if (frame.root)
        currentMeter.audioVoice[n++] = played;
    for (int i = 0; i < frame.voiceCount && n < scale::kMaxVoices; ++i)
        if (std::abs (frame.semitones[i]) < 0.5f || ! lastSettings.voiceSilent (i))
            currentMeter.audioVoice[n++] = played + frame.semitones[i];
    currentMeter.audioVoiceCount = n;
}

void Engine::audioAnchorReset() noexcept
{
    audioRoot = -1;
    audioCount = 0;
    movingHops = stillHops = 0;
    sliding = glissLocked = false;
    lockBend = 0.0f;
    vibWeight = 0.0f;
    heardGuard.reset();   // 2.3
    corrValid = false;
}

// 2.3: the octave voices of Double-String mode are silent while "Ganz sicher" is in doubt, as the
// harmonizer's (Frame::mute, OctaveShifter::setMuted); a frozen loop plays on.
bool Engine::certainMutes (const Settings& s) const noexcept
{
    if (s.response != Response::Certain || stage.harmonyFrozen())
        return false;
    // a note the stage holds on after the tracker let it go ("Ton halten") keeps the mute it ended in
    return tracker.isActive() ? ! certain.open : heldMute && stage.isSounding();
}

// 2.3: "Ganz sicher" (Response::Certain), the audio gate (CertainGate in AudioGuards.h) and the
// timeline's reason (Silent::uncertain): a pitch is there but not (yet) locked with enough confidence.
void Engine::updateCertainGate (const Settings& s) noexcept
{
    const bool on = s.response == Response::Certain;
    if (! on || ! tracker.isActive())
    {
        certain.reset();
        certainGating = on && hopInput.voiced;
        heldMute = heldMute && on && stage.isSounding();   // see certainMutes
        return;
    }
    certainGating = ! certain.update (tracker.trackedPitch(), tracker.wantsHint() && ! tracker.jumpHeld(), tracker.note(),
                                      tracker.attacks(), hopInput.voiced, hopInput.pitch, hopInput.clarity, hopInput.octaveDoubt,
                                      tracker.ringing());   // 2.3.1: ringing hold
    heldMute = ! certain.open;
}

// 2.2: where the pitch rests while the glissando lock holds (the coupled vibrato's centre). Whether
// it holds is the stage's decision (OutputStage::harmonyHeld); `sliding` here only keeps the vibrato
// out while the pitch moves: it has left the last stable note by more than kSlideSemis, moving for at
// least kSlideMs, without settling. A stable note is a pitch centre that stays within kPlateauBand
// for kPlateauMs while the pitch itself is near it.
void Engine::trackSlide (float pitch, bool restart) noexcept
{
    const double hopSec = (double) hop / fs;
    if (restart)
    {
        slideFast = slideCentre = plateauPitch = stillRef = pitch;
        movingHops = stillHops = 0;
        sliding = false;
        return;
    }
    slideFast += (pitch - slideFast) * (float) (1.0 - std::exp (-hopSec / (kSlideFastMs * 0.001)));
    slideCentre += (pitch - slideCentre) * (float) (1.0 - std::exp (-hopSec / (kSlideCentreMs * 0.001)));

    if (std::abs (slideFast - plateauPitch) > kPlateauBand)
        ++movingHops;
    else
        movingHops = 0;
    if (movingHops * hopSec * 1000.0 >= kSlideMs && std::abs (slideFast - plateauPitch) > kSlideSemis)
        sliding = true;

    if (std::abs (slideCentre - stillRef) <= kPlateauBand)
        ++stillHops;
    else
    {
        stillRef = slideCentre;
        stillHops = 0;
    }
    if (stillHops * hopSec * 1000.0 >= kPlateauMs && std::abs (slideFast - stillRef) <= kSlideSemis)   // 2.2: the pitch itself rests too
    {
        if (sliding)
            plateauPitch = stillRef;   // 2.2: a new rest; while resting, the centre follows below (no steps)
        stillHops = 0;
        movingHops = 0;
        sliding = false;
    }
    else if (! sliding)
    {
        // 2.2: the centre of a resting note, smoothed over more than a vibrato cycle (glissando lock)
        plateauPitch += (pitch - plateauPitch) * (float) (1.0 - std::exp (-hopSec / (kRestCentreMs * 0.001)));
    }
}

void Engine::updateHarmonizerFrame (const Settings& s) noexcept
{
    frame = Harmonizer::Frame();
    // 2.1: a new attack of the violin (the bow cue's re-strike: same voices, started anew) and a
    // re-voicing by a chord change (the voices glide in place). Taken at every frame, so the
    // counts stay in step whatever the frame says below.
    frame.attack = tracker.attacks();
    currentMeter.audioHarmJumpHoldActive = false;
    const uint32_t revoices = stage.revoiceCount();
    frame.revoice = revoices != lastRevoices;
    lastRevoices = revoices;

    // 2.3: how long the tone played now has sounded, and the stage's freeze takes (step freezing)
    const int noteNow = tracker.isActive() ? tracker.note() : -1;
    toneHops = noteNow >= 0 && noteNow == toneNote && frame.attack == toneAttack ? toneHops + 1 : (noteNow >= 0 ? 1 : 0);
    toneNote = noteNow;
    toneAttack = frame.attack;
    const unsigned takes = stage.freezeTakes();
    // 2.3: a step take (not the take that starts a freeze): while the loop plays, taken once the
    // tracker is past a leap (below); during a lead-in, the lead-in starts again on the tone now
    const bool stepTake = takes != frozenTakes && stageWasFrozen;
    if (stepTake && frameFrozen)
        takePending = true;
    else if (stepTake && stage.harmonyFrozen() && liveHops > 0)
        liveHops = std::min (liveHops, toneHops);
    frozenTakes = takes;
    stageWasFrozen = stage.harmonyFrozen();
    frame.refreeze = refreezes;

    if (! s.enabled)
        return;

    const auto period = [this] (float note) { return (float) (fsIn / noteToHz ((double) note, cfgA4)); };
    const bool frozenNow = stage.harmonyFrozen();
    const int root = frozenNow ? stage.frozenHarmonyRoot() : stage.harmonyRoot();
    if (root >= 0)
        lastRoot = root;

    const int minLiveHops = (int) std::ceil (kFreezeLeadInSec * fsIn / (double) hop);

    // 2.3: step freezing. The stage froze another chord while the voices were frozen: they loop the
    // tone as it is now (its history follows the violin: Frame::trackPeriod). A tone that has only
    // just started gets its new voices live first and is frozen after the lead-in, as below.
    // While the tracker holds a leap (jump guard, a change still settling) its pitch is the old one,
    // not what the harmonizer hears: the take waits for the new pitch.
    if (! frozenNow || ! tracker.isActive())
        takePending = false;
    if (frozenNow && frameFrozen && takePending)
    {
        if (toneHops < minLiveHops)
        {
            frameFrozen = false;
            liveHops = toneHops;
            takePending = false;
        }
        else if (tracker.wantsHint())
        {
            frozenPitch = tracker.outputPitch();
            frame.refreeze = ++refreezes;
            takePending = false;
        }
    }

    // The harmonizer loops the frozen voices from tone it has already played
    // live. A freeze armed before the note (R7a) is captured in the very hop
    // the harmony starts, before the harmonizer has heard any of it: so the
    // first moments of such a note still go to it as live voices, and the
    // freeze follows once there is tone to loop, or as soon as the note ends.
    const bool leadIn = frozenNow && ! frameFrozen && liveHops < minLiveHops
                        && lastRoot >= 0 && tracker.isActive();

    if (frozenNow && ! leadIn)
    {
        liveHops = 0;

        // The frozen voices are played from the tone as it was when the freeze began.
        if (! frameFrozen)
        {
            frozenPitch = tracker.isActive() ? tracker.outputPitch() : (float) std::max (lastRoot, 0);
            takePending = false;   // 2.3: a fresh freeze takes the tone itself
        }
        frameFrozen = true;

        frame.frozen = true;
        frame.sounding = true;
        frame.periodSamples = period (frozenPitch);
        frame.trackPeriod = tracker.isActive() ? period (tracker.trackedPitch()) : 0.0f;   // 2.3
        bool frozenUnison = false;
        for (int i = 0; i < stage.triadCount() && frame.voiceCount < Harmonizer::kMaxVoices; ++i)
            if (stage.triadNote (i) != lastRoot)
                frame.semitones[frame.voiceCount++] = (float) stage.triadNote (i) - frozenPitch;
            else
                frozenUnison = true;
        applyDropVoicing (frame, lastRoot, s);
        // 2.2: the violin plays on over a frozen chord, so its unison is no longer the violin. Where the
        // violin is not heard (dryKill) and rootInHarmony is on, it loops like the other voices
        // (unshifted, unfiltered: see Harmonizer); with the violin heard it stays as in 2.1.
        if (s.rootInHarmony && s.dryKill && frozenUnison && frame.voiceCount < Harmonizer::kMaxVoices)
            frame.semitones[frame.voiceCount++] = (float) lastRoot - frozenPitch;
        audioAnchorReset();
        return;
    }

    frameFrozen = false;
    if (root < 0 || ! tracker.isActive())
    {
        liveHops = 0;
        audioAnchorReset();   // 2.2
        return;
    }
    ++liveHops;

    // Settings::vibratoCoupling: at 1 the voices move with the player's pitch
    // (vibrato, intonation), at 0 they stay on the tempered note.
    const float pitch = tracker.outputPitch();
    const float follow = std::min (std::max (s.vibratoCoupling, 0.0f), 1.0f);

    // 2.2: the audio voices aim at the stage's chord, taken at once: the stage already debounces a
    // root change (R4c), holds it while the jump guard holds a leap and under the glissando lock (R4g),
    // and re-voices it on a chord change (R9), so audio and MIDI harmony stay congruent.
    int cur[scale::kMaxVoices];
    const int curCount = std::min (stage.triadCount(), scale::kMaxVoices);
    for (int i = 0; i < curCount; ++i)
        cur[i] = stage.triadNote (i);

    const unsigned attacks = tracker.attacks();
    const bool attackNow = attacks != audioAttacks;
    audioAttacks = attacks;
    const bool step = audioRoot >= 0 && std::abs (pitch - lastTracked) >= kStepSemis;
    lastTracked = pitch;
    trackSlide (pitch, audioRoot < 0 || attackNow || step);

    // 2.2: one hold decision for both outputs: the stage's glissando lock (its GlissDetector, R4g).
    // At its start the voices keep what they had moved with the player and settle from there; the
    // coupled vibrato returns once the pitch rests again (trackSlide).
    const bool held = s.glissLock && stage.harmonyHeld();
    if (held && ! glissLocked)
    {
        lockBend = audioRoot >= 0 ? follow * (pitch - (float) audioRoot) : 0.0f;
        sliding = true;
        vibWeight = 0.0f;
    }
    glissLocked = held;

    bool take = root != audioRoot || curCount != audioCount;
    for (int i = 0; i < curCount && ! take; ++i)
        take = cur[i] != audioNotes[i];
    if (take)
    {
        audioRoot = root;
        audioCount = curCount;
        for (int i = 0; i < curCount; ++i)
            audioNotes[i] = cur[i];
    }

    // How far the voices move with the player, in semitones from their notes. Unlocked as in 2.1:
    // the coupled share of the distance from the root. Locked: only what is left of that when the
    // slide began (settling within ~80 ms), and the coupled vibrato once the pitch rests again.
    float bend = follow * (pitch - (float) audioRoot);
    if (glissLocked)
    {
        lockBend *= (float) std::exp (-(double) hop / fs / (kLockBendMs * 0.001));
        const float rampStep = (float) ((double) hop / fs / (kVibratoRampMs * 0.001));
        vibWeight = sliding ? std::max (0.0f, vibWeight - rampStep) : std::min (1.0f, vibWeight + rampStep);
        bend = lockBend + vibWeight * follow * std::min (std::max (pitch - plateauPitch, -kVibratoSemis), kVibratoSemis);
    }

    // Never let an unconfirmed detector pitch override the MIDI stabiliser.
    // Octave ambiguity often occurs on a dying note. Keep the ratio
    // steady without repeatedly muting the tail. Fade a guarded leap.
    const bool protecting = tracker.jumpHeld() || tracker.octaveHeld();
    currentMeter.audioHarmJumpHoldActive = protecting;
    frame.sounding = true;
    frame.mute = tracker.jumpHeld() || (s.response == Response::Certain && ! certain.open);
    frame.periodSamples = period (pitch);
    bool unison = false;
    for (int i = 0; i < audioCount && frame.voiceCount < Harmonizer::kMaxVoices; ++i)
        if (audioNotes[i] != audioRoot)
            frame.semitones[frame.voiceCount++] = (float) (audioNotes[i] - audioRoot);
        else
            unison = true;
    // 2.2: drop voicing is decided on the whole intervals of the chord (a locked voice must not flip
    // an octave while the violin slides past it), then the voices are placed from the pitch heard.
    applyDropVoicing (frame, audioRoot, s);
    // 2.3: Tonhöhen-Glättung. The voices follow the violin's waveform by themselves; the correction
    // (root - heard + bend) is what pulls them towards the tempered notes, and it carries the
    // estimate's jitter. Smoothed with a time constant of up to 150 ms, fast moves (jitter, most of
    // the vibrato) stay in the violin's own pitch, slow ones (intonation) are still corrected. A new
    // note, an attack or a jump of the correction is taken at once. A short ratio slew follows even at 0.
    const float corr = (float) audioRoot - pitch + bend;
    const float smoothing = std::min (std::max (s.harmonyPitchSmoothing, 0.0f), 1.0f);
    if (smoothing > 0.0f && corrValid && ! take && ! attackNow && ! step && std::abs (corr - corrSmooth) < kPitchSmoothResetSemis)
        corrSmooth += (corr - corrSmooth) * (float) (1.0 - std::exp (-(double) hop / fs / (smoothing * kPitchSmoothMaxMs * 0.001)));
    else
        corrSmooth = corr;
    corrValid = true;
    const float correction = heardGuard.update (corrSmooth, (double) hop / fs, smoothing, take || attackNow || step, protecting);
    for (int i = 0; i < frame.voiceCount; ++i)
        frame.semitones[i] += correction;

    // 2.2: the root in the harmony (Settings::rootInHarmony) is the violin itself, unprocessed
    // (the harmonizer adds it only where the dry violin is not already heard). Off: no unison at all.
    const bool unisonInVoicing = (scale::cleanFreeMask (voicingMask (s)) & scale::maskBit (0)) != 0;
    const bool shared = ! s.mpe && s.midiChannel == s.triadChannel;
    frame.root = s.rootInHarmony && (unison || (smartActive (s) ? shared && smart::inRegister (s, audioRoot)
                                                                : unisonInVoicing));
}

void Engine::analyseHop (const Settings& s, int offset, MidiEventList& out)
{
    detector.push (hopBuffer.data(), hop);
    ++hopCount;

    // The chord keyboard is followed also while the detection is off, so the
    // chord is there (and shown) at once when it returns.
    chords.advance (ChordTracker::configFor (s));
    stage.setChord (chords.context());

    if (! s.enabled)
    {
        // Master switch off: everything ends once, then only the level is measured.
        // The history keeps filling, so detection is there at once when it returns.
        if (wasEnabled)
            silenceOutput (s, offset, out);
        wasEnabled = false;

        const int window = (int) std::lround (fs * kLevelWindowSec);
        currentMeter = Meter();
        currentMeter.levelDb = (float) (10.0 * std::log10 (detector.meanSquare (window) + 1.0e-12));
        fillChordMeter();
        tuner.reset();   // 2.4: no detection, no intonation
        fillAutoMeter (s);   // 2.4
        return;
    }
    wasEnabled = true;

    const float hint = tracker.isActive()
                         ? (float) (fs / noteToHz ((double) tracker.trackedPitch(), cfgA4))
                         : 0.0f;

    // Nothing sounding and the input far below the gate: skip the search.
    // The history keeps filling, so a note that starts is found just as fast.
    PitchDetector::Result r;
    bool bleedDecided = false;   // 2.4: the suppression's values are from this hop
    const int shortWindow = (int) std::lround (fs * kLevelWindowSec);
    const float shortLevelDb = (float) (10.0 * std::log10 (detector.meanSquare (shortWindow) + 1.0e-12));
    if (s.bleedSuppression)   // 2.3: the comb-filtered history follows every hop while the setting is on
        bleed.push (hopCount, hopBuffer.data(), hop, tracker.isActive(), tracker.trackedPitch(), s.gateOffDb);
    if (tracker.isActive() || shortLevelDb >= s.gateDb - kIdleSkipDb)
    {
        r = s.bleedSuppression ? bleed.analyse (detector, hint, tracker.wantsHint())
                               : detector.analyse (hint, tracker.wantsHint());
        bleedDecided = s.bleedSuppression;
    }

    // Level over a whole number of periods (at least 5 ms), so it does not
    // flutter at the rate of a low string. While a note sounds, its own period
    // is used: a stray estimate must not change how the level is measured.
    double period = 0.0;
    if (tracker.isActive())
        period = fs / noteToHz ((double) tracker.trackedPitch(), cfgA4);
    else if (r.valid)
        period = r.period;

    int levelWindow = (int) std::lround (fs * kLevelWindowSec);
    if (period > 1.0)
        levelWindow = (int) std::lround (std::ceil ((double) levelWindow / period) * period);
    const float levelDb = (float) (10.0 * std::log10 (detector.meanSquare (levelWindow) + 1.0e-12));

    NoteTracker::Input in;
    in.voiced = r.valid;
    in.pitch = r.valid ? hzToNote (fs / (double) r.period, cfgA4) : 0.0f;
    in.clarity = r.clarity;
    in.hintClarity = r.hintClarity;
    in.hintFundamentalDb = r.hintFundamentalDb;
    in.octaveDoubt = r.octaveDoubt;
    in.levelDb = levelDb;
    in.bowCue = bowCue;

    // 2.2 beta: in double-string mode the spectrum is searched for two notes; a double stop
    // the tracker cannot hear as one period is handed to it as its lower note
    if (s.doubleString)
    {
        // After hops without it (mode or master switch off) nothing of the old analysis is kept.
        if (hopCount != doubleLastHop + 1)
            doubles.reset();
        doubleLastHop = hopCount;
        if ((tracker.isActive() ? tracker.note() : -1) != doubleNote)
        {
            doubleNote = tracker.isActive() ? tracker.note() : -1;
            doubleNoteHop = hopCount;
        }
        doubles.push (hopBuffer.data(), hop, s, tracker.isActive() || levelDb >= s.gateOffDb);
        // The tracker hears neither note of a stable pair (two strings of equal strength have no clear
        // single period): it starts on the lower note, or leaves a note well under the pair (their
        // common subharmonic) for it, and keeps a note of the pair it has against an estimate inside or
        // under the pair. Another note it keeps: at a note change the window still holds the old note
        // or an open string ringing along, and that pair must not replace a correct main note.
        float lower = 0.0f, upper = 0.0f;
        if (doubles.stablePair (lower, upper)
            && ! (in.voiced && (std::abs (in.pitch - lower) < 0.5f || std::abs (in.pitch - upper) < 0.5f)))
        {
            const int held = tracker.isActive() ? tracker.note() : -1;
            // A note held longer than the analysis window that the pair still leaves out is not new:
            // the tracker lost the double stop, unless the estimate hears that note.
            const bool lost = held >= 0 && hopCount - doubleNoteHop > doubleSettleHops
                           && ! (in.voiced && std::abs (in.pitch - (float) held) < 0.5f);
            float feed = 0.0f;
            const bool confident = in.voiced && in.clarity >= 0.85f && ! DoubleString::subharmonic (in.pitch, lower, upper);
            if (held < 0 ? ! confident : (held <= (int) std::lround (lower) - 5 || lost))
                feed = lower;
            else if ((held == (int) std::lround (lower) || held == (int) std::lround (upper))
                     && (! in.voiced || in.pitch < upper))
                feed = held == (int) std::lround (lower) ? lower : upper;
            if (feed > 0.0f)
            {
                in.voiced = true;
                in.pitch = feed;
                in.clarity = in.hintClarity = std::max (in.clarity, 0.95f);
                in.octaveDoubt = false;
            }
        }
        // 2.3: a double stop blurs the single period. Where the spectrum confirms the estimate, its
        // clarity is raised so the tracker starts (it often stayed silent); an estimate at the common
        // subharmonic of the notes found is replaced by the lowest of them.
        float lowest = 0.0f;
        if (in.voiced && in.clarity < 0.9f && doubles.confirms (in.pitch))
        {
            in.clarity = in.hintClarity = 0.9f;
            in.octaveDoubt = false;
        }
        else if (in.voiced && doubles.underneath (in.pitch, lowest))
        {
            in.pitch = lowest;
            in.clarity = in.hintClarity = std::max (in.clarity, 0.95f);
            in.octaveDoubt = false;
        }
    }

    // One decision for both renderers, after the possible double-stop correction.
    // Keep the measured level for diagnostics, release the note as in silence.
    currentMeter.bleedRejected = s.bleedSuppression && in.voiced && bleed.rejectTail (in.pitch);
    if (currentMeter.bleedRejected)
    {
        in.voiced = false;
        in.levelDb = std::min (in.levelDb, s.gateOffDb - 6.0f);
    }
    hopEvents.clear();
    tracker.process (in, s, offset, hopEvents);
    hopInput = in;   // 2.3: the audio path (AudioPitchGuard, CertainGate)
    updateCertainGate (s);   // 2.3
    // 2.2: the glissando lock watches what the tracker plays (OutputStage R4g)
    stage.setGlide (tracker.isActive() ? tracker.note() : -1, tracker.trackedPitch());
    const int second = s.doubleString ? doubles.note2() : -1;
    stage.setSecondNote (s.bleedSuppression && second >= 0 && bleed.rejectTail ((float) second, true) ? -1 : second, 0);
    autoScaleHop (s, levelDb);   // 2.4: before the key filter
    stage.process (hopEvents.data(), (int) hopEvents.size(), in.levelDb, keyed (s), offset, out);

    currentMeter.levelDb = levelDb;
    currentMeter.clarity = r.clarity;
    currentMeter.voiced = r.valid;
    currentMeter.pitch = in.pitch;
    currentMeter.active = stage.isSounding();
    currentMeter.note = stage.note();
    currentMeter.held = stage.isHeld();
    currentMeter.outputPitch = ! stage.isSounding() ? 0.0f
                             : (stage.isHeld() || ! tracker.isActive() ? (float) stage.note() : tracker.outputPitch());
    currentMeter.triadCount = stage.triadCount();
    for (int i = 0; i < scale::kMaxVoices; ++i)
        currentMeter.triad[i] = i < stage.triadCount() ? stage.triadNote (i) : -1;
    currentMeter.frozenNote = stage.frozenNote();
    currentMeter.harmonyFrozen = stage.harmonyFrozen();
    currentMeter.harmonyStep = s.freezeHarmonyStep;
    currentMeter.harmonyPending = stage.waitingForStep();
    currentMeter.audioHarmTargetRatio = 0;
    currentMeter.audioHarmJumpHoldActive = false;
    currentMeter.glissHeld = stage.harmonyHeld();   // 2.2
    // 2.2: the jump guard keeps a leap back (display)
    currentMeter.jumpBlocked = tracker.jumpHeld();
    // 2.4: the open-string suppression for the diagnosis ring
    const bool bleedOn = s.bleedSuppression;
    currentMeter.bleedDecay = bleedOn && bleed.decayActive();
    currentMeter.bleedOpenHz = bleedOn ? bleed.detectedOpenHz() : 0.0f;
    currentMeter.bleedSumHz = bleedDecided ? bleed.detectedSumHz() : 0.0f;
    currentMeter.bleedTargetHz = bleedDecided ? bleed.calculatedTargetHz() : 0.0f;
    currentMeter.bleedTargetOk = bleedDecided && bleed.targetConfirmed();
    fillChordMeter();
    tuneHop (s, in.voiced, in.pitch, levelDb);   // 2.4
    fillAutoMeter (s);   // 2.4

    // 2.2 beta: the second string; while doubleString is off nothing of it runs
    if (s.doubleString)
        doubleHop (s);
    else
    {
        currentMeter.note2 = -1;
        currentMeter.pitch2 = 0.0f;
    }

    if (trace != nullptr || telemetry != nullptr)
        pushTrace (r, in, levelDb);
}

void Engine::doubleHop (const Settings& s)
{
    // A main note sounds and the player is playing (the tracker may lose a double stop for a moment).
    DoubleString::Main main;
    main.sounding = stage.isSounding() && (tracker.isActive() || currentMeter.levelDb >= s.gateOffDb);
    main.note = stage.note();
    main.trackerNote = tracker.isActive() ? tracker.note() : -1;
    doubles.follow (main);

    // What the stage sends (R10): the second note, and its octave voices beside the main harmony.
    currentMeter.note2 = stage.secondNote();
    currentMeter.pitch2 = currentMeter.note2 >= 0 ? doubles.pitch2() : 0.0f;
    for (int i = 0; i < stage.secondTriadCount() && currentMeter.triadCount < scale::kMaxVoices; ++i)
    {
        const int v = stage.secondTriadNote (i);
        if (std::find (currentMeter.triad, currentMeter.triad + currentMeter.triadCount, v) == currentMeter.triad + currentMeter.triadCount)
            currentMeter.triad[currentMeter.triadCount++] = v;
    }

    // The audio voices: octaves of both notes (2.3: none while "Ganz sicher" holds them back).
    currentMeter.audioVoiceCount = 0;
    if (s.audioHarmony && s.slot1AH && s.slot1Mix > 0 && s.harmonyGainDb > -60 && ! certainMutes (s))
    {
        const unsigned shifts = DoubleString::octaveShifts (s);
        const bool root = DoubleString::rootVoice (s) && s.dryKill;
        int n = 0;
        for (int k = 0; k < (currentMeter.active ? 2 : 0); ++k)
        {
            const float p = k == 0 ? (tracker.isActive() ? tracker.trackedPitch() : (float) stage.note()) : doubles.pitch2();
            if (p <= 0.0f)
                continue;
            int companion = 0;
            for (int v = 0; v < OctaveShifter::kShifts + 1 && n < scale::kMaxVoices; ++v)
            {
                const bool isRoot = v == OctaveShifter::kShifts;
                if (isRoot ? root : ((shifts >> v) & 1u) != 0)
                {
                    if (! isRoot && s.voiceSilent (companion++))
                        continue;
                    const float semis = isRoot ? 0.0f : (float) OctaveShifter::kShiftSemis[v];
                    if (n == 0)
                        currentMeter.audioHarmTargetRatio = std::exp2 (semis / 12.0f);
                    currentMeter.audioVoice[n++] = p + semis;
                }
            }
        }
        currentMeter.audioVoiceCount = n;
    }
}

// 2.4: the intonation display. The detector's pitch of every hop (the vibrato is measured, not
// sampled at the display's 30 frames a second); a pitch counts above In or while a note sounds.
void Engine::tuneHop (const Settings& s, bool voiced, float pitch, float levelDb) noexcept
{
    Intonation::Input in;
    in.voiced = voiced && pitch > 0.0f && (tracker.isActive() || levelDb >= s.gateDb);
    in.pitch = pitch;
    in.a4Hz = cfgA4;
    in.key = intonationKey (s);
    in.reference = Intonation::Reference::Tempered;   // the window chooses (Reading::centsFor)
    const unsigned attacks = tracker.attacks();
    in.onset = attacks != tuneAttacks;
    tuneAttacks = attacks;
    currentMeter.tune = Intonation::pack (tuner.update (in));
}

Intonation::Key Engine::intonationKey (const Settings& s) const noexcept
{
    // External chords: the chord's scale (its root is the tonic the just intervals count from).
    // Auto-Scale: the key the harmony uses now (found or locked); before it runs, the fixed key.
    if (s.harmonySource == HarmonySource::AutoScale && autoOn)
        return Intonation::keyOf (autoKey.root(), autoKey.mode());
    if (s.harmonySource == HarmonySource::ExternalChords)
    {
        const chord::Context& c = chords.context();
        return Intonation::keyOf (c.scaleRoot, c.scaleSteps, 7);
    }
    return Intonation::keyOf (s.keyRoot, s.scaleMode);
}

// 2.4: Auto-Scale. Off (another harmony source, or double-string mode) nothing of it runs. Chosen
// as the harmony source, and at every new choice of the fixed key, it starts from that key with an
// empty window. Double-string mode only pauses it: the key found (and a lock) stays.
void Engine::autoScaleHop (const Settings& s, float levelDb) noexcept
{
    const bool on = s.harmonySource == HarmonySource::AutoScale;
    if (on && (! autoWasChosen || s.keyRoot != autoStartRoot || s.scaleMode != autoStartMode))
    {
        autoKey.reset (s.keyRoot, s.scaleMode);
        autoStartRoot = s.keyRoot;
        autoStartMode = s.scaleMode;
    }
    if (autoOn && ! on)
        autoKey.forgetNote();   // paused: the note it was hearing is not followed
    autoOn = on;
    autoWasChosen = autoChosen;
    // A key change that comes with a note starting in this hop: the outgoing harmony ends with its
    // note, the new note's harmony is built in the new key (OutputStage R5e).
    if (on && autoKey.hop (hopEvents.data(), (int) hopEvents.size(), levelDb, AutoScale::configFor (s)) && autoKey.changedWithNote())
        stage.keyFollowsNote();
}

// 2.4: what the output stage works with: with Auto-Scale the key found instead of keyRoot / scaleMode.
// The key filter and the pentatonic filter therefore use that key too (as with external chords the
// chord's scale); the chord tracker and everything else keep the user's settings.
const Settings& Engine::keyed (const Settings& s) noexcept
{
    if (s.harmonySource != HarmonySource::AutoScale || ! autoOn)
        return s;
    keyedSettings = s;
    keyedSettings.keyRoot = autoKey.root();
    keyedSettings.scaleMode = autoKey.mode();
    return keyedSettings;
}

void Engine::fillAutoMeter (const Settings& s) noexcept
{
    const bool on = autoOn && s.harmonySource == HarmonySource::AutoScale;
    currentMeter.autoRoot = on ? autoKey.root() : -1;
    currentMeter.autoMode = on ? autoKey.mode() : 0;
    currentMeter.autoConfidence = on ? autoKey.confidence() : 0.0f;
    currentMeter.autoLocked = on && s.autoScaleLock;
    currentMeter.autoNotes = on ? autoKey.notes() : 0;
    if (on)   // chord names in the key found, not in the start key the chord tracker knows
        currentMeter.keyTonic = chord::homeCollection (autoKey.root(), autoKey.mode());
}

void Engine::fillChordMeter() noexcept
{
    const chord::Context& c = chords.context();
    const bool inForce = c.hasChord && c.chord.valid();
    currentMeter.chordRoot = inForce ? (int) c.chord.root : -1;
    currentMeter.chordQuality = inForce ? (int) c.chord.quality : 0;
    currentMeter.chordBass = inForce ? (int) c.chord.bass : -1;
    currentMeter.chordScaleRoot = (int) c.scaleRoot;
    currentMeter.chordScaleType = (int) c.scaleType;
    currentMeter.keyTonic = (int) c.keyTonic;
    currentMeter.chordActive = c.active;
    chords.heldKeys (currentMeter.chordKeys);
    currentMeter.bowStrokes = tracker.cueStrokes();
}

void Engine::pushTrace (const PitchDetector::Result& r, const NoteTracker::Input& in, float levelDb)
{
    TraceRow row;
    row.timeSec = (double) hopCount * (double) hop / fs;
    row.voiced = r.valid;
    row.pitch = in.pitch;
    row.clarity = r.clarity;
    row.levelDb = levelDb;
    row.active = tracker.isActive();
    row.note = tracker.isActive() ? tracker.note() : -1;
    row.hop = hopCount;
    row.hintClarity = in.hintClarity;
    row.octaveDoubt = in.octaveDoubt;
    row.stageNote = stage.note();
    row.outputPitch = currentMeter.outputPitch;

    if (trace != nullptr)
        trace->push_back (row);   // tests and tools only: may allocate
    if (telemetry != nullptr && ! telemetry->push (&row, 1))
        ++telemetryDropped;       // wait-free: a full ring loses the row, never blocks
}

void Engine::shutdown (MidiEventList& out)
{
    const size_t midiFrom = out.size();   // 2.2
    hopEvents.clear();
    tracker.shutdown (0, hopEvents);
    stage.process (hopEvents.data(), (int) hopEvents.size(), -120.0f, keyed (lastSettings), 0, out);   // 2.4: keyed
    stage.releaseAll (0, out);
    doubles.forget();   // 2.2: the stage ended the second note (R10)
    autoKey.forgetNote();   // 2.4: Auto-Scale does not see the tracker's note-offs here
    currentMeter.note2 = -1;
    currentMeter.active = currentMeter.held = false;
    currentMeter.note = -1;
    currentMeter.triadCount = 0;
    currentMeter.frozenNote = -1;
    currentMeter.glissHeld = false;   // 2.2
    if (lastSettings.lowerZone())
    {
        // The logical offs from releaseAll refer to the stage's channels.
        // R12 has the matching physical channel for each actual note-on.
        out.resize (midiFrom);
        midiEffects.reset();
        if (mpeActive)
            mpeOutput.stop (out);
        mpeActive = false;
        stage.reset();
        midiOutputsReset();
    }
    else
    {
        filterMidiOutputs (lastSettings, midiFrom, out);
        midiEffects.stop (0, out);
    }
}

void Engine::silenceOutput (const Settings& s, int offset, MidiEventList& out)
{
    hopEvents.clear();
    tracker.shutdown (offset, hopEvents);
    stage.process (hopEvents.data(), (int) hopEvents.size(), -120.0f, keyed (s), offset, out);   // 2.4: keyed
    stage.releaseAll (offset, out);
    doubles.forget();   // 2.2: the stage ended the second note (R10)
    autoKey.forgetNote();   // 2.4: Auto-Scale does not see the tracker's note-offs here

    // All notes off as well, in case the instrument missed something earlier.
    appendAllNotesOff (s, offset, out);
}

void Engine::appendAllNotesOff (const Settings& s, int offset, MidiEventList& out)
{
    const int mainChannel = std::min (std::max (s.midiChannel, 1), 16) - 1;
    const int harmonyChannel = std::min (std::max (s.triadChannel, 1), 16) - 1;

    for (int channel = 0; channel < 16; ++channel)
    {
        const bool solo = s.mpe ? channel >= 1 : channel == mainChannel;
        const bool second = s.doubleString && channel == s.doubleChannel - 1;   // 2.3: the second note's own channel
        if (! solo && ! second && ! (s.triad && channel == harmonyChannel))
            continue;

        MidiEvent e;
        e.sampleOffset = offset;
        e.size = 3;
        e.bytes[0] = (uint8_t) (0xB0 | channel);
        e.bytes[1] = 123;
        e.bytes[2] = 0;
        out.push_back (e);
    }
}

void Engine::applyDropVoicing (Harmonizer::Frame& f, int root, const Settings& s) noexcept
{
    // The chord that sounds is the violin itself plus the voices, whichever MIDI
    // channel the harmony uses (on the melody's channel the played note is not
    // among the harmony notes, but it is still played).
    const int chordNotes = f.voiceCount + 1;
    if (smartActive (s) || ! s.dropVoicing || chordNotes < 3 || root < kDropFromNote || f.voiceCount < 1)
        return;

    int top = 0;
    for (int i = 1; i < f.voiceCount; ++i)
        if (f.semitones[i] > f.semitones[top])
            top = i;

    if (f.semitones[top] < 0.5f)
        return;

    const float dropped = f.semitones[top] - 12.0f;
    if (std::abs (dropped) < 0.5f)
        return;
    for (int i = 0; i < f.voiceCount; ++i)
        if (i != top && std::abs (f.semitones[i] - dropped) < 0.5f)
            return;

    f.semitones[top] = dropped;
}

//==============================================================================
// 2.2: the MIDI outputs (Settings::midiMain, midiHarmony); the rules are in Engine.h.

void Engine::midiOutputsReset() noexcept
{
    for (auto& channel : outNote)
        std::fill (std::begin (channel), std::end (channel), (uint8_t) 0);
    for (auto& channel : outCompanion)
        std::fill (std::begin (channel), std::end (channel), (uint8_t) 0);
    mutedVoices = 0;
    for (int ch = 0; ch < 16; ++ch)
        for (int i = 0; i < kOutCtl; ++i)
            outWant[ch][i] = outSent[ch][i] = -1;
    outMainWas = outHarmonyWas = true;
}

// Match the audio mixer order, ignoring the played note. Secondary
// double-stop voices share the controls of the corresponding octave.
int Engine::companionIndex (int note) const noexcept
{
    const int root = stage.harmonyFrozen() ? stage.frozenHarmonyRoot() : stage.harmonyRoot();
    int index = 0;
    for (int i = 0; i < stage.triadCount(); ++i)
    {
        const int voice = stage.triadNote (i);
        if (voice == note)
            return voice == root ? -1 : index;
        if (voice != root)
            ++index;
    }
    if (stage.secondNote() >= 0 && note != stage.secondNote())
    {
        index = 0;
        const unsigned shifts = DoubleString::octaveShifts (lastSettings);
        for (int v = 0; v < OctaveShifter::kShifts; ++v)
            if ((shifts >> v) & 1u)
            {
                if (note == stage.secondNote() + OctaveShifter::kShiftSemis[v])
                    return index;
                ++index;
            }
    }
    return -1;
}

int Engine::midiOutputOf (const Settings& s, int channel, int note) const noexcept
{
    const int mainChannel = std::min (std::max (s.midiChannel, 1), 16) - 1;
    const int harmonyChannel = std::min (std::max (s.triadChannel, 1), 16) - 1;
    if (s.mpe)
        return channel == harmonyChannel && s.triad ? 2 : 1;
    if (channel == mainChannel && channel == harmonyChannel)
    {
        // the harmony on the main channel: the stage's harmony notes are the harmony
        for (int i = 0; note >= 0 && i < stage.triadCount(); ++i)
            if (stage.triadNote (i) == note)
                return 2;
        return 1;
    }
    if (channel == mainChannel)
        return 1;
    // 2.3: the second note of a double stop on its own channel (Settings::doubleChannel) belongs to
    // MIDI-Hauptstimme, also where that channel is the harmony channel
    if (s.doubleString && channel == s.doubleChannel - 1 && note >= 0 && note == stage.secondNote())
        return 1;
    return channel == harmonyChannel ? 2 : 0;
}

bool Engine::midiChannelOn (const Settings& s, int channel, bool mainOn, bool harmonyOn) const noexcept
{
    const int mainChannel = std::min (std::max (s.midiChannel, 1), 16) - 1;
    const int harmonyChannel = std::min (std::max (s.triadChannel, 1), 16) - 1;
    if (! s.mpe && channel == mainChannel && channel == harmonyChannel)
        return mainOn || harmonyOn;
    const int output = midiOutputOf (s, channel, -1);
    return output == 1 ? mainOn : (output == 2 ? harmonyOn : true);
}

void Engine::filterMidiOutputs (const Settings& s, size_t from, MidiEventList& out)
{
    const bool mainOn = s.midiMain, harmonyOn = s.midiHarmony;
    from = std::min (from, out.size());

    // Switched off: the notes of that output end; switched on: what it missed. Both before the block's events.
    const bool endMain = outMainWas && ! mainOn, endHarmony = outHarmonyWas && ! harmonyOn;
    const bool resume = (! outMainWas && mainOn) || (! outHarmonyWas && harmonyOn);
    // R4j: a mute ends the recipient's note immediately. Suppress the
    // later logical off as well. Unmute never creates a fresh attack.
    constexpr uint8_t skipped = 255;
    unsigned muted = 0;
    for (int i = 0; i < scale::kMaxVoices; ++i)
        if (s.voiceSilent (i)) muted |= 1u << i;
    const unsigned closing = muted & ~mutedVoices;
    mutedVoices = muted;
    if (endMain || endHarmony || resume || closing)
    {
        const auto mutedNow = [&] (int ch, int note)
        {
            const auto part = outCompanion[ch][note];
            return part > 0 && part <= scale::kMaxVoices && (closing & (1u << (part - 1))) != 0;
        };
        const auto ending = [&] (int ch, int note)
        {
            const uint8_t owner = outNote[ch][note];
            return (owner == 1 && endMain) || (owner == 2 && (endHarmony || mutedNow (ch, note)));
        };
        const auto missed = [&] (int ch, int i)
        {
            return resume && outWant[ch][i] >= 0 && outWant[ch][i] != outSent[ch][i]
                && midiChannelOn (s, ch, mainOn, harmonyOn) && ! midiChannelOn (s, ch, outMainWas, outHarmonyWas);
        };
        size_t count = 0;
        for (int ch = 0; ch < 16; ++ch)
        {
            for (int note = 0; note < 128; ++note)
                count += ending (ch, note) ? 1u : 0u;
            for (int i = 0; i < kOutCtl; ++i)
                count += missed (ch, i) ? 1u : 0u;
        }
        if (count > 0)
        {
            out.insert (out.begin() + (std::ptrdiff_t) from, count, MidiEvent());   // within maxEventsFor()
            size_t at = from;
            for (int ch = 0; ch < 16; ++ch)
            {
                for (int note = 0; note < 128; ++note)
                    if (ending (ch, note))
                    {
                        MidiEvent& e = out[at++];
                        e.harmony = outNote[ch][note] == 2;
                        e.bytes[0] = (uint8_t) (0x80 | ch);
                        e.bytes[1] = (uint8_t) note;
                        e.bytes[2] = 0;
                        outNote[ch][note] = 0;
                        if (mutedNow (ch, note))
                            outCompanion[ch][note] = skipped;
                    }
                for (int i = 0; i < kOutCtl; ++i)
                    if (missed (ch, i))
                    {
                        MidiEvent& e = out[at++];
                        const int v = outWant[ch][i];
                        if (i == kOutCtl - 1)        { e.bytes[0] = (uint8_t) (0xE0 | ch); e.bytes[1] = (uint8_t) (v & 0x7F); e.bytes[2] = (uint8_t) (v >> 7); }
                        else if (i == kOutCtl - 2)   { e.size = 2; e.bytes[0] = (uint8_t) (0xD0 | ch); e.bytes[1] = (uint8_t) v; }
                        else                         { e.bytes[0] = (uint8_t) (0xB0 | ch); e.bytes[1] = (uint8_t) i; e.bytes[2] = (uint8_t) v; }
                        outSent[ch][i] = (int16_t) v;
                    }
            }
            from = at;
        }
    }
    outMainWas = mainOn;
    outHarmonyWas = harmonyOn;

    // The block's events: kept in place, in order.
    size_t kept = from;
    for (size_t k = from; k < out.size(); ++k)
    {
        MidiEvent e = out[k];
        const int status = e.bytes[0] & 0xF0, ch = e.bytes[0] & 0x0F;
        bool pass = true;
        if (status == 0x90 && e.bytes[2] > 0)
        {
            const int output = midiOutputOf (s, ch, e.bytes[1]);
            e.harmony = output == 2;
            pass = output == 0 || (output == 1 ? mainOn : harmonyOn);
            const int index = e.harmony ? companionIndex (e.bytes[1]) : -1;
            auto& part = outCompanion[ch][e.bytes[1]];
            part = 0;
            if (index >= 0)
            {
                const float amplitude = companion::gain (s, index);
                if (amplitude <= 0)
                {
                    part = skipped;
                    pass = false;
                }
                else
                {
                    part = (uint8_t) (index + 1);
                    e.bytes[2] = (uint8_t) std::clamp ((int) std::lround (e.bytes[2] * amplitude), 1, 127);
                }
            }
            if (pass && output != 0)
                outNote[ch][e.bytes[1]] = (uint8_t) output;
        }
        else if (status == 0x80 || status == 0x90)
        {
            const int output = midiOutputOf (s, ch, e.bytes[1]);
            e.harmony = outNote[ch][e.bytes[1]] == 2;
            pass = outNote[ch][e.bytes[1]] != 0 || output == 0 || (output == 1 ? mainOn : harmonyOn);
            if (outCompanion[ch][e.bytes[1]] == skipped)
                pass = false;
            outCompanion[ch][e.bytes[1]] = 0;
            outNote[ch][e.bytes[1]] = 0;
        }
        else if (status == 0xB0 && e.bytes[1] >= 120)
        {
            if (e.bytes[1] == 120 || e.bytes[1] == 123)   // all sound / all notes off: always
            {
                for (auto& owner : outNote[ch])
                    owner = 0;
                for (auto& part : outCompanion[ch])
                    part = 0;
            }
            else
                pass = midiChannelOn (s, ch, mainOn, harmonyOn);
        }
        else if (status == 0xB0 || status == 0xD0 || status == 0xE0)
        {
            const int c = e.bytes[1];
            const bool registered = status == 0xB0 && (c == 6 || c == 38 || (c >= 98 && c <= 101));
            const int i = status == 0xE0 ? kOutCtl - 1 : (status == 0xD0 ? kOutCtl - 2 : c);
            const int v = status == 0xE0 ? (e.bytes[1] | (e.bytes[2] << 7)) : (status == 0xD0 ? e.bytes[1] : e.bytes[2]);
            pass = registered || midiChannelOn (s, ch, mainOn, harmonyOn);
            if (! registered)
            {
                outWant[ch][i] = (int16_t) v;
                if (pass)
                    outSent[ch][i] = (int16_t) v;
            }
        }
        else
            pass = midiChannelOn (s, ch, mainOn, harmonyOn);

        if (pass)
            out[kept++] = e;
    }
    out.resize (kept);
}

} // namespace vm
