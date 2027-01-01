// Where the harmonizer's voices go (see OutputRouting.h).
#include "OutputRouting.h"

#include <algorithm>
#include <cmath>

namespace routing
{

namespace
{
    bool contains (const std::vector<std::string>& names, const std::string& name)
    {
        return ! name.empty() && std::find (names.begin(), names.end(), name) != names.end();
    }

    bool sameChannels (Channels a, Channels b) noexcept
    {
        return a.first == b.first && a.count == b.count;
    }
}

int pairCount (int outputChannels) noexcept
{
    return outputChannels > 0 ? (outputChannels + 1) / 2 : 0;
}

std::string pairLabel (int pair, int outputChannels)
{
    const int first = 2 * std::max (0, pair) + 1;   // 1-based, as the devices name them
    if (first == outputChannels)
        return "Out " + std::to_string (first) + " (mono)";
    return "Out " + std::to_string (first) + "/" + std::to_string (first + 1);
}

int clampPair (int pair, int outputChannels) noexcept
{
    const int count = pairCount (outputChannels);
    return count > 0 ? std::clamp (pair, 0, count - 1) : 0;
}

Channels channelsFor (int pair, int outputChannels) noexcept
{
    if (pairCount (outputChannels) == 0)
        return {};
    const int first = 2 * clampPair (pair, outputChannels);
    return { first, std::min (2, outputChannels - first) };
}

bool clocksDiffer (const std::string& inputDevice, const std::string& outputDevice)
{
    return ! inputDevice.empty() && ! outputDevice.empty() && inputDevice != outputDevice;
}

bool blackHole (const std::string& output) noexcept
{
    constexpr char name[] = "blackhole";
    int matched = 0;
    for (char c : output)
    {
        if (c == ' ' || c == '-' || c == '_')
            continue;
        if (c >= 'A' && c <= 'Z')
            c = (char) (c - 'A' + 'a');
        matched = c == name[matched] ? matched + 1 : (c == 'b' ? 1 : 0);
        if (name[matched] == 0)
            return true;
    }
    return false;
}

Timing blackHoleTiming (double outputRate, int preferredBuffer, const std::vector<double>& inputRates,
                        const std::vector<int>& inputBuffers, const std::vector<int>& outputBuffers) noexcept
{
    if (! std::isfinite (outputRate) || outputRate < 1000.0 ||
        std::none_of (inputRates.begin(), inputRates.end(), [outputRate] (double r) { return std::abs (r - outputRate) < 0.1; }))
        return {};

    // Keep an explicit 64/128 choice. Otherwise try 64 then 128. For unusual
    // hardware use the smallest common size >= 64 or the largest below it.
    int best = 0;
    for (int n : outputBuffers)
    {
        if (n <= 0 || std::find (inputBuffers.begin(), inputBuffers.end(), n) == inputBuffers.end())
            continue;
        if ((n == 64 || n == 128) && n == preferredBuffer)
            return { outputRate, n };
        if (n == 64 || (n == 128 && best != 64) ||
            (best != 64 && best != 128 && (best < 64 ? n > best : n >= 64 && n < best)))
            best = n;
    }
    return { outputRate, best };
}

bool keepSavedOutput (const std::string& savedOutput, const std::vector<std::string>& outputs)
{
    return savedOutput.empty() || contains (outputs, savedOutput);
}

Decision reconcile (const Wish& wish, const InUse& inUse, const Present& present)
{
    // The channels the pair asks for on the wanted device (or the default one with Automatisch).
    const Channels wanted = wish.multiOut ? Channels { 0, std::clamp (present.wantedOutputChannels, 0, 16) }
                                          : channelsFor (wish.pair, present.wantedOutputChannels);
    const bool inputHere = contains (present.inputs, wish.input);
    const bool usedOutputHere = contains (present.outputs, inUse.output);
    const bool staleBlackHole = wish.output.empty() && ! wish.harmonizerOn && blackHole (inUse.output)
                              && inUse.output != present.defaultOutput;

    // The output that should be open: the chosen device while it is there (never another one in
    // its place: the voices must not end up on the speakers); with Automatisch the macOS default
    // while the harmonizer is on, otherwise what is open and still there (2.0 never closed it).
    std::string target;
    Channels targetChannels;
    if (! wish.output.empty())
    {
        if (contains (present.outputs, wish.output))
        {
            // Without its channel count the pair cannot be placed; what is open stays as it is.
            target = wish.output;
            targetChannels = wanted.count > 0 ? wanted : (inUse.output == wish.output ? inUse.outputChannels : Channels {});
        }
    }
    else if (wish.harmonizerOn && contains (present.outputs, present.defaultOutput) && wanted.count > 0)
    {
        target = present.defaultOutput;
        targetChannels = wanted;
    }
    else if (usedOutputHere && ! staleBlackHole)
    {
        target = inUse.output;
        targetChannels = inUse.outputChannels;
    }

    Decision d;

    // 1. The violin's input is back, or JUCE fell back to the default input when the output
    //    vanished: reopen it, with the output it should have.
    if (inputHere && inUse.input != wish.input)
    {
        d.action = Decision::Action::restoreInput;
        d.input = wish.input;
        if (targetChannels.count > 0)
        {
            d.output = target;
            d.outputChannels = targetChannels;
        }
        return d;
    }

    // 2. The chosen output is there but not in use, or on other channels.
    if (! wish.output.empty() && target == wish.output && wanted.count > 0
        && (inUse.output != wish.output || ! sameChannels (inUse.outputChannels, wanted)))
    {
        d.action = Decision::Action::openOutput;
        d.input = inUse.input;
        d.output = wish.output;
        d.outputChannels = wanted;
        return d;
    }

    // 3. An output is open that has gone, or one that stands in for a chosen device that is not
    //    there (JUCE's fallback): no output, the input stays.
    if (! inUse.output.empty() && (! usedOutputHere || (! wish.output.empty() && target.empty()) || staleBlackHole))
    {
        d.action = Decision::Action::dropOutput;
        d.input = inUse.input;
        return d;
    }

    // 4. Automatisch with the harmonizer on: the default device on the pair.
    if (wish.output.empty() && wish.harmonizerOn && ! target.empty() && target == present.defaultOutput
        && (inUse.output != target || ! sameChannels (inUse.outputChannels, wanted)))
    {
        d.action = Decision::Action::openDefault;
        d.input = inUse.input;
        d.output = target;
        d.outputChannels = wanted;
        return d;
    }

    return d;   // 5. as wanted
}

uint64_t Matrix::pack() const noexcept
{
    uint64_t data = enabled ? 1 : 0;
    for (size_t i = 0; i < channels.size(); ++i)
        data |= (uint64_t) std::clamp (channels[i], 0, 16) << (1 + 5 * i);
    return data;
}

Matrix Matrix::unpack (uint64_t data) noexcept
{
    Matrix matrix;
    matrix.enabled = (data & 1u) != 0;
    for (size_t i = 0; i < matrix.channels.size(); ++i)
        matrix.channels[i] = std::min (16, int ((data >> (1 + 5 * i)) & 31u));
    return matrix;
}

bool Matrix::conflict (int bus) const noexcept
{
    if (bus < 0 || bus >= 4) return false;
    for (size_t ch = 0; ch < channels.size(); ++ch)
        if ((int) ch / 2 != bus && channels[ch] > 0
            && (channels[ch] == channels[2 * (size_t) bus] || channels[ch] == channels[2 * (size_t) bus + 1]))
            return true;
    return false;
}

void BusMixer::prepare (double rate, uint32_t mask) noexcept
{
    int next = 0;
    for (int c = 0; c < 16; ++c)
        index[c] = (mask & (1u << c)) ? next++ : -1;
    step = (float) (1.0 / std::max (1.0, rate * 0.007));
    fresh = true;
}

std::array<float*, 2> BusMixer::exampleOutputs (const Matrix& m, float* const* out, int count) const noexcept
{
    const auto channel = [&] (int number) -> float*
    {
        if (! out || number < 1 || number > 16) return nullptr;
        const int dest = index[number - 1];
        return dest >= 0 && dest < count ? out[dest] : nullptr;
    };
    float* left = channel (m.channels[2]);
    float* right = channel (m.channels[3]);
    // The example is mono. Mix it once, even if both sides share one channel.
    if (! left) return { right, nullptr };
    return { left, left == right ? nullptr : right };
}

void BusMixer::mix (const Matrix& m, const float* const* src, float* const* out,
                    int count, int start, int n) noexcept
{
    if (n <= 0 || count <= 0 || start < 0 || ! src || ! out) return;
    // JUCE passes compacted channels. Sum overlapping sends, average L=R mono,
    // fade changed sends only. Do not silently remap missing outputs to 1/2.
    for (int c = 0; c < 16; ++c)
    {
        const int dest = index[c];
        if (dest < 0 || dest >= count || out[dest] == nullptr) continue;
        auto* y = out[dest] + start;
        for (size_t j = 0; j < m.channels.size(); ++j)
        {
            const float target = m.channels[j] == c + 1 ? (m.channels[j ^ 1] == c + 1 ? 0.5f : 1.0f) : 0.0f;
            float& g = gains[j][c];
            if (fresh) g = target;
            if (! src[j] || (g <= 0 && target <= 0)) continue;
            for (int i = 0; i < n; ++i)
            {
                g += std::clamp (target - g, -step, step);
                y[i] += src[j][i] * g;
            }
        }
        for (int i = 0; i < n; ++i)
            y[i] = std::isfinite (y[i]) ? std::clamp (y[i], -1.0f, 1.0f) : 0.0f;
    }
    fresh = false;
}

} // namespace routing
