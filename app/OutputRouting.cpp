// Where the harmonizer's voices go (see OutputRouting.h).
#include "OutputRouting.h"

#include <algorithm>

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

bool keepSavedOutput (const std::string& savedOutput, const std::vector<std::string>& outputs)
{
    return savedOutput.empty() || contains (outputs, savedOutput);
}

Decision reconcile (const Wish& wish, const InUse& inUse, const Present& present)
{
    // The channels the pair asks for on the wanted device (or the default one with Automatisch).
    const Channels wanted = channelsFor (wish.pair, present.wantedOutputChannels);
    const bool inputHere = contains (present.inputs, wish.input);
    const bool usedOutputHere = contains (present.outputs, inUse.output);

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
    else if (usedOutputHere)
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
    if (! inUse.output.empty() && (! usedOutputHere || (! wish.output.empty() && target.empty())))
    {
        d.action = Decision::Action::dropOutput;
        d.input = inUse.input;
        return d;
    }

    // 4. Automatisch with the harmonizer on: the default device on the pair.
    if (wish.output.empty() && wish.harmonizerOn && ! target.empty() && target == present.defaultOutput
        && (inUse.output.empty() || (inUse.output == target && ! sameChannels (inUse.outputChannels, wanted))))
    {
        d.action = Decision::Action::openDefault;
        d.input = inUse.input;
        d.output = target;
        d.outputChannels = wanted;
        return d;
    }

    return d;   // 5. as wanted
}

} // namespace routing
