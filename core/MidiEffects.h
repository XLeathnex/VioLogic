// Effects run on the MIDI voices which passed the output switches, before
// Lower Zone member assignment. Time is measured in analysis hops.
#pragma once

#include "EffectRack.h"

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
        int left = 0, id = 0;
    };
    struct Lane
    {
        Note last;
        int wait = 0, repeats = 0;
        unsigned index = 0;
    };
    Note sources[32]; // two strings plus their voicings
    Grain grains[8];
    Lane lanes[4][2];
    fx::Levels controls[16] {};
    bool harmony[16] {}, sent[16] {};
    float duck = 0;
    bool started = false, mpe = false;
    int soloCh = 0, harmCh = 0, secondCh = 0;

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
    void setEffects (int ch, const fx::Levels& levels, bool harm, int at, MidiEventList& out)
    {
        harmony[ch] = harm;
        if (controls[ch] == levels) return;
        sent[ch] = false;
        for (size_t j = 0; j < levels.size(); ++j)
        {
            sent[ch] |= levels[j] != 0;
            if (controls[ch][j] == levels[j]) continue;
            controls[ch][j] = levels[j];
            MidiEvent e;
            e.sampleOffset = at;
            e.bytes[0] = (uint8_t) (0xb0 | ch);
            e.bytes[1] = fx::cc[j];
            e.bytes[2] = levels[j];
            e.harmony = harm;
            out.push_back (e);
        }
    }
    static void end (Grain& g, int at, MidiEventList& out)
    {
        if (g.left > 0)
            send (g.note, false, at, out);
        g = {};
    }

    // The octave option keeps each grain in its source pitch class.
    void trigger (int id, bool harm, const FxSlot& t, double hz, int at, MidiEventList& out)
    {
        auto& lane = lanes[id][harm];
        const Note* notes[32];
        int n = 0;
        for (const auto& source : sources)
            if (source.ch >= 0 && source.harmony == harm)
                notes[n++] = &source;
        const float repeat = t.params[2] / 100;
        const float activity = t.params[4] / 100;
        if (n == 0 && lane.repeats <= 0)
        {
            lane = {};
            return;
        }
        if (--lane.wait > 0)
            return;
        const unsigned step = lane.index++;
        const int mode = (int) t.params[0];
        const double time = hz * 0.001 * t.params[1];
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
            lane.last.velocity = (int) std::lround ((float) lane.last.velocity * (0.50f + 0.38f * repeat));
        }

        Note note = lane.last;
        if (note.ch < 0)
            return;
        const float gain = t.mix * (1.0f - 0.75f * (t.params[6] / 100) * duck);
        note.velocity = (int) std::lround (gain * (float) note.velocity);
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
            const int pitch = lane.last.pitch + (t.params[5] < .5f && (mode == 2 || mode == 4) && (step & 1u)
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
                    g.id = id;
                    g.note = note;
                    g.left = std::max (1, (int) std::lround (time * (mode == 1 ? 0.25 : mode == 2 ? 0.48 : 0.75)));
                    send (note, true, at, out);
                    return;
                }
            return;
        }
    }

public:
    // R13: at most 4 old and 4 new CCs on each of 16 channels
    // plus eight particle offs and eight starts. Leave room for a
    // simultaneous mode change and channel resets on panic.
    static constexpr int extraEvents = 192;
    void reset() noexcept { *this = MidiEffects(); }
    void stop (int at, MidiEventList& out)
    {
        for (auto& g : grains)
            end (g, at, out);
        for (int ch = 0; ch < 16; ++ch)
            if (sent[ch]) setEffects (ch, {}, harmony[ch], at, out);
        reset();
    }

    void hop (const MidiEventList& input, const Settings& s, double hz, bool bowed, int at, MidiEventList& out)
    {
        // The output switches can insert note-offs at block start before
        // the first analysis hop. Place route resets before those events.
        const int before = input.empty() ? at : input.front().sampleOffset;
        const bool output[] = { s.enabled && s.midiMain, s.enabled && s.midiHarmony && s.triad };
        const bool shared = ! s.mpe && output[0] && output[1]
                          && (s.midiChannel == s.triadChannel || (s.doubleString && s.doubleChannel == s.triadChannel));
        fx::Levels levels[2] {};
        FxSlot clouds[4];
        bool play[4][2] {};
        if (s.rackEnabled || ((s.fxMidiSolo || s.fxMidiHarmony) && (s.hallEnabled || s.crazyGrains)))
        {
            for (int i = 0; i < 4; ++i)
            {
                const auto t = fx::slot (s, i);
                if (! t.enabled || t.mix <= 0 || (! t.ms && ! t.mh)) continue;
                if (t.type == FxType::Grains)
                {
                    const int id = t.id < 4 ? t.id : i;
                    clouds[id] = t;
                    play[id][0] = output[0] && t.ms;
                    play[id][1] = output[1] && t.mh;
                }
                else
                {
                    const auto id = (size_t) t.type;
                    const auto level = (uint8_t) std::lround (127 * t.mix);
                    if (output[0] && t.ms) levels[0][id] = std::max (level, levels[0][id]);
                    if (output[1] && t.mh) levels[1][id] = std::max (level, levels[1][id]);
                }
            }
            // A single channel can never carry two independent depths.
            if (shared)
                for (size_t j = 0; j < levels[0].size(); ++j)
                    if (levels[0][j] != levels[1][j])
                        levels[0][j] = levels[1][j] = 0;
        }
        if (started && (! s.enabled || s.mpe != mpe || soloCh != s.midiChannel
                        || harmCh != s.triadChannel || secondCh != s.doubleChannel))
            stop (before, out);
        started = s.enabled;
        mpe = s.mpe;
        soloCh = s.midiChannel;
        harmCh = s.triadChannel;
        secondCh = s.doubleChannel;

        for (int id = 0; id < 4; ++id)
            for (int k = 0; k < 2; ++k)
                if (! play[id][k]) lanes[id][k] = {};
        for (auto& g : grains)
            if (g.left > 0 && (! play[g.id][g.note.harmony] || g.left == 1))
                end (g, before, out);
            else if (g.left > 0)
                --g.left;
        // Never start sending a new macro on an idle channel. A previously
        // sent controller is reset when its slot or output is switched off.
        for (int ch = 0; ch < 16; ++ch)
            if (sent[ch])
            {
                auto keep = controls[ch];
                for (size_t j = 0; j < keep.size(); ++j)
                    if (! levels[harmony[ch]][j]) keep[j] = 0;
                setEffects (ch, keep, harmony[ch], before, out);
            }
        if (levels[0] != fx::Levels{} || levels[1] != fx::Levels{})
            for (const auto& source : sources)
                if (source.ch >= 0)
                    setEffects (source.ch, levels[source.harmony], source.harmony, before, out);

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
                    setEffects (ch, levels[harm], harm, e.sampleOffset, out);
                    for (auto& source : sources)
                        if (source.ch < 0)
                        {
                            source = { ch, pitch, e.bytes[2], harm };
                            break;
                        }
                }
                if (all)
                    for (auto& pair : lanes)
                        for (auto& lane : pair)
                            if (lane.last.ch == ch)
                                lane = {};
            }
            out.push_back (e);
        }
        duck += ((bowed ? 1.0f : 0.0f) - duck) * (float) std::min (1.0, 1.0 / (hz * (bowed ? 0.025 : 0.18)));
        for (int id = 0; id < 4; ++id)
            for (int k = 0; k < 2; ++k)
                if (play[id][k])
                    trigger (id, k != 0, clouds[id], hz, at, out);
    }
};
} // namespace vm
