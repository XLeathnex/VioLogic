#include "OctaveShifter.h"

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kHalfGrainSec = 0.010;   // the heads at least this far apart (times the speed difference)
    constexpr double kMaxGrainSec = 0.20;
    constexpr double kMinDelay = 2.0;         // samples, for the interpolation
    constexpr double kAttackSec = 0.005, kMinReleaseSec = 0.03, kVoiceFadeSec = 0.02, kGainSmoothSec = 0.01;

    inline float clampf (float x, float lo, float hi) noexcept { return std::isfinite (x) ? std::min (hi, std::max (lo, x)) : lo; }
    inline double ratioOf (int semitones) noexcept { return std::exp2 ((double) semitones / 12.0); }
}

void OctaveShifter::prepare (double sampleRate)
{
    fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
    int size = 1;
    while (size < (int) (0.25 * fs) + 8)
        size <<= 1;
    for (auto& line : lines)
        line.assign ((size_t) size, 0.0f);
    mask = size - 1;

    // Before reading at 2x (4x) the input must hold nothing above a quarter (an eighth) of the rate.
    aa[0][0].setLowpass (fs, 0.22 * fs, 0.54119610);
    aa[0][1].setLowpass (fs, 0.22 * fs, 1.30656296);
    aa[1][0].setLowpass (fs, 0.11 * fs, 0.54119610);
    aa[1][1].setLowpass (fs, 0.11 * fs, 1.30656296);
    reset();
}

void OctaveShifter::reset() noexcept
{
    for (auto& line : lines)
        std::fill (line.begin(), line.end(), 0.0f);
    for (auto& stage : aa)
        for (Biquad& b : stage)
            b.reset();
    written = 0;
    for (int v = 0; v < kShifts; ++v)
    {
        Voice& voice = voices[v];
        const double len = grainLength (kShiftSemis[v]);
        voice.head[0].pos = 0.0;
        voice.head[1].pos = 0.5 * len;
        voice.head[0].len = voice.head[1].len = len;
        voice.cut.reset();
        voice.cutHz = 0.0;
        voice.level = voice.gL = voice.gR = 0.0f;
    }
    gate = rootLevel = rootL = rootR = gain = dryLevel = 0.0f;
    first = true;
}

void OctaveShifter::setState (unsigned shiftMask, bool root, bool isSounding, float key, float second) noexcept
{
    shifts = shiftMask;
    rootOn = root;
    sounding = isSounding;
    if (std::isfinite (key) && key > 0.0f)
        keyNote = key;
    keyNote2 = std::isfinite (second) && second > 0.0f ? second : 0.0f;
}

double OctaveShifter::grainLength (int shift) const noexcept
{
    // The heads are half a grain apart: a whole number of the main note's periods,
    // and long enough for the heads to pass slowly (the speed difference).
    const double speed = std::abs (1.0 - ratioOf (shift));
    const double halfMin = std::max (kHalfGrainSec, kHalfGrainSec * speed) * fs;
    const double halfMax = 0.5 * kMaxGrainSec * fs;
    const auto periodOf = [this] (float note) { return fs / (440.0 * std::exp2 (((double) note - 69.0) / 12.0)); };
    double half = halfMin;
    if (keyNote > 0.0f)
    {
        const double period = periodOf (keyNote);
        if (period > 1.0)
            half = std::ceil (halfMin / period) * period;

        // With a second note: the multiple of the main period that comes closest to one of its periods too.
        const double period2 = keyNote2 > 0.0f ? periodOf (keyNote2) : 0.0;
        if (period > 1.0 && period2 > 1.0)
        {
            double bestError = 1.0;
            for (double h = half; h <= halfMax; h += period)
            {
                const double cycles = h / period2;
                const double error = std::abs (cycles - std::round (cycles));
                if (error < bestError - 0.02)
                {
                    bestError = error;
                    half = h;
                }
                if (error < 0.08)
                    break;
            }
        }
    }
    return 2.0 * std::min (half, halfMax);
}

float OctaveShifter::read (const std::vector<float>& line, double delay) const noexcept
{
    const double at = (double) written - 1.0 - delay;
    const double base = std::floor (at);
    const int i0 = (int) base;
    const float frac = (float) (at - base);
    const float a = line[(size_t) (i0 & mask)], b = line[(size_t) ((i0 + 1) & mask)];
    return a + (b - a) * frac;
}

void OctaveShifter::process (const float* input, float* left, float* right, int numSamples, const Settings& s) noexcept
{
    if (numSamples <= 0)
        return;

    const float key = keyNote > 0.0f ? keyNote : curve::kLowNote;
    const float gainDb = clampf (s.harmonyGainDb, -200.0f, 6.0f);
    const float levelDb = clampf (curve::value (s.harmonyLevelCurve, key), curve::kLevelLowDb, curve::kLevelHighDb);
    const float gainTarget = gainDb <= -60.0f ? 0.0f : (float) std::pow (10.0, (double) (gainDb + levelDb) / 20.0);
    const float trim = (float) std::pow (10.0, (double) clampf (s.harmonyTrimDb, -24.0f, 12.0f) / 20.0);
    const float dryTarget = s.dryKill ? 0.0f : 1.0f;
    const float spread = clampf (s.stereoSpread, 0.0f, 1.0f);
    const bool rootVoice = rootOn && s.dryKill;   // with the dry violin in the mix it is there already
    const Curve hiCut = curve::sanitised (s.hiCutCurve, curve::kHiCutLowHz, curve::kHiCutHighHz, curve::defaultHiCut());

    // Stereo places as in the Harmonizer: alternating sides, the outer voices furthest out.
    // Order from low to high: -24, -12, the violin, +12, +24.
    int order[kShifts + 1];
    int count = 0;
    for (int v = 0; v < 2; ++v)
        if ((shifts >> v) & 1u) order[count++] = v;
    if (rootVoice) order[count++] = kShifts;
    for (int v = 2; v < kShifts; ++v)
        if ((shifts >> v) & 1u) order[count++] = v;

    float panL[kShifts + 1], panR[kShifts + 1];
    for (int v = 0; v <= kShifts; ++v)
    {
        panL[v] = v < kShifts ? voices[v].gL : rootL;
        panR[v] = v < kShifts ? voices[v].gR : rootR;
    }
    const int pairs = (count + 1) / 2;
    for (int i = 0; i < count; ++i)
    {
        const float width = count == 1 ? 0.5f : (float) ((i >> 1) + 1) / (float) pairs;
        const float pan = spread * width * ((i & 1) == 0 ? -1.0f : 1.0f);
        const double theta = ((double) pan + 1.0) * 0.25 * kPi;
        panL[order[i]] = (float) (std::sqrt (2.0) * std::cos (theta));
        panR[order[i]] = (float) (std::sqrt (2.0) * std::sin (theta));
    }

    for (int v = 0; v < kShifts; ++v)
    {
        Voice& voice = voices[v];
        const double hz = std::min ((double) clampf (curve::value (hiCut, key + (float) kShiftSemis[v], true),
                                                     curve::kHiCutLowHz, curve::kHiCutHighHz), 0.45 * fs);
        if (voice.cutHz <= 0.0 || std::abs (hz / voice.cutHz - 1.0) > 0.01)
        {
            voice.cutHz = hz;
            voice.cut.setLowpass (fs, hz, 0.70710678);
        }
    }

    if (first)
    {
        gain = gainTarget;
        dryLevel = dryTarget;
        first = false;
    }

    const float attack = (float) (1.0 / (kAttackSec * fs));
    const float release = (float) (1.0 / (std::max (kMinReleaseSec, 0.001 * (double) clampf (s.releaseMs, 0.0f, 3000.0f)) * fs));
    const float fade = (float) (1.0 / (kVoiceFadeSec * fs));
    const float smooth = (float) (1.0 - std::exp (-1.0 / (kGainSmoothSec * fs)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float raw = input[i];
        const float dry = std::isfinite (raw) ? raw : 0.0f;
        float x = std::min (16.0f, std::max (-16.0f, dry * trim));
        if (std::abs (x) < 1.0e-20f)
            x = 0.0f;

        const size_t w = (size_t) written;
        lines[0][w] = x;
        lines[1][w] = (float) aa[0][1].process (aa[0][0].process (x));
        lines[2][w] = (float) aa[1][1].process (aa[1][0].process (x));
        written = (written + 1) & mask;

        gate = sounding ? std::min (1.0f, gate + attack) : std::max (0.0f, gate - release);
        gain += (gainTarget - gain) * smooth;
        dryLevel += (dryTarget - dryLevel) * smooth;

        float outL = dry * dryLevel, outR = dry * dryLevel;

        rootLevel = rootVoice ? std::min (1.0f, rootLevel + fade) : std::max (0.0f, rootLevel - fade);
        rootL += (panL[kShifts] - rootL) * smooth;
        rootR += (panR[kShifts] - rootR) * smooth;
        if (rootLevel > 0.0f)
        {
            const float y = x * rootLevel * gate * gain;
            outL += y * rootL;
            outR += y * rootR;
        }

        for (int v = 0; v < kShifts; ++v)
        {
            Voice& voice = voices[v];
            const bool on = ((shifts >> v) & 1u) != 0;
            voice.level = on ? std::min (1.0f, voice.level + fade) : std::max (0.0f, voice.level - fade);
            voice.gL += (panL[v] - voice.gL) * smooth;
            voice.gR += (panR[v] - voice.gR) * smooth;
            if (voice.level <= 0.0f || gate <= 0.0f)
                continue;

            const double ratio = ratioOf (kShiftSemis[v]);
            const double speed = std::abs (1.0 - ratio);
            const bool up = ratio > 1.0;
            const std::vector<float>& line = lines[kShiftSemis[v] == 12 ? 1 : (kShiftSemis[v] == 24 ? 2 : 0)];

            float sum = 0.0f, weight = 0.0f;
            for (int h = 0; h < 2; ++h)
            {
                Head& head = voice.head[h];
                head.pos += speed;
                if (head.pos >= head.len)
                {
                    // Silent here: the head starts its next grain, timed to stay half a grain from the other.
                    head.pos -= head.len;
                    const Head& other = voice.head[1 - h];
                    const double target = grainLength (kShiftSemis[v]);
                    head.len = std::min (1.5 * target, std::max (0.5 * target, (other.len - other.pos) + 0.5 * target));
                    head.pos = std::min (head.pos, 0.5 * head.len);
                }
                const double delay = kMinDelay + (up ? head.len - head.pos : head.pos);
                const double sn = std::sin (kPi * head.pos / head.len);
                const float g = (float) (sn * sn);
                sum += g * read (line, delay);
                weight += g;
            }
            const float y = (float) voice.cut.process ((double) (sum / std::max (weight, 0.5f)))
                          * voice.level * gate * gain;
            outL += y * voice.gL;
            outR += y * voice.gR;
        }

        left[i] = outL;
        right[i] = outR;
    }
}

} // namespace vm
