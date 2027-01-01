#include "OctaveShifter.h"
#include "HarmonizerMix.h"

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
    constexpr double kAttackSec = 0.005, kStopFadeSec = 0.005, kVoiceFadeSec = 0.02, kGainSmoothSec = 0.01;
    // as in the Harmonizer
    constexpr double kClipHoldSec = 0.3;            // the clip LED stays on this long
    constexpr double kLimitKnee = 0.70794578;       // soft limiter: untouched below -3 dBFS, ...
    constexpr double kLimitCeiling = 0.98;          // ... never above this (-0.2 dBFS) ...
    constexpr double kLimitReleaseMs = 80.0;        // ... and its gain recovers over about this time
    constexpr float  kClipLevel = 0.999f;           // full scale
    constexpr double kFreezeFadeSec = 0.06;         // freeze engage and release: crossfade
    constexpr double kHoldSec = 0.5;                // the voices' history kept for a freeze
    constexpr double kFreezeLeadInSec = 0.25;       // a freeze waits for this much tone (as Engine::kFreezeLeadInSec)
    constexpr double kLoopMinSec = 0.05, kLoopMaxSec = 0.12;   // the loop's heads this far apart (half the loop)
    constexpr int    kLoopCandidates = 64;          // at most this many spacings compared at the engage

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

    limRelease = std::exp (-1.0 / (kLimitReleaseMs * 0.001 * fs));
    clipHoldSamples = (int) (kClipHoldSec * fs);
    changeStep = (float) (1.0 / (0.020 * fs));
    int hold = 1;
    while (hold < (int) (kHoldSec * fs) + 8)
        hold <<= 1;
    holdL.assign ((size_t) hold, 0.0f);
    holdR.assign ((size_t) hold, 0.0f);
    holdMask = hold - 1;
    loopL.assign ((size_t) std::ceil (2.0 * kLoopMaxSec * fs) + 8, 0.0f);
    loopR.assign (loopL.size(), 0.0f);
    holdRootL.assign (holdL.size(), 0);
    holdRootR.assign (holdR.size(), 0);
    loopRootL.assign (loopL.size(), 0);
    loopRootR.assign (loopR.size(), 0);
    effects.prepare (fs);
    resonance.prepare (fs);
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
    gate = rootLevel = rootL = rootR = gain = dryLevel = trimGain = 0.0f;
    muted = false;   // 2.3
    muteGain = 1.0f;
    first = true;
    wasSplit = false;
    comparison = 0;
    effects.reset();
    resonance.reset();
    limEnv = 0.0;
    clipHold = 0;
    std::fill (holdL.begin(), holdL.end(), 0.0f);
    std::fill (holdR.begin(), holdR.end(), 0.0f);
    std::fill (loopL.begin(), loopL.end(), 0.0f);
    std::fill (loopR.begin(), loopR.end(), 0.0f);
    holdPos = heard = 0;
    loopLen = loopPos = 0.0;
    freezeWanted = frozen = false;
    freezeTake = 0;   // 2.3
    freezeMix = frozenLevelDb = loopGain = 0.0f;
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

void OctaveShifter::engageFreeze (float levelDb) noexcept
{
    // The loop's two heads are `half` apart: a whole number of periods of every voice of the main note
    // (below it two or four of its periods), the multiple at which the recorded voices repeat best -
    // a second note and the shifted partials meet in phase at the crossfades only where they match.
    const double period = keyNote > 0.0f ? fs / (440.0 * std::exp2 (((double) keyNote - 69.0) / 12.0)) : 0.0;
    const double step = period * ((shifts & 1u) != 0 ? 4.0 : ((shifts & 2u) != 0 ? 2.0 : 1.0));
    const double lo = kLoopMinSec * fs, hi = 0.5 * ((double) loopL.size() - 8.0);
    double half = 0.1 * fs;
    if (step > 1.0 && step <= hi)
    {
        const double first = std::max (1.0, std::ceil (lo / step)) * step;
        const double stride = step * std::max (1.0, std::ceil ((hi - first) / step / (double) kLoopCandidates));
        double best = -2.0;
        half = first;
        for (double h = first; h <= hi; h += stride)
        {
            const int n = (int) std::lround (h);
            const int start = holdPos - 2 * n - 2;
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int j = 0; j < n; ++j)
            {
                const size_t a = (size_t) ((start + j) & holdMask), b = (size_t) ((start + j + n) & holdMask);
                xy += (double) holdL[a] * holdL[b] + (double) holdR[a] * holdR[b];
                xx += (double) holdL[a] * holdL[a] + (double) holdR[a] * holdR[a];
                yy += (double) holdL[b] * holdL[b] + (double) holdR[b] * holdR[b];
            }
            const double c = xy / std::sqrt (xx * yy + 1.0e-30);
            if (c > best + 1.0e-4)
            {
                best = c;
                half = h;
            }
        }
    }

    // Copied out of the history, which goes on recording the live voices.
    loopLen = 2.0 * std::min (half, hi);
    const int count = std::min ((int) loopL.size(), (int) std::ceil (loopLen) + 2);
    for (int j = 0; j < count; ++j)
    {
        const size_t a = (size_t) ((holdPos - count + j) & holdMask);
        loopL[(size_t) j] = holdL[a];
        loopR[(size_t) j] = holdR[a];
        loopRootL[(size_t) j] = holdRootL[a];
        loopRootR[(size_t) j] = holdRootR[a];
    }
    loopPos = 0.0;
    frozenLevelDb = levelDb;
    loopGain = gain;
    frozen = true;
}

float OctaveShifter::read (const std::vector<float>& line, double delay) const noexcept
{
    const double at = (double) written - 1.0 - delay;
    const double base = std::floor (at);
    const int i0 = (int) base;
    const float frac = (float) (at - base);
    const float a = line[(size_t) (i0 & mask)], b = line[(size_t) ((i0 + 1) & mask)];
    const float linear = a + (b - a) * frac;
    if (comparison <= 0)
        return linear;
    // The existing two-sample read margin accommodates both neighbours.
    // B reduces the high-frequency droop of a fractional linear read.
    const float p = line[(size_t) ((i0 - 1) & mask)], q = line[(size_t) ((i0 + 2) & mask)];
    const float cubic = a + 0.5f * frac * (b - p + frac *
        (2 * p - 5 * a + 4 * b - q + frac * (3 * (a - b) + q - p)));
    return linear + comparison * (cubic - linear);
}

void OctaveShifter::process (const float* input, float* left, float* right, int numSamples, const Settings& s,
                            const float* dryInput, bool split) noexcept
{
    if (numSamples <= 0)
        return;

    const float key = keyNote > 0.0f ? keyNote : curve::kLowNote;
    const float gainDb = clampf (s.harmonyGainDb, -200.0f, 6.0f);
    const float levelDb = clampf (curve::value (s.harmonyLevelCurve, key), curve::kLevelLowDb, curve::kLevelHighDb);
    const float gainTarget = gainDb <= -60.0f ? 0.0f : (float) std::pow (10.0, (double) (gainDb + levelDb) / 20.0);
    const float trim = (float) std::pow (10.0, (double) clampf (s.harmonyTrimDb, -24.0f, 12.0f) / 20.0);   // on the voices (and a held loop)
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
    int shifted = 0;
    for (int i = 0; i < count; ++i)
    {
        const float width = count == 1 ? 0.5f : (float) ((i >> 1) + 1) / (float) pairs;
        const float automatic = spread * width * ((i & 1) == 0 ? -1.0f : 1.0f);
        const bool root = order[i] == kShifts;
        const float pan = root ? automatic : companion::pan (s, shifted, automatic);
        const float level = root ? 1.0f : companion::gain (s, shifted++);
        const double theta = ((double) pan + 1.0) * 0.25 * kPi;
        panL[order[i]] = level * (float) (std::sqrt (2.0) * std::cos (theta));
        panR[order[i]] = level * (float) (std::sqrt (2.0) * std::sin (theta));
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

    const float offsetTarget = clampf (s.harmonyOffset, -0.5f, 0);
    if (split != wasSplit)
        effects.reset();
    wasSplit = split;
    const bool fx = ! split && ! s.rackEnabled && effects.configure (s);
    if (first)
    {
        offset = offsetTarget;
        gain = gainTarget;
        dryLevel = dryTarget;
        trimGain = trim;
        comparison = s.harmonizerB ? 1.0f : 0.0f;
        first = false;
    }

    // Harmony freeze: the loop is taken once the voices have sounded a while (a freeze armed
    // before the note, or a mode switch, must not loop silence), and anew only after the
    // last loop has faded out. Released at once when the hold ends.
    if (! freezeWanted)
        frozen = false;
    else if (! frozen && freezeMix <= 0.0f && (double) heard >= kFreezeLeadInSec * fs)
        engageFreeze (levelDb);
    // The loop keeps the level curve of its note; the gain and the trim act on it as on the voices.
    const float loopTarget = gainDb <= -60.0f ? 0.0f : (float) std::pow (10.0, (double) (gainDb + frozenLevelDb) / 20.0);
    const float freezeStep = (float) (1.0 / (kFreezeFadeSec * fs));
    const int heardMax = (int) (kFreezeLeadInSec * fs) + 1;

    const float attack = (float) (1.0 / (kAttackSec * fs));
    const float stopFade = (float) (1.0 / (kStopFadeSec * fs));
    const float fade = (float) (1.0 / (kVoiceFadeSec * fs));
    const float muteDown = (float) (1.0 / (0.005 * fs)), muteUp = (float) (1.0 / (0.015 * fs));   // 2.3
    const float smooth = (float) (1.0 - std::exp (-1.0 / (kGainSmoothSec * fs)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float raw = input[i];
        const float wetInput = std::isfinite (raw) ? raw : 0.0f;
        const float dry = dryInput ? (std::isfinite (dryInput[i]) ? dryInput[i] : 0) : wetInput;
        offset += (offsetTarget - offset) * smooth;
        float x = std::min (16.0f, std::max (-16.0f, wetInput));
        if (std::abs (x) < 1.0e-20f)
            x = 0.0f;
        if (std::abs (x * trim) >= kClipLevel)
            clipHold = clipHoldSamples;

        const size_t w = (size_t) written;
        lines[0][w] = x;
        lines[1][w] = (float) aa[0][1].process (aa[0][0].process (x));
        lines[2][w] = (float) aa[1][1].process (aa[1][0].process (x));
        written = (written + 1) & mask;

        comparison = s.harmonizerB ? std::min (1.0f, comparison + changeStep)
                                   : std::max (0.0f, comparison - changeStep);
        gate = sounding ? std::min (1.0f, gate + attack * (1.0f + 0.6f * comparison)) : std::max (0.0f, gate - stopFade);
        // 2.3: a freeze loops only voices that sounded unmuted for the lead-in (not the dip of a mute)
        heard = sounding && ! muted ? std::min (heardMax, heard + 1) : 0;
        // the voices come back only with a sounding note (or once they are silent anyway): the release
        // of a note that ended in doubt stays muted
        if (muted)
            muteGain = std::max (0.0f, muteGain - muteDown);
        else if (sounding || gate <= 0.0f)
            muteGain = std::min (1.0f, muteGain + muteUp);
        gain += (gainTarget - gain) * smooth;
        loopGain += (loopTarget - loopGain) * smooth;
        trimGain += (trim - trimGain) * smooth;
        dryLevel += (dryTarget - dryLevel) * smooth;

        const float d = split ? 0.0f : dry * dryLevel;
        float outL = 0.0f, outR = 0.0f;   // the voices (and the root), before gain and trim

        rootLevel = rootVoice ? std::min (1.0f, rootLevel + fade) : std::max (0.0f, rootLevel - fade);
        rootL += (panL[kShifts] - rootL) * smooth;
        rootR += (panR[kShifts] - rootR) * smooth;
        if (rootLevel > 0.0f)
        {
            const float y = x * rootLevel * gate;
            outL += y * rootL;
            outR += y * rootR;
        }

        const float unisonL = outL, unisonR = outR;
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
                          * voice.level * gate * muteGain;
            outL += y * voice.gL;
            outR += y * voice.gR;
        }

        // Freeze: the history records the live voices all the time; the loop takes over (and
        // gives back) over 60 ms.
        holdL[(size_t) holdPos] = outL;
        holdR[(size_t) holdPos] = outR;
        holdRootL[(size_t) holdPos] = unisonL;
        holdRootR[(size_t) holdPos] = unisonR;
        holdPos = (holdPos + 1) & holdMask;
        const float liveGain = gain * trimGain;
        float baseL = unisonL * liveGain, baseR = unisonR * liveGain;
        outL *= liveGain;
        outR *= liveGain;
        freezeMix = frozen ? std::min (1.0f, freezeMix + freezeStep) : std::max (0.0f, freezeMix - freezeStep);
        if (freezeMix > 0.0f && loopLen > 2.0)
        {
            float heldL = 0.0f, heldR = 0.0f, heldRootL = 0, heldRootR = 0;
            for (int h = 0; h < 2; ++h)
            {
                double p = loopPos + 0.5 * loopLen * h;
                if (p >= loopLen)
                    p -= loopLen;
                const double sn = std::sin (kPi * p / loopLen);
                const float g = (float) (sn * sn);
                const double base = std::floor (p);
                const size_t a0 = (size_t) base, a1 = a0 + 1;
                const float frac = (float) (p - base);
                const float allL = loopL[a0] + (loopL[a1] - loopL[a0]) * frac;
                const float rootLAt = loopRootL[a0] + (loopRootL[a1] - loopRootL[a0]) * frac;
                heldL += g * allL;
                heldRootL += g * rootLAt;
                const float allR = loopR[a0] + (loopR[a1] - loopR[a0]) * frac;
                const float rootRAt = loopRootR[a0] + (loopRootR[a1] - loopRootR[a0]) * frac;
                heldR += g * allR;
                heldRootR += g * rootRAt;
            }
            loopPos += 1.0;
            if (loopPos >= loopLen)
                loopPos -= loopLen;
            const float held = loopGain * trimGain;
            outL += (heldL * held - outL) * freezeMix;
            outR += (heldR * held - outR) * freezeMix;
            baseL += (heldRootL * held - baseL) * freezeMix;
            baseR += (heldRootR * held - baseR) * freezeMix;
        }

        // Soft limiter on the voices (as in the Harmonizer): the gain follows the stereo peak at
        // once and recovers over ~80 ms; below -3 dBFS nothing happens.
        // The unattenuated chord drives the limiter. The live and held
        // roots are both excluded from the offset.
        resonance.process (outL, outR, s, comparison, baseL, baseR);
        const double reference = std::max (std::abs (outL), std::abs (outR));
        double wl = outL + offset * (outL - baseL), wr = outR + offset * (outR - baseR);
        if (! (std::abs (wl) < 1.0e6) || ! (std::abs (wr) < 1.0e6))
            wl = wr = 0.0;   // also NaN
        if (fx)
            effects.process (wl, wr, dry, unisonL * liveGain * (1 - freezeMix), unisonR * liveGain * (1 - freezeMix));
        const double peak = std::max (std::abs (wl), std::abs (wr));
        if (peak >= (double) kClipLevel)
            clipHold = clipHoldSamples;
        limEnv = std::max ({ peak, limEnv * limRelease, reference });
        if (limEnv > kLimitKnee)
        {
            const double over = (limEnv - kLimitKnee) / (kLimitCeiling - kLimitKnee);
            const double g = (kLimitKnee + (kLimitCeiling - kLimitKnee) * std::tanh (over)) / limEnv;
            wl *= g;
            wr *= g;
        }

        left[i] = d + (float) wl;
        right[i] = d + (float) wr;
        if (std::max (std::abs (left[i]), std::abs (right[i])) >= kClipLevel)   // with the violin
            clipHold = clipHoldSamples;
    }
    clipHold = std::max (0, clipHold - numSamples);
}

} // namespace vm
