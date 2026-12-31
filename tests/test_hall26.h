// Audio effects routing, DSP and Sound-Preset compatibility.
#pragma once

inline void hall26Presets()
{
    vm::Settings old;
    check (vm::settingsfile::fromText ("audioHarmony=1\noverlapMs=390\nreleaseMs=820\n", old)
           && old.audioHarmony && ! old.hallEnabled && ! old.crazyGrains
           && vm::settingsfile::toText (old).find ("releaseMs=") == std::string::npos
           && vm::settingsfile::toText (old).find ("overlapMs=") == std::string::npos,
           "obsolete note lengths are ignored and never saved again");
    vm::HarmonyEffects bus;
    bus.prepare (48000);
    check (! bus.configure (old), "old Sound-Preset skips the wet effects");
    for (int i = 0; i < (int) std::size (vm::hallNames); ++i)
    {
        vm::Settings x = old, y;
        x.fxAudioSolo = x.fxMidiSolo = x.fxMidiHarmony = true;
        x.fxAudioHarmony = false;
        vm::applyHallPreset (x, i);
        const auto text = vm::settingsfile::toText (x);
        check (vm::settingsfile::fromText (text, y) && vm::settingsfile::toText (y) == text, "round trip: %s", vm::hallNames[i]);
        vm::keepOnPresetLoad (y, old);
        check (y.hallEnabled && y.crazyGrains == (i > 0) && y.grainMode == x.grainMode
               && y.grainRepeat == x.grainRepeat && y.grainSpace == x.grainSpace && y.grainTimeMs == x.grainTimeMs
               && y.grainMix == x.grainMix && y.grainActivity == x.grainActivity && y.grainOctaves == x.grainOctaves
               && y.hallMix == x.hallMix && y.hallDecaySec == x.hallDecaySec && y.hallDiffusion == x.hallDiffusion
               && y.hallDucking == x.hallDucking && y.hallHighCutHz == x.hallHighCutHz && y.hallLowCutHz == x.hallLowCutHz
               && y.hallPreDelayMs == x.hallPreDelayMs && y.grainDucking == x.grainDucking
               && y.fxAudioSolo && y.fxMidiSolo && y.fxMidiHarmony && ! y.fxAudioHarmony,
               "Sound-Preset restores every effect field and preserves routing: %s", vm::hallNames[i]);
    }
    // Same detector and MIDI path, even when both effects and the audio
    // shifter are active. A short stroke must actually feed the new tail.
    for (int block : { 64, 128 })
    {
        const int rate = block == 64 ? 44100 : 48000;
        vm::Settings before = hzSettings(), after;
        before.triad = true;
        after = before;
        vm::applyHallPreset (after, 2);
        vm::Engine a, b;
        a.prepare (rate);
        b.prepare (rate);
        vm::MidiEventList leftMidi, rightMidi;
        leftMidi.reserve (4096);
        rightMidi.reserve (4096);
        bool same = true;
        int sent = 0;
        double changed = 0;
        float input[128], x[128], y[128], r[128];
        for (int pos = 0; pos < rate; pos += block)
        {
            for (int j = 0; j < block; ++j)
                input[j] = pos + j < rate / 4 ? (float) (0.1 * std::sin (6.28318530718 * 220 * (pos + j) / rate)) : 0;
            leftMidi.clear();
            rightMidi.clear();
            a.process (input, block, before, leftMidi, x, r);
            b.process (input, block, after, rightMidi, y, r);
            sent += (int) leftMidi.size();
            same = same && leftMidi.size() == rightMidi.size();
            for (size_t i = 0; same && i < leftMidi.size(); ++i)
                same = leftMidi[i].size == rightMidi[i].size && leftMidi[i].sampleOffset == rightMidi[i].sampleOffset
                       && std::memcmp (leftMidi[i].bytes, rightMidi[i].bytes, leftMidi[i].size) == 0;
            for (int j = 0; j < block; ++j)
                if (pos > rate / 2)
                    changed += std::abs (x[j] - y[j]);
        }
        check (same && sent > 1 && changed > 0.01, "%d Hz, %d samples: changed audio tail %.4f, identical MIDI %d (%d events)",
               rate, block, changed, same, sent);
    }
}

inline HzOut fx26Run (const vm::Settings& s, int fs, int block, bool impulse)
{
    vm::HarmonyEffects fx;
    fx.prepare (fs);
    HzOut y;
    y.left.resize ((size_t) fs * 2);
    y.right.resize (y.left.size());
    const auto before = gHzAllocs.load();
    gHzCountAllocs = true;
    for (int i = 0; i < 2 * fs; ++i)
    {
        if (i % block == 0 || i == fs / 2)
            fx.configure (s);
        double l = impulse ? (i == 0 ? 1 : 0) : (i < fs / 2 ? 0.1 * std::sin (i * 6.28318530718 * 257 / fs) : 0);
        double r = l;
        fx.process (l, r, (float) l);
        y.left[(size_t) i] = (float) l;
        y.right[(size_t) i] = (float) r;
    }
    gHzCountAllocs = false;
    check (before == gHzAllocs.load(), "wet effects do not allocate");
    return y;
}

inline void hall26Room()
{
    for (int fs : { 44100, 48000 })
    {
        auto s = hzSettings();
        s.hallEnabled = true;
        s.hallMix = 1;
        s.hallPreDelayMs = 65;
        s.hallDecaySec = 3;
        const HzOut y = fx26Run (s, fs, 64, true);
        check (hzRms (y.left, 0, fs * 7 / 100) == 0, "pre-delay and tank have no direct tap");
        double power = 0, peak = 0, width = 0;
        int filled = 0;
        for (int i = fs / 8; i < fs / 2; ++i)
        {
            const double l = y.left[(size_t) i], r = y.right[(size_t) i];
            peak = std::max (peak, l * l);
            power += l * l;
            width += (l - r) * (l - r);
            if (std::abs (l) > 1e-6)
                ++filled;
        }
        check (power > 0.0001 && peak < power * 0.01 && filled > fs / 3 && width > power * 0.1,
               "dense stereo tail, %d Hz: peak %.3g of %.3g power, width %.3g, %d nonzero", fs, peak, power, width, filled);
        info ("%d Hz: %.3f %% of tail energy at strongest sample, %d samples above -120 dB", fs, 100 * peak / power, filled);
        s.hallDecaySec = 0.5f;
        const auto shortRoom = fx26Run (s, fs, 128, true);
        check (hzRms (shortRoom.left, fs / 2, fs) < 0.1 * hzRms (y.left, fs / 2, fs), "RT60 shortens the tail");
        s.hallDecaySec = 3;
        const auto natural = fx26Run (s, fs, 128, false);
        check (hzRms (natural.left, fs / 2, 6 * fs / 10) > hzRms (natural.left, fs, fs + fs / 10)
               && hzRms (natural.left, fs, fs + fs / 10) > 1e-6,
               "the room alone shapes the tail after a note");
    }
}

inline void hall26Grains()
{
    auto s = hzSettings();
    s.crazyGrains = true;
    s.grainMix = 1;
    s.grainRepeat = 0.65f;
    s.grainActivity = 0.9f;
    HzOut last;
    for (int mode = 0; mode <= 4; ++mode)
    {
        s.grainMode = mode;
        const auto a = fx26Run (s, 48000, 64, false);
        const auto b = fx26Run (s, 48000, 128, false);
        check (a.left == b.left && a.right == b.right, "grain mode %d independent of callback size", mode);
        check (a.left != a.right && a.left != last.left && hzRms (a.left, 0, 48000) > 0.0001,
               "grain mode %d produces distinct stereo audio", mode);
        for (float x : a.left)
            if (! std::isfinite (x) || std::abs (x) > 1)
            {
                check (false, "unstable feedback in mode %d", mode);
                break;
            }
        last = a;
    }
    s.grainMode = 1;
    s.grainRepeat = 0;
    s.grainTimeMs = 35;
    s.grainActivity = 0;
    const auto dry = fx26Run (s, 44100, 64, false);
    s.grainSpace = 1;
    const auto send = fx26Run (s, 44100, 64, false);
    check (dry.left == dry.right && hzRms (dry.left, 30000, 44100) == 0 && hzRms (send.left, 30000, 44100) > 1e-6,
           "zero activity keeps the centre, Space reaches the shared room even with Hall off");
    s.grainActivity = 1;
    const auto active = fx26Run (s, 44100, 64, false);
    s.grainOctaves = true;
    const auto octaves = fx26Run (s, 44100, 64, false);
    check (active.left != send.left && octaves.left != active.left, "activity changes the sound and the octave restriction removes fifths");
}

inline void hall26Offset()
{
    constexpr int fs = 48000, frames = 48000;
    // A shifted octave with the body kept needs a second partial in the
    // input. A lone sinusoid cancels at the half-period overlap.
    std::vector<float> signal (frames);
    for (int i = 0; i < frames; ++i)
    {
        const double phase = i * 6.28318530718 * 220.0 / fs;
        signal[(size_t) i] = (float) (0.08 * std::sin (phase) + 0.04 * std::sin (2 * phase));
    }
    for (bool octave : { false, true })
    {
        const auto render = [&] (float offset, bool root, bool freeze, bool loud)
        {
            auto s = hzSettings();
            if (loud)
            {
                s.harmonyTrimDb = 12;
                s.harmonyGainDb = 6;
                s.harmonyLevelCurve = vm::curve::flat (12);
            }
            vm::Harmonizer h;
            vm::OctaveShifter o;
            if (octave) o.prepare (fs); else h.prepare (fs);
            std::vector<float> y (frames);
            float right[64];
            for (int i = 0; i < frames; i += 64)
            {
                // Move the knob while the chord is already sounding or held.
                s.harmonyOffset = i >= 28032 ? offset : 0;
                const bool held = freeze && i >= fs / 2;
                if (octave)
                {
                    o.setState (root ? 0u : 4u, root, true, 57);
                    o.setFrozen (held);
                    o.process (signal.data() + i, y.data() + i, right, 64, s);
                }
                else
                {
                    auto f = hzFrame (true, fs / 220.0, { root ? 0.0f : 12.0f }, held);
                    if (root && ! held)
                    {
                        f.root = true;
                        f.voiceCount = 0;
                    }
                    h.setFrame (f);
                    h.process (signal.data() + i, y.data() + i, right, 64, s);
                }
            }
            return hzRms (y, 34000, frames);
        };
        for (bool loud : { false, true })
            for (bool root : { false, true })
                for (bool freeze : { false, true })
                {
                    const double base = render (0, root, freeze, loud), half = render (-0.5f, root, freeze, loud);
                    check (base > (loud ? 0.1 : 0.001) && std::abs (half / base - (root ? 1 : 0.5)) < 0.001,
                           "live offset gain %.4f, octave %d root %d freeze %d loud %d", half / base, octave, root, freeze, loud);
                    if (loud && ! freeze)
                        info ("offset in limiter, octave %d root %d: %.5f -> %.5f RMS", octave, root, base, half);
                }
    }
}

inline void hall27Routing()
{
    auto s = hzSettings();
    s.hallEnabled = true;
    s.hallMix = 1;
    s.hallPreDelayMs = 50;
    s.fxAudioHarmony = false;
    s.fxMidiSolo = s.fxMidiHarmony = true;
    vm::HarmonyEffects bus;
    bus.prepare (48000);
    check (! bus.configure (s), "MIDI-only Hall must bypass audio");
    s.fxMidiSolo = s.fxMidiHarmony = false;
    s.fxAudioSolo = true;
    for (bool octave : { false, true })
        for (bool harmonizer : { false, true })
        {
            // No pitch or chord, muted harmony input. Only the solo send
            // hears the original burst even on a wet-only device.
            s.audioHarmony = harmonizer;
            s.harmonyGainDb = -60;
            vm::Harmonizer h;
            vm::OctaveShifter o;
            if (octave) o.prepare (48000); else h.prepare (48000);
            float silent[64] {}, dry[64] {}, l[64], r[64];
            double leak = 0, tail = 0;
            for (int i = 0; i < 48000; i += 64)
            {
                for (int j = 0; j < 64; ++j)
                    dry[j] = i < 1920 ? (float) (0.1 * std::sin (0.045 * (i + j))) : 0;
                if (octave) o.process (silent, l, r, 64, s, dry);
                else h.process (silent, l, r, 64, s, dry);
                for (int j = 0; j < 64; ++j)
                    (i < 2400 ? leak : tail) += l[j] * l[j] + r[j] * r[j];
            }
            check (leak == 0 && tail > 0.001, "solo send, octave %d harmonizer %d: direct %.5f tail %.5f", octave, harmonizer, leak, tail);
        }

    // Selecting both destinations must not feed a live root twice.
    s.audioHarmony = true;
    s.fxAudioHarmony = true;
    vm::HarmonyEffects one, both;
    one.prepare (48000);
    both.prepare (48000);
    both.configure (s);
    s.fxAudioSolo = false;
    one.configure (s);
    double error = 0, energy = 0;
    for (int i = 0; i < 48000; ++i)
    {
        const float violin = (float) (0.1 * std::sin (0.03 * i));
        double a = violin, b = a, c = a, d = a;
        one.process (a, b, violin, violin, violin);
        both.process (c, d, violin, violin, violin);
        error += std::abs (a - c) + std::abs (b - d);
        energy += a * a;
    }
    check (energy > 0.01 && error == 0, "combined audio targets feed one copy of the root");
}

inline void hall27Ambient()
{
    auto s = hzSettings();
    s.crazyGrains = true;
    s.grainMix = 1;
    s.grainMode = 3;
    s.grainTimeMs = 45;
    s.grainRepeat = 0.8f;
    s.grainActivity = 0;
    const auto crest = [] (const HzOut& y)
    {
        double peak = 0;
        for (float v : y.left)
            peak = std::max (peak, (double) std::abs (v));
        return peak / hzRms (y.left, 0, 48000);
    };
    s.grainSpace = 0.30f;
    const auto small = fx26Run (s, 48000, 64, true);
    for (float space : { 0.5f, 1.0f })
    {
        s.grainSpace = space;
        const auto pad = fx26Run (s, 48000, 128, true);
        info ("Space %.0f %%: impulse crest %.2f (30 %%: %.2f)", 100 * space, crest (pad), crest (small));
        check (crest (pad) < 0.5 * crest (small) && pad.left != pad.right && hzRms (pad.left, 12000, 24000) > 1e-6,
               "Space diffuses transients into a sustained stereo cloud");
    }
    // A held harmony does not stop when the player lifts the bow.
    // The sidechain must recover independently of the continuing sound.
    vm::HarmonyEffects normal, ducked;
    normal.prepare (48000);
    ducked.prepare (48000);
    normal.configure (s);
    s.grainDucking = 1;
    ducked.configure (s);
    double ref[2] {}, reduced[2] {};
    for (int i = 0; i < 144000; ++i)
    {
        double a = 0.1 * std::sin (0.04 * i), b = a, c = a, d = a;
        const float bow = i < 72000 ? (float) a : 0;
        normal.process (a, b, bow);
        ducked.process (c, d, bow);
        if (i % 72000 >= 48000)
        {
            ref[i / 72000] += a * a + b * b;
            reduced[i / 72000] += c * c + d * d;
        }
    }
    info ("grain duck at full Space: %.2f dB playing, %.2f dB in pause",
          hzDb (std::sqrt (reduced[0] / ref[0])), hzDb (std::sqrt (reduced[1] / ref[1])));
    check (reduced[0] > 0 && reduced[0] < 0.5 * ref[0] && reduced[1] > 0.95 * ref[1],
           "the pad yields to a real bow, then swells over a held harmony");
}
