#include "DiffuseHall.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace vm
{
namespace
{

constexpr std::size_t kLines = 8;
constexpr std::size_t kScatters = 6;
constexpr float kNorm = 0.3535533905932738f; // 1 / sqrt(8)
constexpr double kPi = 3.14159265358979323846;
constexpr double kLn60dB = -6.907755278982137;

using Lines = std::array<float, kLines>;

// Distinct, short allpasses smear the first arrival rather than sending a
// separate set of prominent taps. The FDN delays have no common sample period.
constexpr std::array<double, kScatters> kLeftScatterMs  { 0.83, 1.53, 2.47, 3.73, 5.41, 7.07 };
constexpr std::array<double, kScatters> kRightScatterMs { 0.97, 1.87, 2.87, 4.13, 5.87, 7.57 };
constexpr std::array<double, kLines> kHallMs { 12.71, 15.73, 19.13, 23.17, 26.53, 30.37, 34.93, 39.17 };

// Row pairs are orthogonal; different sign patterns for the send and return
// keep centre input from producing two copies of the same wet channel.
constexpr Lines kSendL  { 1,  1, -1,  1, -1, -1,  1, -1 };
constexpr Lines kSendR  { 1, -1,  1,  1,  1, -1, -1, -1 };
constexpr Lines kReadL  { 1,  1,  1, -1,  1, -1, -1, -1 };
constexpr Lines kReadR  { 1, -1, -1, -1,  1,  1,  1, -1 };

float quiet (float sample) noexcept
{
    // Do not store denormal tails; this threshold is far below the audio floor.
    return std::abs (sample) >= 1.0e-20f ? sample : 0.0f;
}

float sendSample (float sample) noexcept
{
    return std::isfinite (sample) ? quiet (std::clamp (sample, -4.0f, 4.0f)) : 0.0f;
}

float valueIn (float x, float fallback, float low, float high) noexcept
{
    return std::isfinite (x) ? std::clamp (x, low, high) : fallback;
}

DiffuseHall::Parameters sanitised (const DiffuseHall::Parameters& p) noexcept
{
    const DiffuseHall::Parameters defaults;
    return {
        valueIn (p.decaySeconds, defaults.decaySeconds, 0.5f, 8.0f),
        valueIn (p.preDelayMs, defaults.preDelayMs, 0.0f, 100.0f),
        valueIn (p.diffusion, defaults.diffusion, 0.0f, 1.0f),
        valueIn (p.lowCutHz, defaults.lowCutHz, 20.0f, 500.0f),
        valueIn (p.dampingHz, defaults.dampingHz, 1000.0f, 18000.0f),
        valueIn (p.highCutHz, defaults.highCutHz, 1000.0f, 18000.0f)
    };
}

bool same (const DiffuseHall::Parameters& a, const DiffuseHall::Parameters& b) noexcept
{
    return a.decaySeconds == b.decaySeconds && a.preDelayMs == b.preDelayMs
        && a.diffusion == b.diffusion && a.lowCutHz == b.lowCutHz
        && a.dampingHz == b.dampingHz && a.highCutHz == b.highCutHz;
}

bool isPrime (int x) noexcept
{
    for (int d = 2; d * d <= x; ++d)
        if (x % d == 0)
            return false;
    return x >= 2;
}

int primeDelay (double ms, double sampleRate) noexcept
{
    int samples = std::max (2, static_cast<int> (std::lround (ms * sampleRate / 1000.0)));
    while (! isPrime (samples))
        ++samples;
    return samples;
}

float lowpassCoefficient (float hz, double sampleRate) noexcept
{
    const double g = std::tan (kPi * std::min<double> (hz, 0.45 * sampleRate) / sampleRate);
    return static_cast<float> (g / (1.0 + g));
}

struct Lowpass
{
    float state = 0.0f;

    float step (float x, float coefficient) noexcept
    {
        // Trapezoidal one-pole; low- and high-pass have complementary phase.
        const float delta = (x - state) * coefficient;
        const float low = delta + state;
        state = quiet (low + delta);
        return low;
    }
};

struct Delay
{
    std::vector<float> data;
    std::size_t head = 0;

    void prepare (int length) { data.assign (static_cast<std::size_t> (length), 0.0f); }

    void reset() noexcept
    {
        std::fill (data.begin(), data.end(), 0.0f);
        head = 0;
    }

    float read() const noexcept { return data[head]; }

    float tap (int delay) const noexcept
    {
        const auto offset = static_cast<std::size_t> (delay);
        return data[head >= offset ? head - offset : head + data.size() - offset];
    }

    void write (float x) noexcept
    {
        data[head] = quiet (x);
        if (++head == data.size())
            head = 0;
    }

    float scatter (float x, float g) noexcept
    {
        // Schroeder allpass: a reflection now and opposite-polarity recurrences.
        const float delayed = read();
        const float sum = x + g * delayed;
        write (sum);
        return delayed - g * sum;
    }
};

void mixFeedback (Lines& a) noexcept
{
    // Unitary Hadamard butterfly. It redistributes energy without amplifying
    // it; the per-line decay gain stays strictly below one at every setting.
    for (std::size_t stride = 1; stride < kLines; stride *= 2)
        for (std::size_t i = 0; i < kLines; i += 2 * stride)
            for (std::size_t j = i; j < i + stride; ++j)
            {
                const float x = a[j], y = a[j + stride];
                a[j] = x + y;
                a[j + stride] = x - y;
            }
}

struct Coefficients
{
    float scatter = 0.0f, lowCut = 0.0f, damping = 0.0f, highCut = 0.0f;
    Lines loopGain {};

    void moveToward (const Coefficients& target, float a) noexcept
    {
        scatter += a * (target.scatter - scatter);
        lowCut += a * (target.lowCut - lowCut);
        damping += a * (target.damping - damping);
        highCut += a * (target.highCut - highCut);
        for (std::size_t i = 0; i < kLines; ++i)
            loopGain[i] += a * (target.loopGain[i] - loopGain[i]);
    }
};

} // namespace

struct DiffuseHall::Impl
{
    explicit Impl (double sr)
        : sampleRate (sr), controlStep (static_cast<float> (1.0 - std::exp (-1.0 / (0.020 * sr)))),
          preDelayFadeLength (static_cast<int> (std::lround (0.020 * sr)))
    {
        const int maxPreDelay = static_cast<int> (std::lround (100.0 * sampleRate / 1000.0));
        preL.prepare (maxPreDelay + 1);
        preR.prepare (maxPreDelay + 1);
        for (std::size_t i = 0; i < kScatters; ++i)
        {
            scatterL[i].prepare (primeDelay (kLeftScatterMs[i], sampleRate));
            scatterR[i].prepare (primeDelay (kRightScatterMs[i], sampleRate));
        }
        for (std::size_t i = 0; i < kLines; ++i)
            hall[i].prepare (primeDelay (kHallMs[i], sampleRate));
    }

    void setTarget (const Parameters& p) noexcept
    {
        target.scatter = 0.52f + 0.20f * p.diffusion;
        target.lowCut = lowpassCoefficient (p.lowCutHz, sampleRate);
        target.damping = lowpassCoefficient (p.dampingHz, sampleRate);
        target.highCut = lowpassCoefficient (p.highCutHz, sampleRate);
        for (std::size_t i = 0; i < kLines; ++i)
            target.loopGain[i] = static_cast<float> (std::exp (
                kLn60dB * static_cast<double> (hall[i].data.size()) / (sampleRate * p.decaySeconds)));
        targetPreDelay = static_cast<int> (std::lround (p.preDelayMs * sampleRate / 1000.0));
        // Stop smoothing after 12 time constants, avoiding tiny recurring work.
        controlRemaining = static_cast<int> (std::lround (0.240 * sampleRate));
    }

    void reset() noexcept
    {
        preL.reset();
        preR.reset();
        for (auto& line : scatterL) line.reset();
        for (auto& line : scatterR) line.reset();
        for (auto& line : hall) line.reset();
        damp = {};
        sendLowL = sendLowR = returnLowL = returnLowR = {};
        current = target;
        controlRemaining = 0;
        fromPreDelay = toPreDelay = targetPreDelay;
        preDelayFadePosition = 0;
    }

    void preDelay (float& left, float& right) noexcept
    {
        const float inL = left, inR = right;
        if (fromPreDelay == toPreDelay && toPreDelay != targetPreDelay)
            toPreDelay = targetPreDelay;

        left = fromPreDelay == 0 ? inL : preL.tap (fromPreDelay);
        right = fromPreDelay == 0 ? inR : preR.tap (fromPreDelay);
        if (fromPreDelay != toPreDelay)
        {
            // Fixed taps, smooth crossfade: no pitch ramp. Finish an active
            // fade before chasing a new target so automation cannot jump taps.
            const float t = static_cast<float> (++preDelayFadePosition) / static_cast<float> (preDelayFadeLength);
            const float a = t * t * (3.0f - 2.0f * t);
            left += a * ((toPreDelay == 0 ? inL : preL.tap (toPreDelay)) - left);
            right += a * ((toPreDelay == 0 ? inR : preR.tap (toPreDelay)) - right);
            if (preDelayFadePosition == preDelayFadeLength)
            {
                fromPreDelay = toPreDelay;
                preDelayFadePosition = 0;
            }
        }
        preL.write (inL);
        preR.write (inR);
    }

    void step (float left, float right, float& wetLeft, float& wetRight) noexcept
    {
        if (controlRemaining > 0)
        {
            current.moveToward (target, controlStep);
            if (--controlRemaining == 0)
                current = target;
        }

        preDelay (left, right);
        left -= sendLowL.step (left, current.lowCut);
        right -= sendLowR.step (right, current.lowCut);
        for (std::size_t i = 0; i < kScatters; ++i)
        {
            left = scatterL[i].scatter (left, current.scatter);
            right = scatterR[i].scatter (right, current.scatter);
        }

        Lines feedback;
        float sumL = 0.0f, sumR = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i)
        {
            const float reflected = hall[i].read();
            sumL += kReadL[i] * reflected;
            sumR += kReadR[i] * reflected;
            feedback[i] = damp[i].step (reflected, current.damping) * current.loopGain[i];
        }
        mixFeedback (feedback);
        for (std::size_t i = 0; i < kLines; ++i)
            hall[i].write (kNorm * (kSendL[i] * left + kSendR[i] * right + feedback[i]));

        constexpr float returnScale = 0.6f * kNorm; // headroom; caller controls overall mix
        wetLeft = quiet (returnLowL.step (returnScale * sumL, current.highCut));
        wetRight = quiet (returnLowR.step (returnScale * sumR, current.highCut));
    }

    double sampleRate;
    float controlStep;
    int preDelayFadeLength;
    Coefficients current, target;
    int controlRemaining = 0;
    int fromPreDelay = 0, toPreDelay = 0, targetPreDelay = 0, preDelayFadePosition = 0;
    Delay preL, preR;
    std::array<Delay, kScatters> scatterL, scatterR;
    std::array<Delay, kLines> hall;
    std::array<Lowpass, kLines> damp;
    Lowpass sendLowL, sendLowR, returnLowL, returnLowR;
};

DiffuseHall::DiffuseHall() noexcept = default;
DiffuseHall::~DiffuseHall() = default;

void DiffuseHall::prepare (double sampleRate)
{
    if (! std::isfinite (sampleRate) || sampleRate < 8000.0 || sampleRate > 192000.0)
        sampleRate = 48000.0;
    auto newImpl = std::make_unique<Impl> (sampleRate);
    newImpl->setTarget (parameters);
    newImpl->reset();
    impl = std::move (newImpl);
}

void DiffuseHall::reset() noexcept
{
    if (impl)
        impl->reset();
}

void DiffuseHall::setParameters (const Parameters& p) noexcept
{
    const auto bounded = sanitised (p);
    if (same (parameters, bounded))
        return;
    parameters = bounded;
    if (impl)
        impl->setTarget (parameters);
}

void DiffuseHall::process (const float* inputLeft, const float* inputRight,
                           float* wetLeft, float* wetRight, int n) noexcept
{
    if (n <= 0)
        return;
    if (! impl)
    {
        std::fill_n (wetLeft, n, 0.0f);
        std::fill_n (wetRight, n, 0.0f);
        return;
    }
    for (int i = 0; i < n; ++i)
        impl->step (inputLeft ? sendSample (inputLeft[i]) : 0.0f,
                    inputRight ? sendSample (inputRight[i]) : 0.0f, wetLeft[i], wetRight[i]);
}

} // namespace vm
