// ViolinMIDI core - calibration: the harmonizer part - bands, the dry atlas, the
// search per string zone, the rebuilt curves, the mix level and the Profimodus
// extras (see Calibration.h).
#include "Calibration.h"

#include "Biquad.h"
#include "CalibrationInternal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace vm
{
namespace calib
{
namespace detail
{

namespace
{
    constexpr int kBands = 20;                 // third octaves, 100 Hz .. 8 kHz
    constexpr double kWarmUpSec = 0.05;
    using Bands = std::array<double, kBands>;  // mean square per band

    double centre (int b) noexcept   { return 1000.0 * std::pow (2.0, (double) (b - 10) / 3.0); }

    /** Mean square per band of x over [a, b) (sample indices), 4th-order Butterworth band edges. */
    Bands bandPowers (const std::vector<float>& x, size_t a, size_t b, double fs)
    {
        Bands out {};
        if (b <= a || b > x.size())
            return out;
        const size_t warm = std::min (a, (size_t) (kWarmUpSec * fs));
        for (int band = 0; band < kBands; ++band)
        {
            const double c = centre (band);
            const double lo = c * std::pow (2.0, -1.0 / 6.0);
            const double hi = std::min (c * std::pow (2.0, 1.0 / 6.0), 0.45 * fs);
            Biquad h1, h2, l1, l2;
            h1.setHighpass (fs, lo, 0.54119610);
            h2.setHighpass (fs, lo, 1.30656296);
            l1.setLowpass (fs, hi, 0.54119610);
            l2.setLowpass (fs, hi, 1.30656296);
            double sum = 0.0;
            for (size_t i = a - warm; i < b; ++i)
            {
                const double y = l2.process (l1.process (h2.process (h1.process ((double) x[i]))));
                if (i >= a)
                    sum += y * y;
            }
            out[(size_t) band] = sum / (double) (b - a);
        }
        return out;
    }

    /** Bands in dB relative to the power of the 397 .. 2000 Hz bands. */
    std::array<float, kBands> balance (const std::array<float, kBands>& db)
    {
        double ref = 0.0;
        for (int b = 0; b < kBands; ++b)
            if (b >= 6 && b <= 13)
                ref += std::pow (10.0, (double) db[(size_t) b] / 10.0);
        const float r = (float) (10.0 * std::log10 (ref + 1.0e-30));
        std::array<float, kBands> out {};
        for (size_t b = 0; b < (size_t) kBands; ++b)
            out[b] = db[b] - r;
        return out;
    }

    std::array<float, kBands> toDb (const Bands& p)
    {
        std::array<float, kBands> out {};
        for (size_t b = 0; b < (size_t) kBands; ++b)
            out[b] = (float) (10.0 * std::log10 (p[b] + 1.0e-20));
        return out;
    }

    /** The harmonizer's 12 dB/oct low-pass at cut-off c, in dB at f. */
    float lowpassDb (double f, double c) noexcept
    {
        return (float) (-10.0 * std::log10 (1.0 + std::pow (f / c, 4.0)));
    }

    double noteHz (double note, double a4) noexcept   { return a4 * std::pow (2.0, (note - 69.0) / 12.0); }

    //==========================================================================
    struct ZoneDef
    {
        int anchor, lo, hi, open;
        bool step1, step5, step7, applied;
    };

    constexpr ZoneDef kZones[] = {
        { 55, 55, 57, 55, true, true, false, true },
        { 60, 58, 61, 55, true, true, false, true },
        { 62, 62, 64, 62, true, true, false, true },
        { 67, 65, 68, 62, true, true, false, true },
        { 69, 69, 71, 69, true, true, false, true },
        { 74, 72, 75, 69, true, true, false, true },
        { 76, 76, 78, 76, true, true, false, true },
        { 81, 79, 82, 76, true, true, true,  true },
        { 84, 83, 85, 76, false, false, true, true },
        { 88, 86, 90, 76, false, false, true, true },
        // the low strings share the G3 value of the curve: measured and reported only
        { 48, 48, 54, 48, true, true, false, false },
        { 41, 41, 47, 41, true, true, false, false },
        { 34, 34, 40, 34, true, true, false, false },
    };
    constexpr int kZoneCount = (int) (sizeof (kZones) / sizeof (kZones[0]));

    struct Window { int take = 0, zone = 0; size_t a = 0, b = 0; int note = 0; };

    /** What one render gives for one window. */
    struct WindowStats
    {
        Bands wet {};
        std::map<int, float> voices;   // voice note -> hops
    };

    struct Indices
    {
        float shrill = 0, thin = 0, muddy = 0, dull = 0; bool any = false;
        float dullOwn = 0, dullCut = 0;   // 2.2: against the same string without the high-cut, and the cut's share
    };

    struct ZoneWork
    {
        const ZoneDef* def = nullptr;
        std::vector<int> windows;      // into the window list
        std::vector<int> takes;        // takes the windows come from
        double seconds = 0.0;
        bool measured = false, needsSearch = false;
        float k0 = 0, c0 = 0;
        std::vector<float> ks;
        float coverage = 0;
        Indices atStart, atEnd;
        float kAfter = 0, cAfter = 0;
        bool changed = false;
        Limit kLimit = Limit::none, cutLimit = Limit::none;
        bool safetyEdge = false;
        std::array<float, kBands> bandsAfter {};
    };

    int kKey (float k) noexcept   { return (int) std::lround (k * 1000.0f); }

    /** The render settings S_k of 4.4.4. */
    Settings renderSettings (const Settings& after, float k, bool presetVoicing)
    {
        Settings s = neutralised (after);
        s.triad = true;
        if (! presetVoicing)
        {
            s.voicing = 0;                       // close triad, diatonic, in the preset's key
            s.voicingEdited = false;
            s.harmonyMode = HarmonyMode::Diatonic;
        }
        s.keyFilter = false;
        s.audioHarmony = true;
        s.dryKill = true;
        s.ensemble = 0.0f;
        s.stereoSpread = 0.0f;
        s.harmonyGainDb = 0.0f;
        s.harmonyLevelCurve = curve::flat (0.0f);   // 2.2
        s.overlapMs = 0.0f;
        s.releaseMs = 0.0f;
        s.formantCurve = curve::flat (k);
        s.hiCutCurve = curve::flat (16000.0f);
        s.midiChannel = 1;
        return s;
    }

    struct Render
    {
        std::vector<float> left, right;
        std::vector<Harmonizer::Frame> frames;   // after every 64-sample block
        bool cancelled = false;
    };

    Render render (const Take& take, const Settings& s, const std::atomic<bool>* cancel, bool keepStereo)
    {
        Render r;
        const double fs = take.sampleRate > 1000.0 ? take.sampleRate : 48000.0;
        Engine engine;
        engine.prepare (fs);
        MidiEventList out;
        out.reserve ((size_t) engine.maxEventsFor (64) + 16);
        const size_t n = take.audio.size();
        r.left.assign (n, 0.0f);
        r.right.assign (n, 0.0f);
        r.frames.reserve (n / 64 + 1);
        const size_t checkEvery = (size_t) (0.5 * fs);
        size_t nextCheck = checkEvery;
        for (size_t pos = 0; pos < n; pos += 64)
        {
            if (pos >= nextCheck)
            {
                nextCheck += checkEvery;
                if (cancel != nullptr && cancel->load (std::memory_order_relaxed))
                {
                    r.cancelled = true;
                    return r;
                }
            }
            const int len = (int) std::min<size_t> (64, n - pos);
            out.clear();
            engine.process (take.audio.data() + pos, len, s, out, r.left.data() + pos, r.right.data() + pos);
            r.frames.push_back (engine.harmonizerFrame());
        }
        if (! keepStereo)
        {
            for (size_t i = 0; i < n; ++i)
                r.left[i] = 0.5f * (r.left[i] + r.right[i]);
            r.right.clear();
            r.right.shrink_to_fit();
        }
        return r;
    }

    /** The voice notes the harmonizer played inside [a, b), counted per hop. */
    void countVoices (const Render& r, size_t a, size_t b, double fs, double a4, std::map<int, float>& hist)
    {
        for (size_t f = a / 64; f < r.frames.size() && f * 64 < b; ++f)
        {
            const Harmonizer::Frame& fr = r.frames[f];
            if (! fr.sounding || fr.periodSamples <= 1.0f)
                continue;
            const double played = 69.0 + 12.0 * std::log2 (fs / (double) fr.periodSamples / a4);
            for (int v = 0; v < fr.voiceCount; ++v)
                hist[(int) std::lround (played + (double) fr.semitones[v])] += 1.0f;
        }
    }

    double rms (const std::vector<float>& y, size_t a, size_t b) noexcept
    {
        double s = 0.0;
        b = std::min (b, y.size());
        for (size_t i = a; i < b; ++i)
            s += (double) y[i] * (double) y[i];
        return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
    }

    /** 2.2: the largest second difference in [a, b): high for a click, independent of the level
        around it (the old ratio to the window's RMS rose in every quiet bow-change gap). */
    double maxCurvature (const std::vector<float>& y, size_t a, size_t b) noexcept
    {
        b = std::min (b, y.size());
        double m = 0.0;
        for (size_t i = std::max<size_t> (a, 2); i < b; ++i)
            m = std::max (m, (double) std::abs (y[i] - 2.0f * y[i - 1] + y[i - 2]));
        return m;
    }

    /** Largest sample step relative to the RMS around it, in [a, b) (tools/harmonize.cpp's measure). */
    [[maybe_unused]] double jumpRatio (const std::vector<float>& y, size_t a, size_t b, double fs) noexcept
    {
        const size_t w = (size_t) (0.01 * fs);
        b = std::min (b, y.size());
        if (b <= a + 1)
            return 0.0;
        const double level = rms (y, a >= w ? a - w : 0, std::min (y.size(), b + w));
        if (level < 1.0e-7)
            return 0.0;
        double j = 0.0;
        for (size_t i = std::max<size_t> (a, 1); i < b; ++i)
            j = std::max (j, (double) std::abs (y[i] - y[i - 1]));
        return j / level;
    }

    double autocorrAt (const std::vector<float>& y, size_t a, size_t b, size_t lag) noexcept
    {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (size_t i = a; i + lag < b && i + lag < y.size(); ++i)
        {
            xy += (double) y[i] * (double) y[i + lag];
            xx += (double) y[i] * (double) y[i];
            yy += (double) y[i + lag] * (double) y[i + lag];
        }
        return xx > 0.0 && yy > 0.0 ? xy / std::sqrt (xx * yy) : 0.0;
    }

    /** Fundamental within +-40 cents of `expected` (lag of K periods), 0 if unclear (tools/harmonize.cpp). */
    double measureF0 (const std::vector<float>& y, size_t a, size_t b, double fs, double expected) noexcept
    {
        if (expected <= 0.0)
            return 0.0;
        const double t = fs / expected;
        const int k = std::max (1, std::min (16, (int) (0.02 * fs / t)));
        const size_t lo = (size_t) std::floor ((double) k * t * std::pow (2.0, -40.0 / 1200.0));
        const size_t hi = (size_t) std::ceil ((double) k * t * std::pow (2.0, 40.0 / 1200.0));
        if (lo < 2 || hi + 1 >= b - a)
            return 0.0;
        double best = -2.0;
        size_t lag = lo;
        for (size_t l = lo; l <= hi; ++l)
        {
            const double r = autocorrAt (y, a, b, l);
            if (r > best)
            {
                best = r;
                lag = l;
            }
        }
        const double rm = autocorrAt (y, a, b, lag - 1), rp = autocorrAt (y, a, b, lag + 1);
        const double d = rm - 2.0 * best + rp;
        const double frac = d < 0.0 ? std::max (-0.5, std::min (0.5, 0.5 * (rm - rp) / d)) : 0.0;
        return best > 0.5 ? (double) k * fs / ((double) lag + frac) : 0.0;
    }

    /** 2nd-order 150 Hz high-pass and 6 kHz low-pass, as the mix level measures. */
    std::vector<float> bandLimited (const std::vector<float>& x, double fs)
    {
        Biquad hp, lp;
        hp.setHighpass (fs, 150.0, 0.70710678);
        lp.setLowpass (fs, std::min (6000.0, 0.45 * fs), 0.70710678);
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i)
            y[i] = (float) lp.process (hp.process ((double) x[i]));
        return y;
    }

    double meanSquare (const std::vector<float>& y, size_t a, size_t b) noexcept
    {
        const double r = rms (y, a, b);
        return r * r;
    }

    /** The onset: the first 2 ms window from `from` on whose RMS reaches `levelDb`. */
    double onsetAt (const std::vector<float>& y, size_t from, size_t to, double fs, double levelDb) noexcept
    {
        const size_t w = std::max<size_t> (1, (size_t) (0.002 * fs));
        const double threshold = std::pow (10.0, levelDb / 20.0);
        for (size_t i = from; i + w <= std::min (to, y.size()); i += w / 2 + 1)
            if (rms (y, i, i + w) >= threshold)
                return (double) i / fs;
        return -1.0;
    }
}

int voicesAt69 (const Settings& s) noexcept
{
    const auto v = scale::voices (69, s.keyRoot, s.scaleMode, voicingMask (s), s.harmonyMode == HarmonyMode::Diatonic, true);
    return std::max (1, v.count);
}

void analyseSound (const SoundInputs& si, Result& r)
{
    const Inputs& in = *si.in;
    const auto& refs = *si.refs;
    const auto& usable = *si.usable;
    const Settings& before = in.before;
    const bool presetVoicing = before.triad;
    const double a4 = (double) std::min (std::max (before.a4Hz, kMinA4Hz), kMaxA4Hz);
    const auto cancelled = [&si] { return si.cancel != nullptr && si.cancel->load(); };

    r.soundBefore = SoundValues::of (before);
    r.soundAfter = r.soundBefore;
    r.soundVoicing = presetVoicing ? -1 : 0;

    const Curve formant0 = curve::sanitised (before.formantCurve, curve::kFormantLow, curve::kFormantHigh, curve::defaultFormant());
    const Curve hiCut0 = curve::sanitised (before.hiCutCurve, curve::kHiCutLowHz, curve::kHiCutHighHz, curve::defaultHiCut());

    const auto stepOf = [&in] (int t) { return in.takes[(size_t) t].id.step; };
    const auto openOf = [&in] (int t)
    {
        const Take& tk = in.takes[(size_t) t];
        if (tk.id.step == Step::eHigh)
            return kOpenNotes[kMaxStrings - 1];
        return tk.id.string >= 0 && tk.id.string < in.instrument.strings ? in.instrument.open[tk.id.string] : -1;
    };
    const auto noteWindow = [&in] (const RefNote& n, int t, size_t& a, size_t& b)
    {
        const Take& tk = in.takes[(size_t) t];
        const double s0 = n.tOn + 0.08, s1 = n.tOff - 0.04;
        if (s1 - s0 < 0.15)
            return false;
        a = (size_t) (s0 * tk.sampleRate);
        b = std::min (tk.audio.size(), (size_t) (s1 * tk.sampleRate));
        return b > a + (size_t) (0.1 * tk.sampleRate);
    };

    //==========================================================================
    // the dry atlas: the balance of the violin itself per semitone
    struct AtlasEntry { Bands sum {}; double seconds = 0.0; };
    std::map<int, AtlasEntry> atlasSum;
    std::map<std::pair<int, int>, AtlasEntry> atlasStringSum;   // 2.2: (open string, note)
    {
        struct DryWindow { int take; size_t a, b; int note; };
        std::vector<DryWindow> dry;
        std::map<int, double> perNote;
        for (size_t t = 0; t < in.takes.size(); ++t)
        {
            if (! usable[t])
                continue;
            for (const RefNote& n : refs[t])
            {
                size_t a = 0, b = 0;
                if (! noteWindow (n, (int) t, a, b))
                    continue;
                const double sec = (double) (b - a) / in.takes[t].sampleRate;
                if (perNote[n.note] >= 4.0)
                    continue;
                perNote[n.note] += sec;
                dry.push_back ({ (int) t, a, b, n.note });
            }
        }
        std::vector<Bands> powers (dry.size());
        parallelFor ((int) dry.size(), si.threads, [&] (int i)
        {
            const DryWindow& w = dry[(size_t) i];
            powers[(size_t) i] = bandPowers (in.takes[(size_t) w.take].audio, w.a, w.b, in.takes[(size_t) w.take].sampleRate);
        });
        for (size_t i = 0; i < dry.size(); ++i)
        {
            // the power average of the balances: each window normalised first
            const auto bal = balance (toDb (powers[i]));
            AtlasEntry& e = atlasSum[dry[i].note];
            AtlasEntry& es = atlasStringSum[{ openOf (dry[i].take), dry[i].note }];
            const double sec = (double) (dry[i].b - dry[i].a) / in.takes[(size_t) dry[i].take].sampleRate;
            for (size_t b = 0; b < (size_t) kBands; ++b)
            {
                e.sum[b] += sec * std::pow (10.0, (double) bal[b] / 10.0);
                es.sum[b] += sec * std::pow (10.0, (double) bal[b] / 10.0);
            }
            e.seconds += sec;
            es.seconds += sec;
        }
    }
    std::map<int, std::array<float, kBands>> atlas;
    for (const auto& [note, e] : atlasSum)
    {
        std::array<float, kBands> v {};
        for (size_t b = 0; b < (size_t) kBands; ++b)
            v[b] = (float) (10.0 * std::log10 (e.sum[b] / std::max (e.seconds, 1.0e-9) + 1.0e-30));
        atlas[note] = v;
    }
    std::map<std::pair<int, int>, std::array<float, kBands>> atlasString;
    for (const auto& [key, e] : atlasStringSum)
    {
        std::array<float, kBands> v {};
        for (size_t b = 0; b < (size_t) kBands; ++b)
            v[b] = (float) (10.0 * std::log10 (e.sum[b] / std::max (e.seconds, 1.0e-9) + 1.0e-30));
        atlasString[key] = v;
    }
    /** The reference of one voice note: exact within 2 semitones, extrapolated (weight 0.5) within 7. */
    const auto referenceOf = [&atlas] (int note, float& weight) -> const std::array<float, kBands>*
    {
        for (int d = 0; d <= 7; ++d)
            for (int sign : { 1, -1 })
            {
                const auto it = atlas.find (note + sign * d);
                if (it != atlas.end())
                {
                    weight = d <= 2 ? 1.0f : 0.5f;
                    return &it->second;
                }
                if (d == 0)
                    break;
            }
        weight = 0.0f;
        return nullptr;
    };

    /** 2.2: the same string's own tone within 2 semitones of the voice note (a brighter string
        must not make the voices look dull), else referenceOf. */
    const auto ownReferenceOf = [&atlasString, &referenceOf] (int open, int note, float& weight) -> const std::array<float, kBands>*
    {
        for (int d = 0; d <= 2; ++d)
            for (int sign : { 1, -1 })
            {
                const auto it = atlasString.find ({ open, note + sign * d });
                if (it != atlasString.end())
                {
                    weight = 1.0f;
                    return &it->second;
                }
                if (d == 0)
                    break;
            }
        return referenceOf (note, weight);
    };

    //==========================================================================
    // zones and their windows (longest notes first, up to 4 s each)
    std::vector<Window> windows;
    std::vector<ZoneWork> zones ((size_t) kZoneCount);
    for (int z = 0; z < kZoneCount; ++z)
    {
        ZoneWork& zw = zones[(size_t) z];
        zw.def = &kZones[z];
        const ZoneDef& d = kZones[z];
        zw.k0 = curve::value (formant0, (float) d.anchor);
        zw.c0 = curve::value (hiCut0, (float) d.anchor, true);

        for (int pass = 0; pass < 2 && zw.seconds < 0.6; ++pass)
        {
            struct Cand { int take; size_t a, b; int note; double sec; };
            std::vector<Cand> cands;
            for (size_t t = 0; t < in.takes.size(); ++t)
            {
                if (! usable[t] || openOf ((int) t) != d.open)
                    continue;
                const Step st = stepOf ((int) t);
                const bool wanted = pass == 0 ? ((st == Step::openLong && d.step1) || (st == Step::runDetache && d.step5)
                                                 || (st == Step::eHigh && d.step7))
                                              : st == Step::runLegato;   // the fallback
                if (! wanted)
                    continue;
                for (const RefNote& n : refs[t])
                {
                    size_t a = 0, b = 0;
                    if (n.note < d.lo || n.note > d.hi || ! noteWindow (n, (int) t, a, b))
                        continue;
                    cands.push_back ({ (int) t, a, b, n.note, (double) (b - a) / in.takes[t].sampleRate });
                }
            }
            std::stable_sort (cands.begin(), cands.end(), [] (const Cand& x, const Cand& y) { return x.sec > y.sec; });
            for (const Cand& c : cands)
            {
                if (zw.seconds >= 4.0)
                    break;
                Window w;
                w.take = c.take;
                w.zone = z;
                w.note = c.note;
                w.a = c.a;
                w.b = c.b;
                const double fs = in.takes[(size_t) c.take].sampleRate;
                if (zw.seconds + c.sec > 4.0)
                    w.b = w.a + (size_t) ((4.0 - zw.seconds) * fs);
                zw.seconds += (double) (w.b - w.a) / fs;
                zw.windows.push_back ((int) windows.size());
                windows.push_back (w);
                if (std::find (zw.takes.begin(), zw.takes.end(), c.take) == zw.takes.end())
                    zw.takes.push_back (c.take);
            }
        }
        zw.measured = zw.seconds >= 0.6;
    }

    // renders: (take, k) -> the statistics of that take's windows
    std::map<std::pair<int, int>, std::vector<WindowStats>> cache;
    const Settings& afterDet = si.afterDetection;
    int rendersDone = 0, rendersPlanned = 0;
    const auto renderAll = [&] (const std::vector<std::pair<int, float>>& items)
    {
        std::vector<std::vector<WindowStats>> out (items.size());
        parallelFor ((int) items.size(), si.threads, [&] (int i)
        {
            const int t = items[(size_t) i].first;
            const Take& tk = in.takes[(size_t) t];
            const Render rd = render (tk, renderSettings (afterDet, items[(size_t) i].second, presetVoicing), si.cancel, false);
            if (rd.cancelled)
                return;
            std::vector<WindowStats> stats (windows.size());
            for (size_t w = 0; w < windows.size(); ++w)
            {
                if (windows[w].take != t)
                    continue;
                stats[w].wet = bandPowers (rd.left, windows[w].a, windows[w].b, tk.sampleRate);
                countVoices (rd, windows[w].a, windows[w].b, tk.sampleRate, a4, stats[w].voices);
            }
            out[(size_t) i] = std::move (stats);
        });
        for (size_t i = 0; i < items.size(); ++i)
            cache[{ items[i].first, kKey (items[i].second) }] = std::move (out[i]);
        rendersDone += (int) items.size();
        if (si.progress)
            si.progress (0.8f * (float) rendersDone / (float) std::max (rendersPlanned, 1));
    };

    /** S, D, M, Du of a zone at (k, c) from the cached renders. */
    const auto indicesAt = [&] (ZoneWork& zw, float k, float c, std::array<float, kBands>* deltas) -> Indices
    {
        Indices ix;
        Bands wet {};
        double seconds = 0.0;
        std::map<int, float> hist;
        for (int wi : zw.windows)
        {
            const Window& w = windows[(size_t) wi];
            const auto it = cache.find ({ w.take, kKey (k) });
            if (it == cache.end() || it->second.empty())
                return ix;
            const WindowStats& st = it->second[(size_t) wi];
            const double sec = (double) (w.b - w.a);
            for (size_t b = 0; b < (size_t) kBands; ++b)
                wet[b] += st.wet[b] * sec;
            seconds += sec;
            for (const auto& [note, count] : st.voices)
                hist[note] += count;
        }
        if (seconds <= 0.0 || hist.empty())
            return ix;
        for (double& p : wet)
            p /= seconds;

        // the reference: the dry violin at the voices' own notes
        double total = 0.0, covered = 0.0;
        for (const auto& entry : hist)
            total += (double) entry.second;
        std::array<double, kBands> ref {}, own {};
        double refWeight = 0.0, ownWeight = 0.0;
        int lowestVoice = 999;
        for (const auto& [note, count] : hist)
        {
            if ((double) count >= 0.02 * total)
                lowestVoice = std::min (lowestVoice, note);
            float w = 0.0f, wo = 0.0f;
            if (const auto* ownRow = ownReferenceOf (zw.def->open, note, wo))
            {
                ownWeight += (double) (wo * count);
                for (size_t b = 0; b < (size_t) kBands; ++b)
                    own[b] += (double) (wo * count) * std::pow (10.0, (double) (*ownRow)[b] / 10.0);
            }
            const auto* atlasRow = referenceOf (note, w);
            if (atlasRow == nullptr)
                continue;
            covered += (double) (w * count);
            refWeight += (double) (w * count);
            for (size_t b = 0; b < (size_t) kBands; ++b)
                ref[b] += (double) (w * count) * std::pow (10.0, (double) (*atlasRow)[b] / 10.0);
        }
        zw.coverage = total > 0.0 ? (float) (covered / total) : 0.0f;
        if (refWeight <= 0.0)
            return ix;

        std::array<float, kBands> wetDb = toDb (wet);
        const auto wetBalOpen = balance (wetDb);   // 2.2: the voices as PSOLA makes them (render cut 16 kHz)
        for (size_t b = 0; b < (size_t) kBands; ++b)
            wetDb[b] += lowpassDb (centre ((int) b), (double) c) - lowpassDb (centre ((int) b), 16000.0);
        const auto wetBal = balance (wetDb);
        const double f0 = noteHz ((double) lowestVoice, a4);

        // 2.2: the dullness against the same string, without and with the high-cut
        if (ownWeight > 0.0)
        {
            double sumOpen = 0.0, sumCut = 0.0;
            int n = 0;
            for (size_t b = 0; b < (size_t) kBands; ++b)
            {
                const double fc = centre ((int) b);
                if (fc < 0.8 * f0 || fc < 2500.0 * 0.99 || fc > 8000.0 * 1.01)
                    continue;
                const double refDb = 10.0 * std::log10 (own[b] / ownWeight + 1.0e-30);
                sumOpen += (double) wetBalOpen[b] - refDb;
                sumCut += (double) wetBal[b] - refDb;
                ++n;
            }
            if (n > 0)
            {
                ix.dullOwn = (float) std::max (0.0, -sumOpen / n);
                ix.dullCut = (float) std::max (0.0, -sumCut / n) - ix.dullOwn;
                ix.dullCut = std::max (0.0f, ix.dullCut);
            }
        }

        double shrillMax = -1.0e9, dullSum = 0.0, thinSum = 0.0, mudSum = 0.0;
        int dullN = 0, thinN = 0, mudN = 0;
        std::array<float, kBands> delta {};
        for (size_t b = 0; b < (size_t) kBands; ++b)
        {
            const double fc = centre ((int) b);
            const float refDb = (float) (10.0 * std::log10 (ref[b] / refWeight + 1.0e-30));
            delta[b] = wetBal[b] - refDb;
            if (fc < 0.8 * f0)
            {
                delta[b] = 0.0f;
                continue;
            }
            if (fc >= 2500.0 * 0.99 && fc <= 8000.0 * 1.01)
            {
                shrillMax = std::max (shrillMax, (double) delta[b]);
                dullSum += (double) delta[b];
                ++dullN;
            }
            if (fc >= 315.0 * 0.99 && fc <= 800.0 * 1.01)
            {
                thinSum += (double) delta[b];
                ++thinN;
            }
            if (fc >= 100.0 * 0.99 && fc <= 250.0 * 1.01)
            {
                mudSum += (double) delta[b];
                ++mudN;
            }
        }
        ix.any = true;
        ix.shrill = dullN > 0 ? (float) std::max (0.0, shrillMax) : 0.0f;
        ix.dull = dullN > 0 ? (float) std::max (0.0, -dullSum / dullN) : 0.0f;
        ix.thin = thinN > 0 ? (float) std::max (0.0, -thinSum / thinN) : 0.0f;
        ix.muddy = mudN > 0 ? (float) std::max (0.0, mudSum / mudN) : 0.0f;
        if (deltas != nullptr)
            *deltas = delta;
        return ix;
    };
    const auto worst = [] (const Indices& ix) { return std::max (ix.shrill, std::max (ix.thin, ix.muddy)); };

    // phase 1: every take at the current values of its zones
    {
        std::vector<std::pair<int, float>> items;
        for (const ZoneWork& zw : zones)
            if (zw.measured)
                for (int t : zw.takes)
                    if (std::find (items.begin(), items.end(), std::make_pair (t, zw.k0)) == items.end())
                        items.push_back ({ t, zw.k0 });
        rendersPlanned = (int) items.size() * 2;
        renderAll (items);
    }
    if (cancelled())
        return;

    for (ZoneWork& zw : zones)
    {
        if (! zw.measured)
            continue;
        zw.atStart = indicesAt (zw, zw.k0, zw.c0, nullptr);
        zw.kAfter = zw.k0;
        zw.cAfter = zw.c0;
        if (! zw.atStart.any || zw.coverage < 0.6f)
        {
            zw.measured = zw.atStart.any && zw.coverage >= 0.6f;
            continue;
        }
        zw.needsSearch = worst (zw.atStart) > 3.0f;
        if (zw.needsSearch)
            for (float d : { -0.3f, -0.15f, 0.0f, 0.15f, 0.3f })
            {
                const float k = zw.k0 + d;
                if (k >= -1.0e-4f && k <= 1.0f + 1.0e-4f)
                    zw.ks.push_back (clampF (k, 0.0f, 1.0f));
            }
    }

    // phase 2: the candidate values of the zones with a problem
    {
        std::vector<std::pair<int, float>> items;
        for (const ZoneWork& zw : zones)
            if (zw.needsSearch)
                for (int t : zw.takes)
                    for (float k : zw.ks)
                        if (cache.find ({ t, kKey (k) }) == cache.end()
                            && std::find_if (items.begin(), items.end(),
                                             [t, k] (const std::pair<int, float>& p) { return p.first == t && kKey (p.second) == kKey (k); }) == items.end())
                            items.push_back ({ t, k });
        rendersPlanned = rendersDone + (int) items.size();
        renderAll (items);
    }
    if (cancelled())
        return;

    for (ZoneWork& zw : zones)
    {
        if (! zw.measured)
            continue;
        if (! zw.needsSearch)
        {
            zw.atEnd = indicesAt (zw, zw.k0, zw.c0, &zw.bandsAfter);
            continue;
        }
        std::vector<float> cs;
        if (zw.c0 < 2000.0f)
            cs.push_back (zw.c0);
        else
            for (double f : { 1.0, std::pow (2.0, -1.0 / 3.0), std::pow (2.0, -2.0 / 3.0), 0.5 })
            {
                const float c = (float) ((double) zw.c0 * f);
                if (c >= 2000.0f - 1.0e-3f && c <= 16000.0f)
                    cs.push_back (c);
            }

        float bestJ = 1.0e30f, bestK = zw.k0, bestC = zw.c0;
        Indices bestIx = zw.atStart;
        std::map<int, float> jOfK;   // the best J per k (over c), for the edge test
        for (float k : zw.ks)
            for (float c : cs)
            {
                const Indices ix = indicesAt (zw, k, c, nullptr);
                if (! ix.any)
                    continue;
                const float dk = k - zw.k0;
                const float dc = (float) std::log2 ((double) zw.c0 / (double) c);
                const float j = ix.shrill * ix.shrill + ix.thin * ix.thin + ix.muddy * ix.muddy + 0.25f * ix.dull * ix.dull
                              + 25.0f * dk * dk + 4.0f * dc * dc;
                const int key = kKey (k);
                if (jOfK.count (key) == 0 || j < jOfK[key])
                    jOfK[key] = j;
                if (j < bestJ)
                {
                    bestJ = j;
                    bestK = k;
                    bestC = c;
                    bestIx = ix;
                }
            }

        const float improvement = worst (zw.atStart) - worst (bestIx);
        if (improvement >= 1.5f && zw.def->applied)
        {
            zw.kAfter = clampF (std::round (bestK * 100.0f) / 100.0f, 0.0f, 1.0f);
            // to 50 Hz, but never above the old cut-off: the voices never get brighter
            zw.cAfter = std::abs (bestC - zw.c0) < 1.0f ? zw.c0 : std::min (std::round (bestC / 50.0f) * 50.0f, zw.c0);
            const float floorCut = std::max (2000.0f, 0.5f * zw.c0);
            if (zw.cAfter < floorCut - 1.0e-3f)
                zw.cAfter = std::min (zw.c0, std::ceil (floorCut / 50.0f) * 50.0f);
            zw.changed = std::abs (zw.kAfter - zw.k0) > 1.0e-4f || std::abs (zw.cAfter - zw.c0) > 1.0f;
            zw.atEnd = bestIx;
            indicesAt (zw, bestK, bestC, &zw.bandsAfter);
        }
        else
        {
            zw.atEnd = zw.atStart;
            indicesAt (zw, zw.k0, zw.c0, &zw.bandsAfter);
            if (zw.def->applied)
            {
                zw.kAfter = zw.k0;
                zw.cAfter = zw.c0;
            }
            else
            {
                zw.kAfter = bestK;   // reported only
                zw.cAfter = bestC;
            }
        }

        // the edges: the curve's own (k 0 / 1) and the safety limits (+-0.3, c0 / 2)
        if (! zw.ks.empty())
        {
            const int first = kKey (zw.ks.front()), last = kKey (zw.ks.back());
            if (kKey (bestK) == first && zw.ks.size() > 1 && bestK < 1.0e-3f
                && jOfK[first] < jOfK[kKey (zw.ks[1])])
                zw.kLimit = Limit::low;
            if (kKey (bestK) == last && zw.ks.size() > 1 && bestK > 1.0f - 1.0e-3f
                && jOfK[last] < jOfK[kKey (zw.ks[zw.ks.size() - 2])])
                zw.kLimit = Limit::high;
        }
        if (std::abs (std::abs (bestK - zw.k0) - 0.3f) < 1.0e-3f
            || (cs.size() > 1 && std::abs (bestC - cs.back()) < 1.0f && cs.size() == 4))
            zw.safetyEdge = zw.def->applied && improvement >= 1.5f;
        if (zw.kLimit != Limit::none && zw.def->applied && improvement >= 1.5f)
            zw.cutLimit = Limit::none;
    }

    //==========================================================================
    // findings of the zones
    const ZoneWork* gZone = &zones[0];
    for (ZoneWork& zw : zones)
    {
        const ZoneDef& d = *zw.def;
        if (! zw.measured)
        {
            if (zw.seconds >= 0.6 && zw.coverage < 0.6f)
                r.findings.push_back ({ "sound-coverage-" + std::to_string (d.anchor), "sound", Verdict::ok, 1,
                                        zoneName (d.anchor) + ": zu wenig Vergleichst\xc3\xb6ne gespielt \xe2\x80\x93 unver\xc3\xa4ndert.",
                                        format ("zone %d: dry reference covers only %.0f %% of the voice weight", d.anchor,
                                                (double) zw.coverage * 100.0), "{}" });
            continue;
        }
        const float residual = worst (zw.atEnd);
        if (d.applied && zw.needsSearch && ! zw.changed && residual > 3.0f)
        {
            const char* what = zw.atEnd.shrill >= zw.atEnd.thin && zw.atEnd.shrill >= zw.atEnd.muddy ? "schrill"
                             : (zw.atEnd.thin >= zw.atEnd.muddy ? "d\xc3\xbcnn" : "matschig");
            r.findings.push_back ({ "sound-unfixable-" + std::to_string (d.anchor), "sound", Verdict::parameter, 2,
                                    zoneName (d.anchor) + ": " + what + " um " + number (residual, 1)
                                    + " dB \xe2\x80\x93 mit Formant und High-Cut nicht behebbar.",
                                    zw.atEnd.shrill >= zw.atEnd.muddy
                                        ? "narrow excess in the high bands: an EQ (peak cut) on the voices would be needed"
                                        : "low-end excess on the voices: a low-cut on the voices would be needed", "{}" });
        }
        if (zw.safetyEdge)
            r.findings.push_back ({ "sound-safety-edge-" + std::to_string (d.anchor), "sound", Verdict::ok, 1,
                                    zoneName (d.anchor) + ": Sicherheitsgrenze erreicht \xe2\x80\x93 erneutes Einmessen kann weiter verbessern.",
                                    "the best value lies at the +-0.3 or c0/2 edge of one run", "{}" });
        // 2.2: dullness of the voices themselves (same string, without the cut); the cut's share apart
        if (zw.atEnd.dullOwn > 3.0f && d.applied)
            r.findings.push_back ({ "sound-dull-" + std::to_string (d.anchor), "sound", Verdict::ok, 1,
                                    zoneName (d.anchor) + ": Stimmen " + number (zw.atEnd.dullOwn, 1)
                                    + " dB dumpfer als die Geige auf derselben Saite (ohne High-Cut gemessen).",
                                    "voices duller than the same string's dry tone with the cut-off open (PSOLA)",
                                    format ("{\"dullDb\":%.2f,\"hiCutShareDb\":%.2f}", (double) zw.atEnd.dullOwn, (double) zw.atEnd.dullCut) });
        if (zw.atEnd.dullCut > 3.0f && d.applied)
            r.findings.push_back ({ "sound-hicut-" + std::to_string (d.anchor), "sound", Verdict::ok, 1,
                                    zoneName (d.anchor) + ": Der High-Cut (" + number (zw.cAfter / 1000.0f, 1) + " kHz) macht die Stimmen "
                                    + number (zw.atEnd.dullCut, 1) + " dB dunkler â klingen sie zu matt, den High-Cut dort "
                                    "etwas hÃ¶her stellen und nach GehÃ¶r vergleichen.",
                                    "high-cut share of the dullness against the same string; the calibration does not raise the cut-off",
                                    format ("{\"hiCutShareDb\":%.2f,\"cutHz\":%.0f}", (double) zw.atEnd.dullCut, (double) zw.cAfter) });
        if (! d.applied && zw.needsSearch && gZone->measured)
        {
            const float gK = gZone->kAfter, gC = gZone->cAfter;
            if (std::abs (zw.kAfter - gK) > 0.15f || std::abs (std::log2 (zw.cAfter / std::max (gC, 1.0f))) > 1.0f / 3.0f)
                r.findings.push_back ({ "curve-below-g3-" + std::to_string (d.anchor), "sound", Verdict::parameter, 2,
                                        "Kurve beginnt bei G3 \xe2\x80\x93 die tiefen Saiten teilen sich den Wert. Eine Erweiterung "
                                        "nach unten w\xc3\xa4re n\xc3\xb6tig (" + stringName (d.open) + ").",
                                        format ("best formant %.2f / cut-off %.0f Hz on the %d string against G3's %.2f / %.0f Hz; "
                                                "curve::sanitised clamps x to [55, 88]", (double) zw.kAfter, (double) zw.cAfter,
                                                d.open, (double) gK, (double) gC), "{}" });
        }
    }

    // --- the curves (4.4.5): untouched unless a zone changed
    bool anyChanged = false;
    for (const ZoneWork& zw : zones)
        anyChanged = anyChanged || (zw.def->applied && zw.changed);
    if (anyChanged)
    {
        Curve f, c;
        for (const ZoneWork& zw : zones)
        {
            if (! zw.def->applied || f.count >= Curve::kMaxPoints)
                continue;
            const float x = (float) zw.def->anchor;
            f.x[f.count] = x;
            f.y[f.count] = zw.changed ? zw.kAfter : curve::value (formant0, x);
            ++f.count;
            c.x[c.count] = x;
            c.y[c.count] = zw.changed ? zw.cAfter : curve::value (hiCut0, x, true);
            ++c.count;
        }
        r.soundAfter.formant = curve::sanitised (f, curve::kFormantLow, curve::kFormantHigh, curve::defaultFormant());
        r.soundAfter.hiCut = curve::sanitised (c, curve::kHiCutLowHz, curve::kHiCutHighHz, curve::defaultHiCut());
    }

    // --- the zones in the result
    for (const ZoneWork& zw : zones)
    {
        SoundZone z;
        z.anchor = zw.def->anchor;
        z.lo = (float) zw.def->lo;
        z.hi = (float) zw.def->hi;
        z.measured = zw.measured;
        z.changed = zw.def->applied && zw.changed;
        z.shrillBefore = zw.atStart.shrill;
        z.thinBefore = zw.atStart.thin;
        z.muddyBefore = zw.atStart.muddy;
        z.shrillDb = zw.atEnd.shrill;
        z.thinDb = zw.atEnd.thin;
        z.muddyDb = zw.atEnd.muddy;
        z.dullDb = zw.atEnd.dullOwn;
        z.dullCutDb = zw.atEnd.dullCut;
        z.kBefore = zw.k0;
        z.cutBefore = zw.c0;
        z.kAfter = zw.measured ? zw.kAfter : zw.k0;
        z.cutAfter = zw.measured ? zw.cAfter : zw.c0;
        z.kLimit = zw.kLimit;
        z.cutLimit = zw.cutLimit;
        z.coverage = zw.coverage;
        r.zones.push_back (z);
    }
    r.soundMeasured = false;
    for (const ZoneWork& zw : zones)
        r.soundMeasured = r.soundMeasured || (zw.measured && zw.def->applied);

    if (si.progress)
        si.progress (0.8f);
    if (cancelled())
        return;

    //==========================================================================
    // the mix level (4.4.6)
    Settings mixSettings = neutralised (afterDet);
    r.soundAfter.applyTo (mixSettings);
    mixSettings.triad = true;
    if (! presetVoicing)
    {
        mixSettings.voicing = 0;
        mixSettings.voicingEdited = false;
        mixSettings.harmonyMode = HarmonyMode::Diatonic;
    }
    mixSettings.keyFilter = false;
    mixSettings.audioHarmony = true;
    mixSettings.dryKill = true;
    mixSettings.harmonyGainDb = 0.0f;
    mixSettings.harmonyLevelCurve = curve::flat (0.0f);   // 2.2: measured flat, then filled per string
    mixSettings.midiChannel = 1;
    r.soundVoices = voicesAt69 (mixSettings);

    std::vector<int> mixTakes;
    for (size_t t = 0; t < in.takes.size(); ++t)
        if (usable[t] && (stepOf ((int) t) == Step::openLong || stepOf ((int) t) == Step::runDetache) && ! refs[t].empty())
            mixTakes.push_back ((int) t);
    if (in.professional)
        for (size_t t = 0; t < in.takes.size(); ++t)
            if (usable[t] && (stepOf ((int) t) == Step::openStaccato || stepOf ((int) t) == Step::runStaccato) && ! refs[t].empty())
                mixTakes.push_back ((int) t);

    struct MixStats
    {
        double wet = 0.0, dry = 0.0, seconds = 0.0;
        double peakWet = 0.0;            // with gain 0
        std::vector<float> wetL, wetR;   // kept for the peak with the dry signal and the clicks
        std::vector<float> mono;
        bool used = false;
    };
    std::vector<MixStats> mix (mixTakes.size());
    parallelFor ((int) mixTakes.size(), si.threads, [&] (int i)
    {
        const int t = mixTakes[(size_t) i];
        const Take& tk = in.takes[(size_t) t];
        Render rd = render (tk, mixSettings, si.cancel, true);
        if (rd.cancelled)
            return;
        MixStats& m = mix[(size_t) i];
        const bool levelTake = stepOf (t) == Step::openLong || stepOf (t) == Step::runDetache;
        if (levelTake)
        {
            const auto dryF = bandLimited (tk.audio, tk.sampleRate);
            const auto lF = bandLimited (rd.left, tk.sampleRate), rF = bandLimited (rd.right, tk.sampleRate);
            for (const RefNote& n : refs[(size_t) t])
            {
                size_t a = 0, b = 0;
                if (! noteWindow (n, t, a, b))
                    continue;
                const double sec = (double) (b - a) / tk.sampleRate;
                m.wet += sec * 0.5 * (meanSquare (lF, a, b) + meanSquare (rF, a, b));
                m.dry += sec * meanSquare (dryF, a, b);
                m.seconds += sec;
            }
            m.used = m.seconds > 0.0;
        }
        for (size_t k = 0; k < rd.left.size(); ++k)
            m.peakWet = std::max (m.peakWet, (double) std::max (std::abs (rd.left[k]), std::abs (rd.right[k])));
        m.mono.resize (rd.left.size());
        for (size_t k = 0; k < rd.left.size(); ++k)
            m.mono[k] = 0.5f * (rd.left[k] + rd.right[k]);
        if (! before.dryKill)
        {
            m.wetL = std::move (rd.left);
            m.wetR = std::move (rd.right);
        }
    });
    if (cancelled())
        return;

    double wetSum = 0.0, drySum = 0.0;
    std::vector<double> perStringWet ((size_t) in.instrument.strings, 0.0), perStringDry ((size_t) in.instrument.strings, 0.0);
    for (size_t i = 0; i < mixTakes.size(); ++i)
    {
        if (! mix[i].used)
            continue;
        wetSum += mix[i].wet;
        drySum += mix[i].dry;
        const int s = in.takes[(size_t) mixTakes[i]].id.string;
        if (s >= 0 && s < in.instrument.strings)
        {
            perStringWet[(size_t) s] += mix[i].wet;
            perStringDry[(size_t) s] += mix[i].dry;
        }
    }
    bool mixMeasured = wetSum > 0.0 && drySum > 0.0;
    float gainWanted = r.soundBefore.harmonyGainDb;
    Limit gainLimit = Limit::none;
    // 2.2: the level curve, one point per measured string, so that every string's voices sit as far
    // under the violin as the overall level puts them (0 where a string was not measured)
    std::vector<float> levelOf ((size_t) in.instrument.strings, 0.0f);
    std::vector<bool> levelMeasured ((size_t) in.instrument.strings, false);
    if (mixMeasured)
    {
        const float wetMinusDry = (float) (10.0 * std::log10 (wetSum / drySum));
        for (int s = 0; s < in.instrument.strings; ++s)
            if (perStringWet[(size_t) s] > 0.0 && perStringDry[(size_t) s] > 0.0)
            {
                const float d = (float) (10.0 * std::log10 (perStringWet[(size_t) s] / perStringDry[(size_t) s]));
                levelOf[(size_t) s] = roundHalf (clampF (wetMinusDry - d, curve::kLevelLowDb, curve::kLevelHighDb));
                levelMeasured[(size_t) s] = true;
            }
    }
    const auto levelOfTake = [&] (int t)
    {
        const int s = in.takes[(size_t) t].id.string;
        return s >= 0 && s < in.instrument.strings ? levelOf[(size_t) s] : 0.0f;
    };
    if (mixMeasured)
    {
        const float wetMinusDry = (float) (10.0 * std::log10 (wetSum / drySum));
        gainWanted = kMixTargetDb - wetMinusDry;
        float g = roundHalf (clampF (gainWanted, -24.0f, 6.0f));
        if (gainWanted > 6.0f)
        {
            gainLimit = Limit::high;
            r.findings.push_back ({ "mix-too-quiet", "sound", Verdict::parameter, 2,
                                    "Stimmen bleiben leiser als gew\xc3\xbcnscht (gew\xc3\xbcnscht " + signedNumber (gainWanted, 1)
                                    + " dB, m\xc3\xb6glich +6 dB).",
                                    format ("wanted harmonyGainDb %.1f beyond +6", (double) gainWanted), "{}" });
        }
        // the output must not clip
        bool lowered = false;
        for (int guard = 0; guard < 80; ++guard)
        {
            double peak = 0.0;
            for (size_t i = 0; i < mixTakes.size(); ++i)
            {
                const Take& tk = in.takes[(size_t) mixTakes[i]];
                const double lin = std::pow (10.0, (double) (g + levelOfTake (mixTakes[i])) / 20.0);
                if (before.dryKill)
                    peak = std::max (peak, mix[i].peakWet * lin);
                else
                    for (size_t k = 0; k < mix[i].wetL.size() && k < tk.audio.size(); ++k)
                        peak = std::max (peak, std::max (std::abs ((double) mix[i].wetL[k] * lin + (double) tk.audio[k]),
                                                         std::abs ((double) mix[i].wetR[k] * lin + (double) tk.audio[k])));
            }
            if (peak <= 0.89 || g <= -24.0f)
                break;
            g -= 0.5f;
            lowered = true;
        }
        if (lowered)
            r.findings.push_back ({ "output-peak", "sound", Verdict::setup, 2,
                                    "Ausgang w\xc3\xbcrde \xc3\xbc" "bersteuern \xe2\x80\x93 Pegel am Interface senken.",
                                    "harmony level lowered so that the output peak stays below -1 dBFS", "{}" });
        r.soundAfter.harmonyGainDb = g;

        // 2.2: the per-string level as a curve over the played pitch (points at the open strings)
        Curve level;
        for (int s = 0; s < in.instrument.strings && level.count < Curve::kMaxPoints; ++s)
            if (levelMeasured[(size_t) s])
            {
                level.x[level.count] = (float) in.instrument.open[s];
                level.y[level.count] = levelOf[(size_t) s];
                ++level.count;
                if ((size_t) s < r.strings.size())
                    r.strings[(size_t) s].harmonyLevelDb = levelOf[(size_t) s];
            }
        if (level.count > 0)
            r.soundAfter.level = curve::sanitised (level, curve::kLevelLowDb, curve::kLevelHighDb, curve::defaultLevel());

        std::vector<float> spread;
        for (int s = 0; s < in.instrument.strings; ++s)
            if (perStringWet[(size_t) s] > 0.0 && perStringDry[(size_t) s] > 0.0)
            {
                const float d = (float) (10.0 * std::log10 (perStringWet[(size_t) s] / perStringDry[(size_t) s]));
                spread.push_back (d);
                if ((size_t) s < r.strings.size())
                    r.strings[(size_t) s].wetMinusDryDb = d;
            }
        if (spread.size() >= 2)
        {
            const float range = *std::max_element (spread.begin(), spread.end()) - *std::min_element (spread.begin(), spread.end());
            if (range > 6.0f)
                r.findings.push_back ({ "mix-per-string", "sound", Verdict::ok, 1,
                                        "Stimmen-Pegel je Saite unterschiedlich (" + number (range, 1)
                                        + " dB) \xe2\x80\x93 die Pegel-Kurve gleicht die Saiten aus.",
                                        "wet minus dry differs by more than 6 dB between strings; harmonyLevelCurve compensates per string", "{}" });
        }
        r.soundMeasured = true;
    }

    // --- the changes of the harmonizer part
    for (const ZoneWork& zw : zones)
    {
        if (! zw.def->applied)
            continue;
        const std::string a = std::to_string (zw.def->anchor);
        Change c;
        c.key = "formantCurve@" + a;
        c.label = changeLabel (c.key);
        c.unit = "%";
        c.before = (double) zw.k0 * 100.0;
        c.after = (double) (zw.measured ? zw.kAfter : zw.k0) * 100.0;
        c.wanted = c.after;
        c.limit = zw.kLimit;
        c.measured = zw.measured;
        c.changed = zw.measured && zw.changed && std::abs (c.after - c.before) > 0.05;
        c.reason = ! zw.measured ? std::string ("nicht gemessen")
                 : (zw.needsSearch ? "schrill " + number (zw.atStart.shrill, 1) + " / d\xc3\xbcnn " + number (zw.atStart.thin, 1)
                                     + " / matschig " + number (zw.atStart.muddy, 1) + " dB"
                                   : std::string ("passt"));
        r.changes.push_back (c);

        Change h = c;
        h.key = "hiCutCurve@" + a;
        h.label = changeLabel (h.key);
        h.unit = "Hz";
        h.before = (double) zw.c0;
        h.after = (double) (zw.measured ? zw.cAfter : zw.c0);
        h.wanted = h.after;
        h.limit = zw.cutLimit;
        h.changed = zw.measured && zw.changed && std::abs (h.after - h.before) > 1.0;
        r.changes.push_back (h);
    }
    {
        Change c;
        c.key = "harmonyGainDb";
        c.label = changeLabel (c.key);
        c.unit = "dB";
        c.before = r.soundBefore.harmonyGainDb;
        c.after = r.soundAfter.harmonyGainDb;
        c.wanted = gainWanted;
        c.limit = gainLimit;
        c.measured = mixMeasured;
        c.changed = std::abs (c.after - c.before) > 1.0e-4;
        c.reason = mixMeasured ? "Stimmen " + number (-kMixTargetDb, 0) + " dB unter der Geige" : std::string ("nicht gemessen");
        r.changes.push_back (c);
    }
    // 2.2: the level curve at every open string
    for (int s = 0; s < in.instrument.strings; ++s)
    {
        const int open = in.instrument.open[s];
        Change c;
        c.key = "harmonyLevelCurve@" + std::to_string (open);
        c.label = changeLabel (c.key);
        c.unit = "dB";
        c.before = (double) curve::value (r.soundBefore.level, (float) open);
        c.after = (double) curve::value (r.soundAfter.level, (float) open);
        c.wanted = c.after;
        c.measured = levelMeasured[(size_t) s];
        c.changed = std::abs (c.after - c.before) > 1.0e-4;
        c.reason = c.measured ? "gleich laut wie die anderen Saiten" : std::string ("nicht gemessen");
        r.changes.push_back (c);
    }

    if (si.progress)
        si.progress (0.9f);
    if (! in.professional || cancelled())
        return;

    //==========================================================================
    // Profimodus extras (4.4.7): clicks at the bow changes, voice latency, voice pitch
    const auto zoneIndexOf = [] (int open, int note)
    {
        for (int z = 0; z < kZoneCount; ++z)
            if (kZones[z].open == open && note >= kZones[z].lo && note <= kZones[z].hi)
                return z;
        return -1;
    };
    std::vector<std::vector<float>> clickRatios ((size_t) kZoneCount);
    std::vector<int> clickCount ((size_t) kZoneCount, 0), boundaries ((size_t) kZoneCount, 0);
    for (size_t i = 0; i < mixTakes.size(); ++i)
    {
        const int t = mixTakes[i];
        const Step st = stepOf (t);
        if (st != Step::openStaccato && st != Step::runDetache && st != Step::runStaccato)
            continue;
        const Take& tk = in.takes[(size_t) t];
        const auto& wet = mix[i].mono;
        const auto& nr = refs[(size_t) t];
        const size_t w20 = (size_t) (0.02 * tk.sampleRate);
        for (size_t k = 1; k < nr.size(); ++k)
        {
            const RefNote& prev = nr[k - 1];
            const size_t at = (size_t) (nr[k].tOn * tk.sampleRate);
            const size_t m0 = (size_t) ((prev.tOn + 0.4 * (prev.tOff - prev.tOn)) * tk.sampleRate);
            const size_t m1 = (size_t) ((prev.tOn + 0.6 * (prev.tOff - prev.tOn)) * tk.sampleRate);
            if (at < w20 || m1 <= m0 + w20)
                continue;
            // 2.2: the sharpest bend of the waveform at the bow change against the steady tone's,
            // the voices' and the violin's apart; a quiet gap alone is no click
            const double steadyWet = maxCurvature (wet, m0, m1);
            const double steadyDry = maxCurvature (tk.audio, m0, m1);
            if (steadyWet <= 1.0e-7 || steadyDry <= 1.0e-7)
                continue;
            const double c = maxCurvature (wet, at - w20, at + w20) / steadyWet;
            const double cDry = maxCurvature (tk.audio, at - w20, at + w20) / steadyDry;
            const int z = zoneIndexOf (openOf (t), nr[k].note);
            if (z < 0)
                continue;
            ++boundaries[(size_t) z];
            clickRatios[(size_t) z].push_back ((float) c);
            if (c > 1.5 && c > 1.2 * cDry)
                ++clickCount[(size_t) z];
        }
    }

    // voice latency on the staccato strokes (ensemble off, so the analytic value applies)
    std::vector<std::vector<float>> latency ((size_t) kZoneCount), analytic ((size_t) kZoneCount);
    {
        Settings ls = mixSettings;
        ls.ensemble = 0.0f;
        ls.stereoSpread = 0.0f;
        std::vector<int> list;
        for (size_t t = 0; t < in.takes.size(); ++t)
            if (usable[t] && stepOf ((int) t) == Step::openStaccato && ! refs[t].empty())
                list.push_back ((int) t);
        std::vector<Render> renders (list.size());
        parallelFor ((int) list.size(), si.threads, [&] (int i)
        {
            renders[(size_t) i] = render (in.takes[(size_t) list[(size_t) i]], ls, si.cancel, false);
        });
        for (size_t i = 0; i < list.size(); ++i)
        {
            const int t = list[i];
            const Take& tk = in.takes[(size_t) t];
            if (renders[i].cancelled)
                return;
            Harmonizer h;
            h.prepare (tk.sampleRate);
            for (const RefNote& n : refs[(size_t) t])
            {
                const size_t a = (size_t) (std::max (0.0, n.tOn - 0.03) * tk.sampleRate);
                const size_t b = std::min (tk.audio.size(), (size_t) (n.tOff * tk.sampleRate));
                const size_t m0 = (size_t) ((n.tOn + 0.4 * (n.tOff - n.tOn)) * tk.sampleRate);
                const size_t m1 = (size_t) ((n.tOn + 0.6 * (n.tOff - n.tOn)) * tk.sampleRate) + 1;
                const double dryLevel = 20.0 * std::log10 (rms (tk.audio, m0, m1) + 1.0e-12);
                const double wetLevel = 20.0 * std::log10 (rms (renders[i].left, m0, m1) + 1.0e-12);
                const double dryOn = onsetAt (tk.audio, a, b, tk.sampleRate, dryLevel - 20.0);
                const double wetOn = onsetAt (renders[i].left, a, b + (size_t) (0.1 * tk.sampleRate), tk.sampleRate, wetLevel - 20.0);
                const int z = zoneIndexOf (openOf (t), n.note);
                if (dryOn < 0.0 || wetOn < 0.0 || z < 0 || wetLevel < -100.0)
                    continue;
                latency[(size_t) z].push_back ((float) ((wetOn - dryOn) * 1000.0));
                const float period = (float) (tk.sampleRate / noteHz ((double) n.note, a4));
                analytic[(size_t) z].push_back ((float) ((double) h.latencySamples (period) / tk.sampleRate * 1000.0));
            }
        }
    }

    // voice pitch on the legato runs: every voice alone, against the dry pitch shifted by its interval
    std::vector<std::vector<float>> pitchErr ((size_t) kZoneCount);
    {
        std::vector<int> list;
        for (size_t t = 0; t < in.takes.size(); ++t)
            if (usable[t] && stepOf ((int) t) == Step::runLegato && ! refs[t].empty())
                list.push_back ((int) t);
        std::vector<std::vector<std::pair<int, float>>> errs (list.size());
        parallelFor ((int) list.size(), si.threads, [&] (int i)
        {
            const int t = list[(size_t) i];
            const Take& tk = in.takes[(size_t) t];
            // 2.2: the voices' own accuracy, with full vibrato coupling: a coupling below 1 moves the
            // voices on purpose and is reported apart
            Settings coupled = mixSettings;
            coupled.vibratoCoupling = 1.0f;
            const Render rd = render (tk, coupled, si.cancel, false);
            if (rd.cancelled)
                return;
            Settings vs = coupled;
            vs.ensemble = 0.0f;
            vs.stereoSpread = 0.0f;
            for (int voice = 0; voice < 4; ++voice)
            {
                Harmonizer h;
                h.prepare (tk.sampleRate);
                std::vector<float> y (tk.audio.size(), 0.0f), l (64), rr (64);
                bool any = false;
                for (size_t pos = 0, f = 0; pos < tk.audio.size(); pos += 64, ++f)
                {
                    Harmonizer::Frame fr = rd.frames[std::min (f, rd.frames.size() - 1)];
                    const bool has = voice < fr.voiceCount;
                    any = any || has;
                    fr.voiceCount = has ? 1 : 0;
                    fr.semitones[0] = has ? fr.semitones[voice] : 0.0f;
                    h.setFrame (fr);
                    const int n = (int) std::min<size_t> (64, tk.audio.size() - pos);
                    h.process (tk.audio.data() + pos, l.data(), rr.data(), n, vs);
                    for (int k = 0; k < n; ++k)
                        y[pos + (size_t) k] = l[(size_t) k];
                }
                if (! any)
                    break;
                for (const RefNote& n : refs[(size_t) t])
                {
                    size_t a = 0, b = 0;
                    if (! noteWindow (n, t, a, b))
                        continue;
                    const size_t f = std::min ((a + b) / 2 / 64, rd.frames.size() - 1);
                    const Harmonizer::Frame& fr = rd.frames[f];
                    if (! fr.sounding || voice >= fr.voiceCount || fr.periodSamples <= 1.0f)
                        continue;
                    const double dryHz = measureF0 (tk.audio, a, b, tk.sampleRate, tk.sampleRate / (double) fr.periodSamples);
                    if (dryHz <= 0.0)
                        continue;
                    const double want = dryHz * std::pow (2.0, (double) fr.semitones[voice] / 12.0);
                    const double got = measureF0 (y, a, b, tk.sampleRate, want);
                    if (got > 0.0)
                        errs[(size_t) i].push_back ({ n.note, (float) std::abs (1200.0 * std::log2 (got / want)) });
                }
            }
        });
        for (size_t i = 0; i < list.size(); ++i)
            for (const auto& [note, cents] : errs[i])
            {
                const int z = zoneIndexOf (openOf (list[i]), note);
                if (z >= 0)
                    pitchErr[(size_t) z].push_back (cents);
            }
    }
    if (cancelled())
        return;

    // into the zones and the findings, per string
    for (size_t z = 0; z < (size_t) kZoneCount && z < r.zones.size(); ++z)
    {
        SoundZone& sz = r.zones[z];
        if (boundaries[z] > 0)
        {
            sz.clickShare = (float) clickCount[z] / (float) boundaries[z];
            sz.clickP90 = percentile (clickRatios[z], 90.0f);
        }
        if (! latency[z].empty())
            sz.voiceLatencyMs = median (latency[z]);
        if (! pitchErr[z].empty())
            sz.voicePitchP90Cents = percentile (pitchErr[z], 90.0f);
    }
    for (int s = 0; s < in.instrument.strings; ++s)
    {
        const int open = in.instrument.open[s];
        int clicks = 0, bounds = 0;
        std::vector<float> lat, ana, pitch;
        for (int z = 0; z < kZoneCount; ++z)
            if (kZones[z].open == open)
            {
                clicks += clickCount[(size_t) z];
                bounds += boundaries[(size_t) z];
                lat.insert (lat.end(), latency[(size_t) z].begin(), latency[(size_t) z].end());
                ana.insert (ana.end(), analytic[(size_t) z].begin(), analytic[(size_t) z].end());
                pitch.insert (pitch.end(), pitchErr[(size_t) z].begin(), pitchErr[(size_t) z].end());
            }
        if (bounds > 0 && (float) clicks > 0.1f * (float) bounds)
            r.findings.push_back ({ "clicks-" + std::to_string (open), "sound", Verdict::program, 3,
                                    "Knackser beim Bogenwechsel auf der " + stringName (open) + " (" + std::to_string (clicks)
                                    + " von " + std::to_string (bounds) + ").",
                                    "the voices' largest second difference at bow changes exceeds 1.5x their steady tone's and 1.2x the dry signal's ratio: "
                                    "a real discontinuity (e.g. the live-to-loop handoff in Harmonizer::capture)",
                                    format ("{\"clicks\":%d,\"boundaries\":%d}", clicks, bounds) });
        if (! lat.empty() && ! ana.empty() && median (lat) > median (ana) + 5.0f)
            r.findings.push_back ({ "voice-latency-" + std::to_string (open), "sound", Verdict::program, 2,
                                    "Die Stimmen kommen auf der " + stringName (open) + " " + number (median (lat), 1)
                                    + " ms nach der Geige (erwartet " + number (median (ana), 1) + " ms).",
                                    "measured voice onset later than Harmonizer::latencySamples by more than 5 ms",
                                    format ("{\"measuredMs\":%.2f,\"analyticMs\":%.2f}", (double) median (lat), (double) median (ana)) });
        if (! pitch.empty() && percentile (pitch, 90.0f) > 12.0f)
            r.findings.push_back ({ "voice-pitch-" + std::to_string (open), "sound", Verdict::program, 2,
                                    "Die Stimmen sind auf der " + stringName (open) + " unsauber (90 %: "
                                    + number (percentile (pitch, 90.0f), 0) + " Cent).",
                                    "voice pitch error P90 above 12 cents in the legato runs (vibrato coupling forced to 1)",
                                    format ("{\"p90Cents\":%.2f}", (double) percentile (pitch, 90.0f)) });
    }
    // 2.2: what the vibrato coupling does, as information (not an error of the voices)
    if (before.vibratoCoupling < 0.7f)
        r.findings.push_back ({ "vibrato-coupling", "sound", Verdict::ok, 1,
                                "Vibrato-Kopplung " + number (before.vibratoCoupling * 100.0f, 0) + " %: Die Stimmen folgen deinem Vibrato "
                                "und deiner Intonation nur zu diesem Teil. Klingen sie dagegen verstimmt, die Kopplung h\xc3\xb6her stellen.",
                                "voice pitch is measured with coupling 1; a lower coupling keeps the voices tempered on purpose",
                                format ("{\"vibratoCoupling\":%.2f}", (double) before.vibratoCoupling) });
    if (si.progress)
        si.progress (1.0f);
}

} // namespace detail
} // namespace calib
} // namespace vm
