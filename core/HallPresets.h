// Four starting points for the effect bus. Never change the player's
// tracking, MIDI, expression, routing or voice settings.
#pragma once
#include "Types.h"
#include <iterator>

namespace vm
{
inline constexpr const char* hallNames[] = { "Holzsaal", "Glasregen", "Polarlicht", "Zeitspiegel" };

inline void applyHallPreset (Settings& s, int index) noexcept
{
    struct Scene
    {
        float decay, mix, pre, damping, diffusion, low, duck;
        int mode;
        float time, repeat, grains, space, activity, grainDuck;
        bool octaves;
    };
    static constexpr Scene scenes[] = {
        { 1.65f, .22f, 14, 4900, .94f, 140, .22f, -1, 120, .25f, .25f, .06f, .15f, .00f, true  },
        { 2.85f, .32f, 24, 9400, .79f, 230, .38f,  1,  78, .54f, .56f, .22f, .88f, .26f, false },
        { 7.30f, .56f, 42, 5700, .98f, 180, .67f,  2, 290, .72f, .64f, .92f, .82f, .58f, true  },
        { 5.20f, .42f, 68, 7400, .93f, 205, .46f,  4, 420, .68f, .72f, .52f, .93f, .37f, false }
    };
    static_assert (std::size (scenes) == std::size (hallNames));
    if (index < 0 || index >= (int) std::size (scenes))
        return;
    const auto& scene = scenes[index];
    s.hallEnabled = true;
    s.hallDecaySec = scene.decay;
    s.hallMix = scene.mix;
    s.hallPreDelayMs = scene.pre;
    s.hallHighCutHz = scene.damping;
    s.hallDiffusion = scene.diffusion;
    s.hallLowCutHz = scene.low;
    s.hallDucking = scene.duck;
    s.crazyGrains = scene.mode >= 0;
    s.grainMode = s.crazyGrains ? scene.mode : 0;
    s.grainTimeMs = scene.time;
    s.grainRepeat = scene.repeat;
    s.grainMix = scene.grains;
    s.grainSpace = scene.space;
    s.grainActivity = scene.activity;
    s.grainOctaves = scene.octaves;
    s.grainDucking = scene.grainDuck;
}
} // namespace vm
