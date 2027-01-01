// End-to-end tests for the shared trigger and the wet-only input gate.
#pragma once

inline void bleed26ExposedTail()
{
    Bleed23Scene scene;
    scene.nextSec = .4;
    scene.ringDecayDbPerSec = 6;
    auto x = bleed23Render (scene, .40);
    for (int mode = 0; mode < 4; ++mode)
    {
        vm::Settings s = baseSettings();
        s.bleedSuppression = mode > 0;
        s.bleedWindowMs = mode == 2 ? 100.0f : 900.0f;
        s.bleedStrength = mode == 1 ? 0.0f : .75f;
        s.audioHarmony = s.triad = s.dryKill = true;
        vm::Engine e;
        e.prepare (scene.sampleRate);
        float l[64], r[64];
        vm::MidiEventList out;
        int attacks = 0, rejected = 0, voices = 0;
        double energy = 0;
        bool played = false;
        for (size_t i = 0; i + 64 <= x.samples.size(); i += 64)
        {
            out.clear();
            e.process (x.samples.data() + i, 64, s, out, l, r);
            if ((double) i < scene.sampleRate)
            {
                played |= e.meter().note == 78 && e.meter().audioVoiceCount > 0;
                continue;
            }
            for (const auto& event : out)
                if ((event.bytes[0] & 0xf0) == 0x90 && event.bytes[2] > 0)
                    ++attacks;
            rejected += e.meter().bleedRejected ? 1 : 0;
            if ((double) i > 1.25 * scene.sampleRate)
            {
                voices += e.meter().audioVoiceCount;
                for (auto v : l)
                    energy += v * v;
            }
        }
        info ("bleed %d: %d attacks, %d rejected hops, %d voices, %.6f energy", mode, attacks, rejected, voices, energy);
        if (mode == 3)
            check (played && rejected > 0 && attacks == 0 && voices == 0 && energy < 1e-6,
                   "the exposed string cannot restart MIDI or audio");
        else
            check (rejected == 0 && attacks > 0 && voices > 0 && energy > 1e-4, "off, zero strength or expired window: %d", mode);
    }
}

inline void artifact26()
{
    for (int rate : { 44100, 48000 })
    {
        vm::ArtifactGate gate;
        gate.prepare (rate);
        vm::Settings s = baseSettings();
        s.artifactGate = true;
        s.artifactStrength = 1;
        s.artifactThreshold = .8f;
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> random (-.1f, .1f);
        float x[64], y[64];
        for (int phase = 0; phase < 4; ++phase)
        {
            s.artifactRumble = phase == 3;
            double in = 0, out = 0;
            for (int hop = 0; hop < 300; ++hop)
            {
                for (int i = 0; i < 64; ++i)
                    x[i] = phase == 0 ? random (rng)
                         : .02f * (float) std::sin (6.28318530718 * (phase == 3 ? 50 : 440) * (hop * 64 + i) / rate);
                gate.update (phase == 0 ? .2f : .99f, phase != 0, phase != 0, 69, phase == 2);
                gate.process (x, y, 64, s, 196);
                if (hop > 250)
                    for (int i = 0; i < 64; ++i)
                    {
                        in += x[i] * x[i];
                        out += y[i] * y[i];
                    }
            }
            const double gain = std::sqrt (out / in);
            info ("%d Hz, phase %d: gain %.4f, confidence %.3f", rate, phase, gain, gate.confidence());
            check (phase == 1 ? gain > .98 && gain < 1.02 : gain < (phase == 2 ? .4 : .12),
                   "noise, soft stable tone, jump protection and handling noise, phase %d", phase);
        }

        // At zero wet level the output must be identical down to the last sample.
        vmtest::Synth synth (rate, 3);
        auto signal = synth.render ({ vmtest::tone (69, .35, -22, .02), vmtest::rest (.2) }, {});
        for (size_t i = signal.samples.size() * 2 / 3; i < signal.samples.size(); ++i)
            signal.samples[i] = random (rng);
        vm::Engine a, b;
        a.prepare (rate);
        b.prepare (rate);
        vm::MidiEventList m, n;
        s.audioHarmony = s.triad = true;
        s.harmonyGainDb = -60;
        auto t = s;
        t.artifactGate = true;
        bool same = true;
        float maxReduction = 0;
        int notes = 0;
        for (size_t i = 0; i + 64 <= signal.samples.size(); i += 64)
        {
            float l[64], r[64];
            m.clear();
            n.clear();
            a.process (&signal.samples[i], 64, s, m, l, r);
            b.process (&signal.samples[i], 64, t, n, x, y);
            maxReduction = std::max (maxReduction, b.meter().artifactReduction);
            same &= m.size() == n.size() && std::equal (x, x + 64, l) && std::equal (y, y + 64, r);
            for (size_t k = 0; k < m.size() && same; ++k)
            {
                notes += (m[k].bytes[0] & 0xf0) == 0x90 ? 1 : 0;
                same &= m[k].size == n[k].size && m[k].sampleOffset == n[k].sampleOffset
                     && std::memcmp (m[k].bytes, n[k].bytes, m[k].size) == 0;
            }
        }
        check (same && notes > 0 && maxReduction > .6f, "wet-only gate leaves dry samples and MIDI intact (%d Hz)", rate);
    }
}
