// ViolinMIDI core - 2.3: the diagnosis recording ("Diagnose-Aufnahme"). Header only, plain C++.
//
// The last 10 minutes of the raw input, the audio harmonizer's output, one row per analysis hop
// (the engine's meter), the MIDI that was sent and the settings version in force, all on ONE
// timecode: input samples since the recording began (at the device rate). A sample of input.wav,
// a hop row and a MIDI event with the same sample number happened at the same moment.
//
// One writer (the audio thread) fills preallocated rings: no allocation, lock or wait. A reader
// (the export thread) copies a snapshot while the writer goes on. Every ring has a few seconds of
// room beyond the 10 minutes (kGuardSec), so the window being copied is not overwritten meanwhile;
// after the copy the reader checks the write counters again and trims anything that might have
// been (only possible if copying took longer than the guard).
//
// Memory (allocate()): input 24-bit, harmony 16-bit, 72 + 4 bytes per hop (about 750 hops/s), 16 bytes
// per event (2^19 events). For 605 s: 44.1 kHz 176 MB, 48 kHz 188 MB, 96 kHz 333 MB (bytesFor()).
#pragma once

#include "Engine.h"
#include "Scale.h"
#include "SettingsText.h"
#include "Types.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace vm
{
namespace diag
{

constexpr double kWindowSec = 600.0;   ///< what an export holds at most (10 minutes)
constexpr double kGuardSec = 5.0;      ///< room beyond it in every ring (the reader's head start)

//==============================================================================
/** A 24-bit little-endian PCM sample, exactly as in a WAV file. */
struct Pcm24
{
    uint8_t b[3] = { 0, 0, 0 };
};

/** Full scale is 8388608 (as the WAV readers of the tools decode it): a recording that was
    24-bit or 16-bit comes back bit for bit. Clipped at +-1, NaN gives 0. */
inline Pcm24 toPcm24 (float x) noexcept
{
    int32_t v = 0;
    if (x >= 1.0f)        v = 8388607;
    else if (x <= -1.0f)  v = -8388608;
    else if (! std::isnan (x)) v = (int32_t) std::lrint ((double) x * 8388608.0);
    v = std::min (v, 8388607);
    Pcm24 p;
    p.b[0] = (uint8_t) (v & 0xFF);
    p.b[1] = (uint8_t) ((v >> 8) & 0xFF);
    p.b[2] = (uint8_t) ((v >> 16) & 0xFF);
    return p;
}

inline float fromPcm24 (Pcm24 p) noexcept
{
    int32_t v = (int32_t) ((uint32_t) p.b[0] | ((uint32_t) p.b[1] << 8) | ((uint32_t) p.b[2] << 16));
    if (v & 0x800000)
        v |= ~0xFFFFFF;
    return (float) ((double) v / 8388608.0);
}

/** 16-bit, full scale 32768, clipped. */
inline int16_t toPcm16 (float x) noexcept
{
    if (x >= 1.0f)   return 32767;
    if (x <= -1.0f)  return -32768;
    if (std::isnan (x))  return 0;
    return (int16_t) std::max (-32768L, std::min (32767L, std::lrint ((double) x * 32768.0)));
}

//==============================================================================
/** One analysis hop: the engine's meter after it (Engine::HopTap). 72 bytes. */
struct HopRow
{
    int64_t  sample = 0;           ///< the input sample the hop ended on (the timecode)
    float    pitch = 0.0f;         ///< detected pitch, fractional MIDI note (0 = none)
    float    clarity = 0.0f;
    float    levelDb = -120.0f;
    float    outputPitch = 0.0f;   ///< the pitch the instrument is asked to play
    uint32_t settings = 0;         ///< the settings version in force (SettingsLog)
    int16_t  pitch2 = 0;           ///< second note's pitch in 1/100 semitone, 0 = none
    int16_t  audioVoice[scale::kMaxVoices] = {};   ///< the audio harmonizer's voices, 1/100 semitone
    int8_t   triad[scale::kMaxVoices] = {};        ///< the MIDI harmony notes
    int8_t   note = -1, note2 = -1, frozenNote = -1, chordRoot = -1;
    uint8_t  triadCount = 0, audioVoiceCount = 0, silentWhy = 0;
    uint8_t  flags = 0;            ///< the bits below
    // 2.4: the open-string suppression (Meter::bleed*), as 1/100 semitone above A4 = 440 Hz's note 69 (bleedHz):
    int16_t  bleedOpen = 0;        ///< DetectedFOpen while OpenStringDecayActive, 0 = not active
    int16_t  bleedSum = 0;         ///< DetectedFSum; negative: CalculatedFTarget (= fsum - fopen) failed the cross-check; 0 = none

    enum Flag : uint8_t
    {
        voiced = 1, active = 2, held = 4, jumpBlocked = 8, glissHeld = 16, midiOut = 32, audioOut = 64, harmonyClip = 128
    };
    bool has (Flag f) const noexcept   { return (flags & f) != 0; }
};
static_assert (sizeof (HopRow) <= 72, "the hop ring's budget");
static_assert (std::is_trivially_copyable_v<HopRow>);

inline int16_t centi (float note) noexcept
{
    return (int16_t) std::max (-32768L, std::min (32767L, std::lrint ((double) note * 100.0)));
}

/** 2.4: a frequency as HopRow stores it (1/100 semitone, A4 = 440 Hz), and back; 0 stays 0. */
inline int16_t centiOfHz (float hz) noexcept
{
    return hz > 1.0f ? centi ((float) (69.0 + 12.0 * std::log2 ((double) hz / 440.0))) : (int16_t) 0;
}
inline double hzOfCenti (int16_t c) noexcept
{
    return c != 0 ? 440.0 * std::pow (2.0, ((double) std::abs ((int) c) / 100.0 - 69.0) / 12.0) : 0.0;
}

inline HopRow makeRow (int64_t sample, const Engine::Meter& m, uint32_t settingsVersion) noexcept
{
    HopRow r;
    r.sample = sample;
    r.pitch = m.pitch;
    r.clarity = m.clarity;
    r.levelDb = m.levelDb;
    r.outputPitch = m.outputPitch;
    r.settings = settingsVersion;
    r.pitch2 = m.note2 >= 0 ? centi (m.pitch2) : 0;
    r.note = (int8_t) std::max (-1, std::min (127, m.note));
    r.note2 = (int8_t) std::max (-1, std::min (127, m.note2));
    r.frozenNote = (int8_t) std::max (-1, std::min (127, m.frozenNote));
    r.chordRoot = (int8_t) std::max (-1, std::min (127, m.chordRoot));
    const int triads = std::max (0, std::min (scale::kMaxVoices, m.triadCount));
    r.triadCount = (uint8_t) triads;
    for (int i = 0; i < triads; ++i)
        r.triad[i] = (int8_t) std::max (-1, std::min (127, m.triad[i]));
    const int voices = std::max (0, std::min (scale::kMaxVoices, m.audioVoiceCount));
    r.audioVoiceCount = (uint8_t) voices;
    for (int i = 0; i < voices; ++i)
        r.audioVoice[i] = centi (m.audioVoice[i]);
    r.silentWhy = (uint8_t) m.silentWhy;
    r.bleedOpen = m.bleedDecay ? centiOfHz (m.bleedOpenHz) : (int16_t) 0;   // 2.4
    r.bleedSum = centiOfHz (m.bleedSumHz);
    if (r.bleedSum != 0 && ! m.bleedTargetOk)
        r.bleedSum = (int16_t) -r.bleedSum;
    r.flags = (uint8_t) ((m.voiced ? HopRow::voiced : 0) | (m.active ? HopRow::active : 0) | (m.held ? HopRow::held : 0)
                       | (m.jumpBlocked ? HopRow::jumpBlocked : 0) | (m.glissHeld ? HopRow::glissHeld : 0)
                       | (m.midiOut ? HopRow::midiOut : 0) | (m.audioOut ? HopRow::audioOut : 0)
                       | (m.harmonyClip ? HopRow::harmonyClip : 0));
    return r;
}

/** Something that happened at one sample: a MIDI message sent, the device (re)started, a dropout. 16 bytes. */
struct Event
{
    enum Kind : uint8_t
    {
        midi = 0,          ///< data: byte 0 | byte 1 << 8 | byte 2 << 16 | size << 24
        deviceStart = 1,   ///< the audio device (re)started here; data: its buffer size
        dropout = 2        ///< data: 1 = a callback came late (input lost before it), 2 = a callback overran its budget
    };

    int64_t  sample = 0;
    uint32_t data = 0;
    uint8_t  kind = midi;
    uint8_t  reserved[3] = { 0, 0, 0 };

    int size() const noexcept           { return (int) (data >> 24); }
    uint8_t byte (int i) const noexcept { return (uint8_t) ((data >> (8 * i)) & 0xFF); }
};
static_assert (sizeof (Event) == 16);

inline Event midiEvent (int64_t sample, const MidiEvent& e) noexcept
{
    Event ev;
    ev.sample = sample;
    ev.kind = Event::midi;
    const int size = std::max (1, std::min (3, (int) e.size));
    ev.data = (uint32_t) e.bytes[0] | ((uint32_t) (size > 1 ? e.bytes[1] : 0) << 8)
            | ((uint32_t) (size > 2 ? e.bytes[2] : 0) << 16) | ((uint32_t) size << 24);
    return ev;
}

//==============================================================================
/** A ring of T on a running index (never wraps: 64 bits), one writer, readers that copy without
    stopping it. Items the writer has written but not published yet (at most `inFlight`) may be
    overwriting the oldest ones, so a reader trusts only indices >= intactFrom(). */
template <typename T>
class Ring
{
    static_assert (std::is_trivially_copyable_v<T>);

public:
    /** Message thread, while no writer runs. Zero-filled, so every page is touched here and not on
        the audio thread. Throws std::bad_alloc. */
    void allocate (size_t capacity, size_t inFlightItems)
    {
        data.reset();
        data.reset (new T[std::max<size_t> (1, capacity)]());
        cap = std::max<size_t> (1, capacity);
        inFlight = inFlightItems;
        count.store (0, std::memory_order_release);
    }

    size_t capacity() const noexcept   { return cap; }
    size_t bytes() const noexcept      { return cap * sizeof (T); }

    // --- the writer: at most `inFlight` items written ahead of what is published
    T& at (int64_t index) noexcept           { return data[(size_t) ((uint64_t) index % cap)]; }
    void publish (int64_t newCount) noexcept { count.store (newCount, std::memory_order_release); }
    int64_t published() const noexcept      { return count.load (std::memory_order_acquire); }

    // --- the reader
    /** The oldest index a copy made before this call can trust. */
    int64_t intactFrom() const noexcept
    {
        std::atomic_thread_fence (std::memory_order_acquire);   // the copied data was read before this
        return std::max<int64_t> (0, count.load (std::memory_order_acquire) + (int64_t) inFlight - (int64_t) cap);
    }
    /** Copies [from, to) into dest (to - from items). */
    void read (int64_t from, int64_t to, T* dest) const noexcept
    {
        for (int64_t i = from; i < to;)
        {
            const size_t start = (size_t) ((uint64_t) i % cap);
            const size_t n = (size_t) std::min<int64_t> (to - i, (int64_t) (cap - start));
            std::memcpy (dest, data.get() + start, n * sizeof (T));
            dest += n;
            i += (int64_t) n;
        }
    }

private:
    std::unique_ptr<T[]> data;
    size_t cap = 1, inFlight = 0;
    std::atomic<int64_t> count { 0 };
};

//==============================================================================
// Sidecar indexed by the same hop as HopRow. The ratio is non-negative,
// leaving its sign bit (including negative zero) for the hold state.
struct PitchControl
{
    float value = 0;
    float ratio() const noexcept { return std::abs (value); }
    bool held() const noexcept { return std::signbit (value); }
};

/** What an export holds: [start, end) on the recording's timecode. */
struct Snapshot
{
    double  sampleRate = 0.0;
    int64_t start = 0, end = 0;
    std::vector<Pcm24>   input;     ///< end - start samples, raw input (first channel, before the gain)
    std::vector<int16_t> harmony;   ///< end - start samples, the engine's output (L + R) / 2, 0 while the harmonizer is off
    std::vector<HopRow>  hops;      ///< sample in [start, end), in order
    std::vector<PitchControl> controls; ///< same indices as hops
    std::vector<Event>   events;    ///< sample in [start, end), in order
    int64_t eventsFrom = 0;         ///< events before this sample were overwritten (the event ring was full)
    bool    trimmed = false;        ///< copying took longer than the guard: the oldest part was dropped

    int64_t length() const noexcept    { return end - start; }
    double  seconds() const noexcept   { return sampleRate > 0.0 ? (double) length() / sampleRate : 0.0; }
};

/** The rings and their writer. Implements the engine's hop tap. */
class Recorder final : public Engine::HopTap
{
public:
    struct Layout
    {
        double sampleRate = 48000.0;
        int    hopSamples = 64;              ///< input samples per analysis hop (Engine::hopSize() * decimation())
        double windowSec = kWindowSec;
        double guardSec = kGuardSec;
        size_t eventCapacity = 1u << 19;     ///< MIDI messages, device starts and dropouts
        int    maxChunk = 8192;              ///< the most input one beginChunk() carries
    };

    static size_t audioCapacity (const Layout& l) noexcept
    {
        return (size_t) std::ceil ((l.windowSec + l.guardSec) * std::max (1000.0, l.sampleRate));
    }
    static size_t hopCapacity (const Layout& l) noexcept
    {
        return (size_t) std::ceil ((double) audioCapacity (l) / (double) std::max (1, l.hopSamples)) + 64;
    }
    /** The memory allocate() takes. */
    static size_t bytesFor (const Layout& l) noexcept
    {
        return audioCapacity (l) * (sizeof (Pcm24) + sizeof (int16_t)) + hopCapacity (l) * (sizeof (HopRow) + sizeof (PitchControl))
             + l.eventCapacity * sizeof (Event);
    }

    /** Message thread, while no writer runs. Throws std::bad_alloc. */
    void allocate (const Layout& l)
    {
        layout = l;
        const size_t audio = audioCapacity (l);
        const size_t chunkHops = (size_t) (l.maxChunk / std::max (1, l.hopSamples)) + 2;
        input.allocate (audio, (size_t) l.maxChunk);
        harmony.allocate (audio, (size_t) l.maxChunk);
        hopRing.allocate (hopCapacity (l), chunkHops);
        controls.allocate (hopCapacity (l), chunkHops);
        events.allocate (l.eventCapacity, std::min<size_t> (1024, l.eventCapacity / 4));
        position = chunkBase = 0;
        hopCount = eventCount = 0;
        version = 0;
        pos.store (0, std::memory_order_release);
    }

    const Layout& config() const noexcept   { return layout; }
    size_t bytes() const noexcept
    {
        return input.bytes() + harmony.bytes() + hopRing.bytes() + controls.bytes() + events.bytes();
    }

    //==========================================================================
    // The writer (the audio thread), per piece of input in this order:
    //   beginChunk(input) - engine.process() with this as its hop tap - sent(events) - endChunk(output)

    /** The settings version the audio thread adopted (stamped on every hop row from now). */
    void setSettingsVersion (uint32_t v) noexcept   { version = v; }

    void beginChunk (const float* samples, int n) noexcept
    {
        chunkBase = position;
        n = std::min (n, layout.maxChunk);
        for (int i = 0; i < n; ++i)
            input.at (position + i) = samples != nullptr ? toPcm24 (samples[i]) : Pcm24();
        chunkLength = n;
    }

    /** Engine::HopTap: `offset` is the input sample of this chunk the hop ended on. */
    void hop (int offset, const Engine::Meter& m) noexcept override
    {
        hopRing.at (hopCount) = makeRow (chunkBase + offset, m, version);
        controls.at (hopCount).value = m.audioHarmJumpHoldActive ? -m.audioHarmTargetRatio : m.audioHarmTargetRatio;
        // A single release publishes both writes, also for the wrap check.
        hopRing.publish (++hopCount);
    }

    /** MIDI sent, positioned by their sampleOffset in the current chunk (before beginChunk: at the
        position the next chunk starts). */
    void sent (const MidiEvent* list, size_t count) noexcept
    {
        const int64_t base = chunkLength > 0 ? chunkBase : position;
        for (size_t i = 0; i < count; ++i)
            events.at (eventCount++) = midiEvent (base + std::max (0, list[i].sampleOffset), list[i]);
        if (count > 0)
            events.publish (eventCount);
    }

    /** Something at the current position, or at `at` (a device start, a dropout). */
    void mark (Event::Kind kind, uint32_t data, int64_t at = -1) noexcept
    {
        Event e;
        e.sample = at >= 0 ? at : (chunkLength > 0 ? chunkBase : position);
        e.kind = kind;
        e.data = data;
        events.at (eventCount++) = e;
        events.publish (eventCount);
    }

    /** The harmonizer's output of this chunk (both or neither; null: silence). The timecode advances. */
    void endChunk (const float* left, const float* right) noexcept
    {
        const int n = chunkLength;
        for (int i = 0; i < n; ++i)
            harmony.at (position + i) = left != nullptr && right != nullptr ? toPcm16 (0.5f * (left[i] + right[i])) : int16_t (0);
        position += n;
        chunkLength = 0;
        input.publish (position);
        harmony.publish (position);
        pos.store (position, std::memory_order_release);
    }

    /** Samples recorded so far (any thread). */
    int64_t recorded() const noexcept   { return pos.load (std::memory_order_acquire); }

    //==========================================================================
    /** The reader (any thread but the writer's): the newest `maxSec` seconds (at most the window).
        It starts right after an analysis hop, so a replay from its first sample (a fresh engine)
        analyses on the same hop grid as the live engine did. */
    Snapshot snapshot (double maxSec = kWindowSec) const
    {
        Snapshot s;
        s.sampleRate = layout.sampleRate;
        const int64_t end = input.published();
        const int64_t window = (int64_t) std::floor (std::min (maxSec, layout.windowSec) * layout.sampleRate);

        // the hop rows first: they decide where the window starts
        const int64_t hopEnd = hopRing.published();
        const int64_t hopFrom = hopRing.intactFrom();
        std::vector<HopRow> rows ((size_t) std::max<int64_t> (0, hopEnd - hopFrom));
        std::vector<PitchControl> pitch (rows.size());
        hopRing.read (hopFrom, hopEnd, rows.data());
        controls.read (hopFrom, hopEnd, pitch.data());
        const int64_t rowsLost = std::max<int64_t> (0, hopRing.intactFrom() - hopFrom);
        rows.erase (rows.begin(), rows.begin() + (ptrdiff_t) std::min<int64_t> (rowsLost, (int64_t) rows.size()));
        const bool rowsWrapped = hopFrom + rowsLost > 0;

        int64_t start = std::max<int64_t> ({ 0, end - window, input.intactFrom() });
        if (start > 0)
        {
            // right after the last hop before the start (a little earlier, inside the guard), else the first one after it
            const auto after = std::lower_bound (rows.begin(), rows.end(), start,
                                                 [] (const HopRow& r, int64_t at) { return r.sample < at; });
            if (after != rows.begin() && std::prev (after)->sample + 1 >= input.intactFrom())
                start = std::prev (after)->sample + 1;
            else if (after != rows.end())
                start = after->sample + 1;
        }
        if (rowsWrapped && ! rows.empty())
            start = std::max (start, rows.front().sample + 1);   // no rows for what came before
        start = std::min (start, end);

        s.input.resize ((size_t) (end - start));
        s.harmony.resize ((size_t) (end - start));
        input.read (start, end, s.input.data());
        harmony.read (start, end, s.harmony.data());

        const int64_t eventEnd = events.published();
        const int64_t eventFrom = events.intactFrom();
        std::vector<Event> evs ((size_t) std::max<int64_t> (0, eventEnd - eventFrom));
        events.read (eventFrom, eventEnd, evs.data());

        // what may have been overwritten while copying (only if it took longer than the guard)
        const int64_t audioIntact = std::max (input.intactFrom(), harmony.intactFrom());
        const int64_t eventsLost = std::max<int64_t> (0, events.intactFrom() - eventFrom);
        evs.erase (evs.begin(), evs.begin() + (ptrdiff_t) std::min<int64_t> (eventsLost, (int64_t) evs.size()));
        if (audioIntact > start)
        {
            int64_t newStart = std::min (audioIntact, end);
            const auto after = std::lower_bound (rows.begin(), rows.end(), newStart,
                                                 [] (const HopRow& r, int64_t at) { return r.sample < at; });
            if (after != rows.end())
                newStart = std::min (end, after->sample + 1);   // on the hop grid again
            const size_t drop = (size_t) (newStart - start);
            s.input.erase (s.input.begin(), s.input.begin() + (ptrdiff_t) drop);
            s.harmony.erase (s.harmony.begin(), s.harmony.begin() + (ptrdiff_t) drop);
            s.trimmed = true;
            start = newStart;
        }
        s.start = start;
        s.end = end;

        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].sample >= start && rows[i].sample < end)
            {
                s.hops.push_back (rows[i]);
                s.controls.push_back (pitch[i + (size_t) rowsLost]);
            }
        for (const Event& e : evs)
            if (e.sample >= start && e.sample < end)
                s.events.push_back (e);
        // the event ring was full: what came before its oldest event is gone
        s.eventsFrom = eventFrom + eventsLost > 0 ? (evs.empty() ? end : evs.front().sample) : 0;
        return s;
    }

private:
    Layout layout;
    Ring<Pcm24> input;
    Ring<int16_t> harmony;
    Ring<HopRow> hopRing;
    Ring<PitchControl> controls;
    Ring<Event> events;

    // the writer's own
    int64_t position = 0, chunkBase = 0;
    int     chunkLength = 0;
    int64_t hopCount = 0, eventCount = 0;
    uint32_t version = 0;
    std::atomic<int64_t> pos { 0 };
};

//==============================================================================
/** The settings the audio thread was handed, by version: the message thread notes every change,
    the export looks up the versions its hop rows carry. Two settings are the same version when
    their text (below) is the same. Thread-safe (a mutex; never used by the audio thread). */
class SettingsLog
{
public:
    /** The engine part of the settings file (settingsfile::toText) plus, as comment lines that
        violinmidi_wav skips, what the app sets itself (master switch, freezes, chord keyboard, bow assist). */
    static std::string text (const Settings& s)
    {
        std::string t = settingsfile::toText (s);
        t += "# set by the app, not read back by the tools:\n";
        t += "#enabled=" + std::string (s.enabled ? "1" : "0") + "\n";
        t += "#freezeSolo=" + std::string (s.freezeSolo ? "1" : "0") + "\n";
        t += "#freezeHarmony=" + std::string (s.freezeHarmony ? "1" : "0") + "\n";
        t += "#bowAssist=" + std::string (s.bowAssist ? "1" : "0") + "\n";
        t += "#chordSplit=" + std::to_string (s.chordSplit) + "\n";
        t += "#chordWholeKeyboard=" + std::string (s.chordWholeKeyboard ? "1" : "0") + "\n";
        t += "#chordLatch=" + std::string (s.chordLatch ? "1" : "0") + "\n";
        return t;
    }

    /** "key=value" and "#key=value" lines as (key, value), in order. */
    static std::vector<std::pair<std::string, std::string>> pairs (const std::string& text)
    {
        std::vector<std::pair<std::string, std::string>> out;
        size_t at = 0;
        while (at < text.size())
        {
            size_t end = text.find ('\n', at);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr (at, end - at);
            at = end + 1;
            if (! line.empty() && line[0] == '#')
                line.erase (0, 1);
            const size_t eq = line.find ('=');
            if (eq == std::string::npos || eq == 0 || line.find (' ') < eq)
                continue;
            out.emplace_back (line.substr (0, eq), line.substr (eq + 1));
        }
        return out;
    }

    /** Message thread: the settings handed to the audio thread now, `position` = the recording's
        position now (Recorder::recorded()). Returns their version (the previous one if unchanged).
        Versions start at 1; 0 means none. */
    uint32_t note (const Settings& s, int64_t position)
    {
        std::string t = text (s);
        const std::lock_guard<std::mutex> lock (mutex);
        if (! entries.empty() && lastText == t)
            return entries.back().version;
        lastText = std::move (t);
        entries.push_back ({ ++last, position, s });
        return last;
    }

    /** Forgets entries that ended before `position` (keeps the one in force there and all later). */
    void prune (int64_t position)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        while (entries.size() > 1 && entries[1].position <= position)
            entries.pop_front();
    }

    /** A new recording (rate change, switched on): the newest entry stays in force from position 0. */
    void restart()
    {
        const std::lock_guard<std::mutex> lock (mutex);
        while (entries.size() > 1)
            entries.pop_front();
        if (! entries.empty())
            entries.front().position = 0;
    }

    /** Takes `other`'s entries (an export's own copy: a new recording may restart() the shared log
        while the export still writes). */
    void assign (const SettingsLog& other)
    {
        if (&other == this)
            return;
        const std::scoped_lock lock (mutex, other.mutex);
        entries = other.entries;
        lastText = other.lastText;
        last = other.last;
    }

    /** Adds `other`'s entries newer than this log's newest (versions only grow, restart() keeps
        the newest): an export's copy brought up to the moment of its snapshot. */
    void appendNewer (const SettingsLog& other)
    {
        if (&other == this)
            return;
        const std::scoped_lock lock (mutex, other.mutex);
        const uint32_t newest = entries.empty() ? 0u : entries.back().version;
        for (const Entry& e : other.entries)
            if (e.version > newest)
                entries.push_back (e);
        if (other.last > last)
        {
            last = other.last;
            lastText = other.lastText;
        }
    }

    bool find (uint32_t version, Settings* settings, std::string* text) const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        for (const Entry& e : entries)
            if (e.version == version)
            {
                if (settings != nullptr)  *settings = e.settings;
                if (text != nullptr)      *text = SettingsLog::text (e.settings);
                return true;
            }
        return false;
    }

    size_t size() const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return entries.size();
    }

    uint32_t current() const
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return entries.empty() ? 0u : entries.back().version;
    }

private:
    struct Entry
    {
        uint32_t version = 0;
        int64_t position = 0;   ///< about where it was handed over (the hop rows say exactly)
        Settings settings;
    };
    mutable std::mutex mutex;
    std::deque<Entry> entries;
    std::string lastText;   // of entries.back()
    uint32_t last = 0;
};

} // namespace diag
} // namespace vm
