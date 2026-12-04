#include "Engine.h"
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
    lowpassA.setLowpass (fsIn, cutoff, 0.54119610);
    lowpassB.setLowpass (fsIn, cutoff, 1.30656296);
    lowpassA.reset();
    lowpassB.reset();
    highpass.reset();

    const float absMinHz = (float) noteToHz ((double) kAbsLowestNote - kRangeMarginSemis, kMinA4Hz);
    const float absMaxHz = (float) noteToHz ((double) kAbsHighestNote + kRangeMarginSemis, kMaxA4Hz);
    detector.prepare (fs, absMinHz, absMaxHz, hop);   // 2.2: one cached correlation block per hop
    tracker.prepare (fs / (double) hop);
    stage.prepare (fs / (double) hop);
    chords.prepare (fs / (double) hop);   // timing only: the chord and its key stay
    lastRevoices = stage.revoiceCount();
    harmonizer.prepare (fsIn);
    harmonizerSec = 0.0;   // 2.2
    harmonizerOn = false;
    frame = Harmonizer::Frame();
    frameFrozen = false;
    lastRoot = -1;
    liveHops = 0;
    // 2.2 beta: allocated here, run only in double-string mode
    doubles.prepare (fs);
    octaves.prepare (fsIn);
    octaveOn = false;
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
    tracker.reset();
    stage.reset();
    lastRevoices = stage.revoiceCount();
    doubles.reset();   // 2.2
    hopFill = 0;
    decimPhase = 0;
    currentMeter = Meter();
}

int Engine::maxEventsFor (int numSamples) const noexcept
{
    const int hops = numSamples / std::max (1, hop * decim) + 2;
    return hops * (kMaxOutputEventsPerHop + DoubleString::kMaxEventsPerHop) + 8;   // 2.2: + the second string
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
        case Response::Safe:   detector.setWindow (1.25f, 4.0f); break;
    }

    // Rumble, bow handling and the strings below the range are kept out.
    highpass.setHighpass (fs, 0.6 * noteToHz ((double) lowest, a4), 0.70710678);
}

Settings Engine::effective (const Settings& s) noexcept
{
    Settings e = s;
    if (e.mpe)
        e.bendRangeSemis = kMpeBendRange;
    // 2.2 beta: double-string mode plays only octave voices, without the jump guard
    if (e.doubleString)
        e = DoubleString::restrict (e);
    return e;
}

void Engine::process (const float* input, int numSamples, const Settings& userSettings, MidiEventList& out,
                      float* left, float* right)
{
    const Settings settings = effective (userSettings);
    configure (settings);
    lastSettings = settings;

    // The sound output: between two analyses the harmonizer runs with what the
    // last analysis found; the new state takes effect right after its hop.
    const bool hasOutput = left != nullptr && right != nullptr;
    const bool audio = hasOutput && settings.audioHarmony && settings.enabled;
    if (audio != harmonizerOn)
    {
        harmonizer.reset();
        frame = Harmonizer::Frame();
        harmonizerOn = audio;
    }

    // 2.2 beta: in double-string mode the audio voices are octaves of the whole signal (OctaveShifter)
    const bool octaveAudio = audio && settings.doubleString;
    if (octaveAudio != octaveOn)
    {
        harmonizer.reset();
        frame = Harmonizer::Frame();
        octaves.reset();
        octaveOn = octaveAudio;
    }

    if (hasOutput && ! audio)
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
    }

    int spanStart = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        double x = (double) input[i] * gain;
        if (! (std::abs (x) < 1.0e6)) // also rejects NaN and infinity
            x = 0.0;

        x = lowpassB.process (lowpassA.process (x));

        if (++decimPhase < decim)
            continue;
        decimPhase = 0;

        hopBuffer[(size_t) hopFill] = (float) highpass.process (x);

        if (++hopFill == hop)
        {
            hopFill = 0;
            analyseHop (settings, i, out);

            if (octaveAudio)   // 2.2
            {
                octaves.process (input + spanStart, left + spanStart, right + spanStart, i + 1 - spanStart, settings);
                spanStart = i + 1;
                octaves.setState (DoubleString::octaveShifts (settings), DoubleString::rootVoice (settings),
                                  stage.isSounding() && (tracker.isActive() || currentMeter.levelDb >= settings.gateOffDb),
                                  tracker.isActive() ? tracker.trackedPitch() : (float) std::max (stage.note(), 0),
                                  doubles.pitch2());
            }
            else if (audio)
            {
                const auto started = std::chrono::steady_clock::now();   // 2.2: harmonizerSeconds()
                harmonizer.process (input + spanStart, left + spanStart, right + spanStart, i + 1 - spanStart, settings);
                harmonizerSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
                spanStart = i + 1;
                updateHarmonizerFrame (settings);
                harmonizer.setFrame (frame);
            }
        }
    }

    if (octaveAudio && spanStart < numSamples)   // 2.2
        octaves.process (input + spanStart, left + spanStart, right + spanStart, numSamples - spanStart, settings);
    else if (audio && spanStart < numSamples)
    {
        const auto started = std::chrono::steady_clock::now();   // 2.2: harmonizerSeconds()
        harmonizer.process (input + spanStart, left + spanStart, right + spanStart, numSamples - spanStart, settings);
        harmonizerSec += std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
    }
}

void Engine::updateHarmonizerFrame (const Settings& s) noexcept
{
    frame = Harmonizer::Frame();
    // 2.1: a new attack of the violin (the bow cue's re-strike: same voices, started anew) and a
    // re-voicing by a chord change (the voices glide in place). Taken at every frame, so the
    // counts stay in step whatever the frame says below.
    frame.attack = tracker.attacks();
    const uint32_t revoices = stage.revoiceCount();
    frame.revoice = revoices != lastRevoices;
    lastRevoices = revoices;
    if (! s.enabled)
        return;

    const auto period = [this] (float note) { return (float) (fsIn / noteToHz ((double) note, cfgA4)); };
    const bool frozenNow = stage.harmonyFrozen();
    const int root = frozenNow ? stage.frozenHarmonyRoot() : stage.harmonyRoot();
    if (root >= 0)
        lastRoot = root;

    // The harmonizer loops the frozen voices from tone it has already played
    // live. A freeze armed before the note (R7a) is captured in the very hop
    // the harmony starts, before the harmonizer has heard any of it: so the
    // first moments of such a note still go to it as live voices, and the
    // freeze follows once there is tone to loop, or as soon as the note ends.
    const int minLiveHops = (int) std::ceil (kFreezeLeadInSec * fsIn / (double) hop);
    const bool leadIn = frozenNow && ! frameFrozen && liveHops < minLiveHops
                        && lastRoot >= 0 && tracker.isActive();

    if (frozenNow && ! leadIn)
    {
        liveHops = 0;

        // The frozen voices are played from the tone as it was when the freeze began.
        if (! frameFrozen)
            frozenPitch = tracker.isActive() ? tracker.trackedPitch() : (float) std::max (lastRoot, 0);
        frameFrozen = true;

        frame.frozen = true;
        frame.sounding = true;
        frame.periodSamples = period (frozenPitch);
        for (int i = 0; i < stage.triadCount() && frame.voiceCount < Harmonizer::kMaxVoices; ++i)
            if (stage.triadNote (i) != lastRoot)      // the unison is the violin itself
                frame.semitones[frame.voiceCount++] = (float) stage.triadNote (i) - frozenPitch;
        applyDropVoicing (frame, lastRoot, s);
        return;
    }

    frameFrozen = false;
    if (root < 0 || ! tracker.isActive())
    {
        liveHops = 0;
        return;
    }
    ++liveHops;

    // Settings::vibratoCoupling: at 1 the voices move with the player's pitch
    // (vibrato, intonation), at 0 they stay on the tempered note.
    const float pitch = tracker.trackedPitch();
    const float follow = std::min (std::max (s.vibratoCoupling, 0.0f), 1.0f);
    const float drift = (1.0f - follow) * (pitch - (float) root);

    frame.sounding = true;
    frame.periodSamples = period (pitch);
    for (int i = 0; i < stage.triadCount() && frame.voiceCount < Harmonizer::kMaxVoices; ++i)
        if (stage.triadNote (i) != root)
            frame.semitones[frame.voiceCount++] = (float) (stage.triadNote (i) - root) - drift;
    applyDropVoicing (frame, root, s);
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
        return;
    }
    wasEnabled = true;

    const float hint = tracker.isActive()
                         ? (float) (fs / noteToHz ((double) tracker.trackedPitch(), cfgA4))
                         : 0.0f;

    // Nothing sounding and the input far below the gate: skip the search.
    // The history keeps filling, so a note that starts is found just as fast.
    PitchDetector::Result r;
    const int shortWindow = (int) std::lround (fs * kLevelWindowSec);
    const float shortLevelDb = (float) (10.0 * std::log10 (detector.meanSquare (shortWindow) + 1.0e-12));
    if (tracker.isActive() || shortLevelDb >= s.gateDb - kIdleSkipDb)
        r = detector.analyse (hint, tracker.wantsHint());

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
    in.octaveDoubt = r.octaveDoubt;
    in.levelDb = levelDb;
    in.bowCue = bowCue;

    // 2.2 beta: in double-string mode the spectrum is searched for two notes; a double stop
    // the tracker cannot hear as one period is handed to it as its lower note
    if (s.doubleString)
    {
        doubles.push (hopBuffer.data(), hop, s, tracker.isActive() || levelDb >= s.gateOffDb);
        float lower = 0.0f, upper = 0.0f;
        if (doubles.stablePair (lower, upper)
            && ! (in.voiced && (std::abs (in.pitch - lower) < 0.5f || std::abs (in.pitch - upper) < 0.5f)))
        {
            in.voiced = true;
            in.pitch = lower;
            in.clarity = in.hintClarity = std::max (in.clarity, 0.95f);
            in.octaveDoubt = false;
        }
    }

    hopEvents.clear();
    tracker.process (in, s, offset, hopEvents);
    // 2.2: the glissando lock watches what the tracker plays (OutputStage R4g)
    stage.setGlide (tracker.isActive() ? tracker.note() : -1, tracker.trackedPitch());
    const size_t stageStart = out.size();   // 2.2
    stage.process (hopEvents.data(), (int) hopEvents.size(), levelDb, s, offset, out);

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
    currentMeter.glissHeld = stage.harmonyHeld();   // 2.2
    // 2.2: the jump guard keeps a leap back (display)
    currentMeter.jumpBlocked = tracker.jumpHeld();
    fillChordMeter();

    // 2.2 beta: the second string; while doubleString is off nothing of it runs
    if (s.doubleString || doubles.sounding() || currentMeter.note2 >= 0)
        doubleHop (s, offset, out, stageStart);

    if (trace != nullptr || telemetry != nullptr)
        pushTrace (r, in, levelDb);
}

void Engine::doubleHop (const Settings& s, int offset, MidiEventList& out, size_t stageStart)
{
    if (! s.doubleString)
    {
        doubles.end (offset, out);
        currentMeter.note2 = -1;
        currentMeter.pitch2 = 0.0f;
        return;
    }

    // A main note sounds and the player is playing (the tracker may lose a double stop for a moment).
    const bool playing = stage.isSounding() && (tracker.isActive() || currentMeter.levelDb >= s.gateOffDb);

    int harmony[scale::kMaxVoices];
    DoubleString::Main main;
    main.sounding = playing;
    main.note = stage.note();
    main.trackerNote = tracker.isActive() ? tracker.note() : -1;
    main.harmonyCount = std::min (stage.triadCount(), scale::kMaxVoices);
    for (int i = 0; i < main.harmonyCount; ++i)
        harmony[i] = stage.triadNote (i);
    main.harmony = harmony;
    doubles.midi (s, main, offset, out, stageStart);

    currentMeter.note2 = doubles.note2();
    currentMeter.pitch2 = doubles.pitch2();

    // The audio voices: octaves of both notes.
    if (s.audioHarmony)
    {
        const unsigned shifts = DoubleString::octaveShifts (s);
        const bool root = DoubleString::rootVoice (s) && s.dryKill;
        int n = 0;
        for (int k = 0; k < (currentMeter.active ? 2 : 0); ++k)
        {
            const float p = k == 0 ? (tracker.isActive() ? tracker.trackedPitch() : (float) stage.note()) : currentMeter.pitch2;
            if (p <= 0.0f)
                continue;
            for (int v = 0; v < OctaveShifter::kShifts + 1 && n < scale::kMaxVoices; ++v)
            {
                const bool isRoot = v == OctaveShifter::kShifts;
                if (isRoot ? root : ((shifts >> v) & 1u) != 0)
                    currentMeter.audioVoice[n++] = p + (isRoot ? 0.0f : (float) OctaveShifter::kShiftSemis[v]);
            }
        }
        currentMeter.audioVoiceCount = n;
    }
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
    hopEvents.clear();
    tracker.shutdown (0, hopEvents);
    stage.process (hopEvents.data(), (int) hopEvents.size(), -120.0f, lastSettings, 0, out);
    stage.releaseAll (0, out);
    doubles.end (0, out);   // 2.2
    currentMeter.note2 = -1;
    currentMeter.active = currentMeter.held = false;
    currentMeter.note = -1;
    currentMeter.triadCount = 0;
    currentMeter.frozenNote = -1;
    currentMeter.glissHeld = false;   // 2.2
}

void Engine::silenceOutput (const Settings& s, int offset, MidiEventList& out)
{
    hopEvents.clear();
    tracker.shutdown (offset, hopEvents);
    stage.process (hopEvents.data(), (int) hopEvents.size(), -120.0f, s, offset, out);
    stage.releaseAll (offset, out);
    doubles.end (offset, out);   // 2.2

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
        if (! solo && ! (s.triad && channel == harmonyChannel))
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
    if (! s.dropVoicing || chordNotes < 3 || root < kDropFromNote || f.voiceCount < 1)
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

} // namespace vm
