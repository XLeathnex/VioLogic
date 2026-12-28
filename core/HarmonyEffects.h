// 2.6: the wet bus, before the stereo limiter. Dry audio never enters this
// processor. The ordinary and double-string shifters use the same DSP.
#pragma once

#include "Types.h"

#include <array>
#include <vector>

namespace vm
{

class HarmonyEffects
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Once per block. False means bypass, including a completed fade-out. */
    bool configure (const Settings&, bool playing, bool chordChange = false) noexcept;
    void process (double& left, double& right) noexcept;

private:
    // A logical reset invalidates all history without clearing a large buffer
    // in the callback. After prepare no vector changes its size.
    struct Line
    {
        std::vector<float> data;
        int pos = 0, filled = 0;
        void init (int samples);
        void reset() noexcept { pos = filled = 0; }
        void write (float x) noexcept;
        float read (int back) const noexcept;
        float readLinear (double back) const noexcept;
        float oldest() const noexcept { return filled == (int) data.size() ? data[(size_t) pos] : 0.0f; }
    };

    // Four stereo all-passes diffuse the attacks before an eight-channel
    // feedback delay network. The feedback matrix is an orthogonal reflection.
    struct Room
    {
        Line pre[2], scatter[2][4], tank[8];
        float low[2] {}, high[8] {}, feedback[8] {};
        double phase[8] {}, phaseStep[8] {};
        float modulation = 0;
        float removeBass = 0, damping = 0, diffusion = 0, inputGain = 0;
        float preSamples = 0, targetPre = 0, duck = 0, envelope = 0;
        bool active = false;
        void reset() noexcept;
        void configure (const Settings&, float fs) noexcept;
        void render (float inputL, float inputR, float& l, float& r, float smooth) noexcept;
    } room;

    struct Particle
    {
        double delay = 0, step = 0;
        float l = 1, r = 1;
        int length = 0, age = 0, edge = 0;
    };
    struct Cloud
    {
        Line history[2], filtered[2];
        float antialias[2][2] {};
        std::array<float, 1025> hann {};
        std::array<Particle, 24> particles {};
        int count = 0, countdown = 0, mode = 0, time = 0;
        int loopTakes = 0, loopAge = 0;
        float activity = 0, repeat = 0, envelope = 0, follower = 0;
        double phase = 0, phaseStep = 0;
        bool octaves = false, active = false;
        uint32_t seed = 0;
        void reset() noexcept;
        float random() noexcept;
        void trigger() noexcept;
        void render (float inL, float inR, float& l, float& r) noexcept;
    } cloud;

    float fs = 48000, ramp = 0, smooth = 0;
    float mix = 0, space = 0, grains = 0, mixTarget = 0, spaceTarget = 0, grainsTarget = 0;
    float transition = 0, transitionStep = 0;
    float returnLevel = 1;
    bool first = true, wasPlaying = false, overlap = false, release = false;
};

} // namespace vm
