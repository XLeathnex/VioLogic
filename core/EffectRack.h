// VioLogic 3.0: four freely ordered stereo inserts after the harmonizer.
// The two buses have independent histories. Slot indices here are 0..3 (UI 2..5).
#pragma once
#include "Types.h"
#include <memory>
#include <array>

namespace vm
{
struct FxParam
{
    const char* name;
    const char* unit;
    float min, max, step, initial;
    const char* tip;
};

namespace fx
{
    // 0 means no controller (empty or MIDI particles). Controller 25 is
    // reserved for the existing freeze pedal and 74 for MPE timbre.
    inline constexpr uint8_t cc[] = { 0, 20, 21, 95, 22, 23, 24, 26, 27, 28, 29, 93, 91, 0, 30 };
    static_assert (std::size (cc) == (int) FxType::Count, "Assign each effect a MIDI behaviour");
    using Levels = std::array<uint8_t, std::size (cc)>;
    constexpr int ccIndex (int number) noexcept
    {
        if (number)
            for (int i = 0; i < (int) std::size (cc); ++i)
                if (cc[i] == number) return i;
        return -1;
    }

    const char* name (FxType) noexcept;
    const char* midiHint (FxType) noexcept;
    int paramCount (FxType) noexcept;
    const FxParam& param (FxType, int index) noexcept;
    FxSlot slot (const Settings&, int i) noexcept;
    void setSlot (Settings&, int i, FxSlot) noexcept;
    void assign (Settings&, int i, FxType) noexcept;
    void move (Settings&, int from, int to) noexcept;
    void factory (Settings&, int index) noexcept;
    void applyAmbient (Settings&, const FxSlot&) noexcept;
}

class FxRack
{
public:
    FxRack() noexcept;
    ~FxRack();
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* soloL, float* soloR, float* harmL, float* harmR, int n, const Settings&) noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace vm
