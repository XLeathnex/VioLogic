// Fixed harmonizer slot, comparison, split outputs and companion controls.
#pragma once

namespace sound30
{
struct Output
{
    std::vector<float> l[5], r[5]; // four buses, then the stereo result
    std::vector<vm::MidiEvent> events;
    long allocations = 0;
};

inline Output render (const Signal& x, vm::Settings s, bool taps = true,
                      const std::function<void (vm::Settings&, double)>& change = nullptr, int block = 128)
{
    vm::Engine e;
    e.prepare (x.sampleRate);
    vm::MidiEventList events;
    events.reserve ((size_t) e.maxEventsFor (block));
    Output out;
    for (int i = 0; i < 5; ++i)
    {
        out.l[i].resize (x.samples.size(), -1234);
        out.r[i].resize (x.samples.size(), -1234);
    }
    const long before = gHzAllocs.load();
    for (int at = 0; at < (int) x.samples.size(); at += block)
    {
        const int n = std::min (block, (int) x.samples.size() - at);
        vm::AudioBuses buses;
        for (int i = 0; i < 4; ++i)
        {
            buses.left[i] = out.l[i].data() + at;
            buses.right[i] = out.r[i].data() + at;
        }
        if (change) change (s, at / x.sampleRate);
        events.clear();
        gHzCountAllocs.store (true);
        e.process (x.samples.data() + at, n, s, events, out.l[4].data() + at, out.r[4].data() + at, taps ? &buses : nullptr);
        gHzCountAllocs.store (false);
        out.events.insert (out.events.end(), events.begin(), events.end());
    }
    out.allocations = gHzAllocs.load() - before;
    return out;
}

inline bool matching (const Output& a, const Output& b)
{
    return a.events.size() == b.events.size() && std::equal (a.events.begin(), a.events.end(), b.events.begin(),
        [] (const vm::MidiEvent& x, const vm::MidiEvent& y)
        {
            return x.sampleOffset == y.sampleOffset && x.size == y.size && std::memcmp (x.bytes, y.bytes, x.size) == 0;
        });
}

inline vm::Settings sound()
{
    auto s = baseSettings();
    s.audioHarmony = s.triad = true;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (12);
    s.ensemble = s.stereoSpread = 0;
    s.rootInHarmony = s.dropVoicing = false;
    s.midiChannel = 1;
    s.triadChannel = 2;
    s.dynamics = vm::DynamicsMode::Fixed;
    s.fixedVelocity = 90;
    return s;
}

inline void buses()
{
    for (int hz : { 44100, 48000, 96000 })
    {
        Synth synth (hz, 310);
        auto sig = synth.render ({ rest (0.03), tone (62, 0.55, -28), rest (0.1) }, {});
        auto s = sound();
        s.soloExplicit = s.audioSolo = true;
        s.inputGainDb = 5;
        s.hiCutCurve = vm::curve::flat (3100);
        const auto a = render (sig, s, true, nullptr, hz == 44100 ? 128 : 577);
        const double gain = std::pow (10.0, s.inputGainDb / 20.0);
        bool dry = true, sum = true;
        for (size_t i = 0; i < sig.samples.size(); ++i)
        {
            dry &= a.l[0][i] == (float) (sig.samples[i] * gain) && a.l[0][i] == a.r[0][i];
            sum &= a.l[1][i] + a.l[3][i] == a.l[4][i] && a.r[1][i] + a.r[3][i] == a.r[4][i];
        }
        check (dry && sum && a.allocations == 0, "Solo Dry, stereo and allocation-free rendering at %d Hz", hz);
        check (a.l[0] != a.l[1] && a.l[2] == a.l[3] && a.r[2] == a.r[3]
            && ofRms (a.l[2], hz, .2, .5) > .001, "slot one wet solo and harmony taps at %d", hz);

        auto b = s;
        b.slot1AS = false;
        b.slot1AH = false;
        const auto bypass = render (sig, b);
        check (bypass.l[0] == bypass.l[1] && ofRms (bypass.l[2], hz, 0, .6) == 0
            && ofRms (bypass.r[3], hz, 0, .6) == 0, "both route bypasses at %d", hz);

        b = s;
        b.formantCurve = vm::curve::flat (1);
        const auto formants = render (sig, b, true, nullptr, hz == 44100 ? 128 : 577);
        check (a.l[0] == formants.l[0] && a.l[1] == formants.l[1] && a.l[2] != formants.l[2]
            && matching (a, formants), "formants only affect the harmony at %d", hz);

        b = s;
        b.harmonyLevelCurve = vm::curve::flat (-6.0206f);
        const auto quiet = render (sig, b);
        for (int bus : { 1, 2, 3 })
        {
            const double ratio = ofRms (quiet.l[bus], hz, .2, .5) / ofRms (a.l[bus], hz, .2, .5);
            check (std::abs (ratio - .5) < .02, "string level on bus %d at %d Hz, ratio %.5f", bus, hz, ratio);
        }
        // Each switch must neutralise its complete curve without erasing any
        // anchors, changing the other two curves, or leaking into MIDI.
        b = s;
        b.formantCurve = vm::curve::flat (1);
        b.formantEnabled = false;
        auto reference = s;
        reference.formantCurve = vm::curve::flat (0);
        const auto noBody = render (sig, b);
        const auto plain = render (sig, reference);
        check (noBody.l[2] == plain.l[2] && noBody.r[2] == plain.r[2] && noBody.l[1] == plain.l[1]
               && matching (noBody, plain), "3.1: bypassing formants uses the shifted body at %d Hz", hz);

        b = s;
        b.levelCurveEnabled = false;
        b.harmonyLevelCurve = vm::curve::flat (-15.0f);
        const auto noLevel = render (sig, b);
        const auto standard = render (sig, s);
        check (matching (noLevel, standard), "3.1: string level bypass leaves MIDI unchanged at %d Hz", hz);
        for (int bus : { 1, 2, 3, 4 })
            for (int side : { 0, 1 })
            {
                const auto& actual = side ? noLevel.r[bus] : noLevel.l[bus];
                const auto& expected = side ? standard.r[bus] : standard.l[bus];
                const auto mismatch = std::mismatch (actual.begin(), actual.end(), expected.begin());
                if (mismatch.first != actual.end())
                    check (false, "3.1: bypass vs 0 dB at %d Hz on bus %d %c, sample %zu: %.9g vs %.9g",
                           hz, bus, side ? 'R' : 'L', (size_t) (mismatch.first - actual.begin()),
                           *mismatch.first, *mismatch.second);
            }

        b = s;
        b.hiCutEnabled = false;
        const auto open = render (sig, b);
        b.hiCutCurve = vm::curve::flat (1200);
        const auto stillOpen = render (sig, b);
        check (open.l[0] == standard.l[0] && open.l[1] != standard.l[1] && open.l[2] != standard.l[2]
               && open.l[1] == stillOpen.l[1] && open.l[2] == stillOpen.l[2] && matching (open, standard),
               "3.1: High Cut bypass is independent of every cutoff and spares Solo Dry at %d Hz", hz);

        const auto toggled = render (sig, s, true, [] (vm::Settings& live, double t)
        {
            live.formantEnabled = live.hiCutEnabled = live.levelCurveEnabled = t < 0.18 || t >= 0.35;
        });
        check (toggled.allocations == 0 && matching (toggled, standard) && toggled.l[0] == standard.l[0]
               && std::all_of (toggled.l[4].begin(), toggled.l[4].end(), [] (float v) { return std::isfinite (v); }),
               "3.1: switching all curves live is finite and allocation-free at %d Hz", hz);

        auto stopped = sig;
        std::fill (stopped.samples.begin() + hz / 4, stopped.samples.end(), 0.0f);
        const auto resumed = render (stopped, s, true, [] (vm::Settings& live, double t)
        {
            live.hiCutEnabled = t < 0.18 || t >= 0.4;
        });
        check (ofRms (resumed.l[1], hz, .39, .49) < 1e-10,
               "3.1: high cut resumes in silence without replaying the old bow at %d Hz", hz);

        b = s;
        b.audioHarmony = false;
        const auto solo = render (sig, b);
        check (ofRms (solo.l[3], hz, 0, .6) == 0 && ofRms (solo.l[1], hz, .2, .5) > .001, "independent solo at %d", hz);
        b.dryKill = true;
        const auto muted = render (sig, b);
        for (int i = 0; i < 5; ++i)
            check (ofRms (muted.l[i], hz, 0, .6) == 0 && ofRms (muted.r[i], hz, 0, .6) == 0, "silent output %d at %d", i, hz);
    }
}

// Highly periodic upper partials pass spectral flatness tests. Check a
// 980 Hz tone plus its fourth harmonic at three real audio sample rates.
inline void resonance()
{
    vm::Settings s;
    s.artifactGate = true;
    s.artifactThreshold = s.artifactStrength = 1;
    for (int hz : { 44100, 48000, 96000 })
    {
        vm::companion::ResonanceControl filter;
        filter.prepare (hz);
        double bodySin = 0, bodyCos = 0, edgeSin = 0, edgeCos = 0;
        bool linked = true, clean = true;
        constexpr double pi = 3.141592653589793;
        for (int i = 0; i < hz / 2; ++i)
        {
            const double phase = 2 * pi * 980 * i / hz;
            const float x = .1f * (float) (std::sin (phase) + std::sin (4 * phase));
            float l = x, r = -x;
            filter.process (l, r, s, 1);
            linked &= std::abs (l + r) < 1.0e-8f;
            if (i >= hz * 3 / 10)
            {
                bodySin += l * std::sin (phase);
                bodyCos += l * std::cos (phase);
                edgeSin += l * std::sin (4 * phase);
                edgeCos += l * std::cos (4 * phase);
            }
        }
        const double body = 20 * std::log10 (std::hypot (bodySin, bodyCos) * 100 / hz);
        const double edge = 20 * std::log10 (std::hypot (edgeSin, edgeCos) * 100 / hz);
        info ("B at %d Hz: fundamental %+.2f dB, bright harmonic %+.2f dB", hz, body, edge);
        filter.reset();
        for (int i = 0; i < hz / 4; ++i)
        {
            const float x = .1f * (float) std::sin (2 * pi * 3920 * i / hz);
            float l = x, r = x;
            filter.process (l, r, s, 1, x, x);
            clean &= l == x && r == x;
            filter.process (l, r, s, 0);
            clean &= l == x && r == x;
        }
        check (linked && clean && std::abs (body) < .15 && edge < -2.9 && edge > -3.2,
               "B targets only resonant companions at %d", hz);
    }
}

inline void comparison()
{
    resonance();
    for (int hz : { 44100, 48000 })
    {
        Synth synth (hz, 317);
        auto sig = synth.render ({ rest (.1), tone (62, .7, -25, .002), rest (.15) }, {});
        auto s = sound();
        s.dryKill = true;
        s.artifactGate = s.artifactRumble = true;
        s.artifactStrength = s.artifactThreshold = 1;
        s.freeVoicing |= vm::scale::maskBit (0);
        s.rootInHarmony = true;
        const auto a = render (sig, s, false);
        s.harmonizerB = true;
        const auto b = render (sig, s, false);
        const auto ab = render (sig, s, false, [] (vm::Settings& live, double t) {
            live.harmonizerB = t > .25 && t < .55;
        });
        const double balance = 20 * std::log10 (ofRms (b.l[4], hz, .5, .7) / ofRms (a.l[4], hz, .5, .7));
        const double onset = 20 * std::log10 (ofRms (b.l[4], hz, .1, .14) / ofRms (a.l[4], hz, .1, .14));
        info ("A/B at %d Hz: attack %+.2f dB, sustain %+.2f dB, %ld allocations", hz, onset, balance, ab.allocations);
        check (onset > 1 && std::abs (balance) < 1, "protected attack and matching sustain at %d", hz);
        check (matching (a, b) && matching (a, ab) && ! a.events.empty() && ab.allocations == 0,
            "comparison leaves MIDI unchanged at %d", hz);
        bool intact = true;
        for (double t = .23; t < .58; t += .005)
            intact &= ofRms (ab.l[4], hz, t, t + .005) > .001;
        check (intact, "comparison switches never cut a held note at %d", hz);
        s.artifactGate = false;
        s.rootInHarmony = false;
        for (bool octave : { false, true })
        {
            if (octave) s.voicing = 10;
            s.harmonizerB = false;
            const auto original = render (sig, s);
            s.harmonizerB = true;
            const auto improved = render (sig, s);
            check (original.l[2] != improved.l[2] && matching (original, improved) && ! improved.allocations,
                   "B changes the renderer even without the noise filter, octaves %d, rate %d", (int) octave, hz);
        }
    }
}

inline void voices()
{
    constexpr int hz = 44100;
    Synth synth (hz, 308);
    auto sig = synth.render ({ rest (.04), tone (62, .6, -28), rest (.2) }, {});
    auto s = sound();
    s.dryKill = true;
    const auto normal = render (sig, s);
    s.voiceGainDb[0] = -6.0206f;
    const auto quiet = render (sig, s);
    const double ratio = ofRms (quiet.l[3], hz, .2, .5) / ofRms (normal.l[3], hz, .2, .5);
    check (std::abs (ratio - .5) < .001, "companion -6 dB, ratio %.6f", ratio);
    s.voicePan[0] = 1.0f;
    const auto right = render (sig, s);
    check (ofRms (right.l[3], hz, .2, .5) < 1e-6 && ofRms (right.r[3], hz, .2, .5) > .001,
           "pan reaches the edge, including the default spread");
    s.voiceMute[0] = true;
    const auto off = render (sig, s);
    check (ofRms (off.r[3], hz, 0, .7) == 0, "a muted companion stays silent from sample zero");
    const auto release = render (sig, s, true, [] (vm::Settings& live, double t) { live.voiceMute[0] = t > .3; });
    check (ofRms (release.r[3], hz, .5, .6) < 1e-6 && ! release.allocations, "live mute fades to silence");
    const auto verify = [] (const Output& out, int wanted)
    {
        int main = 0, ons = 0, offs = 0;
        for (auto e : out.events)
        {
            const int type = e.bytes[0] & 0xf0;
            if (type == 0x90 && ! e.harmony && e.bytes[2] == 90) ++main;
            if (! e.harmony) continue;
            if (type == 0x90)
            {
                ++ons;
                check (e.bytes[2] == wanted, "companion velocity expected %d got %d", wanted, e.bytes[2]);
            }
            if (type == 0x80) ++offs;
        }
        check (main > 0 && ons == offs && (wanted > 0 ? ons > 0 : ons == 0),
               "R4j root and note ownership, velocity %d, main %d, ons %d offs %d", wanted, main, ons, offs);
    };
    verify (normal, 90);
    verify (quiet, 45);
    verify (off, 0);
    verify (release, 45);
}

inline void rack()
{
    constexpr int hz = 44100;
    Synth synth (hz, 317);
    auto sig = synth.render ({ rest (.08), tone (62, .45, -25), rest (.20) }, {});
    auto s = sound();
    s.soloExplicit = s.audioSolo = s.rackEnabled = true;
    const auto clean = render (sig, s);
    vm::fx::assign (s, 0, vm::FxType::Distortion);
    s.rack[0].as = true;
    s.rack[0].ah = false;
    const auto solo = render (sig, s);
    check (solo.l[0] == clean.l[0] && solo.l[1] != clean.l[1] && solo.l[2] == clean.l[2] && solo.l[3] == clean.l[3],
           "an AS insert changes only Solo Wet");
    s.rack[0].as = false;
    s.rack[0].ah = true;
    const auto harmony = render (sig, s);
    check (harmony.l[0] == clean.l[0] && harmony.l[1] == clean.l[1] && harmony.l[2] == clean.l[2] && harmony.l[3] != clean.l[3],
           "an AH insert changes only Harmony Wet");
    check (! solo.allocations && ! harmony.allocations && matching (clean, solo) && matching (clean, harmony),
           "isolated effects and no allocations");

    s.slot1AS = false;
    s.inputGainDb = 52;
    const auto loud = render (sig, s);
    bool bounded = true, hot = false;
    for (size_t i = 0; i < sig.samples.size(); ++i)
    {
        hot |= std::abs (loud.l[1][i]) > 1;
        bounded &= std::abs (loud.l[4][i]) < .989f && std::abs (loud.r[4][i]) < .989f;
    }
    check (hot && bounded && ! loud.allocations, "stereo peak protection leaves isolated taps untouched");
}
} // namespace sound30
