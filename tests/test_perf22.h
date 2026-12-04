// 2.2: real-time efficiency - the detector's cached block correlations and the skipped analysis.
#pragma once

//==============================================================================
// The cached block rows give the same detection as correlating every window
// directly (a block longer than every window), over the whole range and for
// every response setting, also when the analyses do not fall on block edges.
inline void detectorBlockCache()
{
    const double fs = 48000.0;
    const float minHz = (float) noteToHz (28.0 - 1.2) * (400.0f / 440.0f);
    const float maxHz = (float) noteToHz (108.0 + 1.2) * (480.0f / 440.0f);
    const float windows[3][2] = { { 0.80f, 2.5f }, { 1.00f, 3.0f }, { 1.25f, 4.0f } };

    int compared = 0, differ = 0;
    double worstPeriod = 0.0, worstClarity = 0.0;
    for (int note = 34; note <= 96; note += 5)
    {
        Synth synth (fs, (unsigned) note);
        const Signal sig = synth.render ({ rest (0.05), tone ((double) note + 0.3, 0.35, -20.0, 0.02) }, Timbre());

        for (int wi = 0; wi < 3; ++wi)
            for (int hop : { 64, 59, 37 })
            {
                vm::PitchDetector cached, direct;
                cached.prepare (fs, minHz, maxHz, 64);
                direct.prepare (fs, minHz, maxHz, 1024);   // longer than every window: all direct
                for (auto* d : { &cached, &direct })
                {
                    d->setRange ((float) noteToHz (34.0 - 1.2), (float) noteToHz (100.0 + 1.2));
                    d->setWindow (windows[wi][0], windows[wi][1]);
                }

                for (size_t pos = 0; pos + (size_t) hop <= sig.samples.size(); pos += (size_t) hop)
                {
                    cached.push (sig.samples.data() + pos, hop);
                    direct.push (sig.samples.data() + pos, hop);
                    const auto a = cached.analyse (0.0f, false);
                    const auto b = direct.analyse (0.0f, false);
                    ++compared;
                    const bool same = a.valid == b.valid && a.octaveDoubt == b.octaveDoubt
                                   && (! a.valid || std::abs (a.period - b.period) <= 1.0e-3f * b.period);
                    if (! same)
                        ++differ;
                    if (a.valid && b.valid)
                        worstPeriod = std::max (worstPeriod, (double) std::abs (a.period - b.period) / b.period);
                    worstClarity = std::max (worstClarity, (double) std::abs (a.clarity - b.clarity));
                }
            }
    }

    info ("%d analyses compared, %d differ; largest difference: period %.2g (relative), clarity %.2g",
          compared, differ, worstPeriod, worstClarity);
    check (differ * 1000 <= compared, "%d of %d analyses differ from the direct correlation", differ, compared);
    check (worstClarity < 1.0e-3, "clarity differs by %.3g", worstClarity);
}

// Analyses skipped for a while (the input far below the gate) and taken up again
// give exactly what an analysis at every hop gives: the cache catches up.
inline void detectorSkippedHops()
{
    const double fs = 44100.0;
    Synth synth (fs, 7u);
    const Signal sig = synth.render ({ rest (0.4), tone (36.0, 0.4, -18.0, 0.02), rest (0.3), tone (60.0, 0.3) }, Timbre());

    vm::PitchDetector every, gated;
    for (auto* d : { &every, &gated })
    {
        d->prepare (fs, 30.0f, 4500.0f, 59);
        d->setRange ((float) noteToHz (34.0 - 1.2), (float) noteToHz (100.0));
        d->setWindow (1.25f, 4.0f);
    }

    int identical = 0, compared = 0;
    for (size_t pos = 0, hop = 0; pos + 59 <= sig.samples.size(); pos += 59, ++hop)
    {
        every.push (sig.samples.data() + pos, 59);
        gated.push (sig.samples.data() + pos, 59);
        const auto a = every.analyse (0.0f, false);
        const bool quiet = gated.meanSquare (220) < 1.0e-6;   // what the engine skips
        if (quiet)
            continue;
        const auto b = gated.analyse (0.0f, false);
        ++compared;
        if (a.valid == b.valid && a.period == b.period && a.clarity == b.clarity && a.octaveDoubt == b.octaveDoubt)
            ++identical;
    }
    check (compared > 100, "only %d analyses compared", compared);
    check (identical == compared, "%d of %d analyses after skipped ones differ", compared - identical, compared);
}

// The engine skips the analysis while nothing sounds and the input is far below the
// gate. A note that starts after such a pause is found as fast as after a pause in
// which the analysis kept running (room noise just below the gate).
inline void onsetAfterSkippedAnalysis()
{
    for (const double fs : { 48000.0, 44100.0 })
        for (const double note : { 34.0, 43.0, 55.0, 69.0, 88.0 })
        {
            vm::Settings s = baseSettings();
            s.lowestNote = 34;

            Timbre t;
            Synth quiet (fs, 3u), noisy (fs, 3u);
            const std::vector<Segment> segs = { rest (0.5), tone (note, 0.5, -20.0, 0.02), rest (0.3) };
            const RunResult a = run (quiet.render (segs, t, -120.0), s);   // analysis skipped in the pause
            const RunResult b = run (noisy.render (segs, t, (double) s.gateDb - 12.0), s);  // runs through the pause

            check (! a.notes.empty() && ! b.notes.empty(), "note %.0f at %.0f Hz: no note", note, fs);
            if (a.notes.empty() || b.notes.empty())
                continue;
            const double da = (a.notes.front().on - 0.5) * 1000.0, db = (b.notes.front().on - 0.5) * 1000.0;
            check (a.notes.front().note == (int) note, "note %.0f at %.0f Hz: found %d", note, fs, a.notes.front().note);
            check (da <= db + 1.5, "note %.0f at %.0f Hz: onset after a silent pause %.1f ms, after room noise %.1f ms",
                   note, fs, da, db);
        }
}
