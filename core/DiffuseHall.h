// ViolinMIDI core - stereo diffuse hall, independent of the dry/voice path.
#pragma once

#include <memory>

namespace vm
{

class DiffuseHall
{
public:
    struct Parameters
    {
        float decaySeconds = 2.4f;   ///< nominal unfiltered RT60, 0.5..8 s
        float preDelayMs = 12.0f;    ///< additional wet-only delay, 0..100 ms
        float diffusion = 0.8f;     ///< 0..1, always diffuse even at the low end
        float lowCutHz = 110.0f;     ///< send high-pass, 20..500 Hz
        float dampingHz = 9500.0f;   ///< feedback low-pass, 1000..18000 Hz
        float highCutHz = 12000.0f;  ///< wet return low-pass, 1000..18000 Hz
    };

    DiffuseHall() noexcept;
    ~DiffuseHall();

    /** Allocates and clears buffers off the audio thread. Supports 8..192 kHz;
        non-finite/out-of-range rates use 48 kHz. Keeps the current parameters. */
    void prepare (double sampleRate);

    /** Clears all audio, and snaps controls to their latest targets.
        Allocation-free, but clears all delay memory: use at stream boundaries. */
    void reset() noexcept;

    /** Audio-thread safe, on the same thread as process(). May also be called
        before prepare(). Non-finite fields use defaults; finite fields clamp.
        Changes smooth once processing runs; reset() applies them immediately. */
    void setParameters (const Parameters&) noexcept;

    /** Replaces wetLeft/wetRight with the stereo hall return. Either input may
        be null (silence); passing the respective output as its own input is OK.
        The two valid output buffers must be distinct. Before prepare(), writes
        silence. No allocation, locks, I/O, or transcendental math in the loop.

        Feed continuous audio/zeros to keep the hall ringing across notes and
        blocks. Caller owns dry gain, wet gain, bypass and final peak limiting;
        wet output is not clipped to full scale. Non-finite samples become
        zero and finite outliers are bounded at +/-4 on the send. */
    void process (const float* inputLeft, const float* inputRight,
                  float* wetLeft, float* wetRight, int numSamples) noexcept;

private:
    struct Impl;
    Parameters parameters;
    std::unique_ptr<Impl> impl;
};

} // namespace vm
