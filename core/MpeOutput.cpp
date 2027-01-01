#include "MpeOutput.h"
#include "OutputStage.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace
{
    void send (MidiEventList& out, int offset, int status, int ch, int a, int b, bool harmony = false, bool particle = false)
    {
        MidiEvent e;
        e.sampleOffset = offset;
        e.size = status == 0xd0 ? 2 : 3;
        e.bytes[0] = (uint8_t) (status | ch);
        e.bytes[1] = (uint8_t) a;
        e.bytes[2] = (uint8_t) b;
        e.harmony = harmony;
        e.particle = particle;
        out.push_back (e);
    }

    void rpn (MidiEventList& out, int ch, int parameter, int value)
    {
        send (out, 0, 0xb0, ch, 101, 0);
        send (out, 0, 0xb0, ch, 100, parameter);
        send (out, 0, 0xb0, ch, 6, value);
        if (parameter == 0)
            send (out, 0, 0xb0, ch, 38, 0); // whole semitones, no cents
        send (out, 0, 0xb0, ch, 101, 127);
        send (out, 0, 0xb0, ch, 100, 127);
    }
}

void MpeOutput::prepare (double sampleRate)
{
    rate = sampleRate;
    fft.prepare (kSize);
    for (int i = 0; i < kSize; ++i)
        window[i] = (float) (0.5 - 0.5 * std::cos (6.283185307179586 * i / kSize));
    reset();
}

void MpeOutput::reset() noexcept
{
    for (auto& m : member)
        m = Member();
    for (auto& c : logical)
        c = Controls();
    serial = 0;
    next = 1;
    interval = filled = 0;
    brightness = 64;
    yEnabled = false;
}

void MpeOutput::start (MidiEventList& out)
{
    reset();
    rpn (out, 0, 6, 15);
    for (int ch = 1; ch <= 15; ++ch)
        rpn (out, ch, 0, 48);
}

void MpeOutput::stop (MidiEventList& out)
{
    for (int ch = 1; ch <= 15; ++ch)
    {
        auto& m = member[ch];
        end (ch, 0, out);
        for (size_t k = 0; k < m.controls.effects.size(); ++k)
            if (m.controls.effects[k])
                send (out, 0, 0xb0, ch, fx::cc[k], 0, m.lastOwner == 0);
        if (m.controls.bend != 8192)
            send (out, 0, 0xe0, ch, 0, 64);
        if (m.pressure > 0)
            send (out, 0, 0xd0, ch, 0, 0);
        if (m.timbre >= 0 && m.timbre != 64)
            send (out, 0, 0xb0, ch, 74, 64);
        for (int k = 0; k < 3; ++k)
            control (ch, k, Controls().dynamics[k], 0, out);
    }
    rpn (out, 0, 6, 0);
    reset();
}

void MpeOutput::end (int ch, int offset, MidiEventList& out)
{
    auto& m = member[ch];
    if (m.note >= 0)
        send (out, offset, 0x80, ch, m.note, 0, m.source == 0, m.particle);
    m.source = m.note = -1;
}

int MpeOutput::allocate (int offset, MidiEventList& out, bool particle)
{
    int oldest = next;
    for (int attempt = 0; attempt < 15; ++attempt)
    {
        const int ch = next;
        next = next % 15 + 1;
        const auto& m = member[ch];
        if (m.note < 0)
            return ch;
        const auto& candidate = member[oldest];
        if ((m.particle && ! candidate.particle) || (m.particle == candidate.particle && m.age < candidate.age))
            oldest = ch;
    }
    // A particle never steals a real voice. Prioritise the oldest particle.
    if (particle && ! member[oldest].particle)
        return -1;
    // Its subsequent logical off no longer owns this member.
    end (oldest, offset, out);
    next = oldest % 15 + 1;
    return oldest;
}

void MpeOutput::control (int ch, int k, int value, int offset, MidiEventList& out)
{
    auto& m = member[ch];
    if (m.controls.dynamics[k] != value)
    {
        send (out, offset, 0xb0, ch, kCC[k], value, m.source == 0);
        m.controls.dynamics[k] = value;
    }
}

bool MpeOutput::measure (const float* samples, int count, bool timbre) noexcept
{
    // One expression update per 512 internal samples (about 11 ms). No FFT
    // when Y is disabled. Start a fresh Hann window when switching it on.
    if (yEnabled != timbre)
    {
        yEnabled = timbre;
        interval = filled = 0;
        brightness = 64;
    }
    bool refresh = false;
    if (timbre)
        for (int i = 0; i < count; ++i)
        {
            real[filled] = samples[i] * window[filled];
            imag[filled] = 0;
            if (++filled != kSize)
                continue;
            filled = 0;
            fft.transform (real, imag);
            double weight = 0.0, sum = 0.0;
            for (int bin = 1; bin < kSize / 2; ++bin)
            {
                const double magnitude = std::sqrt (real[bin] * real[bin] + imag[bin] * imag[bin]);
                sum += magnitude * bin;
                weight += magnitude;
            }
            if (weight > 1.0e-5)
                brightness = (int) std::lround (127.0 * std::clamp (sum * rate / (weight * kSize * 5000.0), 0.0, 1.0));
            refresh = true;
        }

    interval += count;
    if (interval >= kSize)
    {
        interval %= kSize;
        refresh = true;
    }
    return refresh;
}

void MpeOutput::express (int ch, int pressure, int offset, MidiEventList& out)
{
    auto& m = member[ch];
    if (m.pressure != pressure)
    {
        send (out, offset, 0xd0, ch, pressure, 0, m.source == 0);
        m.pressure = pressure;
    }
    if (yEnabled && m.timbre != brightness)
    {
        send (out, offset, 0xb0, ch, 74, brightness, m.source == 0);
        m.timbre = brightness;
    }
}

void MpeOutput::hop (const MidiEventList& events, const Settings& s, const OutputStage& stage,
                     const float* samples, int count, float levelDb, int offset, MidiEventList& out)
{
    if (! s.enabled && events.empty())
        return;
    // Z follows RMS even with fixed velocity or a disabled dynamics controller.
    const int pressure = (int) std::lround (127.0f * std::clamp ((levelDb + 54.0f) / 42.0f, 0.0f, 1.0f));
    if (yEnabled && ! s.mpeTimbre)
        for (int ch = 1; ch <= 15; ++ch)
            if (member[ch].timbre >= 0)
            {
                send (out, 0, 0xb0, ch, 74, 64, member[ch].source == 0);
                member[ch].timbre = -1;
            }
    const bool refresh = measure (samples, count, s.mpeTimbre);
    // R4: when the logical harmony bus may include a unison the stage
    // cannot attenuate that entire bus. Apply the offset per companion.
    const int root = stage.harmonyFrozen() ? stage.frozenHarmonyRoot() : stage.harmonyRoot();
    const auto dynamics = [&] (const Member& m, int k)
    {
        const auto& c = logical[m.source];
        const int value = c.dynamics[k];
        if (m.source == 0 && ! m.root && c.received[k] && s.rootInHarmony)
            return (int) std::lround ((float) value * (1.0f + std::clamp (s.harmonyOffset, -0.5f, 0.0f)));
        return value;
    };
    const auto force = [&] (const Member& m)
    {
        if (m.source == 0 && ! m.root)
            return (int) std::lround ((float) pressure * (1.0f + std::clamp (s.harmonyOffset, -0.5f, 0.0f)));
        return pressure;
    };
    for (const MidiEvent& e : events)
    {
        const int source = e.bytes[0] & 15, type = e.bytes[0] & 0xf0;
        const int a = e.bytes[1], b = e.bytes[2], at = e.sampleOffset;
        auto& c = logical[source];
        if (type == 0x80 || type == 0x90)
        {
            for (int ch = 1; ch <= 15; ++ch)
                if (member[ch].source == source && member[ch].note == a && member[ch].particle == e.particle)
                    end (ch, at, out);
            if (type != 0x90 || b == 0)
                continue;

            const int ch = allocate (at, out, e.particle);
            if (ch < 0)
                continue;
            auto& m = member[ch];
            m.lastOwner = m.source = source;
            m.note = a;
            m.particle = e.particle;
            m.root = source == 0 && a == root;
            m.age = ++serial;
            m.pressure = m.timbre = -1;
            m.controls.bend = c.bend;
            send (out, at, 0xe0, ch, c.bend & 127, c.bend >> 7, source == 0);
            for (int k = 0; k < 3; ++k)
                control (ch, k, dynamics (m, k), at, out);
            for (size_t k = 0; k < c.effects.size(); ++k)
                if (m.controls.effects[k] != c.effects[k])
                {
                    send (out, at, 0xb0, ch, fx::cc[k], c.effects[k], source == 0);
                    m.controls.effects[k] = c.effects[k];
                }
            send (out, at, 0x90, ch, a, b, source == 0, e.particle);
            // A repeat may start in silence. Its own envelope supplies Z.
            express (ch, m.particle ? b : force (m), at, out);
        }
        else if (type == 0xe0 && source != 0)
        {
            c.bend = a | (b << 7);
            for (int ch = 1; ch <= 15; ++ch)
                if (member[ch].source == source)
                {
                    send (out, at, type, ch, a, b);
                    member[ch].controls.bend = c.bend;
                }
        }
        else if (type == 0xb0)
        {
            if (const int effect = fx::ccIndex (a); effect >= 0)
            {
                c.effects[(size_t) effect] = (uint8_t) b;
                for (int ch = 1; ch <= 15; ++ch)
                {
                    auto& m = member[ch];
                    if ((m.source == source || (b == 0 && m.lastOwner == source))
                        && m.controls.effects[(size_t) effect] != b)
                    {
                        send (out, at, 0xb0, ch, a, b, source == 0);
                        m.controls.effects[(size_t) effect] = (uint8_t) b;
                    }
                }
            }
            else if (a == 120 || a == 123)
            {
                for (int ch = 1; ch <= 15; ++ch)
                    if (member[ch].source == source)
                        end (ch, at, out);
                out.push_back (e);
            }
            else
                for (int k = 0; k < 3; ++k)
                    if (a == kCC[k])
                    {
                        c.dynamics[k] = b;
                        c.received[k] = true;
                        for (int ch = 1; ch <= 15; ++ch)
                            if (member[ch].source == source)
                                control (ch, k, dynamics (member[ch], k), at, out);
                    }
            // R6's logical zone announcement is superseded by start().
        }
    }

    // Held voices keep their expression. CC values are recalculated on
    // offset changes even while the bow controller itself is stationary.
    for (int ch = 1; ch <= 15; ++ch)
    {
        auto& m = member[ch];
        if (m.note < 0 || m.particle)
            continue;
        const bool harmony = m.source == 0;
        if (harmony)
        {
            m.root = m.note == root;
            for (int k = 0; k < 3; ++k)
                control (ch, k, dynamics (m, k), offset, out);
        }
        if (refresh && (harmony ? ! stage.harmonyFrozen() : stage.frozenNote() < 0 && ! stage.isHeld()))
            express (ch, force (m), offset, out);
    }
}
} // namespace vm
