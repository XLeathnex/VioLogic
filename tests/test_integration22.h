// Tests for the 2.2 audio harmony next to the MIDI harmony (Engine::updateHarmonizerFrame and
// Engine::process): one glissando-lock decision for both, no bend jumps under the lock, chord
// changes and drop voicing under the lock, the jump guard in the audio, the double-string
// switch without a gap, its clip LED and CPU share.
#pragma once

namespace
{

struct Int22Hop
{
    double t = 0.0;
    float pitch = 0.0f;              // the pitch the frame is built on (0 = not sounding)
    std::vector<int> midi;           // the MIDI harmony (meter.triad)
    std::vector<float> audio;        // the audio voices, absolute (fractional MIDI notes)
    bool glissHeld = false, jump = false;
    float detected = 0.0f;           // meter.pitch (the raw estimate of this hop)
};

using Int22Hook = std::function<void (vm::Engine&, double, vm::Settings&)>;

/** Runs one engine hop by hop and records what MIDI and audio harmony do. */
inline std::vector<Int22Hop> int22Run (const Signal& sig, const vm::Settings& s, const Int22Hook& hook = nullptr,
                                       std::vector<float>* outLeft = nullptr, vm::Engine* keep = nullptr)
{
    const double fs = 48000.0;
    vm::Engine local;
    vm::Engine& e = keep != nullptr ? *keep : local;
    e.prepare (fs);
    std::vector<float> left (sig.samples.size()), right (sig.samples.size());
    vm::MidiEventList ev;
    ev.reserve (1 << 14);
    std::vector<Int22Hop> hops;
    const int block = e.hopSize();
    vm::Settings cur = s;
    for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
    {
        const double t = (double) pos / fs;
        if (hook)
            hook (e, t, cur);
        ev.clear();
        e.process (sig.samples.data() + pos, block, cur, ev, left.data() + pos, right.data() + pos);
        const vm::Engine::Meter& m = e.meter();
        const vm::Harmonizer::Frame& f = e.harmonizerFrame();
        Int22Hop h;
        h.t = t;
        h.pitch = f.sounding && f.periodSamples > 0.0f ? (float) hzToNote (fs / f.periodSamples) : 0.0f;
        for (int i = 0; i < m.triadCount; ++i)
            h.midi.push_back (m.triad[i]);
        if (f.sounding)
            for (int i = 0; i < f.voiceCount; ++i)
                h.audio.push_back (h.pitch + f.semitones[i]);
        h.glissHeld = m.glissHeld;
        h.jump = m.jumpBlocked;
        h.detected = m.pitch;
        hops.push_back (h);
    }
    if (outLeft != nullptr)
        *outLeft = left;
    return hops;
}

/** Milliseconds in which the audio voices (rounded) are not the MIDI harmony notes. */
inline double int22Mismatch (const std::vector<Int22Hop>& hops, double hopMs)
{
    double bad = 0.0;
    for (const Int22Hop& h : hops)
    {
        std::multiset<int> midi (h.midi.begin(), h.midi.end()), audio;
        for (float a : h.audio)
            audio.insert ((int) std::lround (a));
        if (midi != audio)
            bad += hopMs;
    }
    return bad;
}

/** MIDI harmony on channel 16, audio voices with dryKill, the root left out (so both lists compare). */
inline vm::Settings int22Settings()
{
    vm::Settings s = baseSettings();
    s.triad = true;
    s.midiChannel = 15;
    s.triadChannel = 16;
    s.audioHarmony = true;
    s.dryKill = true;
    s.rootInHarmony = false;
    s.dropVoicing = false;
    s.vibratoCoupling = 0.0f;
    return s;
}

inline void integration22Congruent()
{
    const double fs = 48000.0;
    // Slides of every speed, with and without the lock: the audio voices are the MIDI harmony in
    // every hop (2.2.0: an unlocked root change came 24 ms late in the audio, and slides of 4-5
    // semitones per second locked the audio but not the MIDI for over a second).
    for (double secs : { 0.08, 0.3, 0.8, 1.0, 2.0 })
        for (int lock = 0; lock <= 1; ++lock)
        {
            Synth synth (fs, 7);
            const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.5, -20, 0.02), slide (62.0, 66.0, secs), tone (66.0, 0.5, -20, 0) },
                                             Timbre());
            vm::Settings s = int22Settings();
            s.glissLock = lock != 0;
            vm::Engine probe;
            probe.prepare (fs);
            const auto hops = int22Run (sig, s);
            const double hopMs = 1000.0 * probe.hopSize() / fs;
            const double bad = int22Mismatch (hops, hopMs);
            int held = 0;
            for (const Int22Hop& h : hops)
                held += h.glissHeld ? 1 : 0;
            info ("slide 62->66 in %.2f s, lock %d: audio and MIDI differ %.1f ms, gliss held %d hops", secs, lock, bad, held);
            check (bad <= 3.0, "audio and MIDI harmony congruent (slide %.2f s, lock %d: %.1f ms apart)", secs, lock, bad);
            if (lock != 0 && secs <= 0.3)
                check (held > 0, "a fast slide is held and shown (meter.glissHeld)");
        }
}

inline void integration22LockBend()
{
    const double fs = 48000.0;
    // Lock with vibrato coupling: no jump at the lock's onset, no following of the slide, no
    // fall back at its end (2.2.0: up to 3.96 semitones in one hop on an 80 ms slide).
    for (double secs : { 0.08, 0.15, 0.3, 0.6 })
    {
        Synth synth (fs, 9);
        const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.5, -20, 0.02), slide (62.0, 66.0, secs), tone (66.0, 0.5, -20, 0) },
                                         Timbre());
        vm::Settings s = int22Settings();
        s.glissLock = true;
        s.vibratoCoupling = 1.0f;
        const auto hops = int22Run (sig, s);
        float worst = 0.0f, prev = -1.0f, highest = 0.0f;
        for (const Int22Hop& h : hops)
        {
            if (h.audio.empty())
            {
                prev = -1.0f;
                continue;
            }
            const float top = *std::max_element (h.audio.begin(), h.audio.end());
            if (prev > 0.0f && h.t > 0.3)
                worst = std::max (worst, std::abs (top - prev));
            if (h.t > 0.7)
                highest = std::max (highest, top);
            prev = top;
        }
        info ("locked slide %.2f s: worst move of the top voice in one hop %.3f st, highest %.2f", secs, (double) worst, (double) highest);
        check (worst < 0.4f, "no jump of the locked voices (slide %.2f s: %.2f st)", secs, (double) worst);
        check (highest < 70.0f, "the locked voices do not follow the slide (slide %.2f s: up to %.2f)", secs, (double) highest);
    }

    // Vibrato after a locked slide is still followed (vibrato coupling 1).
    {
        Synth synth (fs, 29);
        Segment a = tone (62.0, 0.8, -20, 0.02);
        a.vibratoDepth = 0.35;
        a.vibratoRateHz = 5.5;
        Segment b = tone (65.0, 1.2, -20, 0);
        b.vibratoDepth = 0.35;
        b.vibratoRateHz = 5.5;
        const Signal sig = synth.render ({ rest (0.2), a, slide (62.0, 65.0, 0.25), b }, Timbre());
        vm::Settings s = int22Settings();
        s.glissLock = true;
        s.vibratoCoupling = 1.0f;
        const auto hops = int22Run (sig, s);
        const double end = hops.back().t;
        float pmin = 1e9f, pmax = -1e9f, vmin = 1e9f, vmax = -1e9f;
        int held = 0, n = 0;
        for (const Int22Hop& h : hops)
            if (h.t > end - 0.8 && ! h.audio.empty())
            {
                const float top = *std::max_element (h.audio.begin(), h.audio.end());
                pmin = std::min (pmin, h.pitch);
                pmax = std::max (pmax, h.pitch);
                vmin = std::min (vmin, top);
                vmax = std::max (vmax, top);
                held += h.glissHeld ? 1 : 0;
                ++n;
            }
        info ("vibrato after a locked slide: pitch range %.2f, top voice %.2f..%.2f (%.2f), held %d/%d",
              (double) (pmax - pmin), (double) vmin, (double) vmax, (double) (vmax - vmin), held, n);
        check (held == n, "the slide stays held");
        check (std::abs ((vmax - vmin) - (pmax - pmin)) < 0.15f && vmin > 68.4f && vmax < 69.6f,
               "the locked voices follow the vibrato around their notes (%.2f..%.2f)", (double) vmin, (double) vmax);
    }
}

inline void integration22LockChordAndDrop()
{
    const double fs = 48000.0;
    // External chords: D4 over Dm, slid to E4 (held), then the keyboard plays B minor. MIDI
    // re-voices the held root, and the audio must do the same (2.2.0: it kept F natural).
    {
        Synth synth (fs, 17);
        const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.5, -20, 0.02), slide (62.0, 64.0, 0.12), tone (64.0, 1.0, -20, 0) },
                                         Timbre());
        vm::Settings s = int22Settings();
        s.glissLock = true;
        s.harmonySource = vm::HarmonySource::ExternalChords;
        s.chordMode = vm::ChordMode::Diatonic;
        const auto noteOn = [] (int n) { vm::MidiEvent m; m.bytes[0] = 0x90; m.bytes[1] = (uint8_t) n; m.bytes[2] = 90; m.size = 3; return m; };
        const auto noteOff = [] (int n) { vm::MidiEvent m; m.bytes[0] = 0x80; m.bytes[1] = (uint8_t) n; m.bytes[2] = 0; m.size = 3; return m; };
        int phase = 0;
        const auto hops = int22Run (sig, s, [&] (vm::Engine& e, double t, vm::Settings&) {
            if (phase == 0 && t >= 0.05)
            {
                const vm::MidiEvent c[3] = { noteOn (50), noteOn (53), noteOn (57) };
                e.chordInput (c, 3);
                phase = 1;
            }
            if (phase == 1 && t >= 1.1)
            {
                const vm::MidiEvent c[6] = { noteOff (50), noteOff (53), noteOff (57), noteOn (47), noteOn (50), noteOn (54) };
                e.chordInput (c, 6);
                phase = 2;
            }
        });
        double bad = 0.0;
        bool heldAfter = false, sharp = false;
        for (const Int22Hop& h : hops)
        {
            if (h.t < 1.1)
                continue;
            std::multiset<int> midi (h.midi.begin(), h.midi.end()), audio;
            for (float a : h.audio)
                audio.insert ((int) std::lround (a));
            if (midi != audio)
                bad += 64.0 / 48.0;
            heldAfter = heldAfter || h.glissHeld;
            sharp = sharp || audio.count (66) > 0;
        }
        info ("chord change under the lock: audio and MIDI differ %.1f ms after it", bad);
        check (heldAfter && sharp, "the held harmony is re-voiced to B minor in the audio (F#)");
        check (bad <= 3.0, "audio follows the MIDI re-voicing under the lock (%.1f ms apart)", bad);
    }

    // Drop voicing under the lock: A4 in C major (C5, E5 dropped to E4), slid down past E4 and up
    // past F5. The dropped voice must not flip an octave (2.2.0: E4 -> E5 and back).
    for (int dir = 0; dir < 2; ++dir)
    {
        Synth synth (fs, 11);
        const double a = 69.0, b = dir == 0 ? 63.0 : 77.0;
        const Signal sig = synth.render ({ rest (0.2), tone (a, 0.4, -20, 0.02), slide (a, b, 0.5), tone (b, 0.4, -20, 0) }, Timbre());
        vm::Settings s = int22Settings();
        s.glissLock = true;
        s.dropVoicing = true;
        const auto hops = int22Run (sig, s);
        std::set<std::vector<int>> seen;
        for (const Int22Hop& h : hops)
        {
            if (h.audio.empty())
                continue;
            std::vector<int> v;
            for (float x : h.audio)
                v.push_back ((int) std::lround (x));
            std::sort (v.begin(), v.end());
            seen.insert (v);
        }
        check (seen.size() == 1 && seen.begin()->size() == 2 && (*seen.begin())[0] == 64,
               "drop voicing stays under the locked slide (%s: %d voicings)", dir == 0 ? "down" : "up", (int) seen.size());
    }
}

inline void integration22JumpGuard()
{
    const double fs = 48000.0;
    // D4, then 35 ms of A4 the jump guard holds back, then D4 again. One voice +4: MIDI stays on
    // F#4 (66); the audio must sound F#4 too, although the harmonizer hears A4 (2.2.0: C#5).
    Synth synth (fs, 23);
    const Signal sig = synth.render ({ rest (0.2), tone (62.0, 0.04, -20, 0.01), tone (69.0, 0.035, -20, 0), tone (62.0, 0.4, -20, 0) }, Timbre());
    vm::Settings s = int22Settings();
    s.jumpGuard = true;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (4);
    s.harmonyMode = vm::HarmonyMode::Chromatic;
    s.ensemble = 0.0f;
    std::vector<float> left;
    const auto hops = int22Run (sig, s, nullptr, &left);

    // 2.3: the leap is taken as the pitch heard once it has held for AudioPitchGuard::kStableHops clear
    // hops (2.2 took every hop's raw estimate, which on real takes flipped string and octave hop by hop);
    // from then on the frame is on the leap (A4), not on a stray estimate, and the voice on F#4.
    int heldHops = 0, framesOk = 0, judged = 0;
    for (const Int22Hop& h : hops)
        if (h.jump && ! h.audio.empty())
        {
            ++heldHops;
            if (heldHops < vm::AudioPitchGuard::kStableHops)
                continue;
            ++judged;
            const bool midiHeld = h.midi.size() == 1 && h.midi[0] == 66;
            if (midiHeld && std::abs (h.audio[0] - 66.0f) < 0.3f && std::abs (h.pitch - 69.0f) < 0.3f)
                ++framesOk;
        }
    info ("jump guard: %d hops held, %d of the %d after the guard's wait with the frame on the leap and the voice on F#4",
          heldHops, framesOk, judged);
    check (heldHops > 10, "the jump guard holds the leap (%d hops)", heldHops);
    check (framesOk >= judged - 1, "the audio voice is built on the leap and stays on the held harmony (%d/%d)", framesOk, judged);

    // What sounds: a second engine listens to the output during the hold.
    vm::Engine ear;
    ear.prepare (fs);
    vm::Settings es = baseSettings();
    es.lowestNote = 40;
    es.highestNote = 96;
    vm::MidiEventList ev;
    ev.reserve (4096);
    int heard = 0, onHarmony = 0, onLeap = 0;
    for (size_t pos = 0, k = 0; pos + 64 <= left.size() && k < hops.size(); pos += 64, ++k)
    {
        ev.clear();
        ear.process (left.data() + pos, 64, es, ev);
        if (hops[k].jump && k > 3 && hops[k - 3].jump && ear.meter().voiced)
        {
            ++heard;
            onHarmony += std::abs (ear.meter().pitch - 66.0f) < 0.5f ? 1 : 0;
            onLeap += std::abs (ear.meter().pitch - 73.0f) < 0.5f ? 1 : 0;   // the leap's harmony (C#5)
        }
    }
    info ("jump guard: output on F#4 in %d of %d readings, on the leap's C#5 in %d", onHarmony, heard, onLeap);
    // 2.3: the first ~7 ms of the 35 ms leap still sound from the old reference (the guard's wait)
    check (heard > 5 && onHarmony * 10 >= heard * 6 && onLeap * 10 <= heard * 2,
           "the audio sounds the held harmony during the hold (%d/%d, leap %d)", onHarmony, heard, onLeap);
}

inline void integration22DoubleStringSwitch()
{
    const double fs = 48000.0;
    Synth synth (fs, 21);
    const Signal sig = synth.render ({ rest (0.2), tone (69.0, 1.6, -20, 0.02) }, Timbre());
    vm::Settings s = int22Settings();
    s.rootInHarmony = true;
    s.vibratoCoupling = 1.0f;
    s.voicing = vm::scale::kFreeVoicing;
    s.freeVoicing = vm::scale::maskBit (24 - 12) | vm::scale::maskBit (24 + 12) | vm::scale::maskBit (24);

    // Switched on and off mid-note: no gap in the output (2.2.0: 5-10 ms of silence with dryKill).
    {
        std::vector<float> left;
        int22Run (sig, s, [] (vm::Engine&, double t, vm::Settings& cur) { cur.doubleString = t >= 0.7 && t < 1.3; }, &left);
        for (double t0 : { 0.7, 1.3 })
        {
            double lowest = 0.0;
            for (double w = t0 - 0.01; w < t0 + 0.03; w += 0.002)
            {
                double e = 0.0;
                int n = 0;
                for (long long i = (long long) (w * fs); i < (long long) ((w + 0.002) * fs); ++i, ++n)
                    e += (double) left[(size_t) i] * left[(size_t) i];
                lowest = std::min (lowest, 10.0 * std::log10 (e / n + 1e-12));
            }
            info ("double-string switched at %.1f s: lowest 2 ms level %.1f dB", t0, lowest);
            check (lowest > -45.0, "no gap when double-string mode is switched mid-note (%.1f dB)", lowest);
        }
    }

    // Clip LED and CPU share in double-string mode: a too hot trimmed input lights the LED, a
    // quiet one lets it go out; the OctaveShifter's time counts as the audio harmonizer's.
    {
        vm::Engine e;
        vm::Settings d = s;
        d.doubleString = true;
        d.harmonyTrimDb = 12.0f;
        Synth loud (fs, 5);
        const Signal hot = loud.render ({ rest (0.1), tone (69.0, 0.4, -3.0, 0.02) }, Timbre());
        int22Run (hot, d, nullptr, nullptr, &e);
        check (e.meter().harmonyClip, "the clip LED lights in double-string mode (trim +12 dB, loud input)");
        check (e.harmonizerSeconds() > 0.0, "the OctaveShifter's time counts as the audio harmonizer's (%.6f s)", e.harmonizerSeconds());

        // Lit by the harmonizer, then double-string mode on with a quiet input: the LED goes out.
        vm::Settings h = s;
        h.harmonyTrimDb = 12.0f;
        const Signal both = loud.render ({ rest (0.1), tone (69.0, 0.2, -3.0, 0.02), tone (69.0, 0.8, -40.0, 0.0) }, Timbre());
        bool litBefore = false;
        int22Run (both, h, [&] (vm::Engine& en, double t, vm::Settings& cur) {
            if (t < 0.3)
                litBefore = litBefore || en.meter().harmonyClip;
            cur.doubleString = t >= 0.3;
            cur.harmonyTrimDb = t >= 0.3 ? 0.0f : 12.0f;
        }, nullptr, &e);
        check (litBefore, "the harmonizer lit the LED first");
        check (! e.meter().harmonyClip, "the LED goes out in double-string mode once nothing clips");
    }
}

} // namespace
