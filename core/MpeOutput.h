// ViolinMIDI core - MPE Lower Zone, after the output switches.
// R12: logical channel 0 carries the chord, 1..15 carry the melody and its
// particles (OutputStage R6). Every audible note, including each chord tone, owns
// a physical member until its matching off. A member can change roles, so the
// local harmony tag follows the event instead of relying on a channel number.
#pragma once

#include "Fft.h"
#include "EffectRack.h"

namespace vm
{
class OutputStage;

class MpeOutput
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void start (MidiEventList& out);
    void stop (MidiEventList& out);
    void hop (const MidiEventList& events, const Settings& settings, const OutputStage& stage,
              const float* samples, int count, float levelDb, int offset, MidiEventList& out);

    // One controller may fan out to all fifteen members. A hop may also see
    // an expression update, zone setup/teardown and neutralisation of members.
    static constexpr int maxEventsFor (int n) noexcept { return 18 * n + 384; }

private:
    struct Controls
    {
        int bend = 8192;
        fx::Levels effects {};
        int dynamics[3] = { 0, 127, 127 };
        bool received[3] = {};
    };
    struct Member
    {
        int source = -1, note = -1, lastOwner = -1;
        int pressure = -1, timbre = -1;
        bool particle = false, root = false;
        uint64_t age = 0;
        Controls controls;
    };

    static constexpr int kSize = 512;
    static constexpr int kCC[3] = { 1, 2, 11 };
    Controls logical[16];
    Member member[16]; // index 0 is the manager
    uint64_t serial = 0;
    int next = 1;

    Fft fft;
    float window[kSize] = {}, real[kSize] = {}, imag[kSize] = {};
    double rate = 48000.0;
    int filled = 0, interval = 0, brightness = 64;
    bool yEnabled = false;
    bool measure (const float* samples, int count, bool timbre) noexcept;

    int allocate (int offset, MidiEventList& out, bool particle);
    void end (int ch, int offset, MidiEventList& out);
    void control (int ch, int k, int value, int offset, MidiEventList& out);
    void express (int ch, int pressure, int offset, MidiEventList& out);
};
} // namespace vm
