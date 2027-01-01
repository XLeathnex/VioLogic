#include "EffectRack.h"
#include "HarmonyEffects.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace vm
{
namespace
{
    constexpr float pi = 3.14159265359f;
    float gain (float db) noexcept { return std::exp2 (db / 6.020599913f); }
    float finite (float x) noexcept
    {
        return std::isfinite (x) && std::abs (x) > 1e-22f ? std::clamp (x, -16.0f, 16.0f) : 0;
    }
    float smooth (float& state, float x, float coefficient) noexcept
    {
        state += coefficient * (x - state);
        if (std::abs (state) < 1e-22f) state = 0;
        return state;
    }
    float follow (float& state, float x, float attack, float release) noexcept
    {
        return smooth (state, x, x > state ? attack : release);
    }

    // Topology-preserving state-variable filter. The state survives knob
    // motion, including the continuous frequency sweep of the envelope wah.
    struct Filter
    {
        double i1 = 0, i2 = 0;
        float tick (float x, float g, float damping, float direct, float band, float low) noexcept
        {
            const double b = (i1 + g * (x - i2)) / (1.0 + g * (g + damping));
            const double l = i2 + g * b;
            i1 = 2 * b - i1;
            i2 = 2 * l - i2;
            if (std::abs (i1) < 1e-25) i1 = 0;
            if (std::abs (i2) < 1e-25) i2 = 0;
            return (float) (x * direct + b * band + l * low);
        }
    };
    struct Channel
    {
        Filter filters[5];
        float dc = 0, last = 0, tone = 0, dark = 0;
        float ap[4] {}, feedback = 0;

        float drive (float x, const float* p, bool fuzz) noexcept
        {
            if (! fuzz)
                x -= smooth (dc, x, p[2]);
            // Two substeps plus a pair of low-pass poles before decimating.
            // Subtract the transfer's value at zero to avoid DC at rest.
            const float midpoint = 0.5f * (last + x);
            last = x;
            for (float part : { midpoint, x })
            {
                const float v = part * p[0];
                const float y = fuzz ? std::clamp (v + p[2], -1.0f, 1.0f) - p[2]
                                     : v / std::sqrt (1.0f + v * v);
                smooth (dark, smooth (tone, y, p[1]), p[1]);
            }
            return p[3] * (fuzz ? dark - smooth (dc, dark, p[4]) : dark);
        }
        float phaseShift (float x, float a, float amount) noexcept
        {
            x += feedback * amount;
            for (auto& z : ap)
            {
                const float y = z - a * x;
                z = finite (x + a * y);
                x = y;
            }
            feedback = finite (x);
            return x;
        }
        float body (float x, const float* p) noexcept
        {
            // Modal approximations, not a measured instrument IR. Two
            // moderately broad wood modes retain intonation and vibrato.
            auto bell = [&] (int i, float g, float a, float q)
            {
                const float k = 1 / (q * a);
                x = filters[i].tick (x, g, k, 1, k * (a * a - 1), 0);
            };
            bell (0, p[0], p[1], 3.2f);
            bell (1, p[8], p[2], 3.7f);
            bell (2, p[9], p[2], 4.2f);
            bell (3, p[3], p[4], .9f);
            constexpr float k = 1.41421356f;
            return filters[4].tick (x, p[10], k, p[5] * p[5], k * p[5] * (1 - p[5]), 1 - p[5] * p[5]);
        }
        float equalise (float x, const float* p) noexcept
        {
            constexpr float k = 1.41421356f;
            // Low shelf, bell, high shelf. At 0 dB the corresponding
            // stage is exactly the identity even while the state evolves.
            x = filters[0].tick (x, p[5], k, 1, k * (p[0] - 1), p[0] * p[0] - 1);
            x = filters[1].tick (x, p[2], p[3], 1, p[3] * (p[1] * p[1] - 1), 0);
            return filters[2].tick (x, p[6], k, p[4] * p[4], k * p[4] * (1 - p[4]), 1 - p[4] * p[4]);
        }
    };

    using Pair = std::array<float, 2>;
    struct Delay
    {
        std::vector<Pair> buffer;
        int pos = 0, filled = 0;
        float length = 0, next = 0, morph = 0;

        void reset() noexcept { pos = filled = 0; length = next = morph = 0; }
        float read (float back, size_t c) const noexcept
        {
            back = std::max (1.0f, back);
            const int d = (int) back;
            if (d > filled) return 0;
            int i = pos - d;
            if (i < 0) i += (int) buffer.size();
            const int j = i == 0 ? (int) buffer.size() - 1 : i - 1;
            const float a = buffer[(size_t) i][c];
            const float b = d < filled ? buffer[(size_t) j][c] : 0;
            return a + (back - (float) d) * (b - a);
        }
        Pair taps (float time, float step) noexcept
        {
            // Moving a long delay head creates a large pitch glide. Instead
            // crossfade two fixed taps and accept a new target at its end.
            if (length <= 0) length = next = time;
            if (morph <= 0) next = time;
            Pair result { read (length, 0), read (length, 1) };
            if (std::abs (next - length) > 1e-5f)
            {
                morph = std::min (1.0f, morph + step);
                for (size_t c = 0; c < 2; ++c)
                    result[c] += morph * (read (next, c) - result[c]);
                if (morph >= 1)
                {
                    length = next;
                    morph = 0;
                }
            }
            return result;
        }
        void write (float left, float right) noexcept
        {
            buffer[(size_t) pos] = { finite (left), finite (right) };
            if (++pos == (int) buffer.size()) pos = 0;
            if (filled < (int) buffer.size()) ++filled;
        }
    };

    struct Voice
    {
        Channel ch[2];
        double phase = 0;
        float envelope = 0, volume = 0;
        int hold = 0;
        bool open = false;
        float p[13] {}, target[13] {};
        int ramp = 0;
    };
    struct Unit
    {
        HarmonyEffects ambient;
        Delay delay;
        Voice v;
        FxSlot previous;
        float fs = 44100;
        bool legacy = false;

        void prepare (float rate)
        {
            fs = rate;
            ambient.prepare (rate);
            delay.buffer.resize ((size_t) std::ceil (fs * 1.6f) + 4);
        }
        void reset() noexcept
        {
            ambient.reset();
            delay.reset();
            v = {};
            previous = {};
            legacy = false;
        }
        float pole (float frequency) const noexcept { return -std::expm1 (-2 * pi * frequency / fs); }
        float slope (float ms) const noexcept { return -std::expm1 (-1000 / (fs * ms)); }
        float warp (float hz) const noexcept { return std::tan (pi * std::min (hz / fs, .45f)); }

        void configure (const FxSlot& t) noexcept
        {
            const bool first = previous.type != t.type;
            if (! first && std::abs (previous.mix - t.mix) <= 1e-7f && std::equal (std::begin (t.params), std::end (t.params), previous.params))
                return;
            previous = t;
            const auto& k = t.params;
            auto& p = v.target;
            std::copy_n (k, 7, p);
            p[7] = t.mix;
            switch (t.type)
            {
                case FxType::Distortion:
                case FxType::Fuzz:
                    p[0] = gain (k[0]); p[1] = pole (k[1] * .5f);
                    p[2] = t.type == FxType::Fuzz ? k[2] / 100 : pole (k[2]);
                    p[3] = gain (k[3]); p[4] = pole (22);
                    break;
                case FxType::Phaser:
                    p[0] /= fs; p[1] *= .022f; p[3] *= .01f;
                    break;
                case FxType::Flanger:
                case FxType::Chorus:
                    p[0] /= fs; p[1] *= fs * .001f; p[2] *= fs * .001f; p[3] *= .01f;
                    break;
                case FxType::Delay:
                    p[0] *= fs * .001f; p[1] *= .01f; p[2] = pole (k[2]);
                    p[3] *= .01f; p[4] *= .01f; p[5] = slope (6); p[6] = slope (160);
                    break;
                case FxType::AutoWah:
                    p[0] = gain (k[0]); p[3] = 1 / k[3]; p[4] = slope (k[4]); p[5] = slope (k[5]);
                    break;
                case FxType::EQ:
                    p[0] = gain (k[0] * .5f); p[1] = gain (k[1] * .5f);
                    p[2] = warp (k[2]); p[3] = 1 / (k[3] * p[1]); p[4] = gain (k[4] * .5f);
                    p[5] = warp (300) / std::sqrt (p[0]); p[6] = warp (5500) * std::sqrt (p[4]);
                    break;
                case FxType::Compressor:
                    p[0] = gain (k[0]); p[1] = 1 / k[1] - 1; p[2] = slope (k[2]); p[3] = slope (k[3]);
                    p[4] = gain (k[4]); p[5] = slope (.5f); p[6] = slope (14);
                    if (first) v.volume = 1;
                    break;
                case FxType::Gate:
                    p[0] = gain (k[0]); p[1] = gain (k[0] - k[1]); p[2] = slope (k[2]);
                    p[3] *= fs * .001f; p[4] = slope (k[4]); p[5] = gain (-k[5]);
                    if (first) v.volume = p[5];
                    break;
                case FxType::Body:
                {
                    const float guitar = std::clamp ((270 - k[0]) / 167, 0.0f, 1.0f);
                    p[0] = warp (k[0]); p[1] = gain (k[1] * .5f); p[2] = gain (k[2] * .5f);
                    p[3] = warp (k[3]); p[4] = gain (k[4] * .5f); p[5] = gain (-k[5] * .5f);
                    p[6] *= .01f;
                    p[8] = warp (k[0] * (1.65f + .34f * guitar));
                    p[9] = warp (k[0] * (1.98f + .80f * guitar));
                    p[10] = warp (5300) * std::sqrt (p[5]);
                    p[11] = slope (5); p[12] = slope (125);
                    break;
                }
                case FxType::Notch:
                    p[0] = warp (k[0]); p[1] = 1 / k[1]; p[2] = gain (-k[2]) - 1;
                    break;
                default: break;
            }
            if (first)
                std::copy_n (p, 13, v.p);
            else
                v.ramp = std::max (1, (int) (fs * .008f));
        }

        Pair tick (Pair x, FxType type) noexcept
        {
            auto& p = v.p;
            if (v.ramp)
            {
                for (int j = 0; j < 13; ++j)
                    p[j] += (v.target[j] - p[j]) / (float) v.ramp;
                --v.ramp;
            }
            const float peak = std::max (std::abs (x[0]), std::abs (x[1]));
            Pair y {};
            switch (type)
            {
                case FxType::Distortion:
                case FxType::Fuzz:
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = v.ch[c].drive (x[c], p, type == FxType::Fuzz);
                    break;
                case FxType::Phaser:
                {
                    const float g = warp (p[2] * std::exp2 (p[1] * std::sin (2 * pi * (float) v.phase)));
                    const float a = (1 - g) / (1 + g);
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = v.ch[c].phaseShift (x[c], a, p[3]);
                    v.phase += p[0];
                    break;
                }
                case FxType::Chorus:
                case FxType::Flanger:
                {
                    const bool chorus = type == FxType::Chorus;
                    const float w = 2 * pi * (float) v.phase;
                    y[0] = delay.read (p[2] + p[1] * .5f * (1 + std::sin (w)), 0);
                    y[1] = delay.read (p[2] + p[1] * .5f * (1 + std::sin (w + (chorus ? pi * p[3] : 0))), 1);
                    const float feedback = chorus ? 0 : p[3];
                    delay.write (x[0] + feedback * y[0], x[1] + feedback * y[1]);
                    v.phase += p[0];
                    break;
                }
                case FxType::Delay:
                {
                    const Pair tap = delay.taps (v.target[0], 1 / (.018f * fs));
                    const float level = follow (v.envelope, peak, p[5], p[6]);
                    const float duck = 1 - p[3] * level / (.045f + level);
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = smooth (v.ch[c].tone, tap[c], p[2]);
                    // A convex stereo feedback matrix keeps every loop
                    // contractive, including mono input at full ping-pong.
                    delay.write (x[0] + .5f * p[4] * (x[1] - x[0]) + p[1] * ((1 - p[4]) * y[0] + p[4] * y[1]),
                                 (1 - p[4]) * x[1] + p[1] * ((1 - p[4]) * y[1] + p[4] * y[0]));
                    y[0] *= duck; y[1] *= duck;
                    break;
                }
                case FxType::AutoWah:
                {
                    const float env = follow (v.envelope, peak, p[4], p[5]) * p[0];
                    const float g = warp (p[1] * std::exp2 (p[2] * env / (.3f + env)));
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = v.ch[c].filters[0].tick (x[c], g, p[3], 0, std::sqrt (p[3]), 0);
                    break;
                }
                case FxType::EQ:
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = v.ch[c].equalise (x[c], p);
                    break;
                case FxType::Compressor:
                {
                    const float level = follow (v.envelope, peak, p[5], p[6]);
                    const float factor = level > p[0] ? std::pow (level / p[0], p[1]) : 1;
                    const float g = follow (v.volume, factor, p[3], p[2]) * p[4];
                    y = { x[0] * g, x[1] * g };
                    break;
                }
                case FxType::Gate:
                {
                    if (peak >= (v.open ? p[1] : p[0]))
                    {
                        v.open = true;
                        v.hold = (int) p[3];
                    }
                    else if (v.hold > 0) --v.hold;
                    else v.open = false;
                    const float g = follow (v.volume, v.open ? 1 : p[5], p[2], p[4]);
                    y = { x[0] * g, x[1] * g };
                    break;
                }
                case FxType::Body:
                {
                    const float fast = follow (v.envelope, peak, p[11], 0.18f * p[11]);
                    const float slow = smooth (v.volume, fast, p[12]);
                    const float attack = std::clamp ((fast - slow) / (.002f + fast), 0.0f, 1.0f);
                    const float contour = 1 - p[6] * (.62f - .86f * attack);
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = contour * v.ch[c].body (x[c], p);
                    break;
                }
                case FxType::Notch:
                    for (size_t c = 0; c < 2; ++c)
                        y[c] = v.ch[c].filters[0].tick (x[c], p[0], p[1], 1, p[1] * p[2], 0);
                    break;
                default: return x;
            }
            if (v.phase >= 1) v.phase -= 1;
            return { finite (x[0] + p[7] * (y[0] - x[0])), finite (x[1] + p[7] * (y[1] - x[1])) };
        }

        void space (float* l, float* r, int n, const Settings& s, bool sendOnly) noexcept
        {
            const bool run = ambient.configure (s);
            if (! run && ! sendOnly) return;
            for (int i = 0; i < n; ++i)
            {
                double left = sendOnly ? 0 : finite (l[i]);
                double right = sendOnly ? 0 : finite (r[i]);
                if (run)
                    ambient.process (left, right, sendOnly ? l[i] : std::max (std::abs (l[i]), std::abs (r[i])));
                l[i] = finite ((float) left);
                r[i] = finite ((float) right);
            }
        }

        void render (float* l, float* r, int n, const FxSlot& t, const Settings& settings) noexcept
        {
            if (previous.type != t.type || legacy) reset();
            if (t.type == FxType::Hall || t.type == FxType::Grains)
            {
                previous = t;
                Settings s = settings;
                s.audioHarmony = s.fxAudioHarmony = true;
                s.fxAudioSolo = false;
                s.hallEnabled = s.crazyGrains = false;
                fx::applyAmbient (s, t);
                space (l, r, n, s, false);
                return;
            }
            configure (t);
            for (int i = 0; i < n; ++i)
            {
                const auto y = tick ({ finite (l[i]), finite (r[i]) }, t.type);
                l[i] = y[0]; r[i] = y[1];
            }
        }
    };

    struct Bus
    {
        Unit unit[4];
        uint32_t chain = 0;
        bool started = false;
        Pair last {}, correction {};
        int fade = 0, fadeLength = 1;

        void reset() noexcept
        {
            for (auto& u : unit) u.reset();
            chain = 0; started = false; fade = 0;
        }

        // A dragged insert takes its memory with it. Suppress the step from
        // a new topology over 3 ms, without running a duplicate delay network.
        void transition (float* l, float* r, int n, uint32_t order) noexcept
        {
            if (started && chain != order)
            {
                correction = { last[0] - l[0], last[1] - r[0] };
                fade = fadeLength;
            }
            started = true;
            chain = order;
            for (int i = 0; i < n && fade > 0; ++i, --fade)
            {
                const float a = (float) fade / (float) fadeLength;
                l[i] += a * correction[0];
                r[i] += a * correction[1];
            }
            last = { l[n-1], r[n-1] };
        }

        void run (float* l, float* r, int n, const Settings& s, const FxSlot* slots, bool harm) noexcept
        {
            if (! l || ! r) return;
            uint32_t order = 0;
            unsigned used = 0;
            const bool send = ! harm && ! s.soloEnabled();
            if (! s.rackEnabled)
            {
                const bool route = harm ? s.fxAudioHarmony && s.audioHarmony : s.fxAudioSolo;
                if (route && (s.hallEnabled || s.crazyGrains))
                {
                    auto& u = unit[0];
                    if (! u.legacy) u.reset();
                    u.legacy = true;
                    Settings copy = s;
                    copy.fxAudioSolo = send;
                    copy.audioHarmony = copy.fxAudioHarmony = ! send;
                    u.space (l, r, n, copy, send);
                    used = 1;
                    order = send ? 0xfe : 0xff;
                }
                else if (send)
                {
                    std::fill_n (l, n, 0);
                    std::fill_n (r, n, 0);
                }
            }
            else if (harm ? (s.audioHarmony && s.slot1AH && s.slot1Mix > 0) : ! send)
            {
                for (int i = 0; i < 4; ++i)
                {
                    const auto& t = slots[i];
                    if (! t.enabled || t.mix <= 0 || ! (harm ? t.ah : t.as)) continue;
                    unsigned id = t.id;
                    if (id > 3 || (used & (1u << id)))
                    {
                        id = 0;
                        while (used & (1u << id)) ++id;
                    }
                    used |= 1u << id;
                    order = (order << 8) | (id << 5) | (unsigned) t.type;
                    unit[id].render (l, r, n, t, s);
                }
            }
            for (int j = 0; j < 4; ++j)
                if (! (used & (1u << j)) && (unit[j].previous.type != FxType::Empty || unit[j].legacy))
                    unit[j].reset();
            transition (l, r, n, order);
        }
    };
} // namespace

struct FxRack::State { Bus bus[2]; };
FxRack::FxRack() noexcept = default;
FxRack::~FxRack() = default;

void FxRack::prepare (double rate)
{
    const float fs = rate >= 8000 && rate <= 768000 ? (float) rate : 48000;
    if (! state) state = std::make_unique<State>();
    for (auto& b : state->bus)
    {
        b.fadeLength = std::max (1, (int) (.003f * fs));
        for (auto& u : b.unit) u.prepare (fs);
        b.reset();
    }
}

void FxRack::reset() noexcept
{
    if (state)
        for (auto& b : state->bus) b.reset();
}

void FxRack::process (float* soloL, float* soloR, float* harmL, float* harmR, int n, const Settings& s) noexcept
{
    if (! state || n <= 0) return;
    FxSlot slots[4];
    if (s.rackEnabled)
        for (int i = 0; i < 4; ++i)
            slots[i] = fx::slot (s, i);
    state->bus[0].run (soloL, soloR, n, s, slots, false);
    state->bus[1].run (harmL, harmR, n, s, slots, true);
}
} // namespace vm
