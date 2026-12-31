// Shared by the ordinary and double-string shifters before the stereo
// limiter. The solo input is a send only, never a second direct monitor.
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
    bool configure (const Settings&) noexcept;
    /** Stereo harmony bus in/out. The live unison already present in the
        harmony is subtracted from the send when the solo is selected too. */
    void process (double& left, double& right, float solo = 0, float rootL = 0, float rootR = 0) noexcept;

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

    // A widening, moving diffuser on the particles only. It feeds both
    // the direct grain return and the same room as the ungranulated voices.
    struct Veil
    {
        Line scatter[2][6], drift[2];
        float low[2][2] {}, cutoff = 0;
        double phase = 0, step = 0;
        void reset() noexcept;
        void render (float& left, float& right, float softness, float depth, float fs) noexcept;
    } veil;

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
        float activity = 0, repeat = 0, envelope = 0, follower = 0, softness = 0;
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
    float returnLevel = 0, bowLevel = 0, grainDuck = 0, duckTarget = 0;
    float soloSend = 0, soloTarget = 0, harmonySend = 0, harmonyTarget = 0;
    bool first = true;
};

} // namespace vm
