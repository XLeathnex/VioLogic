// ViolinMIDI - tests for double-string mode (2.2 beta): two notes from one
// pickup, octave voices for both, the octave shifter, and nothing of it while
// the mode is off.
//
// Included by test_main.cpp after test_harmonizer.h, inside that file's
// anonymous namespace (check, info and the allocation counter are available).
#pragma once

} // namespace

#include "../core/DoubleString.h"
#include "../core/OctaveShifter.h"

namespace
{

//==============================================================================
/** Band-limited sawtooths (bowed strings) at equal level, with a little vibrato. */
inline Signal dsSignal (std::initializer_list<double> notes, double seconds = 1.5, double fs = 48000.0,
                        unsigned seed = 7)
{
    Signal sig;
    sig.sampleRate = fs;
    const size_t lead = (size_t) (0.1 * fs), n = (size_t) (seconds * fs);
    sig.samples.assign (lead + n + lead, 0.0f);
    sig.truePitch.assign (sig.samples.size(), -1.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> phase (0.0, 2.0 * kPi);

    for (double note : notes)
    {
        const double f0 = noteToHz (note);
        double ph = 0.0;
        double offsets[64];
        for (double& o : offsets)
            o = phase (rng);
        const double vibRate = 5.0 + 0.5 * phase (rng) / kPi;
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / fs;
            ph += 2.0 * kPi * f0 * std::exp2 (0.15 * std::sin (2.0 * kPi * vibRate * t) / 12.0) / fs;
            double y = 0.0;
            for (int k = 1; k < 64 && k * f0 < 9000.0; ++k)
                y += std::sin (k * ph + offsets[k]) / k;
            const double env = std::min (1.0, t / 0.03) * std::min (1.0, (seconds - t) / 0.03);
            sig.samples[lead + i] += (float) (0.08 * env * y);
        }
    }
    for (size_t i = 0; i < n; ++i)
        sig.truePitch[lead + i] = (float) *notes.begin();
    return sig;
}

inline vm::Settings dsSettings()
{
    vm::Settings s = baseSettings();
    s.doubleString = true;
    s.lowestNote = 34;
    s.midiChannel = 15;
    s.triadChannel = 16;
    s.bendMode = vm::BendMode::Quantized;
    return s;
}

struct DsRun
{
    std::vector<TimedEvent> events;
    std::vector<double> time;          // per block
    std::vector<int> note, note2;      // the meter per block
    int unbalanced = 0;                // notes left sounding after shutdown, or ended without being started
    long long analyses = 0;
};

/** Runs the engine; `change(time, settings)` may alter the settings between blocks. */
inline DsRun dsRun (const Signal& sig, vm::Settings s, const std::function<void (double, vm::Settings&)>& change = {},
                    bool audio = false)
{
    DsRun r;
    vm::Engine engine;
    engine.prepare (sig.sampleRate);
    vm::MidiEventList out;
    out.reserve (4096);
    std::vector<float> left (256), right (256);
    const int block = 256;
    for (size_t pos = 0; pos < sig.samples.size(); pos += block)
    {
        const int n = (int) std::min<size_t> (block, sig.samples.size() - pos);
        if (change)
            change ((double) pos / sig.sampleRate, s);
        out.clear();
        engine.process (sig.samples.data() + pos, n, s, out, audio ? left.data() : nullptr, audio ? right.data() : nullptr);
        for (const vm::MidiEvent& e : out)
            r.events.push_back ({ (long long) pos + e.sampleOffset, e });
        r.time.push_back ((double) (pos + (size_t) n) / sig.sampleRate);
        r.note.push_back (engine.meter().note);
        r.note2.push_back (engine.meter().note2);
    }
    out.clear();
    engine.shutdown (out);
    for (const vm::MidiEvent& e : out)
        r.events.push_back ({ (long long) sig.samples.size(), e });
    r.analyses = engine.doubleString().analyses();

    std::map<int, int> open;
    for (const TimedEvent& te : r.events)
    {
        const vm::MidiEvent& e = te.event;
        const int status = e.bytes[0] & 0xF0, key = (e.bytes[0] & 0x0F) * 128 + e.bytes[1];
        if (status == 0x90 && e.bytes[2] > 0)
            ++open[key];
        else if (status == 0x80 || status == 0x90)
            --open[key];
        if (open[key] < 0 || open[key] > 1)
            ++r.unbalanced;
    }
    for (const auto& kv : open)
        r.unbalanced += kv.second != 0 ? 1 : 0;
    return r;
}

/** The notes sounding on a channel (0-based) at `seconds`. */
inline std::set<int> dsSounding (const DsRun& r, double sampleRate, int channel, double seconds)
{
    std::set<int> on;
    for (const TimedEvent& te : r.events)
    {
        if ((double) te.sample / sampleRate > seconds)
            break;
        const vm::MidiEvent& e = te.event;
        if ((e.bytes[0] & 0x0F) != channel)
            continue;
        const int status = e.bytes[0] & 0xF0;
        if (status == 0x90 && e.bytes[2] > 0)
            on.insert (e.bytes[1]);
        else if (status == 0x80 || status == 0x90)
            on.erase (e.bytes[1]);
    }
    return on;
}

//==============================================================================
void doubleStringIntervals()
{
    const int roots[] = { 43, 48, 55, 62, 69 };
    const int intervals[] = { 3, 4, 7, 8, 9 };   // thirds, fifth, sixths
    int cases = 0, found = 0;
    double covered = 0.0;
    for (int root : roots)
    {
        for (int iv : intervals)
        {
            const Signal sig = dsSignal ({ (double) root, (double) (root + iv) });
            const DsRun r = dsRun (sig, dsSettings());
            ++cases;
            const std::set<int> mid = dsSounding (r, sig.sampleRate, 14, 0.1 + 1.0);
            const bool ok = mid == std::set<int> { root, root + iv };
            found += ok ? 1 : 0;
            if (! ok)
                info ("%d + %d: main channel has %s at 1.0 s", root, iv, toString (std::vector<int> (mid.begin(), mid.end())).c_str());

            int both = 0, blocks = 0;
            for (size_t i = 0; i < r.time.size(); ++i)
            {
                if (r.time[i] < 0.1 + 0.4 || r.time[i] > 0.1 + 1.4)
                    continue;
                ++blocks;
                both += std::set<int> { r.note[i], r.note2[i] } == std::set<int> { root, root + iv } ? 1 : 0;
            }
            covered += (double) both / std::max (1, blocks);
            check (r.unbalanced == 0, "%d + %d: %d unbalanced note-on/off", root, iv, r.unbalanced);
        }
    }
    info ("double stops found at 1.0 s: %d of %d; both notes in the meter %.0f %% of the time (0.4 s after the start on)",
          found, cases, 100.0 * covered / cases);
    check (found >= cases - 4, "double stops found in %d of %d cases", found, cases);
    check (covered / cases >= 0.8, "both notes shown only %.0f %% of the time", 100.0 * covered / cases);
}

void doubleStringSingleNotes()
{
    int falseBlocks = 0, blocks = 0;
    for (int note : { 34, 41, 48, 55, 62, 69, 76, 84, 91 })
    {
        const Signal sig = dsSignal ({ (double) note }, 1.2, 48000.0, (unsigned) note);
        const DsRun r = dsRun (sig, dsSettings());
        for (size_t i = 0; i < r.time.size(); ++i)
        {
            blocks += r.note[i] >= 0 ? 1 : 0;
            falseBlocks += r.note2[i] >= 0 ? 1 : 0;
        }
        const std::set<int> mid = dsSounding (r, sig.sampleRate, 14, 0.7);
        check (mid.size() <= 1, "single note %d: %d notes on the main channel", note, (int) mid.size());
        check (r.unbalanced == 0, "single note %d: %d unbalanced note-on/off", note, r.unbalanced);
    }
    info ("single notes: a second note in %d of %d sounding blocks", falseBlocks, blocks);
    check (falseBlocks == 0, "a second note on a single tone (%d blocks)", falseBlocks);
}

void doubleStringOctaveVoices()
{
    const Signal sig = dsSignal ({ 55.0, 62.0 });   // G3 + D4
    const double t = 0.1 + 1.0;

    // A close triad: of its voices only the note itself (root switch on) remains.
    vm::Settings s = dsSettings();
    s.triad = true;
    s.voicing = 0;
    DsRun r = dsRun (sig, s);
    check (dsSounding (r, sig.sampleRate, 15, t) == std::set<int> { 55, 62 },
           "close triad: harmony channel %s, expected the two notes themselves",
           toString ([&] { auto v = dsSounding (r, sig.sampleRate, 15, t); return std::vector<int> (v.begin(), v.end()); }()).c_str());
    check (r.unbalanced == 0, "close triad: %d unbalanced", r.unbalanced);

    // Octave below and above: for both notes.
    s.voicing = 9;
    r = dsRun (sig, s);
    check (dsSounding (r, sig.sampleRate, 15, t) == std::set<int> { 43, 50, 67, 74 },
           "octaves: harmony channel %s",
           toString ([&] { auto v = dsSounding (r, sig.sampleRate, 15, t); return std::vector<int> (v.begin(), v.end()); }()).c_str());
    check (r.unbalanced == 0, "octaves: %d unbalanced", r.unbalanced);

    // Total free voicing -12, 0, +4, +12 without the root: the octaves, never the third; the
    // second note itself is not sent (the main note's root is the output stage's business).
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (-12) | vm::scale::maskBit (0) | vm::scale::maskBit (4) | vm::scale::maskBit (12);
    s.rootInHarmony = false;
    r = dsRun (sig, s);
    const std::set<int> h = dsSounding (r, sig.sampleRate, 15, t);
    check (h.count (43) && h.count (50) && h.count (67) && h.count (74) && ! h.count (62) && ! h.count (59) && ! h.count (66),
           "free voicing without root: harmony channel %s", toString (std::vector<int> (h.begin(), h.end())).c_str());

    // The settings the main path runs with.
    vm::Settings j = dsSettings();
    j.jumpGuard = true;
    j.voicing = 1;
    const vm::Settings e = vm::DoubleString::restrict (j);
    check (! e.jumpGuard, "the jump guard is off in double-string mode");
    check (vm::voicingMask (e) == vm::scale::maskBit (0), "seventh chord: only the note itself remains");
    check (e.harmonySource == vm::HarmonySource::FixedKey, "chord modes are locked");
}

void doubleStringOffAndSwitching()
{
    const Signal sig = dsSignal ({ 48.0, 55.0 }, 2.0);

    // Off: no analysis at all, no second note.
    vm::Settings off = dsSettings();
    off.doubleString = false;
    off.triad = true;
    DsRun r = dsRun (sig, off);
    check (r.analyses == 0, "%lld analyses while double-string mode is off", r.analyses);
    bool any = false;
    for (int n2 : r.note2)
        any = any || n2 >= 0;
    check (! any, "a second note while the mode is off");

    // On for the first second, then off: every note it started ends.
    vm::Settings on = dsSettings();
    on.triad = true;
    on.voicing = 9;
    r = dsRun (sig, on, [] (double t, vm::Settings& s) { s.doubleString = t < 1.1; });
    check (r.analyses > 0, "no analysis while on");
    check (r.unbalanced == 0, "switching off: %d unbalanced note-on/off", r.unbalanced);
    const std::set<int> late = dsSounding (r, sig.sampleRate, 14, 1.8);
    check (late.size() <= 1, "after switching off %d notes on the main channel", (int) late.size());

    // Channel changes and the master switch end its notes too.
    r = dsRun (sig, on, [] (double t, vm::Settings& s) { s.triadChannel = t < 0.9 ? 16 : 12; s.enabled = t < 1.5; });
    check (r.unbalanced == 0, "channel change and master switch: %d unbalanced note-on/off", r.unbalanced);
}

void doubleStringRealtime()
{
    const Signal sig = dsSignal ({ 50.0, 57.0 }, 1.0);
    vm::Settings s = dsSettings();
    s.triad = true;
    s.voicing = 9;
    s.audioHarmony = true;
    s.dryKill = true;

    vm::Engine engine;
    engine.prepare (sig.sampleRate);
    vm::MidiEventList out;
    out.reserve ((size_t) engine.maxEventsFor (256) + 64);
    std::vector<float> left (256), right (256);
    double energy = 0.0;
    long allocs = 0;
    int shown = 0;
    for (size_t pos = 0; pos + 256 <= sig.samples.size(); pos += 256)
    {
        out.clear();
        gHzAllocs = 0;
        gHzCountAllocs = true;
        engine.process (sig.samples.data() + pos, 256, s, out, left.data(), right.data());
        gHzCountAllocs = false;
        allocs += gHzAllocs.load();
        shown = std::max (shown, engine.meter().audioVoiceCount);
        if (pos > (size_t) (0.6 * sig.sampleRate))
            for (int i = 0; i < 256; ++i)
                energy += (double) left[(size_t) i] * left[(size_t) i];
    }
    check (allocs == 0, "%ld allocations in process() with double-string mode and audio voices", allocs);
    check (energy > 1.0e-3, "the octave voices are silent (energy %g)", energy);
    check (shown == 4, "audio voices shown: %d, expected 4 (two notes, two octaves)", shown);
}

/** Level of `freq` in `x` (Goertzel, normalised to a sine's amplitude). */
inline double dsTone (const std::vector<float>& x, size_t from, double fs, double freq)
{
    const double w = 2.0 * kPi * freq / fs, c = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (size_t i = from; i < x.size(); ++i)
    {
        const double s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double n = (double) (x.size() - from);
    return 2.0 * std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / n;
}

void octaveShifter()
{
    const double fs = 48000.0;
    std::vector<float> in ((size_t) fs), left (in.size()), right (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = (float) (0.5 * std::sin (2.0 * kPi * 220.0 * (double) i / fs) + 0.2 * std::sin (2.0 * kPi * 330.0 * (double) i / fs));

    vm::Settings s;
    s.dryKill = true;
    s.stereoSpread = 0.0f;
    for (int v = 0; v < vm::OctaveShifter::kShifts; ++v)
    {
        vm::OctaveShifter shifter;
        shifter.prepare (fs);
        shifter.setState (1u << v, false, true, 57.0f, 64.0f);   // A3 and E4
        for (size_t pos = 0; pos < in.size(); pos += 64)
            shifter.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, s);

        const double ratio = std::exp2 (vm::OctaveShifter::kShiftSemis[v] / 12.0);
        const size_t from = (size_t) (0.3 * fs);
        const double a = dsTone (left, from, fs, 220.0 * ratio), b = dsTone (left, from, fs, 330.0 * ratio);
        const double orig = dsTone (left, from, fs, 220.0);
        double jump = 0.0;
        for (size_t i = from + 1; i < left.size(); ++i)
            jump = std::max (jump, (double) std::abs (left[i] - left[i - 1]));
        const double maxSlope = 2.0 * kPi * (0.5 * 220.0 * ratio + 0.2 * 330.0 * ratio) / fs;
        info ("shift %+d: %.3f at the shifted 220 Hz, %.3f at the shifted 330 Hz, %.3f at 220 Hz, largest step %.4f (smooth limit %.4f)",
              vm::OctaveShifter::kShiftSemis[v], a, b, orig, jump, maxSlope);
        check (a > 0.25 && b > 0.08, "shift %+d: the shifted partials are weak (%.3f, %.3f)", vm::OctaveShifter::kShiftSemis[v], a, b);
        check (orig < 0.25 * a, "shift %+d: the unshifted tone stays (%.3f)", vm::OctaveShifter::kShiftSemis[v], orig);
        check (jump < 2.5 * maxSlope + 0.01, "shift %+d: a click (step %.4f)", vm::OctaveShifter::kShiftSemis[v], jump);
    }
}

//==============================================================================
// 2.2 fix round: the second note goes through the output stage (R10), nothing stale after switching.

/** Note-ons on a channel (0-based) from `from` seconds on. */
inline std::set<int> dsStarted (const DsRun& r, double sampleRate, int channel, double from = 0.0)
{
    std::set<int> on;
    for (const TimedEvent& te : r.events)
        if ((double) te.sample / sampleRate >= from && (te.event.bytes[0] & 0x0F) == channel
            && (te.event.bytes[0] & 0xF0) == 0x90 && te.event.bytes[2] > 0)
            on.insert (te.event.bytes[1]);
    return on;
}

/** Signal of segments: (start, length, notes). */
struct DsSeg { double start, length; std::vector<double> notes; };
inline Signal dsSegments (std::initializer_list<DsSeg> segs, double total)
{
    Signal sig;
    sig.sampleRate = 48000.0;
    sig.samples.assign ((size_t) (total * sig.sampleRate), 0.0f);
    sig.truePitch.assign (sig.samples.size(), -1.0f);
    for (const auto& seg : segs)
    {
        const Signal part = seg.notes.size() == 1 ? dsSignal ({ seg.notes[0] }, seg.length) : dsSignal ({ seg.notes[0], seg.notes[1] }, seg.length);
        const size_t at = (size_t) ((seg.start - 0.1) * sig.sampleRate);
        for (size_t i = 0; i < part.samples.size() && at + i < sig.samples.size(); ++i)
            sig.samples[at + i] += part.samples[i];
    }
    return sig;
}

void doubleStringThroughStage()
{
    const double fs = 48000.0;
    vm::Settings s = dsSettings();
    s.triad = true;
    s.voicing = 9;   // octave below and above

    // E4 alone, then A3 + E4: E4 must come as the second note also after the mode or the master
    // switch was off while E4 sounded (the second note once kept a stale copy of the stage's notes).
    const Signal sig = dsSegments ({ { 0.1, 1.0, { 64.0 } }, { 1.6, 1.5, { 57.0, 64.0 } } }, 3.4);
    const auto count64 = [] (const DsRun& r) {
        int n = 0;
        for (size_t i = 0; i < r.time.size(); ++i)
            n += r.time[i] >= 1.9 && r.time[i] <= 3.1 && r.note2[i] == 64 ? 1 : 0;
        return n;
    };
    const DsRun ref = dsRun (sig, s);
    const DsRun mode = dsRun (sig, s, [] (double t, vm::Settings& x) { x.doubleString = ! (t > 0.6 && t < 1.4); });
    const DsRun master = dsRun (sig, s, [] (double t, vm::Settings& x) { x.enabled = ! (t > 0.6 && t < 1.4); });
    const DsRun mpe = dsRun (sig, s, [] (double t, vm::Settings& x) { x.mpe = t < 1.3; });
    info ("E4 as the second note: %d blocks, after mode off/on %d, after master off/on %d, after MPE %d",
          count64 (ref), count64 (mode), count64 (master), count64 (mpe));
    check (count64 (ref) > 150, "reference: E4 as the second note in only %d blocks", count64 (ref));
    check (count64 (mode) >= count64 (ref) - 10, "after mode off/on: E4 in %d blocks", count64 (mode));
    check (count64 (master) >= count64 (ref) - 10, "after master off/on: E4 in %d blocks", count64 (master));
    check (count64 (mpe) >= count64 (ref) - 10, "after MPE: E4 in %d blocks", count64 (mpe));
    check (ref.unbalanced + mode.unbalanced + master.unbalanced + mpe.unbalanced == 0, "unbalanced note-on/off");

    // The meter shows the second note's octave voices with the main note's.
    {
        const Signal ds = dsSignal ({ 55.0, 62.0 });
        vm::Engine engine;
        engine.prepare (fs);
        vm::MidiEventList out;
        out.reserve (4096);
        std::set<int> triad;
        for (size_t pos = 0; pos + 256 <= ds.samples.size(); pos += 256)
        {
            out.clear();
            engine.process (ds.samples.data() + pos, 256, s, out, nullptr, nullptr);
            if (std::abs ((double) pos / fs - 1.0) < 0.003)
                for (int i = 0; i < engine.meter().triadCount; ++i)
                    triad.insert (engine.meter().triad[i]);
        }
        check (triad == std::set<int> { 43, 50, 67, 74 }, "meter triad %s, expected 43 50 67 74",
               toString (std::vector<int> (triad.begin(), triad.end())).c_str());
    }

    // "Nur Toene der Tonart", C major: A3 + F#4 sends no F#4 and no octave of it.
    {
        vm::Settings k = s;
        k.keyFilter = true;
        k.keyRoot = 0;
        k.scaleMode = 0;
        k.pentaSustain = false;
        const DsRun r = dsRun (dsSignal ({ 57.0, 66.0 }), k);
        const std::set<int> main = dsStarted (r, fs, 14), harmony = dsStarted (r, fs, 15);
        check (main.count (66) == 0 && harmony.count (54) == 0 && harmony.count (78) == 0,
               "key filter: F#4 or its octaves sent (main %s, harmony %s)",
               toString (std::vector<int> (main.begin(), main.end())).c_str(), toString (std::vector<int> (harmony.begin(), harmony.end())).c_str());
        const DsRun e = dsRun (dsSignal ({ 57.0, 64.0 }), k);
        check (dsStarted (e, fs, 14).count (64) == 1, "key filter: E4 in the key is still sent");
    }

    // A double stop before the master or mode switch is not sent again when A4 plays after it.
    {
        const Signal x = dsSegments ({ { 0.2, 1.0, { 55.0, 62.0 } }, { 1.6, 1.9, { 69.0 } } }, 4.0);
        for (int which = 0; which < 2; ++which)
        {
            const DsRun r = dsRun (x, s, [which] (double t, vm::Settings& v) {
                (which == 0 ? v.enabled : v.doubleString) = ! (t >= 1.1 && t < 1.8); });
            const std::set<int> late = dsStarted (r, fs, 14, 1.75);
            check (late.count (55) == 0 && late.count (62) == 0, "%s off/on: the old double stop is sent again (%s)",
                   which == 0 ? "master" : "mode", toString (std::vector<int> (late.begin(), late.end())).c_str());
        }
    }
}

void octaveShifterLimiterFreeze()
{
    const double fs = 48000.0;
    std::vector<float> in ((size_t) (1.5 * fs)), left (in.size()), right (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = i < (size_t) fs ? (float) (0.9 * std::sin (2.0 * kPi * 220.0 * (double) i / fs)) : 0.0f;

    // Root and all four octaves, +6 dB: the voices stay under full scale and the clip LED lights.
    vm::Settings s;
    s.dryKill = true;
    s.stereoSpread = 0.0f;
    s.harmonyGainDb = 6.0f;
    vm::OctaveShifter shifter;
    shifter.prepare (fs);
    shifter.setState (15u, true, true, 57.0f);
    float peak = 0.0f;
    bool clipped = false;
    for (size_t pos = 0; pos < (size_t) fs; pos += 64)
    {
        shifter.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, s);
        clipped = clipped || shifter.clipping();
    }
    for (size_t i = (size_t) (0.1 * fs); i < (size_t) fs; ++i)
        peak = std::max (peak, std::max (std::abs (left[i]), std::abs (right[i])));
    info ("octave shifter, root + 4 octaves at +6 dB: peak %.3f, clip LED %d", peak, (int) clipped);
    check (peak <= 0.99f, "the limiter lets %.3f through", peak);
    check (clipped, "no clip LED although the voices reached full scale");

    // Freeze: the voices go on after the violin stops, without a click when it engages.
    s.harmonyGainDb = -6.0f;
    shifter.reset();
    shifter.setState (4u, false, true, 57.0f);
    double jump = 0.0;
    for (size_t pos = 0; pos < in.size(); pos += 64)
    {
        const double t = (double) pos / fs;
        shifter.setFrozen (t >= 0.5);   // 2.2: the Engine passes the stage's freeze
        if (t >= 1.0)
            shifter.setState (4u, false, false, 57.0f);
        shifter.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, s);
    }
    for (size_t i = (size_t) (0.45 * fs); i < (size_t) (0.7 * fs); ++i)
        jump = std::max (jump, (double) std::abs (left[i] - left[i - 1]));
    const double after = dsTone (left, (size_t) (1.2 * fs), fs, 440.0);
    const double before = dsTone (std::vector<float> (left.begin(), left.begin() + (long) (0.45 * fs)), (size_t) (0.25 * fs), fs, 440.0);
    info ("octave shifter freeze: 440 Hz %.3f before, %.3f after the violin stopped; largest step at the engage %.4f", before, after, jump);
    check (after > 0.5 * before, "the frozen voice is gone (%.3f of %.3f)", after, before);
    check (jump < 2.5 * 2.0 * kPi * 440.0 * before / fs + 0.01, "a click when the freeze engages (step %.4f)", jump);
}
