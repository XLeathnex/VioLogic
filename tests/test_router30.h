#pragma once

inline void routing30Matrix()
{
    using namespace routing;
    Matrix m;
    check (! m.enabled, "3.0: existing rigs retain the stereo route");
    for (int i = 0; i < 17; ++i)
    {
        m.enabled = (i & 1) != 0;
        for (size_t j = 0; j < m.channels.size(); ++j)
            m.channels[j] = (i + (int) j * 7) % 17;
        const auto copy = Matrix::unpack (m.pack());
        check (copy.enabled == m.enabled && copy.channels == m.channels, "3.0: atomic matrix round trip %d", i);
    }
    m.enabled = true;
    m.channels = { -2, 1024, 3, 3, 0, 0, 15, 16 };
    const auto copy = Matrix::unpack (m.pack());
    check (copy.channels[0] == 0 && copy.channels[1] == 16 && copy.channels[7] == 16,
           "3.0: invalid channels are bounded before packing");
    check (copy.conflict (0) && copy.conflict (3) && ! copy.conflict (1) && ! copy.conflict (2) &&
           ! copy.conflict (-1) && ! copy.conflict (4), "3.0: only shared destinations across buses count as conflicts");
    m.channels = { 1, 2, 2, 4, 5, 6, 6, 7 };
    for (int bus = 0; bus < 4; ++bus)
        check (m.conflict (bus), "3.0: partial overlap flagged for bus %d", bus);
    const auto illegal = Matrix::unpack (~uint64_t (0));
    check (std::all_of (illegal.channels.begin(), illegal.channels.end(), [] (int n) { return n == 16; }),
           "3.0: invalid saved fields cannot exceed the 16-channel matrix");

    Wish w;
    w.input = "Violin"; w.output = "Out"; w.multiOut = true;
    const Present available { {"Violin"}, {"Out"}, "Out", 32 };
    const auto decision = reconcile (w, { "Violin", "Out", { 0, 2 } }, available);
    check (decision.action == Decision::Action::openOutput && decision.outputChannels.first == 0
           && decision.outputChannels.count == 16, "3.0: matrix uses the first 16 channels of a larger interface");
}

inline void routing30Mixer()
{
    using namespace routing;
    constexpr int n = 128;
    BusMixer mixer;
    Matrix m;
    m.enabled = true;
    float input[8][n] {}, output[16][n] {};
    float* dest[16] {};
    const float* src[8] {};
    const auto clear = [&]
    {
        for (int i = 0; i < 16; ++i)
        {
            dest[i] = output[i];
            std::fill_n (dest[i], n, 0);
        }
    };
    for (int j = 0; j < 8; ++j)
    {
        std::fill_n (input[j], n, (float) (j + 1) / 16);
        src[j] = input[j];
    }
    for (int start : { 0, 8 })
    {
        clear();
        mixer.prepare (44100, 0xffffu);
        for (int j = 0; j < 8; ++j) m.channels[(size_t) j] = start + j + 1;
        mixer.mix (m, src, dest, 16, 5, n - 10);
        for (int c = 0; c < 16; ++c)
        {
            const float target = c >= start && c < start+8 ? input[c - start][0] : 0;
            check (std::abs (dest[c][5] - target) < 1e-6f && std::abs (dest[c][n - 6] - target) < 1e-6f
                   && std::abs (dest[c][4]) < 1e-6f && std::abs (dest[c][n - 5]) < 1e-6f,
                   "3.0: stereo channel %d and sample boundaries", c+1);
        }
    }
    clear();
    mixer.prepare (44100, (1u << 3) | (1u << 8) | (1u << 15));
    // Calibration must not leak onto unassigned hardware or double a mono send.
    const auto checkExample = [&] (int l, int r, int count, float* expectedL, float* expectedR)
    {
        m.channels = { 4, 9, l, r, 4, 16, 9, 16 };
        const auto example = mixer.exampleOutputs (m, dest, count);
        check (example[0] == expectedL && example[1] == expectedR,
               "3.0: calibration follows only Solo Wet %d/%d (%d buffers)", l, r, count);
    };
    checkExample (0, 0, 3, nullptr, nullptr);
    checkExample (1, 2, 3, nullptr, nullptr);
    checkExample (9, 16, 3, dest[1], dest[2]);
    checkExample (16, 9, 3, dest[2], dest[1]);
    checkExample (9, 9, 3, dest[1], nullptr);
    checkExample (0, 16, 3, dest[2], nullptr);
    checkExample (9, 16, 2, dest[1], nullptr);
    checkExample (16, 16, 2, nullptr, nullptr);
    dest[1] = nullptr;
    checkExample (9, 16, 3, dest[2], nullptr);
    clear();
    m.channels = { 4, 4, 0, 0, 9, 16, 9, 1 };
    mixer.mix (m, src, dest, 3, 0, n);
    check (std::abs (dest[0][0] - .09375f) < 1e-6f && std::abs (dest[1][0] - .75f) < 1e-6f
           && std::abs (dest[2][0] - .375f) < 1e-6f, "3.0: mono averages, shared buses sum, missing channel never reroutes");
    clear();
    mixer.prepare (44100, 3);
    m.channels = { 1, 2, 1, 2, 1, 2, 1, 2 };
    input[1][0] = std::numeric_limits<float>::quiet_NaN();
    mixer.mix (m, src, dest, 2, 0, n);
    check (std::isfinite (dest[1][0]) && std::abs (dest[1][1] - 1) < 1e-6f, "3.0: finite, bounded sum on coincident buses");
    input[1][0] = .125f;

    for (const int rate : { 44100, 48000, 96000 })
    {
        mixer.prepare (rate, 3);
        m.channels = { 1, 0, 0, 0, 0, 0, 0, 0 };
        clear();
        mixer.mix (m, src, dest, 2, 0, n);
        float previous = dest[0][n-1];
        m.channels[0] = 2;
        bool smooth = true;
        int reached = -1;
        for (int b = 0; b < 7; ++b)
        {
            clear();
            mixer.mix (m, src, dest, 2, 0, n);
            for (int i = 0; i < n; ++i)
            {
                const float a = dest[0][i], b2 = dest[1][i];
                smooth &= a <= previous && previous - a < .00025f && std::abs (a + b2 - input[0][i]) < 2e-6f;
                if (reached < 0 && a < 1e-6f) reached = b*n + i + 1;
                previous = a;
            }
        }
        check (smooth && std::abs (reached - .007 * rate) <= 1.1,
               "3.0: monotonic 7 ms channel change across 128-sample blocks at %d Hz (%d samples)", rate, reached);
    }
}

inline void routing30Filter()
{
    using namespace vm;
    for (const int rate : { 44100, 48000, 96000 })
    {
        InputFilter filter;
        filter.prepare (rate);
        Settings s;
        filter.configure (s);
        bool unchanged = true;
        for (int i = 0; i < 512; ++i)
        {
            const double sample = std::sin (i * .027);
            const double out = filter.process (sample);
            unchanged &= std::memcmp (&out, &sample, sizeof (sample)) == 0;
        }
        check (unchanged, "3.0: factory input filter is bit transparent at %d Hz", rate);
        const auto response = [&] (double f)
        {
            filter.prepare (rate);
            filter.configure (s);
            double in = 0, out = 0;
            for (int i = 0; i < rate * 2; ++i)
            {
                const double x = std::sin (6.283185307179586 * f * i / rate);
                const double y = filter.process (x);
                if (i >= rate) { in += x*x; out += y*y; }
            }
            return std::sqrt (out / in);
        };
        s.preHighPass = true; s.preHighHz = 100;
        check (response (20) < .05 && response (440) > .99, "3.0: high-pass attenuates handling noise at %d Hz", rate);
        s.preHighPass = false; s.preLowPass = true; s.preLowHz = 3200;
        check (response (15000) < .05 && response (440) > .99, "3.0: low-pass preserves the violin at %d Hz", rate);
        s.preLowPass = false; s.preNotch = true; s.preNotchHz = 50; s.preNotchQ = 12;
        check (response (50) < .001 && response (65) > .98 && response (440) > .999, "3.0: narrow mains rejection at %d Hz", rate);
        s = {};
        filter.prepare (rate);
        filter.configure (s);
        for (int i = 0; i < 128; ++i) filter.process (.5);
        s.preHighPass = true;
        filter.configure (s);
        const double first = filter.process (.5);
        double last = first;
        for (int i = 0; i < rate / 10; ++i) last = filter.process (.5);
        check (std::abs (first - .5) < .001 && std::abs (last) < 1e-5, "3.0: high-pass fades in without a discontinuity");
        s.preHighPass = false;
        filter.configure (s);
        for (int i = 0; i < rate / 100; ++i) last = filter.process (.5);
        check (std::abs (last - .5) < 1e-9, "3.0: bypass returns to unity");
    }
}
