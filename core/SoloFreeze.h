// Solo Wet freeze (R7h). Record the shaped, unshifted signal before the
// inserts. Solo Dry and both chord buses are entirely independent.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vm
{
class SoloFreeze
{
public:
    void prepare (double rate)
    {
        const auto size = (size_t) std::max (32, (int) std::lround (0.18 * rate));
        history.resize (size);
        for (auto& take : takes) take.samples.resize (size);
        lead = std::max (16, (int) std::lround (.12 * rate));
        fade = std::max (2, (int) std::lround (.018 * rate));
        reset();
    }

    void reset() noexcept
    {
        live = held = playing = previous = -1;
        filled = write = cross = 0;
        pending = false;
    }

    bool fading() const noexcept { return playing >= 0 || cross > 0; }

    // Only the audio thread touches this state. A very short note is
    // captured when it ends, before the next note overwrites the ring.
    void update (int liveNote, int frozenNote, unsigned step) noexcept
    {
        if (frozenNote < 0)
        {
            if (held >= 0) switchTo (-1);
            pending = false;
        }
        else if (frozenNote != held || step != lastStep)
            pending = true;
        lastStep = step;
        held = frozenNote;
        if (pending && live == held && (filled >= lead || (liveNote != live && filled >= 8)))
        {
            const int target = playing == 0 ? 1 : 0;
            capture (takes[(size_t) target]);
            switchTo (target);
            pending = false;
        }
        if (live != liveNote)
        {
            live = liveNote;
            filled = 0;
        }
    }

    float process (float x) noexcept
    {
        if (live >= 0)
        {
            history[(size_t) write] = x;
            if (++write == (int) history.size()) write = 0;
            if (filled < (int) history.size()) ++filled;
        }
        const float y = playing >= 0 ? takes[(size_t) playing].next() : x;
        if (! cross) return y;
        const float old = previous >= 0 ? takes[(size_t) previous].next() : x;
        const float a = (float) cross-- / (float) fade;
        return y + a * (old - y);
    }

private:
    struct Take
    {
        std::vector<float> samples;
        int pos = 0, first = 0, end = 0;
        float next() noexcept
        {
            const float x = samples[(size_t) pos];
            if (++pos >= end) pos = first;
            return x;
        }
    };

    void switchTo (int next) noexcept
    {
        if (next == playing) return;
        previous = playing;
        playing = next;
        cross = fade;
    }

    void capture (Take& take) noexcept
    {
        const int start = (write + (int) history.size() - filled) % (int) history.size();
        const int tail = std::min (filled, (int) history.size() - start);
        auto* x = take.samples.data();
        std::copy_n (history.data() + start, tail, x);
        std::copy_n (history.data(), filled - tail, x + tail);

        // Align the head to the tail using the recording itself. The
        // bounded search covers a low string period; refine at full sample
        // resolution. A smooth overlap takes the remaining seam out.
        const int overlap = std::min (fade, filled / 4);
        const int search = std::min (filled / 4, 2 * fade);
        const int stride = std::max (1, overlap / 96);
        const int coarse = std::max (1, search / 160);
        const int last = filled - overlap;
        float best = 1.0e30f;
        int head = 0;
        const auto consider = [&] (int j)
        {
            float cost = 0;
            for (int i = 0; i < overlap; i += stride)
            {
                const float d = x[last + i] - x[j + i];
                cost += d * d;
            }
            if (cost < best) { best = cost; head = j; }
        };
        for (int j = 0; j <= search; j += coarse) consider (j);
        const int middle = head;
        for (int j = std::max (0, middle - coarse); j <= std::min (search, middle + coarse); ++j)
            consider (j);

        // Store the blended window at the start. Playback visits the
        // original tail there and then continues after the head overlap.
        for (int i = 0; i < overlap; ++i)
        {
            const float a = (float) i / (float) (overlap - 1);
            x[head + i] = x[last + i] + (x[head + i] - x[last + i]) * (a*a*(3 - 2*a));
        }
        take.first = head;
        // The live signal has already reached the end of the overlap.
        // Begin at the matched continuation to avoid a dip on takeover.
        take.pos = head + overlap;
        take.end = last;
    }

    std::vector<float> history;
    std::array<Take, 2> takes;
    int live = -1, held = -1, filled = 0, write = 0;
    int playing = -1, previous = -1, cross = 0, lead = 0, fade = 0;
    unsigned lastStep = 0;
    bool pending = false;
};
} // namespace vm
