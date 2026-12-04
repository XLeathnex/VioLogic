// Tests for the 2.2 harmonizer: loop level ramp, tone per voice, the root in
// the harmony, freeze crossfade, soft limiter, trim and clip LED, level curve,
// and the engine's voice targets (glissando lock, legato step, true bypass).
// Uses the helpers of test_harmonizer.h.
#pragma once

namespace
{

/** A smooth tone (five harmonics, no noise), amplitude `amp(t)` in seconds. */
inline std::vector<float> hz22Tone (double fs, double hz, double seconds, const std::function<double (double)>& amp)
{
    std::vector<float> y ((size_t) (seconds * fs));
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double t = (double) i / fs;
        double v = 0.0;
        for (int k = 1; k <= 5; ++k)
            v += std::sin (2.0 * kPi * hz * k * t) / (double) k;
        y[i] = (float) (0.6 * amp (t) * v);
    }
    return y;
}

/** RMS in windows of `ms`, from a to b (seconds). */
inline std::vector<double> hz22Envelope (const std::vector<float>& y, double fs, double a, double b, double ms)
{
    std::vector<double> e;
    const long long w = (long long) (ms * 0.001 * fs);
    for (long long s = (long long) (a * fs); s + w <= (long long) (b * fs); s += w)
        e.push_back (hzRms (y, s, s + w));
    return e;
}

/** A raised-cosine move from 1 to `low` and back: down at t0, up again at t1, 3 ms each. */
inline double hz22Dip (double t, double t0, double t1, double low)
{
    const double r = 0.003;
    const auto edge = [r] (double x) { return x <= 0.0 ? 0.0 : x >= r ? 1.0 : 0.5 - 0.5 * std::cos (kPi * x / r); };
    return 1.0 - (1.0 - low) * edge (t - t0) * (1.0 - edge (t - t1));
}

} // namespace

inline void harmonizer22()
{
    const double fs = 48000.0;
    const double note = 62.0, hz = noteToHz (note), period = fs / hz;

    // --- 1. Loop level: a re-bow dip right before a gap of the tracking. The loop's level match
    // (16 dB down here) used to switch at the next grain; now it waits 40 ms and ramps over 25 ms.
    {
        const double gap = 0.6;
        const std::vector<float> in = hz22Tone (fs, hz, 1.2, [gap] (double t) { return hz22Dip (t, gap - 0.015, gap, 0.15); });
        vm::Settings s = hzSettings();
        s.releaseMs = 400.0f;
        const HzOut out = hzRun (in, fs, s, [&] (long long pos) {
            return hzFrame ((double) pos / fs < gap, period, { 4.0f, 7.0f });
        });
        const std::vector<float> y = out.mono();
        const double ref = hzRms (y, (long long) ((gap - 0.12) * fs), (long long) ((gap - 0.03) * fs));
        const std::vector<double> env = hz22Envelope (y, fs, gap + 0.008, gap + 0.04, 4.0);
        double low = 1e9;
        for (double v : env)
            low = std::min (low, v);
        const std::vector<double> e2 = hz22Envelope (y, fs, gap + 0.008, gap + 0.12, 2.0);
        double worstDrop = 0.0;
        for (size_t i = 1; i < e2.size(); ++i)
            worstDrop = std::max (worstDrop, hzDb (e2[i - 1]) - hzDb (e2[i]));
        info ("loop level after a re-bow dip: %.1f dB within 40 ms, worst 2 ms drop %.1f dB", hzDb (low) - hzDb (ref), worstDrop);
        check (low > 0.5 * ref, "the voices do not drop at a short gap (%.1f dB)", hzDb (low) - hzDb (ref));
        check (worstDrop < 4.5, "the level match is a ramp, not a step (worst %.1f dB per 2 ms)", worstDrop);
        const double settled = hzRms (y, (long long) ((gap + 0.09) * fs), (long long) ((gap + 0.11) * fs));
        check (settled < 0.5 * ref, "a real ending still settles at the matched level (%.1f dB)", hzDb (settled) - hzDb (ref));
    }

    // --- 2. Formant and high-cut per voice, from its own target pitch; the unison is left alone.
    {
        const std::vector<float> in = hzResonantSaw (fs, hz, 0.8);
        const auto brightness = [&] (const vm::Curve& cut, float semis, const vm::Curve& formant)
        {
            vm::Settings s = hzSettings();
            s.hiCutCurve = cut;
            s.formantCurve = formant;
            const HzOut out = hzRun (in, fs, s, [&] (long long) { return hzFrame (true, period, { semis }); });
            const std::vector<float> y = out.mono();
            double hf = 0.0, all = 0.0;
            for (size_t i = (size_t) (0.3 * fs); i + 1 < y.size(); ++i)
            {
                hf += (double) (y[i + 1] - y[i]) * (y[i + 1] - y[i]);
                all += (double) y[i] * y[i];
            }
            return std::make_pair (hf / std::max (all, 1e-12), y);
        };
        // Falls from 16 kHz at D3 to 1 kHz at D5: the played D4 itself would get 4 kHz.
        const vm::Curve falling = vm::curve::make ({ { 50.0f, 16000.0f }, { 74.0f, 1000.0f } });
        const vm::Curve open = vm::curve::flat (16000.0f), keep = vm::curve::flat (1.0f);
        const double upOpen = brightness (open, 12.0f, keep).first, upCut = brightness (falling, 12.0f, keep).first;
        const double downOpen = brightness (open, -12.0f, keep).first, downCut = brightness (falling, -12.0f, keep).first;
        info ("high-cut per voice: octave up %.3g -> %.3g, octave down %.3g -> %.3g", upOpen, upCut, downOpen, downCut);
        check (upCut < 0.5 * upOpen, "the voice an octave up is cut at its own pitch (%.3g vs %.3g)", upCut, upOpen);
        check (downCut > 0.8 * downOpen, "the voice an octave down keeps its top (%.3g vs %.3g)", downCut, downOpen);

        const auto a = brightness (falling, 0.0f, vm::curve::flat (0.0f));
        const auto b = brightness (open, 0.0f, keep);
        double diff = 0.0;
        for (size_t i = 0; i < a.second.size(); ++i)
            diff = std::max (diff, (double) std::abs (a.second[i] - b.second[i]));
        check (diff < 1.0e-6, "the unison has no high-cut and no formant shift (difference %.2g)", diff);
    }

    // --- 3. The root: with dryKill the violin itself joins the voices, unprocessed; without
    // dryKill nothing is added (it is heard already).
    {
        const std::vector<float> in = hz22Tone (fs, hz, 0.8, [] (double) { return 0.15; });
        const auto run = [&] (bool root, bool dryKill)
        {
            vm::Settings s = hzSettings();
            s.dryKill = dryKill;
            return hzRun (in, fs, s, [&] (long long) {
                vm::Harmonizer::Frame f = hzFrame (true, period, { 4.0f, 7.0f });
                f.root = root;
                return f;
            }).mono();
        };
        const std::vector<float> with = run (true, true), without = run (false, true);
        std::vector<float> d (in.size());
        for (size_t i = 0; i < d.size(); ++i)
            d[i] = with[i] - without[i] - in[i];
        const double err = hzRms (d, (long long) (0.3 * fs), (long long) (0.7 * fs));
        const double level = hzRms (in, (long long) (0.3 * fs), (long long) (0.7 * fs));
        check (err < 0.01 * level, "with dryKill the root is the input itself (error %.2g of %.2g)", err, level);

        const std::vector<float> a = run (true, false), b = run (false, false);
        double diff = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
            diff = std::max (diff, (double) std::abs (a[i] - b[i]));
        check (diff < 1.0e-6, "without dryKill the root is not doubled (difference %.2g)", diff);
    }

    // --- 4. Freeze: engaged and released as crossfades of about 60 ms.
    {
        const double on = 0.5, off = 1.0;
        const std::vector<float> in = hz22Tone (fs, hz, 1.4, [] (double) { return 0.5; });
        vm::Settings s = hzSettings();
        s.releaseMs = 0.0f;
        const HzOut out = hzRun (in, fs, s, [&] (long long pos) {
            const double t = (double) pos / fs;
            return hzFrame (t < off, period, { 4.0f, 7.0f }, t >= on && t < off);
        });
        const std::vector<float> y = out.mono();
        const double ref = hzRms (y, (long long) ((on - 0.1) * fs), (long long) (on * fs));
        const std::vector<double> e = hz22Envelope (y, fs, on - 0.01, on + 0.1, 4.0);
        double low = 1e9;
        for (double v : e)
            low = std::min (low, v);
        const double tail = hzRms (y, (long long) ((off + 0.03) * fs), (long long) ((off + 0.04) * fs));
        const double gone = hzRms (y, (long long) ((off + 0.1) * fs), (long long) ((off + 0.15) * fs));
        info ("freeze: lowest level while it engages %.1f dB, 30 ms after the release %.1f dB, after 100 ms %.1f dB",
              hzDb (low) - hzDb (ref), hzDb (tail) - hzDb (ref), hzDb (gone) - hzDb (ref));
        check (low > 0.5 * ref, "engaging the freeze keeps the level (%.1f dB)", hzDb (low) - hzDb (ref));
        check (tail > 0.1 * ref && tail < 0.9 * ref, "releasing it is a fade, not a cut (%.1f dB after 30 ms)", hzDb (tail) - hzDb (ref));
        check (gone < 0.01 * ref, "and it ends (%.1f dB)", hzDb (gone) - hzDb (ref));
    }

    // --- 5. Soft limiter on the wet sum, trim and clip LED, level curve.
    {
        const auto run = [&] (double amp, float gainDb, float trimDb, const vm::Curve& level, vm::Harmonizer& h)
        {
            const std::vector<float> in = hz22Tone (fs, hz, 0.8, [amp] (double) { return amp; });
            vm::Settings s = hzSettings();
            s.harmonyGainDb = gainDb;
            s.harmonyTrimDb = trimDb;
            s.harmonyLevelCurve = level;
            h.prepare (fs);
            return hzRun (in, fs, s, [&] (long long) { return hzFrame (true, period, { -12.0f, 4.0f, 7.0f, 12.0f }); },
                          64, 64, &h).mono();
        };
        const vm::Curve flat0 = vm::curve::flat (0.0f);
        vm::Harmonizer h;
        const std::vector<float> q1 = run (0.05, 0.0f, 0.0f, flat0, h);
        const bool quietClip = h.clipping();
        const std::vector<float> q2 = run (0.10, 0.0f, 0.0f, flat0, h);
        double peak2 = 0.0, lin = 0.0;
        for (size_t i = (size_t) (0.05 * fs); i < q1.size(); ++i)   // after the first grains
        {
            peak2 = std::max (peak2, (double) std::abs (q2[i]));
            lin = std::max (lin, (double) std::abs (q2[i] - 2.0f * q1[i]));
        }
        info ("limiter: quiet peak %.1f dBFS, deviation from linear %.2g", hzDb (peak2), lin);
        check (peak2 < 0.7 && lin < 1.0e-4, "below -3 dBFS the limiter does nothing (peak %.2f, deviation %.2g)", peak2, lin);
        check (! quietClip, "no clip LED for a quiet input");

        const std::vector<float> loud = run (0.9, 6.0f, 0.0f, flat0, h);
        double peak = 0.0;
        for (float v : loud)
            peak = std::max (peak, (double) std::abs (v));
        info ("limiter: loud wet sum peaks at %.2f dBFS", hzDb (peak));
        check (peak < 1.0, "the wet sum stays below full scale (%.3f)", peak);
        check (h.clipping(), "a wet sum over full scale lights the clip LED");

        run (0.4, -40.0f, 12.0f, flat0, h);
        check (h.clipping(), "a trimmed input over full scale lights the clip LED");

        const std::vector<float> lower = run (0.05, 0.0f, 0.0f, vm::curve::flat (-6.0f), h);
        const std::vector<float> trimmed = run (0.05, 0.0f, -6.0f, flat0, h);
        const long long a = (long long) (0.3 * fs), b = (long long) (0.7 * fs);
        const double r0 = hzRms (q1, a, b);
        info ("level curve -6 dB: %.2f dB, trim -6 dB: %.2f dB", hzDb (hzRms (lower, a, b)) - hzDb (r0), hzDb (hzRms (trimmed, a, b)) - hzDb (r0));
        check (std::abs (hzDb (hzRms (lower, a, b)) - hzDb (r0) + 6.0) < 0.3, "the level curve adds to the harmony level");
        check (std::abs (hzDb (hzRms (trimmed, a, b)) - hzDb (r0) + 6.0) < 0.3, "the trim sets what the voices are made from");
    }

    // --- 6. Fix round: a bow lift (the level falls 16 dB and stays) releases the voices from the level
    // they had, not from the loop's own louder level (that came back up by 9..20 dB for ~50 ms).
    {
        const double lift = 0.6;
        const std::vector<float> in = hz22Tone (fs, hz, 1.2, [lift] (double t) { return 0.25 * hz22Dip (t, lift, 1.0e9, 0.16); });
        vm::Settings s = hzSettings();
        s.releaseMs = 240.0f;
        const std::vector<float> y = hzRun (in, fs, s, [&] (long long) { return hzFrame (true, period, { 4.0f, 7.0f }); }).mono();
        const double ref = hzRms (y, (long long) ((lift - 0.12) * fs), (long long) ((lift - 0.02) * fs));
        const double ms3 = 3000.0 * period / fs;   // three periods
        const std::vector<double> e = hz22Envelope (y, fs, lift + 0.03, lift + 0.2, ms3);
        double hi = 0.0, lo = 1e9;
        for (size_t i = 0; i < e.size(); ++i)
        {
            hi = std::max (hi, e[i]);
            if ((double) i * ms3 < 70.0)
                lo = std::min (lo, e[i]);
        }
        info ("bow lift -16 dB: voices at most %.1f dB, at least %.1f dB within 100 ms", hzDb (hi) - hzDb (ref), hzDb (lo) - hzDb (ref));
        check (hi < 0.3 * ref, "no swell after a bow lift (%.1f dB, the input is at -16 dB)", hzDb (hi) - hzDb (ref));
        check (lo > 0.03 * ref, "and no dropout (%.1f dB)", hzDb (lo) - hzDb (ref));
    }

    // --- 7. Fix round: with dryKill the root (the violin itself) stays at full where chords
    // crossfade (overlap 0: it dipped 6 dB) and at a sudden piano (it faded with the release).
    {
        const double change = 0.4, piano = 0.8;
        const std::vector<float> in = hz22Tone (fs, hz, 1.3, [piano] (double t) { return 0.2 * hz22Dip (t, piano, 1.0e9, 0.2); });
        const auto run = [&] (bool root)
        {
            vm::Settings s = hzSettings();
            s.releaseMs = 240.0f;
            s.overlapMs = 0.0f;
            return hzRun (in, fs, s, [&] (long long pos) {
                vm::Harmonizer::Frame f = hzFrame (true, period, { (double) pos / fs < change ? 12.0f : 7.0f });
                f.root = root;
                return f;
            }).mono();
        };
        const std::vector<float> with = run (true), without = run (false);
        std::vector<float> r (in.size());
        for (size_t i = 0; i < r.size(); ++i)
            r[i] = with[i] - without[i];
        // the root against the input, period by period
        const long long w = (long long) std::lround (period);
        double worst = 0.0;
        for (long long a = (long long) (0.2 * fs); a + w < (long long) (1.2 * fs); a += w)
            worst = std::min (worst, hzDb (hzRms (r, a, a + w)) - hzDb (hzRms (in, a, a + w)));
        info ("root while playing: worst %.2f dB against the violin (crossfade, sudden piano)", worst);
        check (worst > -0.5, "the root stays at full while the violin plays (%.2f dB)", worst);
    }

    // --- 8. Fix round: the root ends over the release time once the note has ended, from where it was.
    {
        const double end = 0.5;
        const std::vector<float> in = hz22Tone (fs, hz, 1.0, [] (double) { return 0.3; });
        const auto run = [&] (bool root)
        {
            vm::Settings s = hzSettings();
            s.releaseMs = 240.0f;
            return hzRun (in, fs, s, [&] (long long pos) {
                vm::Harmonizer::Frame f = hzFrame ((double) pos / fs < end, period, { 7.0f });
                f.root = root;
                return f;
            }).mono();
        };
        const std::vector<float> with = run (true), without = run (false);
        std::vector<float> r (in.size());
        for (size_t i = 0; i < r.size(); ++i)
            r[i] = with[i] - without[i];
        const auto at = [&] (double t) { return hzRms (r, (long long) (t * fs), (long long) ((t + 0.01) * fs)) / hzRms (in, (long long) (t * fs), (long long) ((t + 0.01) * fs)); };
        info ("root after the note: %.2f after 20 ms, %.2f after 120 ms, %.3f after 300 ms", at (end + 0.02), at (end + 0.12), at (end + 0.3));
        check (at (end + 0.02) > 0.8 && at (end + 0.12) > 0.3 && at (end + 0.12) < 0.7 && at (end + 0.3) < 0.01,
               "the root fades over the release time");
    }

    // --- 9. Fix round: engaging the freeze while the violin already moves on (D4 -> G4 5 ms later): the
    // outgoing chord fades out on the loop, not on the live input (that gave the new note's pitches).
    {
        const double on = 0.5, next = 0.505;
        const auto run = [&] (bool moves)
        {
            std::vector<float> in = hz22Tone (fs, hz, 0.8, [] (double) { return 0.4; });
            const std::vector<float> g4 = hz22Tone (fs, noteToHz (67.0), 0.8, [] (double) { return 0.4; });
            if (moves)
                for (size_t i = (size_t) (next * fs); i < in.size(); ++i)
                    in[i] = g4[i];
            vm::Settings s = hzSettings();
            return hzRun (in, fs, s, [&] (long long pos) {
                return hzFrame (true, period, { 4.0f, 7.0f }, (double) pos / fs >= on);   // the engine sends the frozen period
            }).mono();
        };
        const std::vector<float> moved = run (true), held = run (false);
        std::vector<float> d (moved.size());
        for (size_t i = 0; i < d.size(); ++i)
            d[i] = moved[i] - held[i];
        const long long a = (long long) ((next + 0.012) * fs), b = (long long) ((on + 0.08) * fs);
        const double err = hzDb (hzRms (d, a, b)) - hzDb (hzRms (held, a, b));
        info ("freeze engaged as the note changes: %.1f dB of foreign content while it crossfades", err);
        check (err < -40.0, "the crossfade does not play the next note (%.1f dB)", err);
    }

    // --- 10. Fix round: pulling the trim down 12 dB while bowing is a level change, not a bow lift.
    {
        const double move = 0.5;
        const std::vector<float> in = hz22Tone (fs, hz, 1.2, [] (double) { return 0.3; });
        vm::Settings s = hzSettings();
        s.releaseMs = 240.0f;
        vm::Harmonizer h;
        h.prepare (fs);
        HzOut out;
        out.left.assign (in.size(), 0.0f);
        out.right.assign (in.size(), 0.0f);
        for (size_t pos = 0; pos < in.size(); pos += 64)
        {
            s.harmonyTrimDb = (double) pos / fs < move ? 0.0f : -12.0f;
            h.setFrame (hzFrame (true, period, { 4.0f, 7.0f }));
            const int n = (int) std::min<size_t> (64, in.size() - pos);
            h.process (in.data() + pos, out.left.data() + pos, out.right.data() + pos, n, s);
        }
        const std::vector<float> y = out.mono();
        const double ref = hzRms (y, (long long) ((move - 0.1) * fs), (long long) (move * fs));
        const std::vector<double> e = hz22Envelope (y, fs, move + 0.03, move + 0.6, 20.0);
        double hi = 0.0, lo = 1e9;
        for (double v : e)
        {
            hi = std::max (hi, v);
            lo = std::min (lo, v);
        }
        info ("trim 0 -> -12 dB while bowing: voices between %.1f and %.1f dB", hzDb (lo) - hzDb (ref), hzDb (hi) - hzDb (ref));
        check (hzDb (hi) - hzDb (ref) < -10.5 && hzDb (lo) - hzDb (ref) > -13.5, "the voices just go 12 dB down (%.1f .. %.1f dB)",
               hzDb (lo) - hzDb (ref), hzDb (hi) - hzDb (ref));
    }

    // --- 11. Fix round: the output itself (dry + wet, dryKill off) over full scale lights the clip LED,
    // although neither the input nor the wet sum reaches it.
    {
        const std::vector<float> in = hz22Tone (fs, hz, 0.6, [] (double) { return 0.95; });
        const auto run = [&] (bool dryKill, vm::Harmonizer& h)
        {
            vm::Settings s = hzSettings();
            s.dryKill = dryKill;
            s.harmonyGainDb = -9.0f;
            h.prepare (fs);
            return hzRun (in, fs, s, [&] (long long) { return hzFrame (true, period, { -12.0f, 4.0f, 7.0f }); }, 64, 64, &h).mono();
        };
        vm::Harmonizer h;
        const std::vector<float> wet = run (true, h);
        const bool wetClip = h.clipping();
        const std::vector<float> sum = run (false, h);
        double inPeak = 0.0, wetPeak = 0.0, sumPeak = 0.0;
        for (size_t i = 0; i < in.size(); ++i)
        {
            inPeak = std::max (inPeak, (double) std::abs (in[i]));
            wetPeak = std::max (wetPeak, (double) std::abs (wet[i]));
            sumPeak = std::max (sumPeak, (double) std::abs (sum[i]));
        }
        info ("clip LED: input peak %.2f, wet %.2f, output %.2f", inPeak, wetPeak, sumPeak);
        check (inPeak < 0.99 && ! wetClip && sumPeak > 1.0, "the case is set up (input %.2f, wet %.2f, output %.2f)",
               inPeak, wetPeak, sumPeak);
        check (h.clipping(), "an output over full scale lights the clip LED");
    }
}

/** The engine's side: root flag, glissando lock, legato step, voices for the display, true bypass. */
inline void harmonizer22Engine()
{
    const double fs = 48000.0;
    struct Run
    {
        std::vector<float> maxVoice;   // per block: the highest audio voice (0 = none)
        vm::Harmonizer::Frame last;
        vm::Engine::Meter meter;
    };
    const auto run = [fs] (const Signal& sig, const vm::Settings& es)
    {
        vm::Engine engine;
        engine.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList events;
        events.reserve (8192);
        Run r;
        for (size_t pos = 0; pos < sig.samples.size(); pos += 64)
        {
            const int n = (int) std::min<size_t> (64, sig.samples.size() - pos);
            events.clear();
            engine.process (sig.samples.data() + pos, n, es, events, left.data() + pos, right.data() + pos);
            const vm::Engine::Meter& m = engine.meter();
            float top = 0.0f;
            for (int i = 0; i < m.audioVoiceCount; ++i)
                top = std::max (top, m.audioVoice[i]);
            r.maxVoice.push_back (top);
        }
        r.last = engine.harmonizerFrame();
        r.meter = engine.meter();
        return r;
    };
    const auto at = [fs] (const Run& r, double t) { return r.maxVoice[std::min (r.maxVoice.size() - 1, (size_t) (t * fs / 64.0))]; };

    vm::Settings es = baseSettings();
    es.triad = true;
    es.audioHarmony = true;
    es.dryKill = true;

    // D4 in C major: D F A. The unison is in the triad.
    {
        Synth synth (fs, 31);
        const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.8, -20.0, 0.02) }, Timbre());
        vm::Settings s = es;
        const Run on = run (sig, s);
        s.rootInHarmony = false;
        const Run off = run (sig, s);
        bool unison = false;
        for (int i = 0; i < on.last.voiceCount; ++i)
            unison = unison || std::abs (on.last.semitones[i]) < 0.5f;
        check (on.last.root && ! unison && on.last.voiceCount == 2, "root on: the violin is the root, two shifted voices (%d, root %d)",
               on.last.voiceCount, (int) on.last.root);
        check (! off.last.root && off.last.voiceCount == 2, "root off: no unison at all (%d, root %d)", off.last.voiceCount, (int) off.last.root);
        check (on.meter.audioVoiceCount == 3 && off.meter.audioVoiceCount == 2, "voices for the display: %d with the root, %d without",
               on.meter.audioVoiceCount, off.meter.audioVoiceCount);
        check (std::abs (on.meter.audioVoice[0] - 62.0f) < 0.3f, "the root's pitch is shown (%.2f)", (double) on.meter.audioVoice[0]);

        s.audioHarmony = false;
        const Run bypass = run (sig, s);
        check (bypass.meter.audioVoiceCount == 0 && ! bypass.last.sounding, "audio harmony off: nothing is computed or shown");
    }

    // Glissando lock: a slide without a new stroke keeps the voices on the attacked note's harmony
    // (A4 above D4); without it they slide along. A clean legato step takes them along at once.
    {
        Synth synth (fs, 32);
        const Signal glide = synth.render ({ rest (0.2), tone (62.0, 0.6, -20.0, 0.02), slide (62.0, 65.0, 0.4), tone (65.0, 0.3, -20.0, 0.0) },
                                           Timbre());
        vm::Settings s = es;
        const Run follows = run (glide, s);
        s.glissLock = true;
        const Run locked = run (glide, s);
        const double t = 0.2 + 0.6 + 0.35;
        info ("glissando lock: top voice near the end of the slide %.2f (free %.2f)", (double) at (locked, t), (double) at (follows, t));
        check (at (follows, t) > 70.5f, "without the lock the voices slide along (%.2f)", (double) at (follows, t));
        check (std::abs (at (locked, t) - 69.0f) < 0.7f, "with the lock they stay on the attacked note's harmony (%.2f)", (double) at (locked, t));

        Synth synth2 (fs, 33);
        const Signal step = synth2.render ({ rest (0.2), tone (62.0, 0.6, -20.0, 0.02), tone (67.0, 0.5, -20.0, 0.0) }, Timbre());
        const Run stepped = run (step, s);
        const double t2 = 0.2 + 0.6 + 0.25;
        info ("glissando lock, legato step D4 -> G4: top voice %.2f", (double) at (stepped, t2));
        check (std::abs (at (stepped, t2) - 74.0f) < 0.7f, "a legato step takes the harmony along (%.2f)", (double) at (stepped, t2));
    }
}
