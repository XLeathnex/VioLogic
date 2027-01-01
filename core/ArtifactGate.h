// Slot 1 conditioning. One analysis serves all wet destinations. Its FFT
// and filter history belong to the rendering thread. Solo Dry bypasses it.
#pragma once

#include "Biquad.h"
#include "Fft.h"
#include "Types.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace vm
{
class ArtifactGate
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fft.prepare (size);
        for (int i = 0; i < size; ++i)
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (6.28318530718 * i / size));
        attack = (float) (1.0 - std::exp (-1.0 / (0.003 * fs)));
        release = (float) (1.0 - std::exp (-1.0 / (0.060 * fs)));
        recover = (float) (1.0 - std::exp (-1.0 / (0.005 * fs)));
        changeStep = (float) (1.0 / (0.020 * fs));
        reset();
    }

    void reset() noexcept
    {
        ring.fill (0);
        pos = filled = countdown = 0;
        highpass.reset();
        highCut.reset();
        harshness = reduction = lock = lastPitch = cutoff = 0;
        fastReduction = tonal = body = mix = 0;
        first = true;
        score = 1;
    }

    // One update per analysis hop. Loss of lock lowers the score, while a
    // newly articulated, periodic note can open the gate before lock settles.
    void update (float clarity, bool voiced, bool stable, float pitch, bool jump) noexcept
    {
        const bool same = stable && std::abs (pitch - lastPitch) < 0.6f;
        lock += ((same ? 1.0f : 0.0f) - lock) * (same ? 0.35f : 0.55f);
        lastPitch = pitch;
        const float periodic = voiced ? std::clamp ((clarity - 0.35f) / 0.60f, 0.0f, 1.0f) : 0.0f;
        // A pluck becomes periodic well before the long-term lock settles.
        // Never open on a rejected jump or on the click of the pick alone.
        tonal = ! jump && voiced ? std::clamp ((clarity - 0.73f) / 0.19f, 0.0f, 1.0f) : 0.0f;
        score = std::clamp (0.52f * periodic + 0.25f * (1.0f - harshness) + 0.23f * lock, 0.0f, 1.0f);
        if (jump)
            score *= 0.25f;
    }

    float confidence() const noexcept { return score; }
    float activity() const noexcept { return reduction + mix * (fastReduction - reduction); }

    void process (const float* input, float* output, int count, const Settings& s, float lowestHz) noexcept
    {
        const float strength = std::clamp (s.artifactStrength, 0.0f, 1.0f);
        const float threshold = std::clamp (s.artifactThreshold, 0.0f, 1.0f);
        const float depth = threshold > 0 ? std::clamp (1.0f - score / threshold, 0.0f, 1.0f) : 0.0f;
        const float target = strength * depth * depth * (3.0f - 2.0f * depth);
        const float targetB = target * (1.0f - 0.64f * tonal * (1.0f - lock));
        const float opening = release + (recover - release) * tonal;
        if (first)
        {
            mix = s.harmonizerB ? 1.0f : 0.0f;
            first = false;
        }
        const float low = std::min (lowestHz * 0.92f, (float) fs * 0.4f);
        if (std::abs (low - cutoff) > 0.001f)
        {
            cutoff = low;
            highpass.setHighpass (fs, low, 0.7071);
        }
        // The rumble filter is independent of the scratch gate in 3.1.
        if (! s.artifactGate)
        {
            reduction = fastReduction = 0;
            filled = countdown = 0;
            for (int i = 0; i < count; ++i)
            {
                const auto x = std::abs (input[i]) < 1.0e6f ? input[i] : 0.0f;
                output[i] = s.artifactRumble ? (float) highpass.process (x) : x;
            }
            return;
        }
        highCut.setLowpass (fs, std::min (0.42 * fs, 6000.0 - 3200.0 * harshness), 0.7071);
        for (int i = 0; i < count; ++i)
        {
            float x = std::abs (input[i]) < 1.0e6f ? input[i] : 0.0f;
            ring[(size_t) pos] = x;
            pos = (pos + 1) % size;
            if (filled < size)
                ++filled;
            if (filled == size && --countdown <= 0)
            {
                analyse();
                countdown = size / 2;
            }
            if (s.artifactRumble)
                x = (float) highpass.process (x);
            reduction += (target - reduction) * (target > reduction ? attack : release);
            const float smooth = (float) highCut.process (x);
            // At maximum reduction the remaining amplitude is -24 dB.
            const float original = (x + (smooth - x) * reduction) * (1.0f - 0.9369043f * reduction);
            mix = s.harmonizerB ? std::min (1.0f, mix + changeStep) : std::max (0.0f, mix - changeStep);
            if (mix <= 0.0f)
            {
                fastReduction = reduction;
                output[i] = original;
                continue;
            }
            // B preserves the first cycles of a confirmed pluck. Favour
            // removing noise above the moving cutoff over ducking the
            // entire violin. In unpitched noise both modes retain the
            // same maximum rejection. The ramp keeps switches continuous.
            fastReduction += (targetB - fastReduction) * (targetB > fastReduction ? attack : opening);
            const float damping = fastReduction * (1.0f + harshness * (1.0f - fastReduction));
            const float voice = x + (smooth - x) * damping;
            body += (tonal - body) * recover;
            const float improved = voice * (1.0f - (0.9369043f - 0.30f * body) * fastReduction);
            output[i] = original + mix * (improved - original);
        }
    }

private:
    // Spectral flatness in the bow-noise band. Do not penalise a dark,
    // quiet violin for an empty band.
    void analyse() noexcept
    {
        for (int i = 0; i < size; ++i)
        {
            re[(size_t) i] = ring[(size_t) ((pos + i) % size)] * window[(size_t) i];
            im[(size_t) i] = 0.0f;
        }
        fft.transform (re.data(), im.data());
        const int low = std::max (1, (int) std::ceil (1500.0 * size / fs));
        const int high = std::min (size / 2, (int) std::floor (6000.0 * size / fs));
        double logs = 0, power = 0;
        for (int i = low; i <= high; ++i)
        {
            const double p = re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i] + 1.0e-20;
            logs += std::log (p);
            power += p;
        }
        const int n = high - low + 1;
        harshness = power > 1.0e-8 && n > 1
            ? (float) std::min (1.0, std::exp (logs / n) * n / (0.60 * power)) : 0.0f;
    }

    static constexpr int size = 512;
    Fft fft;
    std::array<float, size> ring {}, re {}, im {}, window {};
    Biquad highpass, highCut;
    double fs = 48000.0;
    int pos = 0, filled = 0, countdown = 0;
    float attack = 0, release = 0, harshness = 0, cutoff = 0;
    float recover = 0, fastReduction = 0, tonal = 0, body = 0, changeStep = 0, mix = 0;
    bool first = true;
    float score = 1, reduction = 0, lock = 0, lastPitch = 0;
};
} // namespace vm
