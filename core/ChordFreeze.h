// One action per press. The release simply rearms the button. A Step is
// resolved against the live harmony in OutputStage (R7f), never the frozen one.
#pragma once

#include "Types.h"

namespace vm
{
class ChordFreeze
{
public:
    bool press (Settings& s, bool solo = false) noexcept
    {
        if (down)
            return false;
        down = true;
        bool& active = solo ? s.freezeSolo : s.freezeHarmony;
        if (solo ? s.freezeSoloStepMode : s.freezeStepMode)
        {
            active = true;
            ++(solo ? s.freezeSoloStep : s.freezeHarmonyStep);
        }
        else
            active = ! active;
        return true;
    }

    // The CC 25 pedal sends exactly 127 and 0. Intermediate messages must
    // neither fire a second take nor rearm the switch.
    bool controller (int value, Settings& s, bool solo = false) noexcept
    {
        if (value == 0)
            release();
        return value == 127 && press (s, solo);
    }

    void release() noexcept { down = false; }
    bool held() const noexcept { return down; }

private:
    bool down = false;
};
} // namespace vm
