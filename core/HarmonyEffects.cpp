#include "HarmonyEffects.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace
{
    constexpr float tau = 6.28318530718f;
    float limit (float x, float lo = 0, float hi = 1) noexcept
    {
        return std::isfinite (x) ? std::clamp (x, lo, hi) : lo;
    }

    float advance (float x, float target, float step) noexcept
    {
        return x < target ? std::min (target, x + step) : std::max (target, x - step);
    }

    float clean (float x) noexcept { return std::abs (x) > 1.0e-20f ? x : 0.0f; }
}

void HarmonyEffects::Line::init (int samples)
{
    data.resize ((size_t) std::max (2, samples));
    reset();
}

void HarmonyEffects::Line::write (float x) noexcept
{
    data[(size_t) pos] = clean (x);
    if (++pos == (int) data.size())
        pos = 0;
    if (filled < (int) data.size())
        ++filled;
}

float HarmonyEffects::Line::read (int back) const noexcept
{
    if (back <= 0 || back > filled)
        return 0;
    int at = pos - back;
    if (at < 0)
        at += (int) data.size();
    return data[(size_t) at];
}

float HarmonyEffects::Line::readLinear (double back) const noexcept
{
    const int n = (int) back;
    const float a = read (n);
    return a + (read (n + 1) - a) * (float) (back - n);
}

void HarmonyEffects::prepare (double rate)
{
    fs = rate > 1000 && rate < 1.0e6 ? (float) rate : 48000;
    ramp = 1.0f / (0.008f * fs);
    smooth = 1.0f - std::exp (-1.0f / (0.012f * fs));
    const auto samples = [this] (float ms) { return (int) std::lround (ms * 0.001f * fs); };
    constexpr float scatterMs[2][4] { { 1.73f, 3.13f, 4.93f, 7.79f }, { 1.43f, 3.77f, 5.29f, 8.41f } };
    constexpr float smearMs[2][6] { { 3.73f, 6.71f, 9.41f, 13.91f, 19.19f, 28.39f },
                                     { 4.33f, 5.57f, 10.37f, 12.49f, 22.67f, 26.11f } };
    constexpr float tankMs[8] { 13.27f, 17.93f, 20.89f, 23.41f, 27.71f, 31.37f, 37.51f, 43.03f };
    for (int c = 0; c < 2; ++c)
    {
        room.pre[c].init (samples (100) + 3);
        for (int j = 0; j < 4; ++j)
            room.scatter[c][j].init (samples (scatterMs[c][j]));
        for (int j = 0; j < 6; ++j)
            veil.scatter[c][j].init (samples (smearMs[c][j]));
        veil.drift[c].init (samples (12) + 3);
        // A 500 ms microloop with four repeats, plus look-back for upward shifts.
        cloud.history[c].init (samples (3500) + 8);
        cloud.filtered[c].init (samples (3500) + 8);
    }
    for (int j = 0; j < 8; ++j)
    {
        room.tank[j].init (samples (tankMs[j]));
        room.phaseStep[j] = (0.13 + 0.0413 * j) / fs;
    }
    veil.step = 0.213 / fs;
    cloud.phaseStep = 0.173 / fs;
    cloud.follower = 1 - std::exp (-1.0f / (0.02f * fs));
    for (size_t j = 0; j < cloud.hann.size(); ++j)
        cloud.hann[j] = 0.5f - 0.5f * std::cos (tau * (float) j / 1024.0f);
    reset();
}

void HarmonyEffects::Room::reset() noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        pre[c].reset();
        low[c] = 0;
        for (auto& line : scatter[c])
            line.reset();
    }
    for (int j = 0; j < 8; ++j)
    {
        tank[j].reset();
        phase[j] = 0.121 * j;
        high[j] = 0;
    }
    envelope = 0;
    active = false;
}

void HarmonyEffects::Room::configure (const Settings& s, float rate) noexcept
{
    targetPre = limit (s.hallPreDelayMs, 0, 100) * 0.001f * rate;
    if (! active)
        preSamples = targetPre;
    active = true;
    removeBass = 1 - std::exp (-tau * limit (s.hallLowCutHz, 100, 300) / rate);
    damping = 1 - std::exp (-tau * limit (s.hallHighCutHz, 1000, 16000) / rate);
    diffusion = 0.28f + 0.42f * limit (s.hallDiffusion);
    duck = limit (s.hallDucking);
    modulation = rate * 0.00055f * limit (s.hallDiffusion);
    // Each line loses 60 dB after the same wall time, independent of the
    // interface rate. Damping reduces the high-frequency decay further.
    const float k = -6.90775528f / (rate * limit (s.hallDecaySec, 0.5f, 8));
    float power = 0;
    for (int j = 0; j < 8; ++j)
    {
        feedback[j] = std::exp (k * (float) tank[j].data.size());
        power += feedback[j] * feedback[j];
    }
    inputGain = 0.5f * std::sqrt (1.0f - power / 8.0f);
}

void HarmonyEffects::Room::render (float inputL, float inputR, float& l, float& r, float glide) noexcept
{
    float in[2] { inputL, inputR };
    preSamples = advance (preSamples, targetPre, 0.25f);
    for (int c = 0; c < 2; ++c)
    {
        low[c] = clean (low[c] + removeBass * (in[c] - low[c]));
        pre[c].write (in[c] - low[c]);
        float x = pre[c].readLinear (1.0 + preSamples);
        for (Line& line : scatter[c])
        {
            const float y = line.oldest() - diffusion * x;
            line.write (x + diffusion * y);
            x = y;
        }
        in[c] = x * inputGain;
    }
    float sum = 0;
    for (int j = 0; j < 8; ++j)
    {
        // Independent, slow motion in each line prevents a static comb
        // colouring sustained notes. Parabolic sweep, no trigonometry per sample.
        phase[j] += phaseStep[j];
        if (phase[j] >= 1)
            phase[j] -= 1;
        const double delay = (double) tank[j].data.size() - modulation * 4 * phase[j] * (1 - phase[j]);
        const float echo = tank[j].readLinear (delay);
        high[j] = clean (high[j] + damping * (echo - high[j]));
        sum += high[j];
    }
    for (int j = 0; j < 8; ++j)
        tank[j].write (((j & 2) != 0 ? -1 : 1) * in[j & 1] + feedback[j] * (high[j] - 0.25f * sum));

    const float peak = std::max (std::abs (l), std::abs (r));
    envelope = clean (envelope + (peak - envelope) * (peak > envelope ? glide : glide * 0.1f));
    const float gain = 0.5f / (1 + 16 * duck * envelope);
    l = gain * (high[0] + high[3] - high[4] - high[7]);
    r = gain * (high[1] - high[2] + high[5] - high[6]);
}

void HarmonyEffects::Veil::reset() noexcept
{
    phase = 0;
    for (int c = 0; c < 2; ++c)
    {
        for (Line& line : scatter[c])
            line.reset();
        drift[c].reset();
        low[c][0] = low[c][1] = 0;
    }
}

void HarmonyEffects::Veil::render (float& left, float& right, float softness, float depth, float rate) noexcept
{
    // Complementary slow sweeps make a sustained bow spread in stereo.
    // The parabolic oscillator avoids a trigonometric call per sample.
    phase += step;
    if (phase >= 1)
        phase -= 1;
    const double motion = 8 * phase * (1 - phase) - 1;
    float pair[] { left, right };
    const float g = 0.59f + 0.145f * depth;
    for (int c = 0; c < 2; ++c)
    {
        float x = pair[c];
        for (auto& line : scatter[c])
        {
            const float y = line.oldest() - g * x;
            line.write (x + g * y);
            x = y;
        }
        drift[c].write (x);
        x = drift[c].readLinear (1 + rate * (0.008 + (c == 0 ? 1 : -1) * motion * depth * 0.002));
        for (auto& pole : low[c])
        {
            pole = clean (pole + cutoff * (x - pole));
            x = pole;
        }
        pair[c] += softness * (x - pair[c]);
    }
    left = pair[0];
    right = pair[1];
}

void HarmonyEffects::Cloud::reset() noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        history[c].reset();
        filtered[c].reset();
        antialias[c][0] = antialias[c][1] = 0;
    }
    count = countdown = loopTakes = loopAge = 0;
    phase = envelope = 0;
    seed = 0xC6BC2796u;
    active = false;
}

float HarmonyEffects::Cloud::random() noexcept
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float) (seed >> 8) * (1.0f / 16777216.0f);
}

void HarmonyEffects::Cloud::trigger() noexcept
{
    const float t = (float) time;
    const float motion = (float) std::sin (phase * tau);
    const bool evolving = mode == 2 || mode == 4;
    // The bow pushes a cloud into faster, wider motion. Between strokes
    // it keeps breathing at the macro's base rate.
    const float a = evolving ? limit (activity * (0.68f + 0.16f * motion + std::min (0.45f, 4 * envelope))) : activity;
    int taps = 1;
    int length = time;
    float delay = t;
    switch (mode)
    {
        case 0: // Crossfade the same slice several times before taking a fresh one.
            // The very first take must already contain the attack. Repeating
            // an empty ring here could miss an entire short stroke.
            if (const int wait = (int) std::ceil (1.125f * t) + 2 - history[0].filled; wait > 0)
            {
                countdown = wait;
                return;
            }
            countdown = time / (a < 0.5f ? 1 : a < 0.85f ? 2 : 4);
            length = countdown + std::max (2, countdown / 8);
            if (loopTakes == 0)
            {
                loopAge = 0;
                loopTakes = 1 + (int) std::lround (4 * repeat);
            }
            delay = 1.125f * t + (float) loopAge;
            loopAge += countdown;
            --loopTakes;
            break;
        case 1: // Regular, distinct Hann particles.
            countdown = (int) (t / (1 + 3 * a));
            delay = t * (1.1f + 0.5f * a * random());
            break;
        case 2: // Independent duration, position and launch jitter for a cloud.
            countdown = (int) (t * (0.7f + 0.6f * random()) / (3 + 7 * a));
            length = (int) (t * (0.6f + 0.8f * random()));
            delay = t * (1.5f + 1.5f * random());
            break;
        case 3: // Four staggered taps. Offset overlapping windows by half a cycle.
            countdown = (int) (t / (2 + 2 * a));
            length = countdown * 2;
            taps = 4;
            break;
        default: // Mirror: interleave a reverse swell and its octave shadow.
            length = (int) (t * (1.3f + 0.4f * motion));
            countdown = (int) ((float) length / (2 + 3 * a));
            delay = 0.08f * t * (1 + motion);
            taps = 2;
            break;
    }
    // Above 30% Space start more grains and stretch their Hann windows.
    // Preserve the microloop's rhythmic grid and repeat count, stretching
    // the window over its neighbours instead. Bound every read by history.
    if (softness > 0)
    {
        if (mode != 0)
            countdown = std::max (1, (int) std::lround ((float) countdown / (1.0f + 0.65f * softness)));
        const float stretch = mode == 0 ? 0.85f : 0.36f;
        length = (int) std::lround ((float) length * (1 + stretch * softness));
        if (mode == 4)
            length = std::min (length, time * 2);
    }
    for (int j = 0; j < taps && count < (int) particles.size(); ++j)
    {
        Particle& g = particles[(size_t) count++];
        g.age = 0;
        g.length = length;
        g.edge = mode == 0 ? std::min (length / 2, length - countdown) : 0;
        const float pan = mode == 4 ? (j == 0 ? 1 : -1) * motion * a
                           : evolving ? (random() - 0.5f + 0.5f * motion) * a : (2 * random() - 1) * a;
        g.l = 1 - std::max (0.0f, pan);
        g.r = 1 + std::min (0.0f, pan);
        float speed = 1;
        if (random() < a * 0.8f)
        {
            // Octaves preserve every pitch class even when the ring holds a
            // different chord from the one selected by Auto-Scale right now.
            const float pick = random();
            speed = pick < (octaves ? 0.5f : 0.33333f) ? 0.5f : octaves || pick > 0.66667f ? 2 : 1.49830708f;
        }
        if (mode == 3)
        {
            speed *= 1 + 0.002f * ((float) j - 1.5f);
            delay = t * (1 + 0.5f * (float) j);
        }
        if (mode == 4)
        {
            if (j != 0)
            {
                speed = motion > 0 ? 2 : 0.5f;
                delay += 0.37f * t;
                g.l *= a;
                g.r *= a;
            }
            speed = -speed;
        }
        else if (mode == 2 && random() < 0.35f * a)
            speed = -speed;
        g.step = 1.0 - speed;
        g.delay = 2.0 + std::max ((double) delay, -g.step * length);
    }
}

void HarmonyEffects::Cloud::render (float inL, float inR, float& l, float& r) noexcept
{
    const float peak = std::max (std::abs (inL), std::abs (inR));
    envelope = clean (envelope + (peak - envelope) * (peak > envelope ? follower : follower * 0.12f));
    phase += phaseStep;
    if (phase >= 1)
        phase -= 1;
    if (countdown <= 0)
        trigger();
    --countdown;
    float weights = 0, power = 0;
    for (int j = 0; j < count;)
    {
        Particle& g = particles[(size_t) j];
        int phase;
        if (g.edge > 0)
            phase = 512 * std::min ({ g.age, g.length - g.age, g.edge }) / g.edge;
        else
            phase = 1024 * g.age / g.length;
        const float w = hann[(size_t) phase];
        const auto* source = std::abs (g.step - 1) > 1.1 ? filtered : history;
        l += w * g.l * source[0].readLinear (g.delay);
        r += w * g.r * source[1].readLinear (g.delay);
        weights += w * std::max (g.l, g.r);
        power += 0.5f * w * w * (g.l * g.l + g.r * g.r);
        g.delay += g.step;
        if (++g.age == g.length)
            g = particles[(size_t) --count];
        else
            ++j;
    }
    // Normalised feedback remains contractive even with every slot occupied.
    const float norm = 1.0f / std::max (1.0f, weights);
    l *= norm;
    r *= norm;
    const float feedback = mode == 0 ? 0 : repeat * 0.86f;
    // Cross-feed the quieter repeats into the opposite side, so a swell
    // travels instead of piling up on one channel.
    float in[2] { inL + feedback * r, inR + feedback * l };
    for (int c = 0; c < 2; ++c)
    {
        history[c].write (in[c]);
        // A second, band-limited copy feeds the octave and fifth up.
        for (float& pole : antialias[c])
        {
            pole = clean (pole + 0.62f * (in[c] - pole));
            in[c] = pole;
        }
        filtered[c].write (in[c]);
    }
    // The grains are generally uncorrelated. Restore their energy only
    // on the output, leaving the repeat path bounded even at maximum density.
    const float makeup = (mode == 4 ? 1.35f : 1.0f) * std::min (2.8f, std::max (1.0f, weights) / std::sqrt (std::max (1.0f, power)));
    l *= makeup;
    r *= makeup;
}

void HarmonyEffects::reset() noexcept
{
    room.reset();
    cloud.reset();
    veil.reset();
    mix = grains = space = returnLevel = bowLevel = grainDuck = 0;
    first = true;
}

bool HarmonyEffects::configure (const Settings& s) noexcept
{
    soloTarget = s.fxAudioSolo ? 1 : 0;
    harmonyTarget = s.fxAudioHarmony && s.audioHarmony ? 1 : 0;
    const bool audio = soloTarget > 0 || harmonyTarget > 0;
    mixTarget = audio && s.hallEnabled ? limit (s.hallMix) : 0;
    grainsTarget = audio && s.crazyGrains ? limit (s.grainMix) : 0;
    spaceTarget = grainsTarget > 0 ? limit (s.grainSpace) : 0;
    duckTarget = limit (s.grainDucking);
    if (first)
    {
        mix = mixTarget;
        grains = grainsTarget;
        space = spaceTarget;
        grainDuck = duckTarget;
        soloSend = soloTarget;
        harmonySend = harmonyTarget;
        returnLevel = mix > 0 || space > 0 ? 1 : 0;
        first = false;
    }
    if (grains > 0 || grainsTarget > 0)
    {
        cloud.active = true;
        const int time = (int) std::lround (limit (s.grainTimeMs, 15, 500) * 0.001f * fs);
        const int mode = std::clamp (s.grainMode, 0, 4);
        if (time != cloud.time || mode != cloud.mode)
        {
            cloud.loopTakes = 0;
            cloud.countdown = std::min (cloud.countdown, time);
            cloud.time = time;
            cloud.mode = mode;
        }
        cloud.repeat = limit (s.grainRepeat);
        cloud.activity = limit (s.grainActivity);
        cloud.octaves = s.grainOctaves;
        const float depth = limit ((spaceTarget - 0.3f) / 0.7f);
        veil.cutoff = 1 - std::exp (-tau * (5700 - 3600 * depth) / fs);
    }
    else if (cloud.active)
    {
        cloud.reset();
        veil.reset();
    }

    if (mix > 0 || mixTarget > 0 || space > 0 || spaceTarget > 0 || (room.active && returnLevel > 0))
        room.configure (s, fs);
    else if (room.active)
        room.reset();
    return room.active || cloud.active;
}

void HarmonyEffects::process (double& left, double& right, float solo, float rootL, float rootR) noexcept
{
    mix = advance (mix, mixTarget, ramp);
    grains = advance (grains, grainsTarget, ramp);
    space = advance (space, spaceTarget, ramp);
    soloSend = advance (soloSend, soloTarget, ramp);
    harmonySend = advance (harmonySend, harmonyTarget, ramp);
    grainDuck = advance (grainDuck, duckTarget, ramp);

    // Keep an unselected harmony dry. Both destinations share a single
    // processor. An explicit wet root already represents the same violin.
    const float harmonyL = (float) left, harmonyR = (float) right;
    const float violin = std::isfinite (solo) ? std::clamp (solo, -16.0f, 16.0f) : 0;
    const float inL = harmonySend * (harmonyL - soloSend * rootL) + soloSend * violin;
    const float inR = harmonySend * (harmonyR - soloSend * rootR) + soloSend * violin;

    float particleL = 0, particleR = 0;
    const float depth = limit ((space - 0.3f) / 0.7f);
    if (cloud.active)
    {
        // At 50% the direct tap is fully diffused. Depth keeps adding
        // motion and progressively shifts the balance into the room.
        const float amount = limit ((space - 0.3f) * 5);
        cloud.softness = amount * amount * (3 - 2 * amount);
        cloud.render (inL, inR, particleL, particleR);
        if (cloud.softness > 0)
            veil.render (particleL, particleR, cloud.softness, depth, fs);
        // Sidechain from the real bow even during a frozen harmony or
        // a wet-only return. Never lower the feedback or erase history.
        const float peak = std::abs (violin);
        bowLevel = clean (bowLevel + (peak - bowLevel) * (peak > bowLevel ? smooth : smooth * 0.085f));
        const float duck = 1 - 0.76f * grainDuck * bowLevel / (bowLevel + 0.035f);
        particleL *= duck;
        particleR *= duck;
    }

    // Equal-power balance on selected voices only. The direct solo is
    // deliberately left to the host's monitor and dryKill switch.
    const float direct = 1 + harmonySend * (std::sqrt ((1 - grains) * (1 - mix)) - 1);
    const float particles = std::sqrt (grains);
    const float close = particles * (1 - 0.76f * depth);
    float l = harmonyL * direct + particleL * close;
    float r = harmonyR * direct + particleR * close;
    if (room.active)
    {
        const float directSend = std::sqrt (mix * (1 - grains));
        // At 30% this is the previous maximum. Beyond it move from
        // distinct particles towards the continuous stereo return.
        const float grainSend = (limit (space / 0.3f) + 0.65f * depth) * particles;
        returnLevel = advance (returnLevel, mixTarget > 0 || spaceTarget > 0 ? 1 : 0, ramp);
        float hallL = inL, hallR = inR;
        room.render (inL * directSend + grainSend * particleL, inR * directSend + grainSend * particleR, hallL, hallR, smooth);
        l += returnLevel * hallL;
        r += returnLevel * hallR;
    }
    left = l;
    right = r;
}

} // namespace vm
