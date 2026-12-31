// Effects run on the MIDI voices which passed the output switches, before
// Lower Zone member assignment. Time is measured in analysis hops.
#pragma once

#include "Types.h"

#include <algorithm>
#include <cmath>

namespace vm
{
class MidiEffects
{
    struct Note
    {
        int ch = -1, pitch = -1, velocity = 0;
        bool harmony = false;
    };
    struct Grain
    {
        Note note;
        int left = 0;
    };
    struct Lane
    {
        Note last;
        int wait = 0, repeats = 0;
        unsigned index = 0;
    };
    Note sources[32]; // two strings plus their voicings
    Grain grains[8];
    Lane lanes[2];
    int hall[16] = {};
    bool harmony[16] = {};
    float duck = 0;
    bool started = false, mpe = false;
    int soloCh = 0, harmCh = 0, secondCh = 0;

    static float unit (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }
    static void send (const Note& note, bool on, int at, MidiEventList& out)
    {
        MidiEvent e;
        e.sampleOffset = at;
        e.bytes[0] = (uint8_t) ((on ? 0x90 : 0x80) | note.ch);
        e.bytes[1] = (uint8_t) note.pitch;
        e.bytes[2] = (uint8_t) (on ? note.velocity : 0);
        e.harmony = note.harmony;
        e.particle = true;
        out.push_back (e);
    }
    void setHall (int ch, int value, bool harm, int at, MidiEventList& out)
    {
        harmony[ch] = harm;
        if (hall[ch] == value)
            return;
        hall[ch] = value;
        MidiEvent e;
        e.sampleOffset = at;
        e.bytes[0] = (uint8_t) (0xb0 | ch);
        e.bytes[1] = 91;
        e.bytes[2] = (uint8_t) value;
        e.harmony = harm;
        out.push_back (e);
    }
    static void end (Grain& g, int at, MidiEventList& out)
    {
        if (g.left > 0)
            send (g.note, false, at, out);
        g = {};
    }

    // The octave option keeps each grain in its source pitch class.
    void trigger (Lane& lane, bool harm, const Settings& s, double hz, int at, MidiEventList& out)
    {
        const Note* notes[32];
        int n = 0;
        for (const auto& source : sources)
            if (source.ch >= 0 && source.harmony == harm)
                notes[n++] = &source;
        const float repeat = unit (s.grainRepeat);
        const float activity = unit (s.grainActivity);
        if (n == 0 && lane.repeats <= 0)
        {
            lane = {};
            return;
        }
        if (--lane.wait > 0)
            return;
        const unsigned step = lane.index++;
        const int mode = std::clamp (s.grainMode, 0, 4);
        const double time = hz * 0.001 * std::clamp (s.grainTimeMs, 15.0f, 500.0f);
        const double rhythm = mode == 1 ? 0.75 : mode == 2 ? 0.5 : mode == 3 && step % 2 ? 1.5 : 1.0;
        lane.wait = std::max (1, (int) std::lround (std::max (hz * 0.025, time * rhythm * (1.3 - activity))));
        if (n > 0)
        {
            const int pos = (int) (step % (unsigned) n);
            lane.last = *notes[mode == 4 ? n - 1 - pos : pos];
            lane.repeats = (int) std::lround (repeat * 6.0f);
        }
        else
        {
            --lane.repeats;
            lane.last.velocity = (int) std::lround (lane.last.velocity * (0.50f + 0.38f * repeat));
        }

        Note note = lane.last;
        if (note.ch < 0)
            return;
        const float gain = unit (s.grainMix) * (1.0f - 0.75f * unit (s.grainDucking) * duck);
        note.velocity = (int) std::lround (gain * note.velocity);
        if (note.velocity < 1)
            return;
        // Never stack two note-ons on the same MIDI channel and key. The
        // live voice always wins, including against a still-playing grain.
        static constexpr int up[]   = { 12, 24, -12, -24 };
        static constexpr int down[] = { -12, -24, 12, 24 };
        const int* offsets = mode == 4 ? down : up;
        const unsigned start = mode == 0 ? 0 : (step * (mode == 2 ? 3 : 1)) % 4;
        for (unsigned i = 0; i < 4; ++i)
        {
            const int shift = offsets[(start + i) % 4];
            // With octave lock off, granular and mirror modes also allow
            // perfect fifths on alternating grains.
            const int pitch = lane.last.pitch + (! s.grainOctaves && (mode == 2 || mode == 4) && (step & 1u)
                            ? (shift > 0 ? shift - 5 : shift + 5) : shift);
            if (pitch < 0 || pitch > 127)
                continue;
            bool busy = false;
            for (const auto& source : sources)
                busy |= source.ch == note.ch && source.pitch == pitch;
            for (const auto& g : grains)
                busy |= g.left > 0 && g.note.ch == note.ch && g.note.pitch == pitch;
            if (busy)
                continue;
            note.pitch = pitch;
            for (auto& g : grains)
                if (g.left == 0)
                {
                    g.note = note;
                    g.left = std::max (1, (int) std::lround (time * (mode == 1 ? 0.25 : mode == 2 ? 0.48 : 0.75)));
                    send (note, true, at, out);
                    return;
                }
            return;
        }
    }

public:
    // At most eight offs, two starts, and sixteen CCs per hop, plus channel
    // resets on route changes. Repeated starts on a channel share its CC91.
    static constexpr int extraEvents = 64;
    void reset() noexcept { *this = MidiEffects(); }
    void stop (int at, MidiEventList& out)
    {
        for (auto& g : grains)
            end (g, at, out);
        for (int ch = 0; ch < 16; ++ch)
            setHall (ch, 0, harmony[ch], at, out);
        reset();
    }

    void hop (const MidiEventList& input, const Settings& s, double hz, bool bowed, int at, MidiEventList& out)
    {
        // The output switches can insert note-offs at block start before
        // the first analysis hop. Place route resets before those events.
        const int before = input.empty() ? at : input.front().sampleOffset;
        const bool route[] = { s.enabled && s.midiMain && s.fxMidiSolo,
                               s.enabled && s.midiHarmony && s.triad && s.fxMidiHarmony };
        const bool play[] = { route[0] && s.crazyGrains && s.grainMix > 0,
                              route[1] && s.crazyGrains && s.grainMix > 0 };
        const bool shared = ! s.mpe && s.triad && s.midiMain && s.midiHarmony
                          && (s.midiChannel == s.triadChannel || (s.doubleString && s.doubleChannel == s.triadChannel));
        const int sendLevel = s.hallEnabled && (! shared || route[0] == route[1])
                            ? (int) std::lround (127 * unit (s.hallMix)) : 0;
        if (started && (! s.enabled || s.mpe != mpe || soloCh != s.midiChannel
                        || harmCh != s.triadChannel || secondCh != s.doubleChannel))
            stop (before, out);
        started = s.enabled;
        mpe = s.mpe;
        soloCh = s.midiChannel;
        harmCh = s.triadChannel;
        secondCh = s.doubleChannel;

        for (int k = 0; k < 2; ++k)
            if (! play[k])
                lanes[k] = {};
        for (auto& g : grains)
            if (g.left > 0 && (! play[g.note.harmony] || g.left == 1))
                end (g, before, out);
            else if (g.left > 0)
                --g.left;
        for (int ch = 0; ch < 16; ++ch)
            if (hall[ch] != 0)
                setHall (ch, route[harmony[ch]] ? sendLevel : 0, harmony[ch], before, out);
        if (sendLevel)
            for (const auto& source : sources)
                if (source.ch >= 0 && route[source.harmony])
                    setHall (source.ch, sendLevel, source.harmony, before, out);

        for (const auto& e : input)
        {
            const int ch = e.bytes[0] & 15, type = e.bytes[0] >> 4, pitch = e.bytes[1];
            const bool all = type == 11 && (pitch == 120 || pitch == 123);
            if (type == 8 || type == 9 || all)
            {
                const bool on = type == 9 && e.bytes[2] > 0;
                for (auto& source : sources)
                    if (source.ch == ch && (all || source.pitch == pitch))
                        source = {};
                if (on || all)
                    for (auto& g : grains)
                        if (g.left > 0 && g.note.ch == ch && (all || g.note.pitch == pitch))
                            end (g, e.sampleOffset, out);
                if (on)
                {
                    const bool harm = e.harmony;
                    setHall (ch, route[harm] ? sendLevel : 0, harm, e.sampleOffset, out);
                    for (auto& source : sources)
                        if (source.ch < 0)
                        {
                            source = { ch, pitch, e.bytes[2], harm };
                            break;
                        }
                }
                if (all)
                    for (auto& lane : lanes)
                        if (lane.last.ch == ch)
                            lane = {};
            }
            out.push_back (e);
        }
        duck += ((bowed ? 1.0f : 0.0f) - duck) * (float) std::min (1.0, 1.0 / (hz * (bowed ? 0.025 : 0.18)));
        for (int k = 0; k < 2; ++k)
            if (play[k])
                trigger (lanes[k], k != 0, s, hz, at, out);
    }
};
} // namespace vm
