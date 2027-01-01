// VioLogic 3.0: re-attacks, short plucks, open-string continuity and diagnosis.
#pragma once

inline vm::Settings detect30Setup()
{
    auto s = baseSettings();
    s.response = vm::Response::Safe;
    s.gateDb = -35.5f;
    s.gateOffDb = -45.5f;
    s.octaveAttackMs = 10.0f;
    s.bleedSuppression = true;
    s.bleedStrength = 1.0f;
    s.bleedWindowMs = 2500.0f;
    return s;
}

// D6: the acquisition threshold after an explicit new stroke is not the
// one used to stop a dying note from sounding again without a fresh attack.
void detect30Reattack()
{
    for (float pitch : { 41.0f, 55.0f, 64.0f, 73.0f, 91.0f })
        for (float rise : { 5.5f, 6.1f, 8.5f, 11.0f })
        {
            T2Rig r (44100.0 / 59.0);
            r.s = detect30Setup();
            for (int i = 0; i < 130; ++i) r.feed (t2Voiced (pitch, -17.0f));
            for (int i = 0; i < 12; ++i) r.feed (t2Voiced (pitch, -29.0f));
            const int from = r.hop;
            for (int i = 0; i < 100; ++i) r.feed (t2Voiced (pitch, -29.0f + rise));
            const int on = d22OnAt (r.all, (int) pitch, from);
            const bool expected = rise >= 6.0f;
            check (r.trk.isActive() && (expected ? (on >= from && on - from < 22) : on < 0),
                   "D6: %.0f +%.1f dB confirmed at hop %d after the rise", pitch, rise, on - from);
            r.shutdown();
            check (t2CountOn (r.all, (int) pitch) == (expected ? 2 : 1)
                   && t3CountOff (r.all, (int) pitch) == (expected ? 2 : 1), "D6: exactly one matching off per stroke");
        }

    T2Rig tail;
    tail.s = detect30Setup();
    for (int i = 0; i < 120; ++i) tail.feed (t2Voiced (69, -25));
    for (int i = 0; i < 10; ++i) tail.feed (t2Voiced (69, -46));
    for (int i = 0; i < 24; ++i) tail.feed (t2Voiced (69, -40));
    check (! tail.trk.isActive() && t2CountOn (tail.all, 69) == 1, "D6: a rise below In cannot retrigger");
}

void detect30Plucks()
{
    // D7: actual audio through the full detector and output stage. Include
    // plucks so short the lowest notes do not contain two usable cycles.
    int total = 0, hits = 0, wrong = 0, upperMisses = 0;
    auto s = detect30Setup();
    for (double rate : { 44100.0, 48000.0 })
        for (double slope : { 230.0, 400.0, 600.0 })
            for (double db : { -20.0, -25.0, -29.0 })
                for (int note : { 34, 41, 48, 55, 59, 62, 69, 76, 81, 91 })
                {
                    Synth synth (rate, (unsigned) note);
                    Timbre timbre;
                    timbre.bowNoiseDb = -53.0;
                    auto q = tone (note, 0.090, db, 0.001);
                    q.decayDbPerSec = slope;
                    const auto sig = synth.render ({ rest (0.05), q, rest (0.09) }, timbre);
                    const auto r = run (sig, s, 128);
                    checkProtocol (r, "D7");
                    const bool correct = r.notes.size() == 1 && r.notes.front().note == note;
                    ++total;
                    if (correct)
                    {
                        ++hits;
                        if (note >= 62)
                            check (r.notes.front().on < 0.070, "D7: high-register delay over 20 ms on %d", note);
                    }
                    else
                    {
                        wrong += ! r.notes.empty();
                        upperMisses += note >= 55;
                    }
                }
    info ("D7: %d / %d plucks, %d wrong, %d misses above and including G3", hits, total, wrong, upperMisses);
    check (hits >= 150 && wrong == 0 && upperMisses == 0, "D7: low notes improve without sacrificing G3 and up");

    // A real attack must cross In before a stable period can finish on the
    // tail. Noise, octave doubt and the strict response must not use D7.
    for (int mode = 0; mode < 6; ++mode)
    {
        T2Rig r;
        r.s = s;
        if (mode == 3)
            r.s.response = vm::Response::Certain;
        for (int i = 0; i < 60; ++i) r.feed (t2Silent());
        auto attack = t2Silent();
        attack.levelDb = mode == 1 ? -37.0f : -24.0f;
        for (int i = 0; i < 4; ++i) r.feed (attack);
        for (int i = 0; i < 18; ++i)
        {
            auto input = d22Voiced (mode == 5 && i % 2 ? 78.0f : 62.0f,
                                    -37.0f, mode == 2 ? 0.58f : 0.91f);
            input.octaveDoubt = mode == 4;
            r.feed (input);
        }
        check (r.trk.isActive() == (mode == 0), "D7: attack and periodicity checks, case %d", mode);
    }

    std::mt19937 rng (133);
    std::uniform_real_distribution<float> noise (-0.55f, 0.55f);
    Signal clicks;
    clicks.sampleRate = 44100.0;
    clicks.samples.resize (44100 * 2);
    for (size_t i = 0; i < clicks.samples.size(); ++i)
        if (i % 4410 < 75)
            clicks.samples[i] = noise (rng);
    check (run (clicks, s, 128).notes.empty(), "D7: short pickup impacts do not generate notes");
}

void detect30OpenStrings()
{
    // D8: drift outside the arming tolerance cannot end a sounding note.
    const auto s = detect30Setup();
    int intact = 0;
    for (int note : { 34, 41, 48, 55, 62, 69, 76 })
        for (double rate : { 44100.0, 48000.0 })
            for (double depth : { 0.435, 0.60 })
            {
                auto v = tone (note, 0.75, -19.0, 0.0);
                v.vibratoDepth = depth;
                v.vibratoRateHz = 6.0;
                Synth synth (rate, (unsigned) note);
                const auto sig = synth.render ({ rest (0.10), tone (note, 0.15), v, rest (0.12) }, Timbre());
                const auto r = run (sig, s, 128);
                checkProtocol (r, "D8");
                // At 60 cents the oscillation can legitimately cross a
                // semitone. Require a continuous, correctly bent note even
                // when the MIDI representation changes on the same sample.
                bool ok = ! r.notes.empty() && r.notes.front().note == note && r.notes.back().off > 0.98;
                for (size_t i = 1; i < r.notes.size(); ++i)
                    ok &= depth > 0.5 && std::abs (r.notes[i].note - note) <= 1
                         && std::abs (r.notes[i].on - r.notes[i-1].off) < 1.0e-8;
                check (ok, "D8: open %d %.0f Hz depth %.3f, got %s", note, rate, depth, describeNotes (r).c_str());
                intact += ok;
            }
    info ("D8: %d / 28 uninterrupted vibrating open notes", intact);
}

void detect30Reasons()
{
    using Why = vm::Silent;
    std::set<std::string> codes;
    for (int i = 1; i <= (int) Why::noAudio; ++i)
    {
        const auto reason = vm::silentReason ((Why) i);
        check (reason.code[0] && reason.label[0] && reason.detail[0]
            && std::strcmp (reason.code, vm::diag::detail::silentName (i)) == 0
            && codes.insert (reason.code).second && ! std::strpbrk (reason.detail, ",\n\r\""),
            "diagnosis code %d must be unique, readable and CSV-safe", i);
    }
    T2Rig r;
    r.s = detect30Setup();
    r.feed (t2Voiced (23, -20));
    check (r.trk.silentWhy() == Why::outsideRange, "range");
    r.feed (d22Voiced (55, -20, 0.54f));
    check (r.trk.silentWhy() == Why::weakPitch, "insufficient clarity");
    r.feed (t2Voiced (55, -20, true));
    check (r.trk.silentWhy() == Why::octaveGuard, "octave doubt");
    r.feed (t2Voiced (55, -20));
    check (r.trk.silentWhy() == Why::confirming, "confirmation");
    for (int i = 0; i < 90; ++i) r.feed (t2Voiced (55, -20));
    check (r.trk.silentWhy() == Why::none, "no red reason while playing");

    // Every hop above In without the requested MIDI output carries a
    // distinct cause, all the way through the fixed-size diagnosis ring.
    struct Probe : vm::Engine::HopTap
    {
        int red = 0, gaps = 0;
        void hop (int, const vm::Engine::Meter& m) noexcept override
        {
            if (m.levelDb < -35.5f || m.midiOut || m.audioOut)
                return;
            ++red;
            const auto row = vm::diag::makeRow (0, m, 1);
            gaps += row.silentWhy == 0 || row.silentWhy == (int) Why::other;
        }
    } probe;
    vm::Engine e;
    e.prepare (44100.0);
    e.setHopTap (&probe);
    Synth synth (44100.0, 19);
    const auto sig = synth.render ({ rest (0.1), tone (55, 0.35), rest (0.2), tone (76, 0.4) }, Timbre());
    vm::MidiEventList events;
    for (size_t i = 0; i + 128 <= sig.samples.size(); i += 128)
    {
        events.clear();
        e.process (sig.samples.data() + i, 128, r.s, events);
    }
    e.setHopTap (nullptr);
    check (probe.red > 5 && probe.gaps == 0, "%d diagnostic hops, %d blank or generic", probe.red, probe.gaps);
}
