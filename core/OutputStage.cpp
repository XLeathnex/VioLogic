#include "OutputStage.h"
#include "SmartVoicing.h"

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    constexpr int    kCentre = 8192;
    constexpr double kSettleSec = 0.030;
    constexpr float  kSettleTolerance = 0.30f;
    constexpr float  kHarmonyHysteresis = 0.15f;  // R4c: semitones past the half-way point
    constexpr int    kFadeController = 11;        // R8: what rings on is faded with expression

    // The controllers that may carry the bow loudness, and where they rest.
    constexpr int kDynNumber[3]  = { 1, 2, 11 };
    constexpr int kDynNeutral[3] = { 0, 127, 127 };

    inline int dynIndex (int controller) noexcept
    {
        return controller == 11 ? 2 : (controller == 1 ? 0 : (controller == 2 ? 1 : -1));
    }

    inline int   clampi (int v, int lo, int hi) noexcept       { return std::min (hi, std::max (lo, v)); }
    inline float clampf (float v, float lo, float hi) noexcept { return std::min (hi, std::max (lo, v)); }

    inline bool isNoteOn (const MidiEvent& e) noexcept
    {
        return (e.bytes[0] & 0xF0) == 0x90 && (e.bytes[2] & 0x7F) > 0;
    }
}

void OutputStage::prepare (double hopsPerSecond) noexcept
{
    hopRate = std::max (50.0, hopsPerSecond);
    settleHops = std::max (1, (int) std::lround (kSettleSec * hopRate));
    setShortNoteMs (shortMs);
    gliss.prepare (hopRate);
    reset();
}

void OutputStage::reset() noexcept
{
    cur = Voice();
    old = Voice();
    for (Tail& t : tails)
        t = Tail();
    haveCfg = false;
    scaleMask = 0xFFFu;
    srcActive = false;
    srcNote = -1;
    srcVelocity = 100;
    srcBend14 = kCentre;
    srcPressure = -1;
    blocked = false;
    settleCount = 0;
    settleTarget = -1;
    sentBend14 = kCentre;
    sentPressure = -1;
    velocity = 100;
    lastMainChannel = 0;
    triadCount_ = 0;
    priorSmart = {};
    smartOpen = false;
    triadBend14 = kCentre;
    triadBendMoved = false;
    harmActive = false;
    harmRoot = -1;
    harmCand = -1;
    harmCount = 0;
    soloFreeze = harmFreeze = Freeze::Off;
    soloDrone = Voice();
    harmDroneCount = 0;
    harmDroneChan = 0;
    harmDroneRoot = -1;
    harmRefreeze = false;   // 2.3
    mpeNext = 1;
    chordNow = chord::Context();
    harmTargets = false;
    lockCount = 0;
    harmWaiting = false;
    hopCounter = 0;
    harmBorn = 0;
    gliss.reset();
    glideNote = -1;
    glidePitch = 0.0f;
    secondWanted = -1;
    second = Voice();
    secondHarmCount = 0;
    secondHarmChan = 0;

    for (int k = 0; k < kDynCount; ++k)
    {
        srcDyn[k] = sentDyn[k] = triadDyn[k] = -1;
        triadDynMoved[k] = false;
    }

    for (int ch = 0; ch < 16; ++ch)
    {
        chanBend[ch] = kCentre;
        chanPressure[ch] = -1;
        for (int k = 0; k < kDynCount; ++k)
            chanDyn[ch][k] = -1;
    }
}

bool OutputStage::allowed (int note) const noexcept
{
    return ! (cfg.keyFilter || cfg.pentaFilter) || scale::contains (scaleMask, note);
}

//==============================================================================
// External chords (R9)

unsigned OutputStage::filterMask (const Settings& s) const noexcept
{
    if (chordsFor (s))
        return s.pentaFilter ? chordNow.pentaMask : (s.keyFilter ? chordNow.scaleMask : 0xFFFu);   // R9a
    if (s.pentaFilter)
        return scale::mask (s.keyRoot, s.scaleMode, true);
    return s.keyFilter ? scale::mask (s.keyRoot, s.scaleMode, s.pentatonic) : 0xFFFu;
}

bool OutputStage::targetsFor (int root, const Settings& s) const noexcept
{
    return chordsFor (s) && (s.chordMode == ChordMode::HybridA || s.chordMode == ChordMode::HybridB)
        && root >= 0 && (chordNow.chordMask & chord::pcBit (root)) != 0;
}

uint64_t OutputStage::harmonyMask (const Settings& s) noexcept
{
    // R4h: the unshifted voice only with rootInHarmony; the double-string beta keeps octaves only.
    uint64_t mask = voicingMask (s);
    if (s.doubleString)
        mask &= scale::maskBit (-24) | scale::maskBit (-12) | scale::maskBit (0) | scale::maskBit (12) | scale::maskBit (24);
    if (! s.rootInHarmony)
        mask &= ~scale::maskBit (0);
    return mask;
}

scale::Voices OutputStage::voicesFor (int root, const Settings& s, bool targets, scale::Voices* remember) const noexcept
{
    if (smartActive (s))
    {
        auto notes = smart::voices (root, s, smartOpen, priorSmart);
        if (remember != nullptr)
            *remember = notes;
        if (! s.rootInHarmony || ! mirrorFor (s))
            notes.count = (int) (std::remove (notes.notes, notes.notes + notes.count, root) - notes.notes);
        return notes;
    }
    if (chordsFor (s))
        return chord::voices (root, chordNow, harmonyMask (s), s.chordMode, targets, ! mirrorFor (s));
    return scale::voices (root, s.keyRoot, s.scaleMode, harmonyMask (s), s.harmonyMode == HarmonyMode::Diatonic,
                          ! mirrorFor (s));
}

bool OutputStage::sameHarmony (const chord::Context& a, const chord::Context& b) noexcept
{
    return a.hasChord == b.hasChord && a.chordMask == b.chordMask && a.scaleRoot == b.scaleRoot
        && a.scaleType == b.scaleType && a.scaleMask == b.scaleMask && a.pentaMask == b.pentaMask;
}

bool OutputStage::sameVoices (const scale::Voices& wanted) const noexcept
{
    bool same = wanted.count == triadCount_ && triadChan == cfg.triadChannel - 1;
    for (int i = 0; same && i < wanted.count; ++i)
        same = wanted.notes[i] == triadNotes[i];
    return same;
}

void OutputStage::applyChordChange (int offset, MidiEventList& out)
{
    // R9c: a held note the new chord does not allow ends; a bowed note carries on.
    if (cur.note >= 0 && cur.held && ! allowed (cur.note))
    {
        endVoice (cur, offset, out);
        blocked = srcActive;
    }
    settleCount = 0;
    settleTarget = -1;

    // What rings on the harmony's own channel belongs to the old chord.
    if (mirror())
        flushTailsOn (cfg.triadChannel - 1, offset, out);

    if (harmActive && cur.note >= 0)
    {
        harmTargets = targetsFor (harmRoot, cfg);
        lockCount = 0;
        revoice (offset, out);
    }
}

void OutputStage::revoice (int offset, MidiEventList& out)
{
    // R9d: only what differs - the voices that go end, then the new ones start; common voices carry on.
    const scale::Voices wanted = voicesFor (harmRoot, cfg, harmTargets, &priorSmart);
    bool changed = false;

    for (int i = 0; i < triadCount_; ++i)
    {
        bool stays = false;
        for (int k = 0; k < wanted.count && ! stays; ++k)
            stays = wanted.notes[k] == triadNotes[i];
        if (! stays)
        {
            emit (Track::Harmony, offset, 0x80, triadChan, triadNotes[i], 0, out);
            changed = true;
        }
    }

    for (int k = 0; k < wanted.count; ++k)
    {
        bool sounds = false;
        for (int i = 0; i < triadCount_ && ! sounds; ++i)
            sounds = triadNotes[i] == wanted.notes[k];
        if (! sounds)
        {
            emit (Track::Harmony, offset, 0x90, triadChan, wanted.notes[k], harmonyVelocity (wanted.notes[k]), out);
            changed = true;
        }
    }

    triadCount_ = wanted.count;
    for (int k = 0; k < wanted.count; ++k)
        triadNotes[k] = wanted.notes[k];

    if (changed)
        ++revoices;
}

void OutputStage::countLock (int offset, MidiEventList& out)
{
    // R9b, Hybrid B: a non-chord root that stays snaps the voices to chord tones once.
    if (! chordsOn() || cfg.chordMode != ChordMode::HybridB || harmTargets || chordNow.chordMask == 0)
        return;

    if (lockCount >= lockHops)
    {
        harmTargets = true;
        revoice (offset, out);
    }
    else
    {
        ++lockCount;
    }
}

//==============================================================================
void OutputStage::emitAlways (int offset, int status, int channel, int data1, int data2, MidiEventList& out)
{
    channel &= 0x0F;
    data1 &= 0x7F;
    data2 &= 0x7F;

    if (status == 0x90)
    {
        takeFromTails (channel, data1, offset, out);  // R8d: off first, never two of the same note
        takeFromSecond (channel, data1, offset, out); // R10, likewise
    }

    MidiEvent e;
    e.sampleOffset = offset;
    e.size = (uint8_t) (status == 0xD0 ? 2 : 3);
    e.bytes[0] = (uint8_t) (status | channel);
    e.bytes[1] = (uint8_t) data1;
    e.bytes[2] = (uint8_t) data2;
    append (e, out);
}

void OutputStage::append (const MidiEvent& e, MidiEventList& out)
{
    out.push_back (e);

    const int status = e.bytes[0] & 0xF0, channel = e.bytes[0] & 0x0F;
    const int data1 = e.bytes[1] & 0x7F, data2 = e.bytes[2] & 0x7F;

    if (status == 0xE0)
    {
        chanBend[channel] = data1 | (data2 << 7);
    }
    else if (status == 0xD0)
    {
        chanPressure[channel] = data1;
    }
    else if (status == 0xB0)
    {
        const int k = dynIndex (data1);
        if (k >= 0)
            chanDyn[channel][k] = data2;
    }
}

void OutputStage::emit (Track track, int offset, int status, int channel, int data1, int data2, MidiEventList& out)
{
    if ((track == Track::Solo ? soloFreeze : harmFreeze) == Freeze::On)   // R7b
        return;

    if ((status == 0x90 || status == 0x80) && frozenHas (channel & 0x0F, data1))   // R7e
        return;

    // R7e: the harmony does not bend a frozen solo note whose channel it has moved onto.
    if (track == Track::Harmony && status != 0x90 && status != 0x80
        && soloFreeze == Freeze::On && soloDrone.channel == (channel & 0x0F))
        return;

    if (heldBack (track, status, channel & 0x0F, data1))   // R8e
        return;

    emitAlways (offset, status, channel, data1, data2, out);
}

bool OutputStage::heldBack (Track track, int status, int channel, int data1) const noexcept
{
    if (status != 0xE0 && ! (status == 0xB0 && data1 == kFadeController))
        return false;

    if (! tailOn (channel))
        return false;

    return track == Track::Solo ? cur.note < 0 : ! harmActive;
}

bool OutputStage::soloHas (int channel, int note) const noexcept
{
    if (soloFreeze == Freeze::On)
        return soloDrone.channel == channel && soloDrone.note == note;

    return (cur.note == note && cur.channel == channel) || (old.note == note && old.channel == channel);
}

bool OutputStage::harmonyHas (int channel, int note) const noexcept
{
    const bool frozen = harmFreeze == Freeze::On;
    if ((frozen ? harmDroneChan : triadChan) != channel)
        return false;

    const int count = frozen ? harmDroneCount : triadCount_;
    const int* notes = frozen ? harmDrone : triadNotes;
    for (int i = 0; i < count; ++i)
        if (notes[i] == note)
            return true;
    return false;
}

bool OutputStage::frozenHas (int channel, int note) const noexcept
{
    return (soloFreeze == Freeze::On && soloHas (channel, note))
        || (harmFreeze == Freeze::On && harmonyHas (channel, note));
}

//==============================================================================
void OutputStage::process (const MidiEvent* in, int numIn, float levelDb, const Settings& settings,
                           int offset, MidiEventList& out)
{
    // R9c: a new chord, not only keys being struck (that changes the serial as well, R9e).
    const bool newChord = pendingChord.serial != chordNow.serial && ! sameHarmony (pendingChord, chordNow);
    chordNow = pendingChord;

    // 2.2
    ++hopCounter;
    if (settings.glissLock)
    {
        // R4g: a new attack is a note-on while the tracker has no note (fresh, or after its note-off).
        bool attack = false, playing = srcActive;
        for (int i = 0; i < numIn; ++i)
        {
            const int status = in[i].bytes[0] & 0xF0;
            if (isNoteOn (in[i]))
            {
                attack = attack || ! playing;
                playing = true;
            }
            else if ((status == 0x80 || status == 0x90) && (in[i].bytes[1] & 0x7F) == srcNote)
            {
                playing = false;
            }
        }
        gliss.update (glideNote, glidePitch, attack);
    }
    else
    {
        gliss.reset();
    }

    // R11c: re-evaluate on every hop, including a crescendo inside one bow.
    // A new attack from silence must reach the full threshold again.
    const bool wasOpen = smartOpen;
    if (settings.triad && smartActive (settings))
    {
        const float db = clampf (settings.smartThresholdDb, -60.0f, 0.0f);
        const bool keep = smartOpen && harmActive && cfg.smartDynamics && settings.smartThresholdDb == cfg.smartThresholdDb;
        smartOpen = ! settings.smartDynamics || levelDb >= db - (keep ? 3.0f : 0.0f);
    }
    else if (smartOpen || priorSmart.count > 0)
    {
        smartOpen = false;
        priorSmart = {};
    }
    applySettings (settings, offset, out);
    keyWithNote = false;   // 2.4: R5e, this call only

    if (newChord && chordsOn())
        applyChordChange (offset, out);                // R9c

    advanceTails (offset, out);

    for (int i = 0; i < numIn; ++i)
    {
        // R6: what comes before a note-on in the same hop belongs to the new note.
        bool noteOnAhead = false;
        if (cfg.mpe)
            for (int j = i + 1; j < numIn && ! noteOnAhead; ++j)
                noteOnAhead = isNoteOn (in[j]);

        handle (in[i], noteOnAhead, levelDb, offset, out);
    }

    // 2.4 (R5e): the harmony of the old key was kept for its note. If that note goes on (a held note,
    // the new note outside the filtered key, the glissando lock), the harmony follows the new key now.
    // A new note started in this hop already has its harmony in the new key: nothing changes then.
    if (harmKeyStale)
    {
        harmKeyStale = false;
        if (cur.note >= 0 && cfg.triad && harmActive && ! sameVoices (voicesFor (harmRoot, cfg, harmTargets)))
        {
            endTriad (offset, out);
            startTriad (offset, out);
        }
    }

    // R1d: a held note lives on the bow. Below the threshold it ends.
    if (cur.note >= 0 && cur.held && levelDb < cfg.gateOffDb)
        endVoice (cur, offset, out);

    // R3: the tracker's note was not sent, but the finger may slide into the key.
    bool settling = false;
    if (blocked && srcActive)
    {
        const float pitch = (float) srcNote + (float) (srcBend14 - kCentre) / 8192.0f * cfg.bendRangeSemis;
        const int target = (int) std::lround (pitch);

        if (target >= 0 && target <= 127 && allowed (target) && std::abs (pitch - (float) target) <= kSettleTolerance)
        {
            settling = true;
            if (target != settleTarget)
            {
                settleTarget = target;
                settleCount = 0;
            }

            if (++settleCount >= settleHops)
            {
                if (cur.note >= 0)
                    endVoice (cur, offset, out);   // a held note makes way first
                startMain (target, srcVelocity, srcNote, cfg.mpe ? allocChannel() : cfg.midiChannel - 1, offset, out);
                blocked = false;
                settling = false;
            }
        }
    }

    if (! settling)
    {
        settleCount = 0;
        settleTarget = -1;
    }

    // R9e: the chord is there. After this hop's events, so a note that ends now gets no harmony at all.
    if (harmWaiting && (! chordsOn() || ! chordNow.gathering))
    {
        harmWaiting = false;
        beginHarmony (offset, out);
    }

    // 2.3 R7f: step freezing. The frozen harmony is let go before this hop's harmony changes
    // go out (and the second note's voices follow it), and the harmony as it is then is taken.
    // R7g: no deferred capture. Releasing in silence ends the drone now.
    const bool refreeze = harmRefreeze;
    if (refreeze)
    {
        harmRefreeze = false;
        releaseHarmony (offset, out);
    }

    updateHarmony (offset, out);
    if (wasOpen != smartOpen && harmActive && smartActive (cfg) && cfg.smartChord >= SmartChord::Seventh)
        revoice (offset, out);
    updateSecond (offset, out);                         // R10

    if (refreeze && triadCount_ > 0)
        captureHarmony (offset, out);
}

void OutputStage::releaseAll (int offset, MidiEventList& out)
{
    priorSmart = {};
    smartOpen = false;
    // R7d. What is not frozen ends first: its note-offs go out, while everything
    // that was only kept back (it never sounded) and every note a frozen one
    // stood for (R7e) is dropped by emit(). Then the frozen notes end.
    const bool soloWasFrozen = soloFreeze == Freeze::On;
    const bool harmWasFrozen = harmFreeze == Freeze::On;
    const int  droneChannel = harmDroneChan;

    endSecond (offset, out);                          // R10
    flushTails (offset, out);
    endVoice (old, offset, out);
    endVoice (cur, offset, out);
    endTriad (offset, out);

    const Voice drone = soloDrone;
    soloDrone = Voice();
    harmWaiting = false;
    lockCount = 0;
    if (soloWasFrozen)
        emitAlways (offset, 0x80, drone.channel, drone.note, 0, out);

    if (harmWasFrozen)
        for (int i = 0; i < harmDroneCount; ++i)
            if (! (soloWasFrozen && droneChannel == drone.channel && harmDrone[i] == drone.note))
                emitAlways (offset, 0x80, droneChannel, harmDrone[i], 0, out);
    harmDroneCount = 0;
    harmRefreeze = false;   // 2.3

    soloFreeze = haveCfg && cfg.freezeSolo ? Freeze::Armed : Freeze::Off;
    harmFreeze = haveCfg && cfg.freezeHarmony && ! cfg.freezeStepMode ? Freeze::Armed : Freeze::Off;

    if (haveCfg)
    {
        const int harmonyChannel = cfg.triadChannel - 1;

        if (harmWasFrozen)
        {
            handBackChannel (droneChannel, offset, out);
            if (harmonyChannel != droneChannel && mirror())
                handBackChannel (harmonyChannel, offset, out);

            triadBend14 = kCentre;
            triadBendMoved = false;
            for (int k = 0; k < kDynCount; ++k)
            {
                triadDyn[k] = -1;
                triadDynMoved[k] = false;
            }
        }
        else
        {
            neutraliseTriadChannel (harmonyChannel, offset, out);
        }

        // Every bend this stage moved goes back to the centre - also one left behind on a
        // channel the solo track had while it was frozen (the centring there was held back).
        for (int ch = 0; ch < 16; ++ch)
            if (chanBend[ch] != kCentre)
                emitAlways (offset, 0xE0, ch, 0, 64, out);
    }

    srcActive = false;
    srcNote = -1;
    srcBend14 = kCentre;
    srcPressure = -1;
    sentBend14 = kCentre;
    sentPressure = -1;
    for (int k = 0; k < kDynCount; ++k)
        srcDyn[k] = sentDyn[k] = -1;
    blocked = false;
    settleCount = 0;
    settleTarget = -1;
}

//==============================================================================
void OutputStage::applySettings (const Settings& s, int offset, MidiEventList& out)
{
    Settings n = s;
    n.midiChannel    = clampi (n.midiChannel, 1, 16);
    n.triadChannel   = clampi (n.triadChannel, 1, 16);
    n.keyRoot        = scale::pitchClass (n.keyRoot);
    n.scaleMode      = scale::clampMode (n.scaleMode);
    n.voicing        = scale::clampVoicing (n.voicing);
    n.freeVoicing    = scale::cleanFreeMask (n.freeVoicing);
    n.voicingVoices  = scale::cleanFreeMask (n.voicingVoices);
    n.harmonyMode    = n.harmonyMode == HarmonyMode::Chromatic ? HarmonyMode::Chromatic : HarmonyMode::Diatonic;
    n.bendRangeSemis = clampf (n.bendRangeSemis, 0.1f, 96.0f);
    n.gateOffDb      = std::min (n.gateOffDb, n.gateDb);
    n.harmonySource  = chordsFor (n) ? HarmonySource::ExternalChords : HarmonySource::FixedKey;
    n.chordMode      = static_cast<ChordMode> (clampi (static_cast<int> (n.chordMode), 0, 3));
    n.hybridLockMs   = clampf (n.hybridLockMs, 150.0f, 1000.0f);
    lockHops = std::max (1, (int) std::lround (n.hybridLockMs * 0.001 * hopRate));

    if (! haveCfg)
    {
        cfg = n;
        haveCfg = true;
        scaleMask = filterMask (cfg);
        soloFreeze = cfg.freezeSolo ? Freeze::Armed : Freeze::Off;
        harmRefreeze = cfg.freezeHarmony && cfg.freezeStepMode;
        harmFreeze = cfg.freezeHarmony && ! harmRefreeze ? Freeze::Armed : Freeze::Off;
        if (cfg.mpe)
            sendMpeZone (15, offset, out);
        return;
    }

    applyFreeze (n, offset, out);

    const bool sourceChanged = n.harmonySource != cfg.harmonySource
                            || ((chordsFor (n) || chordsFor (cfg)) && n.chordMode != cfg.chordMode);
    const bool keyChanged = n.keyFilter != cfg.keyFilter || n.keyRoot != cfg.keyRoot || n.scaleMode != cfg.scaleMode
                         || n.pentatonic != cfg.pentatonic || n.pentaSustain != cfg.pentaSustain
                         || n.pentaFilter != cfg.pentaFilter || sourceChanged;
    const bool smartChanged = smartActive (n) != smartActive (cfg)
                           || (smartActive (n) && (n.smartChord != cfg.smartChord || n.smartMelodyTop != cfg.smartMelodyTop
                               || n.smartLeading != cfg.smartLeading || n.smartDrop2 != cfg.smartDrop2
                               || n.rootInHarmony != cfg.rootInHarmony));
    const bool triadChanged = smartChanged || n.triad != cfg.triad
                           || n.triadChannel != cfg.triadChannel || n.voicing != cfg.voicing
                           || n.harmonyMode != cfg.harmonyMode || harmonyMask (n) != harmonyMask (cfg) || sourceChanged;
    const bool mpeChanged = n.mpe != cfg.mpe;
    const bool channelChanged = mpeChanged || (! n.mpe && n.midiChannel != cfg.midiChannel);

    if (! keyChanged && ! triadChanged && ! channelChanged)
    {
        cfg = n;
        scaleMask = filterMask (cfg);
        return;
    }

    flushTails (offset, out);                         // R8f

    if (mpeChanged)
    {
        // R5d: the solo track changes its channels. Everything there ends where it was started.
        endVoice (old, offset, out);
        endVoice (cur, offset, out);
        blocked = srcActive;

        const int harmonyChannel = cfg.triadChannel - 1;
        for (int ch = 0; ch < 16; ++ch)
        {
            const bool solo = cfg.mpe ? ch >= 1 : ch == cfg.midiChannel - 1;
            if (solo && chanBend[ch] != kCentre && ! (cfg.triad && ch == harmonyChannel))
                emit (Track::Solo, offset, 0xE0, ch, 0, 64, out);
        }

        sendMpeZone (n.mpe ? 15 : 0, offset, out);
        sentBend14 = n.mpe ? kCentre : chanBend[n.midiChannel - 1];
        sentPressure = -1;
    }

    // A harmony setting changed, but the voices that sound are the ones wanted: they carry on.
    bool keepHarmony = false;
    if (triadChanged && ! channelChanged && harmActive && cur.note >= 0 && n.triad && n.triadChannel == cfg.triadChannel)
    {
        const scale::Voices wanted = voicesFor (harmRoot, n, targetsFor (harmRoot, n));
        keepHarmony = wanted.count == triadCount_ && triadChan == n.triadChannel - 1;
        for (int i = 0; keepHarmony && i < wanted.count; ++i)
            keepHarmony = wanted.notes[i] == triadNotes[i];
    }

    // What was started under the old settings ends on the old channels.
    if ((triadChanged || channelChanged) && ! keepHarmony)
    {
        endTriad (offset, out);

        // The second channel gets its controllers back when it is left.
        const bool mirrorsAfter = n.triad && (n.mpe || n.triadChannel != n.midiChannel);
        if (! mirrorsAfter || n.triadChannel != cfg.triadChannel)
            neutraliseTriadChannel (cfg.triadChannel - 1, offset, out);
    }

    if ((keyChanged || channelChanged) && cur.note >= 0 && cur.held)
        endVoice (cur, offset, out);

    cfg = n;
    scaleMask = filterMask (cfg);

    // R9e: no harmony is waiting for a chord once the harmony is off or the main channel changed.
    if (channelChanged || ! cfg.triad)
        harmWaiting = false;

    if (keyChanged)
    {
        settleCount = 0;
        settleTarget = -1;

        if (cur.note >= 0 && ! allowed (cur.note))
        {
            endVoice (cur, offset, out);
            blocked = srcActive;
        }
    }

    // R6/R1e: the harmony has taken the member channel of the main note. That note
    // moves to a free channel at once (a held one ends, R3 applies from then on).
    if (triadChanged && cfg.mpe && cfg.triad && cur.note >= 0 && cur.channel == cfg.triadChannel - 1)
    {
        const Voice moved = cur;
        endVoice (cur, offset, out);
        if (moved.held)
            blocked = srcActive;
        else
            startMain (moved.note, velocity, moved.src, allocChannel(), offset, out);
    }

    // On a channel change the tracker ends its note in this very hop: no new harmony for it.
    // 2.4 (R5e): a key change by Auto-Scale with a note starting in this hop leaves the sounding
    // harmony to end with its note.
    const bool keyOnly = keyChanged && ! triadChanged && ! channelChanged;
    const bool r5e = keyOnly && keyWithNote && harmActive;
    harmKeyStale = cur.note >= 0 && ! channelChanged && r5e;
    if (cur.note >= 0 && ! channelChanged && ! r5e)
    {
        if (! cfg.triad)
        {
            endTriad (offset, out);
        }
        else if (harmActive)
        {
            // A change of the harmony settings decides the chord targets again (R9b), as a new start would.
            const bool targets = triadChanged ? targetsFor (harmRoot, cfg) : harmTargets;
            if (sameVoices (voicesFor (harmRoot, cfg, targets)))
            {
                harmTargets = targets;
            }
            else
            {
                endTriad (offset, out);
                startTriad (offset, out);
            }
        }
        else
        {
            beginHarmony (offset, out);
        }
    }
}

void OutputStage::applyFreeze (const Settings& n, int offset, MidiEventList& out)
{
    if (n.freezeSolo != cfg.freezeSolo)
    {
        if (! n.freezeSolo)
            releaseSolo (offset, out);
        else if (cur.note >= 0)
            captureSolo (offset, out);
        else
            soloFreeze = Freeze::Armed;
    }

    // Switching from an armed Hold to Step must never take a future
    // note. A sounding frozen chord survives switching modes.
    if (n.freezeStepMode && harmFreeze == Freeze::Armed)
        harmFreeze = Freeze::Off;
    if (n.freezeHarmony && (n.freezeHarmonyStep != cfg.freezeHarmonyStep
                            || (n.freezeStepMode && ! cfg.freezeHarmony)))
        harmRefreeze = true;
    else if (n.freezeHarmony != cfg.freezeHarmony)
    {
        if (! n.freezeHarmony)
            releaseHarmony (offset, out);
        else if (triadCount_ > 0)
            captureHarmony (offset, out);
        else
            harmFreeze = Freeze::Armed;
    }

    cfg.freezeSolo = n.freezeSolo;
    cfg.freezeHarmony = n.freezeHarmony;
    cfg.freezeHarmonyStep = n.freezeHarmonyStep;
}

//==============================================================================
void OutputStage::handle (const MidiEvent& e, bool noteOnAhead, float levelDb, int offset, MidiEventList& out)
{
    const int status = e.bytes[0] & 0xF0, channel = e.bytes[0] & 0x0F;
    const int data1 = e.bytes[1] & 0x7F, data2 = e.bytes[2] & 0x7F;

    if (status == 0x90 && data2 > 0)
    {
        srcActive = true;
        srcNote = data1;
        srcVelocity = data2;
        blocked = false;

        if (allowed (data1))
        {
            if (old.note >= 0)
                endVoice (old, offset, out);

            if (cur.note >= 0)
            {
                const bool sharedChannel = cfg.triad && ! mirror();
                if (cur.held || cur.note == data1 || sharedChannel)
                {
                    endVoice (cur, offset, out);      // off first, then the new note
                }
                else
                {
                    // Legato from the tracker: new note on, then its note-off for the old one.
                    // R4g: a harmony the glissando lock holds carries on with the new note.
                    if (! harmonyHeld())
                        endTriad (offset, out, overlapHops(), false);
                    old = cur;
                    cur = Voice();
                }
            }
            startMain (data1, data2, data1, cfg.mpe ? allocChannel() : channel, offset, out);
        }
        else
        {
            blocked = true;
            if (cur.note >= 0 && ! cur.held)
            {
                if (canHold())
                    beginHold (offset, out);
                else
                    endVoice (cur, offset, out);
            }
        }
        return;
    }

    if (status == 0x80 || status == 0x90)
    {
        if (old.note >= 0 && old.src == data1)
        {
            endVoice (old, offset, out, overlapHops(), cfg.mpe);      // R8a
        }
        else if (cur.note >= 0 && ! cur.held && cur.src == data1)
        {
            if (canHold() && levelDb >= cfg.gateOffDb)
                beginHold (offset, out);
            else
                endVoice (cur, offset, out, releaseHops(), true);     // R8b
        }
        // else: this note was never sent

        if (data1 == srcNote)
        {
            srcActive = false;
            blocked = false;
        }
        return;
    }

    if (status == 0xE0)
    {
        srcBend14 = data1 | (data2 << 7);

        if (cur.note >= 0 && cur.held)
            return;                                   // R2: a held note is not bent

        if (cfg.mpe)
        {
            if (cur.note >= 0 && ! noteOnAhead)
                forwardBend (offset, out);            // R6: on the channel of the note it belongs to
            return;
        }

        if (cur.note >= 0 && cur.src != cur.note)
        {
            forwardBend (offset, out);                // R3: re-centred on the note that sounds
            return;
        }

        if (soloFreeze != Freeze::On && ! heldBack (Track::Solo, status, channel, data1))
            append (e, out);                          // R0: exactly as it came
        sentBend14 = srcBend14;
        mirrorBend (offset, out);
        return;
    }

    if (status == 0xB0)
    {
        const int k = dynIndex (data1);

        if (! cfg.mpe)
        {
            if (soloFreeze != Freeze::On && ! heldBack (Track::Solo, status, channel, data1))
                append (e, out);
        }
        else if (k < 0)
        {
            emit (Track::Solo, offset, 0xB0, 0, data1, data2, out);
        }
        else if (noteOnAhead)
        {
            srcPressure = data2;                      // sent in startMain, on the new channel
        }
        else if (cur.note >= 0)
        {
            emit (Track::Solo, offset, 0xB0, cur.channel, data1, data2, out);
            if (data2 != sentPressure)
                emit (Track::Solo, offset, 0xD0, cur.channel, data2, 0, out);
            sentPressure = srcPressure = data2;
        }
        else
        {
            // The tracker hands a controller back after the note: it goes where the note was.
            emit (Track::Solo, offset, 0xB0, lastMainChannel, data1, data2, out);
            srcPressure = -1;
        }

        if (k >= 0)
        {
            srcDyn[k] = sentDyn[k] = data2;
            mirrorDynamics (k, data2, offset, out);
        }
        return;
    }

    if (soloFreeze != Freeze::On)
        append (e, out);
}

//==============================================================================
void OutputStage::startMain (int note, int vel, int srcNoteFor, int channel, int offset, MidiEventList& out)
{
    velocity = clampi (vel, 1, 127);
    cur.note = note;
    cur.channel = channel & 0x0F;
    cur.src = srcNoteFor;
    cur.held = false;
    cur.born = hopCounter;
    lastMainChannel = cur.channel;

    if (soloFreeze != Freeze::On)
        stopFades (cur.channel, offset, out);         // R8c

    // What the channel really has: a bend may have been held back while a note rang on there.
    sentBend14 = chanBend[cur.channel];

    if (cfg.mpe)
    {
        // R6: a channel of its own. It is brought to the tracker's state before the note starts.

        for (int k = 0; k < kDynCount; ++k)
        {
            const int have = chanDyn[cur.channel][k] >= 0 ? chanDyn[cur.channel][k] : kDynNeutral[k];
            if (srcDyn[k] >= 0 && srcDyn[k] != have)
                emit (Track::Solo, offset, 0xB0, cur.channel, kDynNumber[k], srcDyn[k], out);
        }

        if (srcPressure >= 0 && chanPressure[cur.channel] != srcPressure)
            emit (Track::Solo, offset, 0xD0, cur.channel, srcPressure, 0, out);
        sentPressure = srcPressure;
    }

    forwardBend (offset, out);
    emit (Track::Solo, offset, 0x90, cur.channel, note, velocity, out);

    if (soloFreeze == Freeze::Armed)
        captureSolo (offset, out);                    // R7a

    beginHarmony (offset, out);
}

void OutputStage::endVoice (Voice& v, int offset, MidiEventList& out, int tailHops, bool fade)
{
    if (&v == &cur)
        harmWaiting = false;                          // R9e: the note ended, nothing starts

    if (v.note < 0)
        return;

    if (shortNote (v.born))
        tailHops = 0;                                 // R8g: a short note is not stretched

    // R8: the note rings on instead of ending - unless it is not really sounding (frozen track, R7).
    // No fade on a channel that holds frozen harmony notes (R4f): they would be faded too (R7).
    if (tailHops > 0 && soloFreeze != Freeze::On && ! frozenHas (v.channel, v.note))
        startTail (v.channel, &v.note, 1, tailHops,
                   fade && ! (harmFreeze == Freeze::On && harmDroneCount > 0 && harmDroneChan == v.channel), offset, out);
    else
        emit (Track::Solo, offset, 0x80, v.channel, v.note, 0, out);

    const bool wasCurrent = &v == &cur;
    v = Voice();

    if (wasCurrent)
        endTriad (offset, out, tailHops, fade);
}

void OutputStage::beginHold (int offset, MidiEventList& out)
{
    cur.held = true;

    // The note goes back to its own pitch at once, and so does a harmony that had followed the bend (R4c).
    const bool rootMoved = mirror() && harmActive && harmRoot != cur.note;
    if (rootMoved)
        endTriad (offset, out);

    if (sentBend14 != kCentre)
        sendBend (kCentre, offset, out);

    if (rootMoved)
    {
        harmRoot = cur.note;
        startTriad (offset, out);
    }
}

void OutputStage::sendBend (int value14, int offset, MidiEventList& out)
{
    value14 = clampi (value14, 0, 16383);
    const int channel = cur.note >= 0 ? cur.channel : cfg.midiChannel - 1;
    emit (Track::Solo, offset, 0xE0, channel, value14 & 0x7F, (value14 >> 7) & 0x7F, out);
    sentBend14 = value14;
    mirrorBend (offset, out);
}

void OutputStage::forwardBend (int offset, MidiEventList& out)
{
    int value = srcBend14;
    if (cur.note >= 0 && cur.src != cur.note)
    {
        const float semis = (float) (srcBend14 - kCentre) / 8192.0f * cfg.bendRangeSemis + (float) (cur.src - cur.note);
        value = clampi (kCentre + (int) std::lround (semis / cfg.bendRangeSemis * 8192.0f), 0, 16383);
    }

    if (value != sentBend14)
        sendBend (value, offset, out);
}

void OutputStage::syncSolo (int channel, int offset, MidiEventList& out)
{
    if (chanBend[channel] != sentBend14)
        emit (Track::Solo, offset, 0xE0, channel, sentBend14 & 0x7F, (sentBend14 >> 7) & 0x7F, out);

    for (int k = 0; k < kDynCount; ++k)
        if (sentDyn[k] >= 0 && chanDyn[channel][k] != sentDyn[k])
            emit (Track::Solo, offset, 0xB0, channel, kDynNumber[k], sentDyn[k], out);

    if (cfg.mpe && sentPressure >= 0 && chanPressure[channel] != sentPressure)
        emit (Track::Solo, offset, 0xD0, channel, sentPressure, 0, out);
}

//==============================================================================
// Harmony

float OutputStage::harmonyPitch() const noexcept
{
    if (cur.note < 0)
        return 0.0f;

    // A held note, or one the tracker has left, sounds where it was started.
    if (cur.held || ! srcActive || cur.src != srcNote)
        return (float) cur.note;

    return (float) srcNote + (float) (srcBend14 - kCentre) / 8192.0f * cfg.bendRangeSemis;
}

int OutputStage::harmonyBend() const noexcept
{
    return kCentre;                                   // R4e (2.2): the harmony channel is never bent
}

void OutputStage::mirrorBend (int offset, MidiEventList& out)
{
    if (! mirror())
        return;

    const int value = harmonyBend();
    if (value == triadBend14)
        return;

    emit (Track::Harmony, offset, 0xE0, cfg.triadChannel - 1, value & 0x7F, (value >> 7) & 0x7F, out);
    triadBend14 = value;
    triadBendMoved = value != kCentre;
}

void OutputStage::mirrorDynamics (int k, int value, int offset, MidiEventList& out)
{
    if (! mirror())
        return;

    value = harmonyController (value);
    emit (Track::Harmony, offset, 0xB0, cfg.triadChannel - 1, kDynNumber[k], value, out);
    triadDyn[k] = value;
    triadDynMoved[k] = value != kDynNeutral[k];
}

int OutputStage::harmonyController (int value) const noexcept
{
    // R4i: MIDI 1.0 CCs affect the whole channel. When the unison is
    // present, use per-note velocity for the offset. Lower Zone also
    // scales the companions' CCs after channel assignment.
    const bool mayPlayRoot = cfg.rootInHarmony && (cfg.lowerZone() || smartActive (cfg)
        || chordsOn() || (harmonyMask (cfg) & scale::maskBit (0)) != 0);
    return mayPlayRoot ? value : forHarmony (value);
}

int OutputStage::forHarmony (int value) const noexcept
{
    // Settings::harmonyOffset: the harmony is this much softer than the played note.
    const float factor = 1.0f + clampf (cfg.harmonyOffset, -0.5f, 0.0f);
    return factor >= 1.0f ? value : clampi ((int) std::lround ((float) value * factor), 0, 127);
}

void OutputStage::beginHarmony (int offset, MidiEventList& out)
{
    harmWaiting = false;
    if (! cfg.triad || cur.note < 0 || harmActive)
        return;                                       // harmActive: held through a legato change (R4g)

    // R9e: keys are being struck - the harmony waits for that chord, the main note does not.
    if (chordsOn() && chordNow.gathering)
    {
        harmWaiting = true;
        return;
    }

    harmCand = -1;
    harmCount = 0;

    if (! mirror())
    {
        harmRoot = cur.note;                          // R4f
        startTriad (offset, out);
        return;
    }

    // R4b: at once, on the semitone nearest to the pitch. Waiting for the pitch to
    // settle first (as 1.4.0 did) made the harmony up to 30 ms late and gained
    // nothing: the nearest semitone is the same before and after.
    harmRoot = clampi ((int) std::lround (harmonyPitch()), 0, 127);
    startTriad (offset, out);
}

void OutputStage::updateHarmony (int offset, MidiEventList& out)
{
    if (! cfg.triad || cur.note < 0)
        return;

    if (! mirror())
    {
        if (harmActive)
            countLock (offset, out);                  // R4f: the root is the main note itself
        return;
    }

    const float pitch = harmonyPitch();
    const int nearest = clampi ((int) std::lround (pitch), 0, 127);

    if (! harmActive)
        return;

    // R4g: the glissando lock holds the root; a finger step takes it along at once.
    const bool held = harmonyHeld();
    const bool step = cfg.glissLock && gliss.stepped() && nearest != harmRoot;

    if (held || (! step && std::abs (pitch - (float) harmRoot) <= 0.5f + kHarmonyHysteresis))
    {
        harmCand = -1;
        harmCount = 0;
        countLock (offset, out);                      // the root stays
        return;
    }

    if (nearest != harmCand)
    {
        harmCand = nearest;
        harmCount = 0;
    }

    if (++harmCount >= settleHops || step)            // R4c
    {
        endTriad (offset, out, overlapHops(), false);
        harmRoot = nearest;
        harmCand = -1;
        harmCount = 0;
        startTriad (offset, out);
        countLock (offset, out);                      // counted from the new start, as at a note-on
    }
}

void OutputStage::startTriad (int offset, MidiEventList& out)
{
    if (! cfg.triad || cur.note < 0 || harmActive)
        return;

    const bool ownChannel = mirror();
    harmTargets = targetsFor (harmRoot, cfg);         // R9b: decided whenever the harmony starts
    lockCount = 0;
    const scale::Voices v = voicesFor (harmRoot, cfg, harmTargets, &priorSmart);
    triadChan = cfg.triadChannel - 1;
    harmActive = true;
    harmBorn = hopCounter;

    if (harmFreeze != Freeze::On)
        stopFades (triadChan, offset, out);           // R8c

    if (ownChannel)
    {
        // The second channel starts at the same pitch and loudness as the first.
        // Compared with what the channel really has as well: it may have been bent by
        // something else (a main note before it, in mpe).
        const int bend = harmonyBend();
        if (triadBend14 != bend || (harmFreeze != Freeze::On && chanBend[triadChan] != bend))
        {
            emit (Track::Harmony, offset, 0xE0, triadChan, bend & 0x7F, (bend >> 7) & 0x7F, out);
            triadBend14 = bend;
            triadBendMoved = bend != kCentre;
        }

        for (int k = 0; k < kDynCount; ++k)
        {
            const int wanted = sentDyn[k] >= 0 ? harmonyController (sentDyn[k]) : -1;
            if (wanted >= 0 && triadDyn[k] != wanted)
            {
                emit (Track::Harmony, offset, 0xB0, triadChan, kDynNumber[k], wanted, out);
                triadDyn[k] = wanted;
                triadDynMoved[k] = wanted != kDynNeutral[k];
            }
        }
    }

    for (int i = 0; i < v.count && i < scale::kMaxVoices; ++i)
    {
        const int note = v.notes[i];
        emit (Track::Harmony, offset, 0x90, triadChan, note, harmonyVelocity (note), out);
        triadNotes[triadCount_++] = note;
    }

    if (harmFreeze == Freeze::Armed && triadCount_ > 0)
        captureHarmony (offset, out);                 // R7a
}

void OutputStage::endTriad (int offset, MidiEventList& out, int tailHops, bool fade)
{
    if (shortNote (harmBorn))
        tailHops = 0;                                 // R8g

    if (tailHops > 0 && harmFreeze != Freeze::On)
    {
        // R8: the voices ring on. A voice a frozen note stands for (R7e) is not sounding by itself.
        int ringing[scale::kMaxVoices];
        int count = 0;
        for (int i = 0; i < triadCount_; ++i)
            if (! frozenHas (triadChan, triadNotes[i]))
                ringing[count++] = triadNotes[i];

        // R7e: no fade on a channel that holds a frozen solo note - it would fade that note as well.
        const bool canFade = fade && ! (soloFreeze == Freeze::On && soloDrone.channel == triadChan);
        startTail (triadChan, ringing, count, tailHops, canFade, offset, out);
    }
    else
    {
        for (int i = 0; i < triadCount_; ++i)
            emit (Track::Harmony, offset, 0x80, triadChan, triadNotes[i], 0, out);
    }

    triadCount_ = 0;
    harmActive = false;
}

void OutputStage::neutraliseTriadChannel (int channel, int offset, MidiEventList& out)
{
    if (triadBendMoved)
        emit (Track::Harmony, offset, 0xE0, channel, 0, 64, out);

    for (int k = 0; k < kDynCount; ++k)
    {
        if (triadDynMoved[k])
            emit (Track::Harmony, offset, 0xB0, channel, kDynNumber[k], kDynNeutral[k], out);

        triadDynMoved[k] = false;
        triadDyn[k] = -1;
    }

    triadBendMoved = false;
    triadBend14 = kCentre;
}

void OutputStage::handBackChannel (int channel, int offset, MidiEventList& out)
{
    if (chanBend[channel] != kCentre)
        emitAlways (offset, 0xE0, channel, 0, 64, out);

    for (int k = 0; k < kDynCount; ++k)
        if (chanDyn[channel][k] >= 0 && chanDyn[channel][k] != kDynNeutral[k])
            emitAlways (offset, 0xB0, channel, kDynNumber[k], kDynNeutral[k], out);
}

//==============================================================================
// Freeze (R7)

void OutputStage::captureSolo (int offset, MidiEventList& out)
{
    if (old.note >= 0)
        endVoice (old, offset, out);                  // its note-off would be swallowed otherwise

    flushTailsOn (cur.channel, offset, out);
    soloDrone = cur;
    soloFreeze = Freeze::On;
}

void OutputStage::releaseSolo (int offset, MidiEventList& out)
{
    const bool wasOn = soloFreeze == Freeze::On;
    soloFreeze = Freeze::Off;
    if (! wasOn)
        return;

    const Voice drone = soloDrone;
    soloDrone = Voice();

    // Still (or again) on the frozen note: it simply carries on. So does a note the harmony has there (R7e).
    const bool same = cur.note >= 0 && cur.note == drone.note && cur.channel == drone.channel;
    if (! same && ! harmonyHas (drone.channel, drone.note))
        emitAlways (offset, 0x80, drone.channel, drone.note, 0, out);

    if (cur.note >= 0)
    {
        syncSolo (cur.channel, offset, out);
        if (! same)
            emit (Track::Solo, offset, 0x90, cur.channel, cur.note, velocity, out);
    }
    else if (! cfg.mpe)
    {
        syncSolo (cfg.midiChannel - 1, offset, out);
    }

    // What the harmony could not send on the frozen note's channel (R7e) is made up now.
    const int harmonyChannel = cfg.triadChannel - 1;
    if (mirror() && harmFreeze != Freeze::On && harmonyChannel == drone.channel)
    {
        if (chanBend[harmonyChannel] != triadBend14)
            emit (Track::Harmony, offset, 0xE0, harmonyChannel, triadBend14 & 0x7F, (triadBend14 >> 7) & 0x7F, out);

        for (int k = 0; k < kDynCount; ++k)
            if (triadDyn[k] >= 0 && chanDyn[harmonyChannel][k] != triadDyn[k])
                emit (Track::Harmony, offset, 0xB0, harmonyChannel, kDynNumber[k], triadDyn[k], out);
    }
}

void OutputStage::captureHarmony (int offset, MidiEventList& out)
{
    flushTailsOn (triadChan, offset, out);

    harmDroneCount = triadCount_;
    harmDroneChan = triadChan;
    harmDroneRoot = harmRoot;
    for (int i = 0; i < triadCount_; ++i)
        harmDrone[i] = triadNotes[i];

    harmFreeze = Freeze::On;
    ++harmTakes;   // 2.3
}

void OutputStage::releaseHarmony (int offset, MidiEventList& out)
{
    const bool wasOn = harmFreeze == Freeze::On;
    harmFreeze = Freeze::Off;
    harmRefreeze = false;   // 2.3
    if (! wasOn)
        return;

    bool same = triadCount_ > 0 && triadCount_ == harmDroneCount && triadChan == harmDroneChan;
    for (int i = 0; same && i < triadCount_; ++i)
        same = triadNotes[i] == harmDrone[i];

    if (! same)
        for (int i = 0; i < harmDroneCount; ++i)
            if (! soloHas (harmDroneChan, harmDrone[i]))   // R7e: the solo track has this very note
                emitAlways (offset, 0x80, harmDroneChan, harmDrone[i], 0, out);

    const int droneChannel = harmDroneChan;
    const int harmonyChannel = cfg.triadChannel - 1;
    harmDroneCount = 0;

    if (! (mirror() && droneChannel == harmonyChannel) && (cfg.mpe || droneChannel != cfg.midiChannel - 1))
        handBackChannel (droneChannel, offset, out);  // the harmony has left this channel meanwhile (R5b)

    if (mirror())
    {
        // The harmony's channel (the same or a new one): bring it to where the harmony is now (R7c).
        if (chanBend[harmonyChannel] != triadBend14)
            emitAlways (offset, 0xE0, harmonyChannel, triadBend14 & 0x7F, (triadBend14 >> 7) & 0x7F, out);

        for (int k = 0; k < kDynCount; ++k)
            if (triadDyn[k] >= 0 && chanDyn[harmonyChannel][k] != triadDyn[k])
                emitAlways (offset, 0xB0, harmonyChannel, kDynNumber[k], triadDyn[k], out);
    }

    if (! same)
        for (int i = 0; i < triadCount_; ++i)
            emit (Track::Harmony, offset, 0x90, triadChan, triadNotes[i], harmonyVelocity (triadNotes[i]), out);
}

//==============================================================================
// Ringing on (R8)

int OutputStage::overlapHops() const noexcept
{
    return (int) std::lround (clampf (cfg.overlapMs, 0.0f, 1500.0f) * 0.001 * hopRate);
}

int OutputStage::releaseHops() const noexcept
{
    return (int) std::lround (clampf (cfg.releaseMs, 0.0f, 3000.0f) * 0.001 * hopRate);
}

int OutputStage::harmonyVelocity (int note) const noexcept
{
    return std::max (1, note == harmRoot ? velocity : forHarmony (velocity));
}

bool OutputStage::tailOn (int channel) const noexcept
{
    for (const Tail& t : tails)
        if (t.active && t.channel == channel)
            return true;
    return false;
}

/** The expression value the channel should have when nothing is fading there. */
int OutputStage::liveExpression (int channel) const noexcept
{
    constexpr int k = 2;   // index of controller 11 among the dynamics controllers

    if (mirror() && channel == cfg.triadChannel - 1)
        return triadDyn[k] >= 0 ? triadDyn[k] : kDynNeutral[k];

    const bool solo = cur.note >= 0 ? cur.channel == channel : (! cfg.mpe && channel == cfg.midiChannel - 1);
    return solo && sentDyn[k] >= 0 ? sentDyn[k] : kDynNeutral[k];
}

void OutputStage::startTail (int channel, const int* notes, int count, int hops, bool fade, int offset, MidiEventList& out)
{
    if (count <= 0)
        return;

    Tail* slot = nullptr;
    for (Tail& t : tails)
    {
        if (! t.active)
        {
            slot = &t;
            break;
        }
    }

    if (slot == nullptr)
    {
        // All in use: the one that has least left gives way.
        slot = &tails[0];
        for (Tail& t : tails)
            if (t.total - t.hops < slot->total - slot->hops)
                slot = &t;
        finishTail (*slot, offset, out);
    }

    // One fade per channel: the controller can only follow the newest. What rings there
    // already is faded with it, so it ends with it too - it must not come back at full level
    // when the controller is restored.
    if (fade)
        for (Tail& t : tails)
            if (t.active && t.channel == channel)
            {
                t.fade = false;
                t.total = std::min (t.total, t.hops + std::max (1, hops));
            }

    Tail& t = *slot;
    t.active = true;
    t.channel = channel;
    t.count = std::min (count, scale::kMaxVoices);
    for (int i = 0; i < t.count; ++i)
        t.notes[i] = notes[i];
    t.hops = 0;
    t.total = std::max (1, hops);
    t.fade = fade;
    t.startValue = chanDyn[channel][2] >= 0 ? chanDyn[channel][2] : kDynNeutral[2];
    t.lastValue = t.startValue;
    // R8c: with mpe the loudness of a note may hang on its channel pressure, so that is faded too.
    t.startPressure = fade && cfg.mpe ? chanPressure[channel] : -1;
    t.lastPressure = t.startPressure;
}

void OutputStage::finishTail (Tail& t, int offset, MidiEventList& out)
{
    if (! t.active)
        return;

    for (int i = 0; i < t.count; ++i)
        if (! frozenHas (t.channel, t.notes[i]))      // R7e
            emitAlways (offset, 0x80, t.channel, t.notes[i], 0, out);

    const bool faded = t.fade;
    const int channel = t.channel;
    t = Tail();

    // The channel gets back what it would have had without the fade - once everything that
    // was faded with it there has ended, so no note-off goes out at the restored level.
    if (faded)
    {
        for (Tail& other : tails)
            if (other.active && other.channel == channel)
                finishTail (other, offset, out);

        const int value = liveExpression (channel);
        if (chanDyn[channel][2] != value)
            emitAlways (offset, 0xB0, channel, kFadeController, value, out);
    }

    if (tailOn (channel))
        return;

    // ...and the bend and controller 11 that were held back (R8e), where no note of that track sounds now.
    if (mirror() && channel == cfg.triadChannel - 1)
    {
        if (! harmActive && harmFreeze != Freeze::On && chanBend[channel] != triadBend14)
            emitAlways (offset, 0xE0, channel, triadBend14 & 0x7F, (triadBend14 >> 7) & 0x7F, out);
        if (! harmActive && harmFreeze != Freeze::On && triadDyn[2] >= 0 && chanDyn[channel][2] != triadDyn[2])
            emitAlways (offset, 0xB0, channel, kFadeController, triadDyn[2], out);
    }
    else if (! cfg.mpe && channel == cfg.midiChannel - 1)
    {
        if (cur.note < 0 && soloFreeze != Freeze::On && chanBend[channel] != sentBend14)
            emitAlways (offset, 0xE0, channel, sentBend14 & 0x7F, (sentBend14 >> 7) & 0x7F, out);
        if (cur.note < 0 && soloFreeze != Freeze::On && sentDyn[2] >= 0 && chanDyn[channel][2] != sentDyn[2])
            emitAlways (offset, 0xB0, channel, kFadeController, sentDyn[2], out);
    }
}

void OutputStage::advanceTails (int offset, MidiEventList& out)
{
    for (Tail& t : tails)
    {
        if (! t.active)
            continue;

        ++t.hops;

        if (t.fade)
        {
            const int value = t.startValue * std::max (0, t.total - t.hops) / t.total;
            if (value != t.lastValue)
            {
                emitAlways (offset, 0xB0, t.channel, kFadeController, value, out);
                t.lastValue = value;
            }

            if (t.startPressure > 0)
            {
                const int pressure = t.startPressure * std::max (0, t.total - t.hops) / t.total;
                if (pressure != t.lastPressure)
                {
                    emitAlways (offset, 0xD0, t.channel, pressure, 0, out);
                    t.lastPressure = pressure;
                }
            }
        }

        if (t.hops >= t.total)
            finishTail (t, offset, out);
    }
}

void OutputStage::stopFades (int channel, int offset, MidiEventList& out)
{
    // R8c: a new note on this channel. What rings on there stops fading - the
    // controller is the new note's now - and has the overlap time left at most.
    // Controller 11 may also have been held back behind a tail that did not fade (R8e).
    const int limit = overlapHops();
    bool upToDate = soloFreeze == Freeze::On && soloDrone.channel == channel;   // R7e: not onto a frozen solo note

    for (Tail& t : tails)
    {
        if (! t.active || t.channel != channel)
            continue;

        if (t.fade || ! upToDate)
        {
            t.fade = false;
            upToDate = true;
            const int value = liveExpression (channel);
            const int have = chanDyn[channel][2] >= 0 ? chanDyn[channel][2] : kDynNeutral[2];
            if (have != value)
                emitAlways (offset, 0xB0, channel, kFadeController, value, out);
        }

        t.total = std::min (t.total, t.hops + limit);
        if (t.hops >= t.total)
            finishTail (t, offset, out);
    }
}

void OutputStage::takeFromTails (int channel, int note, int offset, MidiEventList& out)
{
    for (Tail& t : tails)
    {
        if (! t.active || t.channel != channel)
            continue;

        for (int i = 0; i < t.count; ++i)
        {
            if (t.notes[i] != note)
                continue;

            MidiEvent e;
            e.sampleOffset = offset;
            e.size = 3;
            e.bytes[0] = (uint8_t) (0x80 | channel);
            e.bytes[1] = (uint8_t) note;
            e.bytes[2] = 0;
            append (e, out);

            t.notes[i] = t.notes[--t.count];
            --i;
        }

        if (t.count == 0)
            finishTail (t, offset, out);
    }
}

void OutputStage::flushTails (int offset, MidiEventList& out)
{
    for (Tail& t : tails)
        finishTail (t, offset, out);
}

void OutputStage::flushTailsOn (int channel, int offset, MidiEventList& out)
{
    for (Tail& t : tails)
        if (t.active && t.channel == channel)
            finishTail (t, offset, out);
}

//==============================================================================
// Second note (R10, 2.2 beta)

void OutputStage::updateSecond (int offset, MidiEventList& out)
{
    // 2.3: on its own channel (doubleChannel) or on the main channel; on its own channel it belongs
    // to the main voice, so "MIDI-Hauptstimme" aus silences it too
    const bool own = cfg.doubleChannel >= 1 && cfg.doubleChannel <= 16 && cfg.doubleChannel != cfg.midiChannel;
    const int channel = own ? cfg.doubleChannel - 1 : cfg.midiChannel - 1;
    const int wanted = secondWanted;
    int note = -1;

    if (cfg.doubleString && ! cfg.mpe && (! own || cfg.midiMain) && cur.note >= 0 && ! cur.held && soloFreeze != Freeze::On
        && wanted >= 0 && wanted <= 127 && wanted != cur.note && ! soloHas (channel, wanted)
        && ! harmonyHas (channel, wanted) && ! frozenHas (channel, wanted) && allowed (wanted))
        note = wanted;

    // Its harmony: octave voices only (R4h), without what the main note's harmony has.
    // While the harmony is frozen, its voices stay as they are (part of the frozen chord).
    const bool harmFrozen = harmFreeze == Freeze::On && cfg.doubleString && ! cfg.mpe;
    int voices[scale::kMaxVoices];
    int count = 0;
    const int harmonyChannel = cfg.triadChannel - 1;
    if (note >= 0 && mirror() && harmActive && ! harmFrozen && triadChan == harmonyChannel)
    {
        const scale::Voices v = voicesFor (note, cfg, false);
        for (int i = 0; i < v.count; ++i)
            if (! harmonyHas (harmonyChannel, v.notes[i]) && ! frozenHas (harmonyChannel, v.notes[i])
                && ! (channel == harmonyChannel && v.notes[i] == note))   // 2.3: the second note itself sounds there
                voices[count++] = v.notes[i];
    }

    // What goes ends first, on the channel it was started on.
    for (int i = 0; i < secondHarmCount; ++i)
    {
        bool stays = false;
        if (secondHarmChan == harmonyChannel)
            for (int k = 0; k < count && ! stays; ++k)
                stays = voices[k] == secondHarm[i];
        if (! stays && ! harmFrozen)
        {
            emitAlways (offset, 0x80, secondHarmChan, secondHarm[i], 0, out);
            secondHarm[i] = secondHarm[--secondHarmCount];
            --i;
        }
    }

    if (second.note >= 0 && (second.note != note || second.channel != channel))
    {
        emitAlways (offset, 0x80, second.channel, second.note, 0, out);
        second = Voice();
    }

    if (note >= 0 && second.note < 0)
    {
        secondVel = clampi (secondWantedVel > 0 ? secondWantedVel : velocity, 1, 127);
        // 2.3: a key its (frozen) harmony holds on this channel goes to the second note: the harmony's
        // ends first, never the same key twice (its note-off would later end the second note)
        for (int i = 0; i < secondHarmCount && secondHarmChan == channel; ++i)
            if (secondHarm[i] == note)
            {
                emitAlways (offset, 0x80, channel, note, 0, out);
                secondHarm[i] = secondHarm[--secondHarmCount];
                break;
            }
        emitAlways (offset, 0x90, channel, note, secondVel, out);
        second.note = note;
        second.channel = channel;
        second.born = hopCounter;
    }

    for (int k = 0; k < count; ++k)
    {
        bool sounds = false;
        for (int i = 0; i < secondHarmCount && ! sounds; ++i)
            sounds = secondHarm[i] == voices[k];
        if (! sounds && secondHarmCount < scale::kMaxVoices)
        {
            emitAlways (offset, 0x90, harmonyChannel, voices[k], std::max (1, voices[k] == note ? secondVel : forHarmony (secondVel)), out);
            secondHarm[secondHarmCount++] = voices[k];
            secondHarmChan = harmonyChannel;
        }
    }
}

void OutputStage::endSecond (int offset, MidiEventList& out)
{
    for (int i = 0; i < secondHarmCount; ++i)
        emitAlways (offset, 0x80, secondHarmChan, secondHarm[i], 0, out);
    secondHarmCount = 0;

    if (second.note >= 0)
        emitAlways (offset, 0x80, second.channel, second.note, 0, out);
    second = Voice();
}

void OutputStage::takeFromSecond (int channel, int note, int offset, MidiEventList& out)
{
    // R10: a main track starts a note the second note (or its harmony) has: off first.
    if (second.note == note && second.channel == channel)
    {
        second = Voice();
        emitAlways (offset, 0x80, channel, note, 0, out);
    }

    for (int i = 0; i < secondHarmCount; ++i)
    {
        if (secondHarmChan == channel && secondHarm[i] == note)
        {
            secondHarm[i] = secondHarm[--secondHarmCount];
            emitAlways (offset, 0x80, channel, note, 0, out);
            break;
        }
    }
}

//==============================================================================
// MPE (R6)

void OutputStage::sendMpeZone (int memberChannels, int offset, MidiEventList& out)
{
    emitAlways (offset, 0xB0, 0, 101, 0, out);
    emitAlways (offset, 0xB0, 0, 100, 6, out);
    emitAlways (offset, 0xB0, 0, 6, memberChannels, out);
}

bool OutputStage::channelBusy (int channel) const noexcept
{
    return (cur.note >= 0 && cur.channel == channel)
        || (old.note >= 0 && old.channel == channel)
        || (soloFreeze == Freeze::On && soloDrone.channel == channel)
        || (cfg.triad && channel == cfg.triadChannel - 1)
        || (harmFreeze == Freeze::On && harmDroneCount > 0 && harmDroneChan == channel)
        || tailOn (channel);
}

int OutputStage::allocChannel() noexcept
{
    for (int tries = 0; tries < 15; ++tries)
    {
        const int channel = mpeNext;
        mpeNext = mpeNext >= 15 ? 1 : mpeNext + 1;
        if (! channelBusy (channel))
            return channel;
    }
    return mpeNext;   // not reached: at most five channels are ever in use
}

} // namespace vm
