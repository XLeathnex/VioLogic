#include "Engine.h"

#include <algorithm>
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
    constexpr double kRetargetMs = 25.0;         // a new root without a new attack or a step must last this long
    constexpr float  kStepSemis = 0.5f;          // the tracked pitch moving this far in one hop: a step to a new note
    constexpr float  kSlideSemis = 0.5f;         // a slide: this far from the last stable note ...
    constexpr double kSlideMs = 60.0;            // ... after moving continuously for at least this long
    constexpr float  kPlateauBand = 0.15f;       // a stable note: the pitch centre stays this close ...
    constexpr double kPlateauMs = 50.0;          // ... for this long
    constexpr double kSlideFastMs = 10.0, kSlideCentreMs = 60.0;   // pitch smoothing of the slide detector
    constexpr double kLockBendMs = 80.0;         // glissando lock: the voices settle on their notes over about this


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
    detector.prepare (fs, absMinHz, absMaxHz);
    tracker.prepare (fs / (double) hop);
    stage.prepare (fs / (double) hop);
    chords.prepare (fs / (double) hop);   // timing only: the chord and its key stay
    lastRevoices = stage.revoiceCount();
    harmonizer.prepare (fsIn);
    harmonizerOn = false;
    frame = Harmonizer::Frame();
    frameFrozen = false;
    lastRoot = -1;
    liveHops = 0;
    audioAnchorReset();   // 2.2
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
    hopFill = 0;
    decimPhase = 0;
    currentMeter = Meter();
}

int Engine::maxEventsFor (int numSamples) const noexcept
{
    const int hops = numSamples / std::max (1, hop * decim) + 2;
    return hops * kMaxOutputEventsPerHop + 8;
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
        audioAnchorReset();   // 2.2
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

            if (audio)
            {
                harmonizer.process (input + spanStart, left + spanStart, right + spanStart, i + 1 - spanStart, settings);
                spanStart = i + 1;
                updateHarmonizerFrame (settings);
                harmonizer.setFrame (frame);
            }
        }
    }

    if (audio && spanStart < numSamples)
        harmonizer.process (input + spanStart, left + spanStart, right + spanStart, numSamples - spanStart, settings);

    fillAudioMeter (audio);   // 2.2
}

// 2.2: the clip LED and the voices of the audio harmonizer, for the display (0 while it is off)
void Engine::fillAudioMeter (bool audio) noexcept
{
    currentMeter.harmonyClip = audio && harmonizer.clipping();
    currentMeter.audioVoiceCount = 0;
    if (! audio || ! frame.sounding || ! (frame.periodSamples > 0.0f))
        return;
    const float played = hzToNote (fsIn / (double) frame.periodSamples, cfgA4);
    int n = 0;
    if (frame.root)
        currentMeter.audioVoice[n++] = played;
    for (int i = 0; i < frame.voiceCount && n < scale::kMaxVoices; ++i)
        currentMeter.audioVoice[n++] = played + frame.semitones[i];
    currentMeter.audioVoiceCount = n;
}

void Engine::audioAnchorReset() noexcept
{
    audioRoot = pendingRoot = -1;
    audioCount = pendingHops = 0;
    movingHops = stillHops = 0;
    sliding = glissLocked = false;
    lockBend = 0.0f;
}

// 2.2: a local slide detector on the tracked pitch (NoteTracker may offer one later): the pitch
// has left the last stable note by more than kSlideSemis, moving for at least kSlideMs, without
// settling. A stable note is a pitch centre that stays within kPlateauBand for kPlateauMs.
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
    if (stillHops * hopSec * 1000.0 >= kPlateauMs)
    {
        plateauPitch = stillRef;
        stillHops = 0;
        movingHops = 0;
        sliding = false;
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
    const float pitch = tracker.trackedPitch();
    const float follow = std::min (std::max (s.vibratoCoupling, 0.0f), 1.0f);

    // 2.2: which chord the audio voices aim at (flutter protection, glissando lock). The stage's
    // chord follows the tracked note, so the jump guard holds the voices as it holds the MIDI.
    int cur[scale::kMaxVoices];
    const int curCount = std::min (stage.triadCount(), scale::kMaxVoices);
    for (int i = 0; i < curCount; ++i)
        cur[i] = stage.triadNote (i);

    const unsigned attacks = tracker.attacks();
    const bool attackNow = attacks != audioAttacks;
    audioAttacks = attacks;
    const bool step = audioRoot >= 0 && std::abs (pitch - lastTracked) >= kStepSemis;
    lastTracked = pitch;
    const bool fresh = audioRoot < 0 || attackNow || step;
    trackSlide (pitch, fresh);

    bool take = false;
    if (fresh)
    {
        take = true;
        glissLocked = false;   // a new attack, or a clean step to a new note: the harmony comes along at once
    }
    else if (s.glissLock && (glissLocked || sliding))
    {
        if (! glissLocked)
            lockBend = follow * (pitch - (float) audioRoot);
        glissLocked = true;    // a slide without a new attack: the voices stay on their notes
    }
    else if (root == audioRoot)
    {
        take = curCount != audioCount;   // the chord moved under the same note (external chords): at once
        for (int i = 0; i < curCount && ! take; ++i)
            take = cur[i] != audioNotes[i];
    }
    else
    {
        // a new root without an attack or a step (a semitone border, a short excursion): only once it lasts
        pendingHops = root == pendingRoot ? pendingHops + 1 : 1;
        pendingRoot = root;
        take = (double) pendingHops * (double) hop / fs * 1000.0 >= kRetargetMs;
    }
    if (! s.glissLock)
        glissLocked = false;
    if (take)
    {
        audioRoot = root;
        audioCount = curCount;
        for (int i = 0; i < curCount; ++i)
            audioNotes[i] = cur[i];
        pendingRoot = -1;
        pendingHops = 0;
    }
    if (root == audioRoot)
        pendingHops = 0;

    // How far the voices move with the player, in semitones from their notes. Unlocked as in 2.1:
    // the coupled share of the distance from the root. Locked: only what is left of that when the
    // slide began (settling within ~80 ms), and the coupled vibrato once the pitch rests again.
    float bend = follow * (pitch - (float) audioRoot);
    if (glissLocked)
    {
        lockBend *= (float) std::exp (-(double) hop / fs / (kLockBendMs * 0.001));
        bend = lockBend + (sliding ? 0.0f : follow * (pitch - plateauPitch));
    }

    frame.sounding = true;
    frame.periodSamples = period (pitch);
    bool unison = false;
    for (int i = 0; i < audioCount && frame.voiceCount < Harmonizer::kMaxVoices; ++i)
        if (audioNotes[i] != audioRoot)
            frame.semitones[frame.voiceCount++] = (float) audioNotes[i] - pitch + bend;
        else
            unison = true;
    applyDropVoicing (frame, audioRoot, s);

    // 2.2: the root in the harmony (Settings::rootInHarmony) is the violin itself, unprocessed
    // (the harmonizer adds it only where the dry violin is not already heard). Off: no unison at all.
    const bool unisonInVoicing = (scale::cleanFreeMask (voicingMask (s)) & scale::maskBit (0)) != 0;
    frame.root = s.rootInHarmony && (unison || unisonInVoicing);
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

    hopEvents.clear();
    tracker.process (in, s, offset, hopEvents);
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
    fillChordMeter();

    if (trace != nullptr || telemetry != nullptr)
        pushTrace (r, in, levelDb);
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
    currentMeter.active = currentMeter.held = false;
    currentMeter.note = -1;
    currentMeter.triadCount = 0;
    currentMeter.frozenNote = -1;
}

void Engine::silenceOutput (const Settings& s, int offset, MidiEventList& out)
{
    hopEvents.clear();
    tracker.shutdown (offset, hopEvents);
    stage.process (hopEvents.data(), (int) hopEvents.size(), -120.0f, s, offset, out);
    stage.releaseAll (offset, out);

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
