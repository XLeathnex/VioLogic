// ViolinMIDI core - calibration (2.4): the string data of the Geigen-Preset - the open
// strings' exact pitch and decay (for the open-string suppression) and the tone
// fingerprints of the 1st and the 3rd position (for the adaptive piezo EQ). See
// CalibrationInternal.h, StringTone.h.
#include "Calibration.h"

#include "CalibrationInternal.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace calib
{
namespace detail
{

namespace
{
    constexpr float kVoicedAboveNoiseDb = 20.0f;   // frames this far above N0 count
    constexpr double kFrameSpacingSec = 0.02;       // one fingerprint window per 20 ms
    constexpr double kStableSec = 0.03;             // the pitch stood this long (no attack, no shift)
    constexpr int kMinWindows = 10;

    double hzOf (double note, double a4) noexcept   { return a4 * std::pow (2.0, (note - 69.0) / 12.0); }

    /** The level smoothed over about 10 ms (rows are about 1.3 ms apart). */
    std::vector<float> smoothLevel (const std::vector<MeasureRow>& rows)
    {
        std::vector<float> out (rows.size());
        const double dt = rows.size() > 1 ? std::max (rows[1].t - rows[0].t, 1.0e-4) : 1.0 / 750.0;
        const int half = std::max (1, (int) std::lround (0.005 / dt));
        double sum = 0.0;
        int n = 0;
        size_t a = 0, b = 0;   // [a, b)
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const size_t to = std::min (rows.size(), i + (size_t) half + 1);
            const size_t from = i >= (size_t) half ? i - (size_t) half : 0;
            while (b < to) { sum += rows[b].levelDb0; ++n; ++b; }
            while (a < from) { sum -= rows[a].levelDb0; --n; ++a; }
            out[i] = n > 0 ? (float) (sum / n) : rows[i].levelDb0;
        }
        return out;
    }

    size_t indexAt (const std::vector<MeasureRow>& rows, double t) noexcept
    {
        const auto it = std::lower_bound (rows.begin(), rows.end(), t, [] (const MeasureRow& r, double v) { return r.t < v; });
        return (size_t) (it - rows.begin());
    }
}

float decayT40Ms (const std::vector<double>& t, const std::vector<float>& level, size_t from, size_t to, float sustainDb,
                  float floorDb, bool& extrapolated)
{
    extrapolated = false;
    to = std::min (to, std::min (t.size(), level.size()) - (t.empty() ? 0 : 1));
    if (t.empty() || from >= to)
        return -1.0f;

    // the bow leaves the string: the last moment the level is within 3 dB of the stroke's
    size_t t0 = to + 1;
    for (size_t i = to + 1; i-- > from;)
        if (level[i] >= sustainDb - 3.0f)
        {
            t0 = i;
            break;
        }
    if (t0 > to)
        return -1.0f;

    // the free decay: from 6 dB down to 43 dB down (or the floor, or a new rise)
    size_t a = t0;
    while (a <= to && level[a] > sustainDb - 6.0f)
        ++a;
    if (a > to)
        return -1.0f;
    const float stop = std::max (sustainDb - 43.0f, floorDb);
    size_t b = a;   // the lowest point before a new rise
    float lowest = level[a];
    for (size_t i = a; i <= to; ++i)
    {
        if (level[i] > lowest + 6.0f)
            break;   // a new stroke or a knock
        if (level[i] < lowest)
        {
            lowest = level[i];
            b = i;
        }
        if (level[i] <= stop)
            break;
    }
    if (level[a] - level[b] < 10.0f || t[b] - t[a] < 0.08)
        return -1.0f;

    // least squares over the decay
    double st = 0.0, sl = 0.0, stt = 0.0, stl = 0.0;
    const double n = (double) (b - a + 1);
    for (size_t i = a; i <= b; ++i)
    {
        const double x = t[i] - t[a], y = (double) level[i];
        st += x; sl += y; stt += x * x; stl += x * y;
    }
    const double den = n * stt - st * st;
    if (den <= 0.0)
        return -1.0f;
    const double slope = (n * stl - st * sl) / den;   // dB per second
    if (slope > -1.0)
        return -1.0f;
    extrapolated = level[b] > sustainDb - 42.5f;
    return (float) std::min (60000.0, 40.0 / -slope * 1000.0);
}

void analyseTone (const ToneInputs& ti, Result& r)
{
    const Inputs& in = *ti.in;
    const Instrument& inst = in.instrument;
    const size_t count = in.takes.size();
    const double a4 = std::min (std::max ((double) in.before.a4Hz, (double) kMinA4Hz), (double) kMaxA4Hz);
    const float n0 = ti.noiseDb0;
    const auto cancelled = [&ti] { return ti.cancel != nullptr && ti.cancel->load(); };

    const auto hasAudio = [&in] (size_t i)
    {
        const Take& t = in.takes[i];
        return ! t.skipped && t.audio.size() > (size_t) std::max (t.preroll, 0) + 256 && t.sampleRate > 1000.0;
    };

    // pass A leaves the 3rd-position takes out (no detection metrics): they are measured here
    std::vector<std::vector<MeasureRow>> own (count);
    std::vector<size_t> extra;
    for (size_t i = 0; i < count; ++i)
        if (in.takes[i].id.step == Step::thirdPosition && hasAudio (i))
            extra.push_back (i);
    Settings probe = in.before;
    probe.lowestNote = std::min (in.before.lowestNote, std::max (inst.lowest() - 1, kAbsLowestNote));
    parallelFor ((int) extra.size(), ti.threads, [&] (int k)
    {
        own[extra[(size_t) k]] = measure (in.takes[extra[(size_t) k]], probe, ti.cancel);
    });
    if (cancelled())
        return;

    const auto rowsOf = [&] (size_t i) -> const std::vector<MeasureRow>&
    {
        return ! own[i].empty() || ti.rows == nullptr || i >= ti.rows->size() ? own[i] : (*ti.rows)[i];
    };
    const auto takesOf = [&] (Step step, int string)
    {
        std::vector<size_t> list;
        for (size_t i = 0; i < count; ++i)
            if (in.takes[i].id.step == step && in.takes[i].id.string == string && hasAudio (i) && rowsOf (i).size() > 8)
                list.push_back (i);
        return list;
    };

    struct Out
    {
        StringCal cal;
        bool extrapolated = false;
        tone::Print prints[tone::kPositions];
    };
    std::vector<Out> outs ((size_t) inst.strings);

    parallelFor (inst.strings, ti.threads, [&] (int s)
    {
        Out& out = outs[(size_t) s];
        const float o = (float) inst.open[s];

        // --- the open string's pitch: the steady frames of step 1 (else step 2)
        for (Step st : { Step::openLong, Step::openShort })
        {
            std::vector<float> pitches;
            for (size_t i : takesOf (st, s))
                for (const MeasureRow& h : rowsOf (i))
                    if (h.voiced && h.clarity >= 0.8f && h.levelDb0 >= n0 + kVoicedAboveNoiseDb && std::abs (h.pitch - o) < 0.5f)
                        pitches.push_back (h.pitch);
            if (pitches.size() >= 50)
            {
                out.cal.openHz = (float) hzOf ((double) median (pitches), a4);
                break;
            }
        }

        // --- the decay after the strokes of step 1 (held, then ringing out into the quiet); only without
        // one there step 2's strokes (short pauses, often a bow change rather than a free decay)
        std::vector<float> decays;
        std::vector<bool> extrapolatedOf;
        for (Step st : { Step::openLong, Step::openShort })
        {
            if (! decays.empty())
                break;
            for (size_t i : takesOf (st, s))
            {
                const auto& rows = rowsOf (i);
                const std::vector<float> level = smoothLevel (rows);
                std::vector<double> t (rows.size());
                for (size_t k = 0; k < rows.size(); ++k)
                    t[k] = rows[k].t;

                // the strokes: where the open string sounds above the noise; a new one after a fall of
                // 15 dB below the peak and a rise of 6 dB from the valley (a decay is not a new stroke)
                std::vector<std::pair<size_t, size_t>> strokes;   // [on, next on)
                bool inStroke = false;
                float peak = -200.0f, valley = 200.0f;
                size_t on = 0;
                for (size_t k = 0; k < rows.size(); ++k)
                {
                    const bool loud = level[k] >= n0 + kVoicedAboveNoiseDb + 6.0f && rows[k].voiced
                                   && std::abs (rows[k].pitch - o) < 0.6f;
                    if (! inStroke)
                    {
                        valley = std::min (valley, level[k]);
                        if (loud && (strokes.empty() || level[k] > valley + 6.0f))
                        {
                            if (! strokes.empty())
                                strokes.back().second = k;
                            strokes.push_back ({ k, rows.size() - 1 });
                            inStroke = true;
                            peak = level[k];
                            on = k;
                        }
                    }
                    else
                    {
                        peak = std::max (peak, level[k]);
                        if (level[k] < peak - 15.0f && t[k] - t[on] > 0.05)
                        {
                            inStroke = false;
                            valley = level[k];
                        }
                    }
                }
                for (const auto& [from, next] : strokes)
                {
                    // the stroke's level: the upper quartile of the 300 ms after its start (its own decay excluded)
                    const size_t sustainEnd = std::min (next, indexAt (rows, t[from] + 0.3));
                    if (sustainEnd <= from + 8)
                        continue;
                    const std::vector<float> part (level.begin() + (long) from, level.begin() + (long) sustainEnd);
                    const float sustain = percentile (part, 75.0f);
                    const size_t to = next > from + 1 ? next - 1 : from;
                    const size_t guard = std::min (to, indexAt (rows, std::max (t[to] - 0.02, t[from])));   // before the next attack
                    bool extrapolated = false;
                    const float ms = decayT40Ms (t, level, from, guard, sustain, std::max (n0 + 6.0f, sustain - 70.0f), extrapolated);
                    if (ms > 0.0f)
                    {
                        decays.push_back (ms);
                        extrapolatedOf.push_back (extrapolated);
                    }
                }
            }
        }
        if (! decays.empty())
        {
            std::vector<float> sorted (decays);
            std::sort (sorted.begin(), sorted.end());
            const float m = sorted[sorted.size() / 2];
            out.cal.decayMs = std::min (std::max (m, 50.0f), 30000.0f);
            for (size_t k = 0; k < decays.size(); ++k)
                if (decays[k] == m)
                    out.extrapolated = extrapolatedOf[k];
        }

        // --- the tone fingerprints: the same windows as StringToneEstimator, on steady frames
        const auto printOf = [&] (std::initializer_list<Step> steps, float lo, float hi)
        {
            std::vector<float> scratch;
            for (Step st : steps)
            {
                tone::Accumulator acc;
                for (size_t i : takesOf (st, st == Step::eHigh ? inst.strings - 1 : s))
                {
                    const Take& take = in.takes[i];
                    const auto& rows = rowsOf (i);
                    const double fs = take.sampleRate;
                    const double dt = rows.size() > 1 ? std::max (rows[1].t - rows[0].t, 1.0e-4) : 1.0 / 750.0;
                    const size_t back = (size_t) std::max (1L, std::lround (kStableSec / dt));
                    double lastT = -1.0;
                    for (size_t k = back; k < rows.size(); ++k)
                    {
                        const MeasureRow& h = rows[k];
                        if (! h.voiced || h.clarity < 0.85f || h.levelDb0 < n0 + kVoicedAboveNoiseDb || h.pitch < lo || h.pitch > hi
                            || std::abs (h.pitch - std::round (h.pitch)) > 0.4f || h.t - lastT < kFrameSpacingSec)
                            continue;
                        const MeasureRow& before = rows[k - back];
                        if (! before.voiced || std::abs (before.pitch - h.pitch) > 0.25f)
                            continue;
                        const double f0 = hzOf ((double) h.pitch, a4);
                        const int n = tone::windowLength (fs, f0);
                        const long end = std::lround (h.t * fs);
                        if (end - n < (long) std::max (take.preroll, 0) || end > (long) take.audio.size())
                            continue;
                        if ((int) scratch.size() < n)
                            scratch.resize ((size_t) n);
                        tone::Features f;
                        if (tone::measureWindow (take.audio.data() + (end - n), n, fs, f0, scratch.data(), f))
                        {
                            acc.add (f);
                            lastT = h.t;
                        }
                    }
                }
                const tone::Print p = acc.print (kMinWindows);
                if (p.measured())
                    return p;
            }
            return tone::Print();
        };
        const bool top = s == inst.strings - 1;
        out.prints[0] = printOf ({ Step::runDetache, Step::runLegato, Step::runStaccato, Step::openLong }, o - 0.5f, o + 7.5f);
        out.prints[1] = top ? printOf ({ Step::eHigh }, o + 3.5f, o + 13.5f)
                            : printOf ({ Step::thirdPosition }, o + 3.5f, o + 13.5f);
    });
    if (cancelled())
        return;

    // into the result: what was measured replaces the profile's value, the rest stays
    if (r.strings.size() < (size_t) inst.strings)
        r.strings.resize ((size_t) inst.strings);
    int opens = 0, prints[tone::kPositions] = {};
    std::string text;
    for (int s = 0; s < inst.strings && s < kMaxStrings; ++s)
    {
        const Out& out = outs[(size_t) s];
        StringReport& sr = r.strings[(size_t) s];
        const int at = kMaxStrings - inst.strings + s;   // the string data are kept per absolute string (index 0 = B-flat 1)
        sr.open = inst.open[s];
        if (out.cal.openHz > 0.0f)
        {
            sr.openHz = out.cal.openHz;
            r.detectionAfter.stringCal[at].openHz = out.cal.openHz;
            ++opens;
        }
        if (out.cal.decayMs > 0.0f)
        {
            sr.decayMs = out.cal.decayMs;
            sr.decayExtrapolated = out.extrapolated;
            r.detectionAfter.stringCal[at].decayMs = out.cal.decayMs;
        }
        for (int k = 0; k < tone::kPositions; ++k)
            if (out.prints[k].measured())
            {
                sr.tone[k] = out.prints[k];
                r.detectionAfter.stringTone[at][k] = out.prints[k];
                ++prints[k];
            }
        if (out.cal.openHz > 0.0f || out.cal.decayMs > 0.0f)
            text += (text.empty() ? "" : "; ") + stringName (inst.open[s])
                  + (out.cal.openHz > 0.0f ? " " + number (out.cal.openHz, 1) + " Hz" : std::string())
                  + (out.cal.decayMs > 0.0f ? ", klingt " + number (out.cal.decayMs / 1000.0, 1) + " s" : std::string());
    }

    Finding f;
    f.id = "string-data";
    f.area = "sound";
    f.verdict = Verdict::ok;
    f.severity = 1;
    f.text = "Leersaiten eingemessen: " + (text.empty() ? std::string ("keine") : text) + ". Klang-Fingerabdruck 1. Lage: "
           + std::to_string (prints[0]) + " von " + std::to_string (inst.strings) + " Saiten, 3. Lage: " + std::to_string (prints[1])
           + " von " + std::to_string (inst.strings) + ".";
    f.dev = format ("open pitch on %d strings, decay T40 from the slope after the strokes of steps 1-2; tone prints %d (1st) / %d (3rd)",
                    opens, prints[0], prints[1]);
    f.evidenceJson = format ("{\"openStrings\":%d,\"prints1st\":%d,\"prints3rd\":%d}", opens, prints[0], prints[1]);
    r.findings.push_back (std::move (f));
}

} // namespace detail
} // namespace calib
} // namespace vm
