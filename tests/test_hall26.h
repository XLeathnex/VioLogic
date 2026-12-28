// The effect bus has no dependence on MIDI, the dry signal or the host block size.
#pragma once

inline void hall26Presets()
{
    vm::Settings old;
    check (vm::settingsfile::fromText ("audioHarmony=1\noverlapMs=390\nreleaseMs=820\n", old)
           && old.audioHarmony && ! old.hallEnabled && ! old.crazyGrains
           && old.releaseMs == 820 && old.overlapMs == 390, "old sustains keep their loop sound");
    vm::HarmonyEffects bus;
    bus.prepare (48000);
    check (! bus.configure (old, true), "old Sound-Preset skips the wet effects");
    for (int i = 0; i < (int) std::size (vm::hallNames); ++i)
    {
        vm::Settings x = old, y;
        vm::applyHallPreset (x, i);
        const auto text = vm::settingsfile::toText (x);
        check (vm::settingsfile::fromText (text, y) && vm::settingsfile::toText (y) == text, "round trip: %s", vm::hallNames[i]);
        vm::keepOnPresetLoad (y, old);
        check (y.hallEnabled && y.crazyGrains == (i > 0) && y.grainMode == x.grainMode
               && y.grainRepeat == x.grainRepeat && y.grainSpace == x.grainSpace && y.grainTimeMs == x.grainTimeMs
               && y.grainMix == x.grainMix && y.grainActivity == x.grainActivity && y.grainOctaves == x.grainOctaves
               && y.hallMix == x.hallMix && y.hallDecaySec == x.hallDecaySec && y.hallDiffusion == x.hallDiffusion
               && y.hallDucking == x.hallDucking && y.hallHighCutHz == x.hallHighCutHz && y.hallLowCutHz == x.hallLowCutHz
               && y.hallPreDelayMs == x.hallPreDelayMs && y.overlapMs == old.overlapMs && y.releaseMs == old.releaseMs,
               "Sound-Preset restores every effect field and leaves the timing: %s", vm::hallNames[i]);
    }
    // Same detector and MIDI path, even when both effects and the audio
    // shifter are active. A short stroke must actually feed the new tail.
    for (int block : { 64, 128 })
    {
        const int rate = block == 64 ? 44100 : 48000;
        vm::Settings before = hzSettings(), after;
        before.triad = true;
        before.overlapMs = 100;
        before.releaseMs = 210;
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

inline HzOut fx26Run (const vm::Settings& s, int fs, int block, bool impulse, bool change = false)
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
            fx.configure (s, i < fs / 2 || change, change && i == fs / 2);
        double l = impulse ? (i == 0 ? 1 : 0) : (i < fs / 2 ? 0.1 * std::sin (i * 6.28318530718 * 257 / fs) : 0);
        double r = l;
        fx.process (l, r);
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
        s.releaseMs = 240;
        const auto timed = fx26Run (s, fs, 128, false);
        check (hzRms (timed.left, fs / 2, 6 * fs / 10) > 0.0001 && hzRms (timed.left, 8 * fs / 10, fs) == 0,
               "release fades the diffuse return to silence");
        s.overlapMs = 360;
        const auto overlap = fx26Run (s, fs, 64, false, true);
        check (hzRms (overlap.left, fs / 2, 6 * fs / 10) > hzRms (overlap.left, fs, fs + fs / 10),
               "the same room decays across a chord change");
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
        const auto render = [&] (float offset, bool root, bool freeze)
        {
            auto s = hzSettings();
            s.harmonyOffset = offset;
            vm::Harmonizer h;
            vm::OctaveShifter o;
            if (octave) o.prepare (fs); else h.prepare (fs);
            std::vector<float> y (frames);
            float right[64];
            for (int i = 0; i < frames; i += 64)
            {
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
        for (bool root : { false, true })
            for (bool freeze : { false, true })
            {
                const double base = render (0, root, freeze), half = render (-0.5f, root, freeze);
                check (base > 0.001 && std::abs (half / base - (root ? 1 : 0.5)) < 0.001,
                       "offset gain %.4f, octave %d root %d freeze %d", half / base, octave, root, freeze);
            }
    }
}
