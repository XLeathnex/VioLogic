// Fixed-capacity, session-only tap of messages submitted to either MIDI output.
#pragma once

#include "SpscRing.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <utility>

namespace vm::tx
{

enum class Port : uint8_t { standard, vmp };
enum class Kind : uint8_t
{
    noteOn, noteOff, polyPressure, controller, program, pressure, bend, context
};

struct Row
{
    uint64_t order = 0;
    uint32_t generation = 0;
    Port port = Port::standard;
    Kind kind = Kind::noteOn;
    uint8_t channel = 0;    // 1–16 for channel MIDI, 0 for context
    uint8_t index = 0;      // note or controller number, if present
    uint16_t value = 0;     // velocity, controller value, pressure, program or 14-bit bend
};

/** Producers: AudioHost for standard, the VMP worker for vmp. Consumer, start/stop/clear: UI.
    Independent fixed rings make either producer wait-free. Rows from an in-flight old session
    are ignored by generation, including after clearing a still-running monitor. */
class Monitor
{
public:
    static constexpr unsigned capacity = 256;

    void start() noexcept
    {
        if (generation.load (std::memory_order_relaxed) != 0)
            return;

        resetWindow();
    }

    void stop() noexcept
    {
        generation.store (0, std::memory_order_release);
        standard.rows.discard (capacity);
        vmp.rows.discard (capacity);
    }

    void clear() noexcept
    {
        if (active())
            resetWindow();
    }

    bool active() const noexcept { return generation.load (std::memory_order_acquire) != 0; }

    /** The original sender always runs exactly once, with the original bytes. */
    template <class Send>
    void submitShort (Port port, const uint8_t* bytes, int size, Send&& send) noexcept
    {
        const auto session = generation.load (std::memory_order_acquire);
        std::forward<Send> (send)();
        if (session == 0 || bytes == nullptr || size < 2)
            return;

        const auto status = bytes[0];
        if (status < 0x80 || status >= 0xf0 || bytes[1] >= 128)
            return; // never retain system messages or raw SysEx

        const auto opcode = status & 0xf0;
        const int expected = opcode == 0xc0 || opcode == 0xd0 ? 2 : 3;
        if (size != expected || (expected == 3 && bytes[2] >= 128))
            return;

        Row row;
        row.port = port;
        row.generation = session;
        row.channel = uint8_t ((status & 0x0f) + 1);
        row.index = bytes[1];
        row.value = expected == 3 ? bytes[2] : bytes[1];
        switch (opcode)
        {
            case 0x80: row.kind = Kind::noteOff; break;
            case 0x90: row.kind = row.value == 0 ? Kind::noteOff : Kind::noteOn; break;
            case 0xa0: row.kind = Kind::polyPressure; break;
            case 0xb0: row.kind = Kind::controller; break;
            case 0xc0: row.kind = Kind::program; row.index = 0; break;
            case 0xd0: row.kind = Kind::pressure; row.index = 0; break;
            case 0xe0: row.kind = Kind::bend; row.value = uint16_t (row.index + 128 * row.value); row.index = 0; break;
            default: return;
        }
        retain (row);
    }

    /** VMP context bypasses raw decoding; do not pass its bytes into the monitor. */
    void submittedContext() noexcept
    {
        const auto session = generation.load (std::memory_order_acquire);
        if (session == 0)
            return;

        Row row;
        row.generation = session;
        row.port = Port::vmp;
        row.kind = Kind::context;
        retain (row);
    }

    bool pop (Port port, Row& row) noexcept
    {
        const auto session = generation.load (std::memory_order_acquire);
        if (session == 0)
            return false;

        for (unsigned i = 0; i < capacity && lane (port).rows.pop (&row, 1) != 0; ++i)
            if (row.generation == session)
                return true;
        return false;
    }

    uint64_t dropped() const noexcept
    {
        const auto session = generation.load (std::memory_order_acquire);
        if (session == 0)
            return 0;
        const auto count = [session] (const Lane& l)
        {
            const auto v = l.overflow.load (std::memory_order_relaxed);
            return v >> 32 == session ? uint64_t (uint32_t (v)) : uint64_t (0);
        };
        return count (standard) + count (vmp);
    }

private:
    struct Lane
    {
        SpscRing<Row> rows { capacity };
        std::atomic<uint64_t> overflow { 0 };
        uint32_t droppedGeneration = 0, droppedCount = 0; // producer only
    };

    static_assert (std::atomic<uint32_t>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free,
                   "MIDI monitoring must remain lock-free");
    Lane standard, vmp;
    std::atomic<uint32_t> generation { 0 };
    std::atomic<uint64_t> sequence { 0 };
    uint32_t nextGeneration = 0; // UI only

    void resetWindow() noexcept
    {
        standard.rows.discard (capacity);
        vmp.rows.discard (capacity);
        if (++nextGeneration == 0)
            ++nextGeneration;
        generation.store (nextGeneration, std::memory_order_release);
    }

    Lane& lane (Port port) noexcept { return port == Port::standard ? standard : vmp; }

    void retain (Row row) noexcept
    {
        auto& dst = lane (row.port);
        row.order = sequence.fetch_add (1, std::memory_order_relaxed);
        if (dst.rows.push (&row, 1))
            return;

        if (dst.droppedGeneration != row.generation)
        {
            dst.droppedGeneration = row.generation;
            dst.droppedCount = 0;
        }
        if (dst.droppedCount != std::numeric_limits<uint32_t>::max())
            ++dst.droppedCount;
        dst.overflow.store ((uint64_t (row.generation) << 32) | dst.droppedCount, std::memory_order_relaxed);
    }
};

} // namespace vm::tx
