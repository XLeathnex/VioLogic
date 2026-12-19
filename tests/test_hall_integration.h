// End-to-end tests for the Hall routing through the normal Engine caller.
#pragma once

namespace hallintegration
{
using halltest::Stereo;
using halltest::samples;

constexpr double kPi = 3.14159265358979323846;
constexpr double kMainNoteStart = 0.240;
constexpr double kMainNoteDuration = 0.052;

double db (double value) { return 20.0 * std::log10 (std::max (value, 1.0e-10)); }

double cosineRamp (double x)
{
    return 0.5 - 0.5 * std::cos (kPi * std::clamp (x, 0.0, 1.0));
}

double wave (double phase, double bright = 1.0)
{
    constexpr double gain[] { 0, .71, .40, .25, .23, .12, .17, .13, .09, .07, .07, .06, .05, .04 };
    double x = 0.0;
    for (int h = 1; h < 14; ++h)
        x += gain[h] * (h >= 5 ? bright : 1.0) * std::sin (2.0 * kPi * h * phase + 0.26 * h * h);
    return x;
}

// Synthetic two-note fixture with identifiable stroke and pitch. The slow
// previous bow is deliberately a tempting source for a legacy release loop.
std::vector<float> phrase (int rate, bool previous, bool second, double firstLength = 0.123,
                           double length = kMainNoteDuration)
{
    std::vector<float> signal (samples (rate, 3.50), 0.0f);
    double phase = 0.0, prevNoise = 0.0;
    unsigned noiseState = 0x9e3779bbu;
    for (int i = 0; i < (int) signal.size(); ++i)
    {
        const double t = (double) i / rate - kMainNoteStart;
        noiseState ^= noiseState << 13;
        noiseState ^= noiseState >> 17;
        noiseState ^= noiseState << 5;
        const double noise = (double) noiseState / 2147483648.0 - 1.0;
        const double hp = noise - prevNoise;
        prevNoise = noise;
        const double firstTime = t + 0.154;
        if (previous && firstTime > 0.0 && firstTime < firstLength)
            signal[i] = (float) (0.12 * cosineRamp (firstTime / 0.0025)
                * cosineRamp ((firstLength - firstTime) / 0.003) * wave (noteToHz (62) * firstTime + 0.22));
        if (! second || t < 0.0 || t >= length + 0.015)
            continue;
        phase += noteToHz (55 + 0.035 * std::sin (2.0 * kPi * 5.2 * t)) / rate;
        const double release = (t > length ? std::exp (-(t - length) / 0.0019) : 1.0)
            * (1.0 - std::clamp ((t - length - 0.012) / 0.003, 0.0, 1.0));
        const double scratch = std::exp (-std::pow ((t - 0.010) / 0.006, 2.0));
        signal[i] += (float) (0.145 * cosineRamp (t / 0.004) * release
            * ((1.0 + 0.15 * std::exp (-t / 0.012)) * wave (phase + 0.26, 1.0 + 2.0 * scratch)
                + 0.5 * scratch * hp + 0.007 * noise));
    }
    return signal;
}

vm::Settings settings()
{
    vm::Settings s;
    s.audioHarmony = s.triad = s.dryKill = true;
    s.rootInHarmony = s.dropVoicing = false;
    s.ensemble = s.stereoSpread = s.vibratoCoupling = 0.0f;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (7);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.releaseMs = 420.0f;
    return s;
}

struct Result
{
    explicit Result (int n) : audio (n) {}
    Stereo audio;
    std::vector<std::array<int, 5>> midi;
    std::vector<int> melody;
    long allocations = 0;
};

Result run (const std::vector<float>& input, int rate, int block, vm::Settings s,
            const std::vector<int>& switches = {}, int hallOffAt = -1, bool muteHarmony = false)
{
    vm::Engine e;
    e.prepare (rate);
    const int n = (int) input.size();
    Result out (n);
    vm::MidiEventList events;
    events.reserve ((size_t) e.maxEventsFor (block));
    auto next = switches.begin();
    gHzAllocs.store (0);
    for (int i = 0; i < n;)
    {
        if (next != switches.end() && i == *next)
        {
            s.doubleString = ! s.doubleString;
            ++next;
        }
        if (i == hallOffAt)
        {
            if (muteHarmony)
                s.harmonyGainDb = -60.0f;
            else
                s.harmonyHall = false;
        }
        int count = std::min (n - i, block);
        if (next != switches.end())
            count = std::min (count, *next - i);
        if (hallOffAt > i)
            count = std::min (count, hallOffAt - i);
        events.clear();
        gHzCountAllocs.store (true);
        e.process (input.data() + i, count, s, events, out.audio.left.data() + i, out.audio.right.data() + i);
        gHzCountAllocs.store (false);
        for (const auto& m : events)
        {
            out.midi.push_back ({ i + m.sampleOffset, m.size, m.bytes[0], m.bytes[1], m.size == 3 ? m.bytes[2] : 0 });
            if (m.size == 3 && m.bytes[0] == 0x90 && m.bytes[2] > 0)
                out.melody.push_back (m.bytes[1]);
        }
        i += count;
    }
    out.allocations = gHzAllocs.load();
    return out;
}

double partial (const Stereo& audio, const Stereo& subtract, int rate, double note, double begin, double end)
{
    const int a = samples (rate, begin), b = samples (rate, end);
    const double k = 2.0 * kPi * noteToHz (note) / rate;
    double x = 0.0, y = 0.0;
    for (int i = a; i < b; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos (2.0 * kPi * (i - a) / (b - a));
        const double value = 0.5 * window * ((double) audio.left[i] - subtract.left[i]
                                             + (double) audio.right[i] - subtract.right[i]);
        x += value * std::cos (k * i);
        y += value * std::sin (k * i);
    }
    return 4.0 * std::hypot (x, y) / (b - a);
}

} // namespace hallintegration

void hallIntegrationLegacyAndShortNotes()
{
    using namespace hallintegration;
    const auto legacy = settings();
    auto hall = legacy;
    hall.harmonyHall = true;
    for (const int rate : { 44100, 48000 })
    {
        const auto exposed = phrase (rate, true, true);
        const auto prior = phrase (rate, true, false);
        const auto shorts = phrase (rate, true, true, 0.052);
        for (const int block : { 64, 128 })
        {
            const Result before = run (exposed, rate, block, legacy);
            const Result oldPrior = run (prior, rate, block, legacy);
            const Result after = run (exposed, rate, block, hall);
            const Result newPrior = run (prior, rate, block, hall);
            const Result shortBefore = run (shorts, rate, block, legacy);
            const Result shortAfter = run (shorts, rate, block, hall);
            check (before.melody == std::vector<int> ({ 62, 55 }) && shortAfter.melody == before.melody
                   && before.midi == after.midi && shortBefore.midi == shortAfter.midi,
                   "%d Hz/%d: both genuine notes, exact MIDI bytes and sample offsets", rate, block);
            check (after.allocations == 0 && shortAfter.allocations == 0,
                   "%d Hz/%d: hall Engine callback must not allocate", rate, block);
            check (halltest::finiteNormal (after.audio, 1.0f) && halltest::finiteNormal (shortAfter.audio, 1.0f),
                   "%d Hz/%d: finite, in-range played notes and tails", rate, block);

            // The input second note is G3, so its +7 harmony belongs at D4,
            // not A4 (which can only come from re-capturing the previous D4).
            const double beforeWrong = db (partial (before.audio, oldPrior.audio, rate, 69, 0.372, 0.432));
            const double beforeRight = db (partial (before.audio, oldPrior.audio, rate, 62, 0.372, 0.432));
            const double afterWrong = db (partial (after.audio, newPrior.audio, rate, 69, 0.372, 0.432));
            const double afterRight = db (partial (after.audio, newPrior.audio, rate, 62, 0.372, 0.432));
            check (beforeWrong > beforeRight + 12.0 && afterWrong < beforeWrong - 20.0 && afterRight > -75.0,
                   "%d Hz/%d: prior-note tone: A4 %.1f -> %.1f dBFS, expected D4 %.1f -> %.1f dBFS",
                   rate, block, beforeWrong, afterWrong, beforeRight, afterRight);

            const double late = halltest::energy (shortAfter.audio, samples (rate, 0.80), samples (rate, 1.02));
            const double final = halltest::energy (shortAfter.audio, samples (rate, 3.2), samples (rate, 3.5));
            check (late > 1.0e-6 && final < late * 0.001,
                   "%d Hz/%d: 52 ms pair gives a sustained and decaying tail, energy %g -> %g", rate, block, late, final);
            if (gVerbose)
                info ("%d Hz/%d: wrong A4 %.1f -> %.1f dBFS, expected D4 %.1f -> %.1f dBFS, tail energy %.3g -> %.3g",
                      rate, block, beforeWrong, afterWrong, beforeRight, afterRight, late, final);
        }
    }
}

void hallIntegrationRoutingAndModes()
{
    using namespace hallintegration;
    constexpr int rate = 48000;
    auto dry = settings();
    dry.dryKill = false;
    dry.triad = false;
    dry.harmonyGainDb = -60.0f;
    const std::vector<int> liveSwitches { samples (rate, 0.121), samples (rate, 0.265) };
    const auto music = phrase (rate, true, true);
    for (const bool piezo : { false, true })
    {
        dry.piezoTame = piezo ? 0.9f : 0.0f;
        dry.lowPresenceDb = piezo ? 2.0f : 0.0f;
        const Result direct = run (music, rate, 128, dry, liveSwitches);
        auto silentHall = dry;
        silentHall.harmonyHall = true;
        const Result positioned = run (music, rate, 128, silentHall, liveSwitches);
        check (halltest::equal (direct.audio, positioned.audio) && direct.midi == positioned.midi,
               "dry path exactly unchanged through both mode steps (adaptive EQ %s)", piezo ? "on" : "off");
    }

    auto activeOffset = settings();
    activeOffset.harmonyHall = true;
    activeOffset.harmonyOffset = -0.5f;
    const Result hallUnlinked = run (music, rate, 128, activeOffset);
    activeOffset.harmonyOffsetAudio = true;
    const Result hallLinked = run (music, rate, 128, activeOffset);
    float gainError = 0.0f;
    for (size_t i = 0; i < hallUnlinked.audio.left.size(); ++i)
    {
        gainError = std::max (gainError, std::abs (hallLinked.audio.left[i] - 0.5f * hallUnlinked.audio.left[i]));
        gainError = std::max (gainError, std::abs (hallLinked.audio.right[i] - 0.5f * hallUnlinked.audio.right[i]));
    }
    check (gainError <= 2.0e-6f && hallLinked.midi == hallUnlinked.midi,
           "Audio offset also scales the diffuse return (max error %.3g), with identical MIDI", gainError);

    auto hall = settings();
    hall.harmonyHall = true;
    hall.freeVoicing = vm::scale::maskBit (12);
    const Result ordinary = run (music, rate, 64, hall);
    const std::vector<int> tailSwitches { samples (rate, 0.65), samples (rate, 0.70) };
    const Result switched = run (music, rate, 64, hall, tailSwitches);
    check (halltest::equal (ordinary.audio, switched.audio) && switched.allocations == 0,
           "Hall tail crosses two processor mode switches without resetting or ticking twice");
    const int stopHall = samples (rate, 0.65);
    const Result off = run (music, rate, 128, hall, {}, stopHall);
    check (halltest::energy (off.audio, stopHall, stopHall + samples (rate, 0.020)) > 1.0e-9
           && halltest::energy (off.audio, stopHall + samples (rate, 0.021), samples (rate, 3.5)) == 0.0,
           "Hall switch releases smoothly in 20 ms, then the return is silent");
    for (const int block : { 128, 8192 })
    {
        const Result mute = run (music, rate, block, hall, {}, stopHall, true);
        check (halltest::energy (mute.audio, stopHall, stopHall + samples (rate, 0.020)) > 1.0e-9
               && halltest::energy (mute.audio, stopHall + samples (rate, 0.021), samples (rate, 3.5)) == 0.0,
               "%d: the harmony level off position also fades the already stored hall", block);
    }

    // Exercise the alternate stem with a note long enough to get through the
    // octave detector and delayed read heads. Playback after release should
    // contain Hall, not the normal octave path's former long gate.
    hall.doubleString = true;
    const auto held = phrase (rate, false, true, 0.0, 0.40);
    Result octave = run (held, rate, 128, hall);
    auto noHall = hall;
    noHall.harmonyHall = false;
    noHall.releaseMs = 0.0f;
    Result without = run (held, rate, 128, noHall);
    const int tailA = samples (rate, 0.96), tailB = samples (rate, 1.15);
    check (halltest::energy (octave.audio, tailA, tailB) > 1.0e-6 && halltest::energy (without.audio, tailA, tailB) == 0.0,
           "octave harmony supplies the hall stem, not the dry violin or the long gate");

    // Wet summing must not create overload even when the undelayed dry violin
    // and direct harmony are already close to (or above) full scale.
    std::vector<float> loud = held;
    for (float& x : loud)
        x *= 5.5f;
    hall.doubleString = false;
    hall.dryKill = false;
    hall.freeVoicing = vm::scale::maskBit (7);
    noHall = hall;
    noHall.harmonyHall = false;
    const Result unprocessed = run (loud, rate, 128, noHall);
    const Result protectedMix = run (loud, rate, 128, hall);
    float excess = 0.0f, audibleReturn = 0.0f;
    for (int i = samples (rate, 0.32); i < samples (rate, 0.56); ++i)
    {
        const float base = unprocessed.audio.left[i];
        const float mixed = protectedMix.audio.left[i];
        excess = std::max (excess, std::abs (mixed) - std::max (0.999f, std::abs (base)));
        audibleReturn = std::max (audibleReturn, std::abs (mixed - base));
    }
    check (audibleReturn > 0.005f && excess < 2.0e-7f,
           "wet restraint adds an audible return (%.3f peak) without increasing overload (%.3g)", audibleReturn, excess);
}

void hallIntegrationPresetsAndFreeze()
{
    using namespace hallintegration;
    auto restored = vm::Settings();
    const auto old = std::string ("audioHarmony=1\nreleaseMs=420\noverlapMs=180\nharmonySource=0\n");
    check (vm::settingsfile::fromText (old, restored) && restored.audioHarmony && ! restored.harmonyHall
           && restored.releaseMs == 420.0f && restored.overlapMs == 180.0f,
           "a pre-Hall settings file leaves Hall off and legacy times intact");
    auto hall = settings();
    hall.harmonyHall = true;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (hall), restored) && restored.harmonyHall
           && vm::settingsfile::find ("harmonyHall")->scope == vm::settingsfile::Field::Scope::preset,
           "Hall opt-in is round-tripped as a sound-preset setting");
    auto legacy = restored;
    legacy.harmonyHall = false;
    vm::keepOnPresetLoad (legacy, hall);
    check (! legacy.harmonyHall, "switching to an old sound preset does not silently retain Hall");

    constexpr int rate = 48000;
    const auto input = phrase (rate, false, true, 0.0, 0.6);
    const auto frames = [&] (long long pos)
    {
        const bool freeze = pos > samples (rate, 0.58);
        auto f = hzFrame (pos >= samples (rate, 0.247), rate / noteToHz (55), { 7.0f }, freeze);
        f.attack = 1;
        return f;
    };
    const auto frozenBefore = hzRun (input, rate, legacy, frames);
    const auto frozenAfter = hzRun (input, rate, hall, frames);
    check (frozenBefore.left == frozenAfter.left && frozenBefore.right == frozenAfter.right
           && hzRms (frozenAfter.left, samples (rate, 1.0), samples (rate, 1.5)) > 0.01,
           "ordinary-loop replacement leaves an intentional Freeze capture and held sound unchanged");
}
