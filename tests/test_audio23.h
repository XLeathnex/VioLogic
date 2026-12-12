// Tests for 2.3, area A: the audio harmonizer's input pitch while the jump guard holds a leap
// (AudioPitchGuard), the harmonizer's octave filter keeping the intervals of the period in use,
// the pitch smoothing (Settings::harmonyPitchSmoothing) and "Ganz sicher" (Response::Certain:
// NoteTracker C1..C3, CertainGate, Harmonizer::Frame::mute, Silent::uncertain).
// Uses the helpers of test_harmonizer.h, test_harmonizer22.h and test_integration22.h.
#pragma once

namespace
{

// 1. The guard alone: stray estimates during a held leap are ignored, a leap that holds is taken.
inline void audio23PitchGuard()
{
    vm::AudioPitchGuard g;
    // Not held: always the tracker's pitch, whatever the estimate says.
    check (std::abs (g.update (55.0f, false, true, 43.0f, 0.99f, false) - 55.0f) < 1.0e-4f, "not held: the tracked pitch");

    // Held, the estimate flipping between G2, D4 and G3 hop by hop (s3-d of 2026-11-30, 0.27-0.29 s).
    const float flips[] = { 43.0f, 62.4f, 43.0f, 55.0f, 74.2f, 43.0f, 62.4f, 55.1f, 43.0f, 62.3f };
    int moved = 0;
    for (float raw : flips)
        moved += std::abs (g.update (55.0f, true, true, raw, 0.92f, false) - 55.0f) > 0.5f ? 1 : 0;
    info ("held leap, flipping estimates: %d of 10 hops moved the pitch heard (2.2: every one that was not G3)", moved);
    check (moved == 0, "stray estimates move nothing (%d)", moved);

    // Vibrato on the same note follows; unclear or octave-doubt estimates are ignored.
    check (std::abs (g.update (55.0f, true, true, 55.3f, 0.9f, false) - 55.3f) < 1.0e-4f, "vibrato is followed");
    check (std::abs (g.update (55.0f, true, true, 67.3f, 0.6f, false) - 55.3f) < 1.0e-4f, "an unclear estimate is ignored");
    check (std::abs (g.update (55.0f, true, true, 67.3f, 0.99f, true) - 55.3f) < 1.0e-4f, "an octave-doubt estimate is ignored");

    // A real leap: taken after kStableHops clear hops in a row.
    int taken = -1;
    for (int k = 0; k < 10 && taken < 0; ++k)
        if (std::abs (g.update (55.0f, true, true, 62.0f + 0.02f * (float) k, 0.95f, false) - 62.0f) < 0.5f)
            taken = k + 1;
    info ("a leap that holds is taken after %d hops", taken);
    check (taken == vm::AudioPitchGuard::kStableHops, "the leap is taken after %d hops (%d)", vm::AudioPitchGuard::kStableHops, taken);
}

// 2. The harmonizer's octave filter: while a jump of the period waits to be believed, the voices keep
// the intervals of the period in use (2.2 took the jump's intervals at once: a new layer per stray hop).
inline void audio23OctaveFilter()
{
    const double fs = 48000.0;
    vm::Harmonizer h;
    h.prepare (fs);
    vm::Settings s;
    s.harmonyGainDb = 0.0f;
    s.dryKill = true;
    s.ensemble = 0.0f;
    s.overlapMs = 110.0f;
    s.releaseMs = 240.0f;
    const double hz = 196.0;   // G3
    const auto tone = hz22Tone (fs, hz, 1.0, [] (double) { return 1.0; });
    std::vector<float> l (64), r (64);
    int most = 0;
    for (size_t pos = 0, k = 0; pos + 64 <= tone.size(); pos += 64, ++k)
    {
        vm::Harmonizer::Frame f;
        f.sounding = true;
        f.voiceCount = 2;
        const bool stray = pos > (size_t) (0.4 * fs) && pos < (size_t) (0.6 * fs) && (k % 2 == 0);   // every other hop
        const double p = stray ? fs / (hz * 2.5) : fs / hz;
        f.periodSamples = (float) p;
        const float shift = stray ? (float) (-12.0 * std::log2 (2.5)) : 0.0f;   // measured from the stray pitch
        f.semitones[0] = 4.0f + shift;
        f.semitones[1] = 7.0f + shift;
        h.setFrame (f);
        h.process (tone.data() + pos, l.data(), r.data(), 64, s);
        if (pos > (size_t) (0.4 * fs))
            most = std::max (most, h.computedVoices());
    }
    info ("single-hop period jumps every other hop: at most %d voices computed (2 = no new layer)", most);
    check (most == 2, "stray period jumps start no new layers (%d voices)", most);
}

// 3. Pitch smoothing: 0 is 2.2; 1 calms the voices' correction, a new note is taken at once.
inline void audio23Smoothing()
{
    const double fs = 48000.0;
    Synth synth (fs, 31);
    Timbre timbre;
    timbre.jitterCents = 12.0;
    Segment a = tone (62.0, 1.0, -20, 0.02);
    a.vibratoDepth = 0.25;
    a.vibratoRateHz = 5.5;
    const Signal sig = synth.render ({ rest (0.2), a, tone (67.0, 0.6, -20, 0) }, timbre);
    vm::Settings s = int22Settings();
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (4);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.vibratoCoupling = 0.25f;

    double moveAt[2] = {};
    float afterStep[2] = {};
    for (int run = 0; run < 2; ++run)
    {
        s.harmonyPitchSmoothing = run == 0 ? 0.0f : 1.0f;
        const auto hops = int22Run (sig, s);
        double sum = 0.0;
        int n = 0;
        float prev = -1000.0f;
        for (const Int22Hop& hh : hops)
        {
            if (hh.t > 0.5 && hh.t < 1.15 && hh.audio.size() == 1)
            {
                const float corr = hh.audio[0] - hh.pitch;   // the voice's interval to the tone heard
                if (prev > -999.0f)
                {
                    sum += std::abs (corr - prev);
                    ++n;
                }
                prev = corr;
            }
            if (hh.t > 1.32 && hh.t < 1.36 && hh.audio.size() == 1)
                afterStep[run] = hh.audio[0];
        }
        moveAt[run] = n > 0 ? sum / n : 0.0;
    }
    info ("hop-to-hop move of the voices' interval: smoothing 0 %.4f st, smoothing 1 %.4f st; after the step to G4: %.2f / %.2f",
          moveAt[0], moveAt[1], afterStep[0], afterStep[1]);
    check (moveAt[1] < 0.3 * moveAt[0], "smoothing calms the voices' correction (%.4f vs %.4f)", moveAt[1], moveAt[0]);
    check (std::abs (afterStep[1] - afterStep[0]) < 0.3f && std::abs (afterStep[1] - 71.0f) < 0.5f,
           "a new note is taken at once (%.2f vs %.2f)", afterStep[1], afterStep[0]);

    // Settings text: the new key round-trips, a missing key is 0 (as 2.2).
    vm::Settings t;
    t.harmonyPitchSmoothing = 0.4f;
    vm::Settings back;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (t), back) && std::abs (back.harmonyPitchSmoothing - 0.4f) < 1.0e-4f,
           "harmonyPitchSmoothing round-trips (%.3f)", back.harmonyPitchSmoothing);
    vm::Settings old;
    check (vm::settingsfile::fromText ("response=2\n", old) && old.harmonyPitchSmoothing == 0.0f, "a 2.2 file loads smoothing 0");
}

// 4. "Ganz sicher": 30 ms of bow scratch inside a note (the tone down 14 dB under loud noise) mutes the
// voices within a few ms and starts no note; before the first lock the timeline reports Silent::uncertain.
// (A clean, clearly detected change of pitch is a lock, also for "Ganz sicher".)
inline void audio23Certain()
{
    const double fs = 48000.0;
    Synth synth (fs, 37);
    Timbre timbre;
    Signal sig = synth.render ({ rest (0.2), tone (62.0, 1.1, -20, 0.03) }, timbre);
    {
        std::mt19937 rng (5);
        std::normal_distribution<float> gauss (0.0f, 0.12f);
        for (size_t i = (size_t) (0.8 * fs); i < (size_t) (0.83 * fs); ++i)
            sig.samples[i] = 0.2f * sig.samples[i] + gauss (rng);
    }
    vm::Settings s = int22Settings();
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (4);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.ensemble = 0.0f;

    double rmsIn[2] = {}, rmsOut[2] = {};
    int notesOn[2] = {}, excursionNotes[2] = {}, muted[2] = {}, uncertain[2] = {};
    long long firstOn[2] = { -1, -1 };
    for (int run = 0; run < 2; ++run)
    {
        s.response = run == 0 ? vm::Response::Safe : vm::Response::Certain;
        vm::Engine e;
        e.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (sig.samples.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
            for (const vm::MidiEvent& m : ev)
                if ((m.bytes[0] & 0xF0) == 0x90 && m.bytes[2] > 0 && (m.bytes[0] & 0x0F) == s.midiChannel - 1)
                {
                    ++notesOn[run];
                    excursionNotes[run] += m.bytes[1] != 62 ? 1 : 0;
                    if (firstOn[run] < 0)
                        firstOn[run] = (long long) pos;
                }
            const double t = (double) pos / fs;
            if (t > 0.805 && t < 0.83)
                muted[run] += e.harmonizerFrame().mute ? 1 : 0;
            if (e.meter().silentWhy == vm::Silent::uncertain)
                ++uncertain[run];
        }
        // the output while the excursion sounds (from 8 ms after its start), against before it
        rmsIn[run] = hzRms (left, (long long) (0.6 * fs), (long long) (0.78 * fs));
        rmsOut[run] = hzRms (left, (long long) (0.808 * fs), (long long) (0.83 * fs));
    }
    const auto db = [] (double a, double b) { return 20.0 * std::log10 ((a + 1.0e-12) / (b + 1.0e-12)); };
    info ("Safe: %d note-ons (%d not D4), scratch %.1f dB, muted hops %d; Certain: %d note-ons (%d not D4), scratch %.1f dB, "
          "muted hops %d, uncertain hops %d; first note-on Safe %.1f ms, Certain %.1f ms",
          notesOn[0], excursionNotes[0], db (rmsOut[0], rmsIn[0]), muted[0], notesOn[1], excursionNotes[1], db (rmsOut[1], rmsIn[1]),
          muted[1], uncertain[1], firstOn[0] * 1000.0 / fs, firstOn[1] * 1000.0 / fs);
    check (excursionNotes[1] == 0 && notesOn[1] == 1, "Certain: one note, D4 (%d, %d other)", notesOn[1], excursionNotes[1]);
    check (muted[0] == 0 && muted[1] >= 10, "the voices are muted during the scratch only with Certain (%d / %d hops)", muted[0], muted[1]);
    check (db (rmsOut[1], rmsIn[1]) < -30.0, "Certain: the voices are silent during the scratch (%.1f dB)", db (rmsOut[1], rmsIn[1]));
    check (uncertain[0] == 0 && uncertain[1] > 0, "Silent::uncertain only with Certain (%d / %d hops)", uncertain[0], uncertain[1]);
    check (firstOn[1] >= firstOn[0] && firstOn[1] - firstOn[0] < (long long) (0.03 * fs), "Certain starts at most 30 ms after Safe");

    // The harmonizer itself: Frame::mute fades the voices out within a few ms.
    {
        vm::Harmonizer h;
        h.prepare (fs);
        vm::Settings hs;
        hs.dryKill = true;
        hs.ensemble = 0.0f;
        const auto y = hz22Tone (fs, 293.66, 0.6, [] (double) { return 1.0; });
        std::vector<float> l (y.size()), r (y.size());
        for (size_t pos = 0; pos + 64 <= y.size(); pos += 64)
        {
            vm::Harmonizer::Frame f;
            f.sounding = true;
            f.periodSamples = (float) (fs / 293.66);
            f.voiceCount = 1;
            f.semitones[0] = 4.0f;
            f.mute = pos >= (size_t) (0.4 * fs);
            h.setFrame (f);
            h.process (y.data() + pos, l.data() + pos, r.data() + pos, 64, hs);
        }
        const double before = hzRms (l, (long long) (0.3 * fs), (long long) (0.39 * fs));
        const double after = hzRms (l, (long long) (0.408 * fs), (long long) (0.5 * fs));
        info ("Frame::mute: %.1f dB from 7 ms after it", db (after, before));
        check (db (after, before) < -60.0, "muted voices are gone within 7 ms (%.1f dB)", db (after, before));
    }

    // Settings text and parameters accept 3.
    vm::Settings t;
    check (vm::settingsfile::fromText ("response=3\n", t) && t.response == vm::Response::Certain, "response=3 is Ganz sicher");
}

// 5. Review 2.3: "Ganz sicher" with only the audio harmonizer wanted. While it mutes the voices the
// meter lists none, so the timeline shows red "unsicher" (not green). (Double-String mode silences its
// octave voices the same way, Engine::certainMutes; there the scratch below is no doubt: its input
// holds the double stop's note.) A freeze that begins while the voices are muted loops the tone
// of that moment (it was silent for the whole hold), and the next note starts as any note.
inline void audio23CertainReview()
{
    const double fs = 48000.0;
    Synth synth (fs, 37);
    Timbre timbre;
    Signal sig = synth.render ({ rest (0.2), tone (62.0, 1.1, -20, 0.03) }, timbre);
    {
        std::mt19937 rng (5);
        std::normal_distribution<float> gauss (0.0f, 0.12f);
        for (size_t i = (size_t) (0.8 * fs); i < (size_t) (0.83 * fs); ++i)
            sig.samples[i] = 0.2f * sig.samples[i] + gauss (rng);
    }
    vm::Settings s = int22Settings();
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (4);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.ensemble = 0.0f;
    s.response = vm::Response::Certain;
    s.midiMain = s.midiHarmony = false;   // only the audio voices are wanted

    {
        const int octaveMode = 0;
        vm::Engine e;
        e.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        int mutedVoices = 0, scratchUncertain = 0, scratchGreen = 0, sounding = 0;
        for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (sig.samples.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
            const double t = (double) pos / fs;
            if (! octaveMode && e.harmonizerFrame().mute && e.meter().audioVoiceCount > 0)
                ++mutedVoices;
            if (t > 0.81 && t < 0.83)
            {
                scratchUncertain += e.meter().silentWhy == vm::Silent::uncertain ? 1 : 0;
                scratchGreen += e.meter().audioOut ? 1 : 0;
            }
            if (t > 0.5 && t < 0.78)
                sounding += e.meter().audioOut ? 1 : 0;
        }
        info ("%s: hops muted with voices listed %d; in the scratch %d hops unsicher, %d green; before it %d green",
              octaveMode ? "Double-String" : "harmonizer", mutedVoices, scratchUncertain, scratchGreen, sounding);
        check (mutedVoices == 0, "%s: %d muted hops list audio voices", octaveMode ? "Double-String" : "harmonizer", mutedVoices);
        check (scratchUncertain >= 5, "%s: only %d hops \"unsicher\" in the scratch", octaveMode ? "Double-String" : "harmonizer", scratchUncertain);
        check (sounding > 50, "%s: the voices sound before the scratch (%d hops)", octaveMode ? "Double-String" : "harmonizer", sounding);
    }

    // Double-String mode: OctaveShifter::setMuted silences the octave voices within a few ms; the root
    // voice (with "Nur Harmoniestimmen" the violin itself) plays on.
    {
        std::vector<float> in ((size_t) fs), left (in.size()), right (in.size());
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = (float) (0.5 * std::sin (2.0 * 3.14159265358979 * 220.0 * (double) i / fs));
        vm::Settings os;
        os.dryKill = true;
        os.stereoSpread = 0.0f;
        const auto db = [] (double a, double b) { return 20.0 * std::log10 ((a + 1.0e-12) / (b + 1.0e-12)); };
        for (int root = 0; root < 2; ++root)
        {
            vm::OctaveShifter o;
            o.prepare (fs);
            o.setState (root ? 0u : 4u, root == 1, true, 57.0f);   // +12, or the root voice alone
            for (size_t pos = 0; pos + 64 <= in.size(); pos += 64)
            {
                o.setMuted (pos >= (size_t) (0.5 * fs) && pos < (size_t) (0.7 * fs));
                o.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, os);
            }
            const double before = hzRms (left, (long long) (0.4 * fs), (long long) (0.49 * fs));
            const double muted = hzRms (left, (long long) (0.508 * fs), (long long) (0.69 * fs));
            const double back = hzRms (left, (long long) (0.75 * fs), (long long) (0.9 * fs));
            info ("OctaveShifter %s: muted %.1f dB, after %.1f dB", root ? "root voice" : "octave voice", db (muted, before), db (back, before));
            if (root)
                check (std::abs (db (muted, before)) < 1.0, "the root voice (the violin) is muted too (%.1f dB)", db (muted, before));
            else
                check (db (muted, before) < -40.0, "the octave voice is not muted within 8 ms (%.1f dB)", db (muted, before));
            check (std::abs (db (back, before)) < 1.0, "%s: not back after the mute (%.1f dB)", root ? "root" : "octave", db (back, before));
        }

        // A muted note that ends: the gate closes, the mute lifts with it - the release must not bring
        // the octave voice back for its tail.
        vm::OctaveShifter o;
        o.prepare (fs);
        std::fill (left.begin(), left.end(), 0.0f);
        for (size_t pos = 0; pos + 64 <= in.size(); pos += 64)
        {
            o.setState (4u, false, pos < (size_t) (0.55 * fs), 57.0f);
            o.setMuted (pos >= (size_t) (0.5 * fs) && pos < (size_t) (0.56 * fs));
            o.process (in.data() + pos, left.data() + pos, right.data() + pos, 64, os);
        }
        const double before = hzRms (left, (long long) (0.4 * fs), (long long) (0.49 * fs));
        const double tail = hzRms (left, (long long) (0.56 * fs), (long long) (0.9 * fs));
        info ("OctaveShifter: release after a muted end %.1f dB", db (tail, before));
        check (db (tail, before) < -40.0, "the octave voice comes back in the release of a muted note (%.1f dB)", db (tail, before));
    }

    // The harmonizer: muted, then frozen while still muted (a frozen frame is never muted).
    {
        vm::Harmonizer h;
        h.prepare (fs);
        vm::Settings hs;
        hs.dryKill = true;
        hs.ensemble = 0.0f;
        const auto y = hz22Tone (fs, 293.66, 1.0, [] (double) { return 1.0; });
        std::vector<float> l (y.size()), r (y.size());
        for (size_t pos = 0; pos + 64 <= y.size(); pos += 64)
        {
            vm::Harmonizer::Frame f;
            f.sounding = true;
            f.periodSamples = (float) (fs / 293.66);
            f.voiceCount = 1;
            f.semitones[0] = 4.0f;
            f.frozen = pos >= (size_t) (0.5 * fs);
            f.mute = pos >= (size_t) (0.4 * fs) && ! f.frozen;
            h.setFrame (f);
            h.process (y.data() + pos, l.data() + pos, r.data() + pos, 64, hs);
        }
        const auto db = [] (double a, double b) { return 20.0 * std::log10 ((a + 1.0e-12) / (b + 1.0e-12)); };
        const double before = hzRms (l, (long long) (0.3 * fs), (long long) (0.39 * fs));
        const double frozen = hzRms (l, (long long) (0.6 * fs), (long long) (0.9 * fs));
        info ("frozen after a mute: %.1f dB against before", db (frozen, before));
        check (db (frozen, before) > -12.0, "a freeze begun while muted is silent (%.1f dB)", db (frozen, before));
    }
}

// review 2.3: Double-String under "Ganz sicher", a note that ends in doubt (noise at the same level).
// With "Nur Töne der Tonart" and "Ton halten" the stage holds the note on after the tracker let it go:
// the octave voices stay muted through that hold, as they do without it.
inline void audio23CertainHold()
{
    const double fs = 48000.0;
    Synth synth (fs, 37);
    Signal sig = synth.render ({ rest (0.2), tone (62.0, 1.6, -20, 0.03), rest (0.6) }, Timbre());
    {
        std::mt19937 rng (5);
        std::normal_distribution<float> gauss (0.0f, 0.10f);
        for (size_t i = (size_t) (1.0 * fs); i < (size_t) (1.8 * fs); ++i)
            sig.samples[i] = 0.05f * sig.samples[i] + gauss (rng);
    }
    double tail[2] = { 0.0, 0.0 }, before[2] = { 0.0, 0.0 };
    int held[2] = { 0, 0 }, listed[2] = { 0, 0 };
    for (int hold = 0; hold < 2; ++hold)
    {
        vm::Settings s = int22Settings();
        s.doubleString = true;
        s.voicing = vm::scale::kFreeVoicing;
        s.freeVoicing = vm::scale::maskBit (12);
        s.response = vm::Response::Certain;
        s.keyFilter = hold != 0;
        s.pentaSustain = hold != 0;
        vm::Engine e;
        e.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (sig.samples.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
            const double t = (double) pos / fs;
            if (t > 1.1 && t < 1.8)
            {
                held[hold] += e.meter().held ? 1 : 0;
                listed[hold] += e.meter().audioVoiceCount > 0 ? 1 : 0;
            }
        }
        before[hold] = hzRms (left, (long long) (0.6 * fs), (long long) (0.95 * fs));
        tail[hold] = hzRms (left, (long long) (1.1 * fs), (long long) (1.8 * fs));
        info ("hold %d: %d hops held, %d list voices; out before %.4f, in the noise %.4f", hold, held[hold], listed[hold],
              before[hold], tail[hold]);
    }
    check (held[1] > 100, "the stage does not hold the note in this scenario (%d hops)", held[1]);
    check (before[0] > 0.02 && before[1] > 0.02, "the octave voice does not sound before the noise (%.4f, %.4f)", before[0], before[1]);
    for (int hold = 0; hold < 2; ++hold)
    {
        check (tail[hold] < 0.1 * before[hold], "hold %d: the octave voices play the doubtful tail (%.4f against %.4f)", hold,
               tail[hold], before[hold]);
        check (listed[hold] < 40, "hold %d: %d hops list audio voices in the noise", hold, listed[hold]);
    }
}

// 2.3 (integration): the timeline's red band names the key filter. A note outside C major with
// "Nur Töne der Tonart" on and "Ton halten" off sounds nowhere: Silent::keyFilter while it is bowed;
// the same note with the filter off is sent (no reason), and an in-key note is sent too.
inline void timelineKeyFilterReason()
{
    const double fs = 48000.0;
    Synth synth (fs, 41);
    Timbre timbre;
    int filtered[3] = {}, notesOn[3] = {};
    for (int run = 0; run < 3; ++run)
    {
        const double note = run == 2 ? 67.0 : 66.0;   // F#4 (not in C major) / G4
        Signal sig = synth.render ({ rest (0.2), tone (note, 0.8, -20, 0.03), rest (0.2) }, timbre);
        vm::Settings s = int22Settings();
        s.audioHarmony = false;
        s.keyFilter = run != 1;
        s.keyRoot = 0;
        s.scaleMode = 0;
        s.pentaSustain = false;
        vm::Engine e;
        e.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (sig.samples.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
            for (const vm::MidiEvent& m : ev)
                if ((m.bytes[0] & 0xF0) == 0x90 && m.bytes[2] > 0 && (m.bytes[0] & 0x0F) == s.midiChannel - 1)
                    ++notesOn[run];
            filtered[run] += e.meter().silentWhy == vm::Silent::keyFilter ? 1 : 0;
        }
    }
    info ("F#4 filtered: %d note-ons, %d hops \"Tonart\"; unfiltered: %d / %d; G4: %d / %d",
          notesOn[0], filtered[0], notesOn[1], filtered[1], notesOn[2], filtered[2]);
    check (notesOn[0] == 0 && filtered[0] > 100, "a filtered note: nothing sent, the reason is the key filter (%d hops)", filtered[0]);
    check (notesOn[1] >= 1 && filtered[1] == 0, "filter off: sent, no reason");
    check (notesOn[2] >= 1 && filtered[2] == 0, "a note of the key: sent, no reason");
}

} // namespace
