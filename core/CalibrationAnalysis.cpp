// ViolinMIDI core - calibration: the passes over the takes, the reference notes,
// the metrics, the detection values, the dead zone and the orchestration of the
// analysis (see Calibration.h).
#include "Calibration.h"

#include "CalibrationInternal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace vm
{
namespace calib
{

//==============================================================================
// The calibrated values

SoundValues SoundValues::of (const Settings& s) noexcept
{
    SoundValues v;
    v.formant = s.formantCurve;
    v.hiCut = s.hiCutCurve;
    v.harmonyGainDb = s.harmonyGainDb;
    v.level = s.harmonyLevelCurve;
    return v;
}

void SoundValues::applyTo (Settings& s) const noexcept
{
    s.formantCurve = formant;
    s.hiCutCurve = hiCut;
    s.harmonyGainDb = harmonyGainDb;
    s.harmonyLevelCurve = level;
}

void copyCalibratedFields (const Settings& from, Settings& into) noexcept
{
    DetectionValues::of (from, 0.0f).applyTo (into);
    SoundValues::of (from).applyTo (into);
}

Settings neutralised (const Settings& before) noexcept
{
    Settings s = before;
    s.keyFilter = false;
    s.pentatonic = false;
    s.pentaFilter = false;
    s.pentaSustain = false;
    s.harmonySource = HarmonySource::FixedKey;
    s.freezeSolo = false;
    s.freezeHarmony = false;
    s.bowAssist = false;
    s.mpe = false;
    s.enabled = true;
    s.doubleString = false;   // 2.2: its restrictions (no jump guard, octave voices only) would hide what is measured
    s.piezoTame = 0.0f;       // 2.4: the adaptive piezo EQ follows the note; the harmonizer is measured without it
    s.lowPresenceDb = 0.0f;
    s.harmonyOffsetAudio = false;   // measure the baseline gain without the player's extra attenuation
    s.harmonyHall = false;          // measure the original audio voices, not their room or shortened fades
    return s;
}

//==============================================================================
// Helpers

namespace detail
{

float percentile (std::vector<float> values, float p, float fallback)
{
    if (values.empty())
        return fallback;
    std::sort (values.begin(), values.end());
    const double rank = (double) clampF (p, 0.0f, 100.0f) / 100.0 * (double) (values.size() - 1);
    const size_t lo = (size_t) std::floor (rank);
    const size_t hi = std::min (lo + 1, values.size() - 1);
    const double frac = rank - (double) lo;
    return (float) ((double) values[lo] + frac * ((double) values[hi] - (double) values[lo]));
}

float median (std::vector<float> values, float fallback)
{
    return percentile (std::move (values), 50.0f, fallback);
}

float roundHalf (float v) noexcept
{
    return std::round (v * 2.0f) * 0.5f;
}

float ceilTo (float v, float step) noexcept
{
    return std::ceil (v / step - 1.0e-4f) * step;
}

float clampF (float v, float lo, float hi) noexcept
{
    return std::min (std::max (v, lo), hi);
}

bool near (float a, float b, float tolerance) noexcept
{
    return std::abs (a - b) < tolerance;
}

float powerAverageDb (const std::vector<float>& db, const std::vector<float>* weights)
{
    double sum = 0.0, wsum = 0.0;
    for (size_t i = 0; i < db.size(); ++i)
    {
        const double w = weights != nullptr && i < weights->size() ? (double) (*weights)[i] : 1.0;
        sum += w * std::pow (10.0, (double) db[i] / 10.0);
        wsum += w;
    }
    return wsum > 0.0 && sum > 0.0 ? (float) (10.0 * std::log10 (sum / wsum)) : -120.0f;
}

void parallelFor (int count, int threads, const std::function<void (int)>& job)
{
    if (count <= 0)
        return;
    const int workers = std::min (std::max (threads, 1), count);
    if (workers == 1)
    {
        for (int i = 0; i < count; ++i)
            job (i);
        return;
    }

    std::atomic<int> next { 0 };
    const auto work = [&next, count, &job]
    {
        for (int i = next.fetch_add (1); i < count; i = next.fetch_add (1))
            job (i);
    };
    std::vector<std::thread> pool;
    pool.reserve ((size_t) workers - 1);
    for (int w = 1; w < workers; ++w)
        pool.emplace_back (work);
    work();
    for (auto& t : pool)
        t.join();
}

Settings probeBase (const Settings& before, int lowestNote) noexcept
{
    Settings s = neutralised (before);
    s.midiChannel = 1;
    s.lowestNote = std::min (std::max (lowestNote, kAbsLowestNote), 60);
    s.highestNote = Settings().highestNote;
    s.triad = false;
    s.audioHarmony = false;
    return s;
}

double prerollSec (const Take& take) noexcept
{
    return take.sampleRate > 0.0 ? (double) std::max (take.preroll, 0) / take.sampleRate : 0.0;
}

DetectionRun runDetection (const Take& take, const Settings& settings, const std::atomic<bool>* cancel)
{
    DetectionRun run;
    const double fs = take.sampleRate > 1000.0 ? take.sampleRate : 48000.0;
    Settings s = neutralised (settings);
    s.triad = false;
    s.audioHarmony = false;
    // 2.2: the musical release and overlap would move every note end to the next note-on
    s.releaseMs = 0.0f;
    s.overlapMs = 0.0f;
    const int channel = std::min (std::max (s.midiChannel, 1), 16) - 1;
    const double pre = prerollSec (take);

    Engine engine;
    engine.prepare (fs);
    run.trace.reserve (take.audio.size() / 64 + 16);
    engine.setTrace (&run.trace);
    MidiEventList out;
    out.reserve ((size_t) engine.maxEventsFor (256) + 16);

    // the bend of the channel over time, to split a note where its sounding pitch moves on
    struct Bend { double t; float semis; };
    std::vector<Bend> bends;
    float bendNow = 0.0f;
    const float range = s.bendRangeSemis;
    double openOn[128];
    for (double& v : openOn)
        v = -1.0;
    const auto closeNote = [&run, &openOn, &bends, pre] (int note, double t)
    {
        const double on = openOn[note];
        openOn[note] = -1.0;
        if (on < 0.0 || on < pre - 1.0e-9 || t <= on)
            return;
        // pieces of constant sounding semitone; a piece the bend only passes (< 25 ms) is no note
        std::vector<Span> pieces;
        float b = 0.0f;
        for (const Bend& e : bends)
            if (e.t <= on)
                b = e.semis;
        Span cur;
        cur.note = (int) std::lround ((float) note + b);
        cur.on = on;
        cur.noteOn = true;
        for (const Bend& e : bends)
        {
            if (e.t <= on || e.t >= t)
                continue;
            const int p = (int) std::lround ((float) note + e.semis);
            if (p == cur.note)
                continue;
            cur.off = e.t;
            pieces.push_back (cur);
            cur.note = p;
            cur.on = e.t;
            cur.noteOn = false;
        }
        cur.off = t;
        pieces.push_back (cur);
        // short pieces (< 25 ms) are passed through: the first joins the next, the others the one before
        std::vector<Span> kept;
        for (size_t i = 0; i < pieces.size(); ++i)
        {
            const Span& sp = pieces[i];
            if (pieces.size() > 1 && sp.off - sp.on < 0.025)
            {
                if (! kept.empty())
                {
                    kept.back().off = sp.off;
                    continue;
                }
                if (i + 1 < pieces.size())
                {
                    pieces[i + 1].on = sp.on;
                    pieces[i + 1].noteOn = true;
                    continue;
                }
            }
            if (! kept.empty() && kept.back().note == sp.note)
            {
                kept.back().off = sp.off;
                continue;
            }
            kept.push_back (sp);
        }
        run.spans.insert (run.spans.end(), kept.begin(), kept.end());
    };
    const auto handle = [&] (const MidiEvent& e, double t)
    {
        const int status = e.bytes[0] & 0xF0;
        if ((e.bytes[0] & 0x0F) != channel)
            return;
        const int note = e.bytes[1] & 0x7F;
        if (status == 0x90 && e.bytes[2] > 0)
        {
            if (openOn[note] >= 0.0)
                closeNote (note, t);
            openOn[note] = t;
        }
        else if (status == 0x80 || status == 0x90)
            closeNote (note, t);
        else if (status == 0xE0)
        {
            const int value = (e.bytes[1] & 0x7F) | ((e.bytes[2] & 0x7F) << 7);
            const float semis = (float) (value - 8192) / 8192.0f * range;
            if (std::abs (semis - bendNow) > 1.0e-4f)
            {
                bendNow = semis;
                bends.push_back ({ t, semis });
            }
        }
    };

    const size_t total = take.audio.size();
    const size_t checkEvery = (size_t) (0.5 * fs);
    size_t nextCheck = checkEvery;
    for (size_t pos = 0; pos < total; pos += 256)
    {
        if (pos >= nextCheck)
        {
            nextCheck += checkEvery;
            if (cancel != nullptr && cancel->load (std::memory_order_relaxed))
            {
                run.cancelled = true;
                return run;
            }
        }
        const int n = (int) std::min<size_t> (256, total - pos);
        out.clear();
        engine.process (take.audio.data() + pos, n, s, out);
        for (const MidiEvent& e : out)
            handle (e, (double) (pos + (size_t) std::max (e.sampleOffset, 0)) / fs);
    }
    out.clear();
    engine.shutdown (out);
    for (const MidiEvent& e : out)
        handle (e, (double) total / fs);
    for (int note = 0; note < 128; ++note)
        if (openOn[note] >= 0.0)
            closeNote (note, (double) total / fs);

    std::sort (run.spans.begin(), run.spans.end(), [] (const Span& a, const Span& b) { return a.on < b.on; });
    return run;
}

std::vector<MeasureRow> measure (const Take& take, const Settings& before, const std::atomic<bool>* cancel)
{
    Settings s = probeBase (before, before.lowestNote);
    s.inputGainDb = 0.0f;
    s.gateDb = -90.0f;     // the detector runs at every hop
    s.gateOffDb = -96.0f;
    const DetectionRun run = runDetection (take, s, cancel);
    std::vector<MeasureRow> rows;
    if (run.cancelled)
        return rows;

    const double pre = prerollSec (take);
    rows.reserve (run.trace.size());
    for (const Engine::TraceRow& t : run.trace)
    {
        if (t.timeSec < pre)
            continue;
        MeasureRow r;
        r.t = t.timeSec;
        r.levelDb0 = t.levelDb;
        r.pitch = t.pitch;
        r.clarity = t.clarity;
        r.hintClarity = t.hintClarity;
        r.voiced = t.voiced;
        r.doubt = t.octaveDoubt;
        rows.push_back (r);
    }
    return rows;
}

namespace
{
    bool octaveLike (int interval) noexcept
    {
        const int a = std::abs (interval);
        return a == 12 || a == 19 || a == 24;
    }

    /** The level of the hop at or just before t. */
    float levelAt (const std::vector<Engine::TraceRow>& trace, double t) noexcept
    {
        if (trace.empty())
            return -120.0f;
        const auto it = std::lower_bound (trace.begin(), trace.end(), t,
                                          [] (const Engine::TraceRow& r, double v) { return r.timeSec < v; });
        if (it == trace.end())
            return trace.back().levelDb;
        return it->levelDb;
    }

    float minLevelBetween (const std::vector<Engine::TraceRow>& trace, double a, double b) noexcept
    {
        float m = 1.0e9f;
        auto it = std::lower_bound (trace.begin(), trace.end(), a,
                                    [] (const Engine::TraceRow& r, double v) { return r.timeSec < v; });
        for (; it != trace.end() && it->timeSec <= b; ++it)
            m = std::min (m, it->levelDb);
        return m < 1.0e8f ? m : levelAt (trace, a);
    }

    float maxLevelBetween (const std::vector<Engine::TraceRow>& trace, double a, double b) noexcept
    {
        float m = -1.0e9f;
        auto it = std::lower_bound (trace.begin(), trace.end(), a,
                                    [] (const Engine::TraceRow& r, double v) { return r.timeSec < v; });
        for (; it != trace.end() && it->timeSec <= b; ++it)
            m = std::max (m, it->levelDb);
        return m > -1.0e8f ? m : levelAt (trace, a);
    }

    /** Share of the hops in [a, b] that carry a clear tone near `note` (or an octave of it). */
    float clearShare (const std::vector<Engine::TraceRow>& trace, double a, double b, int note) noexcept
    {
        int all = 0, clear = 0;
        auto it = std::lower_bound (trace.begin(), trace.end(), a,
                                    [] (const Engine::TraceRow& r, double v) { return r.timeSec < v; });
        for (; it != trace.end() && it->timeSec <= b; ++it)
        {
            ++all;
            if (! it->voiced || it->clarity < 0.8f)
                continue;
            const float d = std::abs (it->pitch - (float) note);
            if (d < 0.6f || std::abs (d - 12.0f) < 0.6f)
                ++clear;
        }
        return all > 0 ? (float) clear / (float) all : 0.0f;
    }

    bool legatoTake (const TakeId& id) noexcept
    {
        return id.step == Step::runLegato || (id.step == Step::eHigh && id.variant == 0);
    }
}

EvalDetail evaluateDetail (const Take& take, const std::vector<RefNote>& refsIn, const Settings& candidate,
                           const std::atomic<bool>* cancel)
{
    EvalDetail d;
    const DetectionRun run = runDetection (take, candidate, cancel);
    if (run.cancelled)
    {
        d.cancelled = true;
        return d;
    }

    std::vector<RefNote> refs = refsIn;
    std::sort (refs.begin(), refs.end(), [] (const RefNote& a, const RefNote& b) { return a.tOn < b.tOn; });
    const auto& spans = run.spans;
    const float out = candidate.gateOffDb;
    const bool strokes = take.id.step == Step::openShort || take.id.step == Step::openStaccato;
    constexpr double kNear = 0.04;

    d.m.notes = (int) refs.size();

    // --- every span against the references
    for (const Span& s : spans)
    {
        const double length = s.off - s.on;
        bool nearAny = false, matched = false;
        for (const RefNote& r : refs)
        {
            if (r.tOn - kNear < s.off && r.tOff + kNear > s.on)
            {
                nearAny = true;
                if (r.note == s.note)
                    matched = true;
            }
        }
        if (! nearAny)
        {
            // a clear tone nobody asked for (a wrong string) is not a ghost note
            if (! (length >= 0.06 && clearShare (run.trace, s.on, s.off, s.note) >= 0.6f))
            {
                ++d.m.spurious;
                d.spuriousPeakDb.push_back (maxLevelBetween (run.trace, s.on, s.off));
            }
            continue;
        }
        if (matched)
            continue;

        // the reference this span starts in (or the last one before it), and the next one
        int current = -1;
        for (size_t i = 0; i < refs.size(); ++i)
            if (refs[i].tOn - kNear <= s.on)
                current = (int) i;
        const RefNote* cur = current >= 0 ? &refs[(size_t) current] : nullptr;
        const RefNote* nxt = current + 1 < (int) refs.size() ? &refs[(size_t) (current + 1)] : nullptr;
        if (cur == nullptr && ! refs.empty())
        {
            nxt = &refs[0];
        }

        bool octave = false;
        for (const RefNote& r : refs)
            if (r.tOn < s.off && r.tOff > s.on && octaveLike (s.note - r.note))
            {
                octave = true;
                ++d.m.octaveErrors;
                Event e;
                e.time = s.on;
                e.note = s.note;
                e.expected = r.note;
                d.octaveEvents.push_back (e);
                if (s.on - r.tOn <= 0.12)
                    ++d.octaveOnset;
                else
                    ++d.octaveInside;
            }

        // the jump guard's blips: short, far from the note before and after, early in a note
        if (cur != nullptr && length < 0.08 && s.on - cur->tOn <= 0.2 && s.on >= cur->tOn - kNear)
        {
            const int a = std::abs (s.note - cur->note);
            const int b = nxt != nullptr ? std::abs (s.note - nxt->note) : 99;
            if (a >= 5 && b >= 5)
            {
                Blip bl;
                bl.on = s.on;
                bl.duration = length;
                bl.sinceNoteStart = std::max (0.0, s.on - cur->tOn);
                bl.interval = a;   // the leap away from the note it interrupts
                d.blips.push_back (bl);
            }
        }
        if (octave)
            continue;

        // a short note during a slurred change of note
        if (legatoTake (take.id) && s.noteOn && length < 0.05 && cur != nullptr && nxt != nullptr && ! nxt->separated
            && s.on >= cur->tOff - 0.06 && s.on <= nxt->tOn + 0.06)
        {
            ++d.m.glissBlips;
            continue;
        }

        double overlap = 0.0;
        for (const RefNote& r : refs)
            overlap = std::max (overlap, std::min (s.off, r.tOff) - std::max (s.on, r.tOn));
        if (overlap >= 0.025 || length >= 0.025)
            ++d.m.wrongNotes;
    }

    // --- every reference
    for (size_t i = 0; i < refs.size(); ++i)
    {
        const RefNote& r = refs[i];
        const double length = r.tOff - r.tOn;
        std::vector<const Span*> same;
        for (const Span& s : spans)
            if (s.note == r.note && s.on < r.tOff && s.off > r.tOn - kNear)
                same.push_back (&s);

        bool covered = false;
        if (length >= 0.06)
        {
            const double a = r.tOn + std::min (0.06, 0.5 * length), b = r.tOff;
            double sum = 0.0;
            for (const Span* s : same)
                sum += std::max (0.0, std::min (b, s->off) - std::max (a, s->on));
            covered = b > a ? sum / (b - a) >= 0.5 : ! same.empty();
            if (! covered)
                ++d.m.missed;
        }
        else
            covered = ! same.empty();

        // the span that starts this note (not the end of the one before)
        const Span* first = nullptr;
        for (const Span* sp : same)
            if (sp->on >= r.tOn - kNear)
            {
                first = sp;
                break;
            }
        if (covered && first != nullptr)
        {
            const float latency = (float) ((first->on - r.tOn) * 1000.0);
            d.latencyMs.push_back (latency);
            d.latencySumMs += (double) latency;
            ++d.latencyCount;

            if (strokes)
            {
                const Span* last = same.back();
                const bool nextSameStarts = i + 1 < refs.size() && refs[i + 1].note == r.note && refs[i + 1].tOn < last->off;
                if (! nextSameStarts && last->on < r.tOff)
                    d.hangMs.push_back ((float) ((last->off - r.tOff) * 1000.0));
            }
        }

        // a note of the right pitch ended early: pitch lost (level still above Out), Out too high,
        // or another note took over (a wrong note: not the bridge's or Out's business)
        for (const Span* s : same)
            if (s->off < r.tOff - kNear && s->off > r.tOn + kNear)
            {
                // 2.2: a new stroke of the same note right where this one ends (the tracker's re-attack) is a
                // re-strike, not a dropout; a note that comes back later is a real gap
                bool restrike = false;
                for (const Span& o : spans)
                    restrike = restrike || (&o != s && o.note == s->note && std::abs (o.on - s->off) <= 0.002);
                if (restrike)
                {
                    ++d.restrikes;
                    continue;
                }
                bool takenOver = false;
                for (const Span& o : spans)
                    takenOver = takenOver || (o.note != s->note && std::abs (o.on - s->off) <= 0.005);
                if (takenOver)
                    ++d.interruptions;
                else if (levelAt (run.trace, s->off) >= out)
                    ++d.pitchDropouts;
                else
                    ++d.outDropouts;
            }

        // two separated strokes of the same note heard as one
        if (i + 1 < refs.size() && refs[i + 1].note == r.note && refs[i + 1].separated)
        {
            const RefNote& n = refs[i + 1];
            for (const Span& s : spans)
                if (s.note == r.note && s.on < n.tOn - 0.02 && s.off > n.tOn + 0.05 && s.on < r.tOff)
                {
                    ++d.m.missedRetriggers;
                    const float dip = std::min (r.sustainDb0, n.sustainDb0) + candidate.inputGainDb
                                      - minLevelBetween (run.trace, r.tOff, n.tOn);
                    d.retriggerDips.push_back (dip);
                    break;
                }
        }
    }

    d.m.dropouts = d.pitchDropouts + d.outDropouts + d.interruptions;
    d.spuriousCount = d.m.spurious;
    d.m.latencyMedianMs = median (d.latencyMs);
    d.m.latencyP90Ms = percentile (d.latencyMs, 90.0f);
    d.m.hangMedianMs = median (d.hangMs);
    d.m.hangP90Ms = percentile (d.hangMs, 90.0f);
    return d;
}

int score (const Metrics& m) noexcept
{
    return 4 * m.octaveErrors + 3 * m.wrongNotes + 3 * m.dropouts + 2 * m.missed + 2 * m.spurious
         + m.missedRetriggers + m.glissBlips;
}

void add (Metrics& sum, const Metrics& m) noexcept
{
    sum.notes += m.notes;
    sum.missed += m.missed;
    sum.octaveErrors += m.octaveErrors;
    sum.wrongNotes += m.wrongNotes;
    sum.glissBlips += m.glissBlips;
    sum.dropouts += m.dropouts;
    sum.spurious += m.spurious;
    sum.missedRetriggers += m.missedRetriggers;
}

Metrics combine (const std::vector<const EvalDetail*>& parts)
{
    Metrics m;
    std::vector<float> latency, hang;
    for (const EvalDetail* d : parts)
    {
        add (m, d->m);
        latency.insert (latency.end(), d->latencyMs.begin(), d->latencyMs.end());
        hang.insert (hang.end(), d->hangMs.begin(), d->hangMs.end());
    }
    m.latencyMedianMs = median (latency);
    m.latencyP90Ms = percentile (latency, 90.0f);
    m.hangMedianMs = median (hang);
    m.hangP90Ms = percentile (hang, 90.0f);
    return m;
}

} // namespace detail

//==============================================================================
// The public pieces

std::vector<MeasureRow> measurePass (const Take& take, const Settings& before)
{
    return detail::measure (take, before, nullptr);
}

std::vector<RefNote> referenceNotes (const std::vector<MeasureRow>& rows, const Take& take, const Instrument& in,
                                     float noiseDb0)
{
    std::vector<RefNote> notes;
    if (take.id.step == Step::silence || take.id.step == Step::doubleStop || take.skipped || rows.size() < 4)
        return notes;   // 2.2: the double stops have no reference yet

    const Goal goal = goalFor (take.id, in);
    const bool openString = take.id.step == Step::openLong || take.id.step == Step::openShort
                         || take.id.step == Step::openStaccato;
    const int open = openString && take.id.string >= 0 && take.id.string < in.strings ? in.open[take.id.string] : -1;
    const double dt = rows.size() > 1 ? std::max (1.0e-4, rows[1].t - rows[0].t) : 64.0 / 48000.0;
    const float validLevel = noiseDb0 + 15.0f;

    // 1-2: runs of clear hops at a steady pitch (up to two unclear hops inside are bridged)
    struct Run { size_t a = 0, b = 0; float pitch = 0; };
    std::vector<Run> runs;
    {
        bool open_ = false;
        size_t start = 0, last = 0;
        std::vector<float> pitches, window;
        const auto close = [&]
        {
            if (open_ && rows[last].t - rows[start].t + dt >= 0.025)
            {
                Run r;
                r.a = start;
                r.b = last;
                r.pitch = detail::median (pitches);
                runs.push_back (r);
            }
            open_ = false;
            pitches.clear();
        };
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const MeasureRow& h = rows[i];
            const bool valid = h.voiced && h.clarity >= 0.8f && h.levelDb0 >= validLevel;
            if (valid)
            {
                bool extend = open_ && i - last <= 3;
                if (extend)
                {
                    // the running median of the run's last 100 ms
                    window.assign (pitches.end() - (long) std::min<size_t> (pitches.size(), 75), pitches.end());
                    const float m = detail::median (window);
                    extend = std::abs (h.pitch - m) <= 0.35f;
                }
                if (! extend)
                {
                    close();
                    open_ = true;
                    start = i;
                }
                last = i;
                pitches.push_back (h.pitch);
            }
            else if (open_ && i - last > 2)
                close();
        }
        close();
    }

    // 3: the range of the take; an octave-like interval outside it is folded in
    // open strings: up to 75 cents off (a string tuned down is measured, not dropped); runs: the
    // goal's range and half a semitone
    const auto inRange = [&goal, openString] (float p)
    {
        const float tol = openString ? 0.25f : 0.5f;
        return p >= goal.lowNote - tol && p <= goal.highNote + tol;
    };
    struct Note { size_t a = 0, b = 0; int note = 0; bool folded = false; };
    std::vector<Note> kept;
    for (const Run& r : runs)
    {
        Note n;
        n.a = r.a;
        n.b = r.b;
        float p = r.pitch;
        if (! inRange (p))
        {
            bool found = false;
            for (float shift : { 12.0f, 19.0f, 24.0f, -12.0f })
                if (inRange (p - shift) && std::abs (p - shift - std::round (p - shift)) <= 0.4f)
                {
                    p -= shift;
                    found = true;
                    break;
                }
            if (! found)
                continue;
            n.folded = true;
        }
        n.note = openString ? open : (int) std::lround (p);
        kept.push_back (n);
    }

    // The runs are stepwise scales: a short note far from both neighbours is the detector's
    // (or the bow's) blip, not a played note - the jump guard's target, so not in the reference.
    if (! openString)
    {
        std::vector<Note> clean;
        for (size_t i = 0; i < kept.size(); ++i)
        {
            const Note& n = kept[i];
            const bool shortNote = rows[n.b].t - rows[n.a].t + dt < 0.08;
            const bool farBefore = i == 0 || std::abs (n.note - kept[i - 1].note) >= 5;
            const bool farAfter = i + 1 >= kept.size() || std::abs (n.note - kept[i + 1].note) >= 5;
            if (shortNote && farBefore && farAfter && kept.size() > 1)
                continue;
            clean.push_back (n);
        }
        kept.swap (clean);
    }

    // 4: the same semitone across a gap without a re-bow dip is one note (a scratch at a bow
    // change keeps the level up but loses the pitch; the bridge's range is up to 200 ms)
    // the bowed level of a note: the median of the hops within 10 dB of its loud part, so a
    // ringing tail after the bow leaves the string does not pull it down
    const auto medianLevel = [&rows] (size_t a, size_t b)
    {
        std::vector<float> v;
        for (size_t i = a; i <= b && i < rows.size(); ++i)
            v.push_back (rows[i].levelDb0);
        const float loud = detail::percentile (v, 90.0f, -120.0f);
        std::vector<float> bowed;
        for (float x : v)
            if (x >= loud - 10.0f)
                bowed.push_back (x);
        return detail::median (bowed, -120.0f);
    };

    // 2.2: a run also splits where the level dips 9 dB under the bowed level of both sides and
    // comes back (a new stroke on a string that keeps a clear pitch through the bow change); a
    // free decay that does not come back stays one note
    {
        std::vector<Note> split;
        for (const Note& whole : kept)
        {
            Note n = whole;
            for (int guard = 0; guard < 64; ++guard)
            {
                const float bowed = medianLevel (n.a, n.b);
                size_t cut = 0;
                for (size_t i = n.a + 1; i < n.b && cut == 0; ++i)
                {
                    if (rows[i].levelDb0 >= bowed - 9.0f)
                        continue;
                    // the lowest point of this dip, then a rise back to within 6 dB of the bowed level
                    size_t low = i, j = i;
                    for (; j <= n.b && rows[j].levelDb0 < bowed - 6.0f; ++j)
                        if (rows[j].levelDb0 < rows[low].levelDb0)
                            low = j;
                    if (j > n.b)
                        break;                                  // no rise: the end of the note
                    const bool longEnough = rows[low].t - rows[n.a].t >= 0.04 && rows[n.b].t - rows[low].t >= 0.04;
                    if (longEnough && std::min (medianLevel (n.a, low), medianLevel (low, n.b)) - rows[low].levelDb0 >= 9.0f)
                        cut = low;
                    i = j;
                }
                if (cut == 0)
                    break;
                Note left = n;
                left.b = cut;
                split.push_back (left);
                n.a = cut;
            }
            split.push_back (n);
        }
        kept.swap (split);
    }
    std::vector<Note> merged;
    for (const Note& n : kept)
    {
        if (! merged.empty())
        {
            Note& p = merged.back();
            const double gap = rows[n.a].t - rows[p.b].t;
            if (p.note == n.note && gap <= 0.200)
            {
                float lowest = 1.0e9f;
                for (size_t i = p.b; i <= n.a; ++i)
                    lowest = std::min (lowest, rows[i].levelDb0);
                const float sustain = std::min (medianLevel (p.a, p.b), medianLevel (n.a, n.b));
                if (sustain - lowest < 9.0f)
                {
                    p.b = n.b;
                    p.folded = p.folded && n.folded;
                    continue;
                }
            }
        }
        merged.push_back (n);
    }

    // 5: start, end and separation from the level
    for (size_t k = 0; k < merged.size(); ++k)
    {
        const Note& n = merged[k];
        RefNote r;
        r.note = n.note;
        r.folded = n.folded;
        r.sustainDb0 = medianLevel (n.a, n.b);

        size_t on = n.a;
        if (rows[on].levelDb0 < r.sustainDb0 - 20.0f)
        {
            while (on < n.b && rows[on].levelDb0 < r.sustainDb0 - 20.0f)
                ++on;
        }
        else
        {
            const size_t limit = k > 0 ? merged[k - 1].b + 1 : 0;
            while (on > limit && rows[n.a].t - rows[on - 1].t <= 0.08
                   && rows[on - 1].levelDb0 >= r.sustainDb0 - 20.0f && rows[on - 1].levelDb0 <= rows[on].levelDb0 + 0.5f)
                --on;
        }
        r.tOn = rows[on].t;

        // a slurred change to another note ends this one where the next begins
        const bool legatoNext = k + 1 < merged.size() && merged[k + 1].note != n.note
                                && rows[merged[k + 1].a].t - rows[n.b].t <= 0.030;
        if (legatoNext)
            r.tOff = rows[n.b].t;
        else
        {
            size_t off = n.a;
            for (size_t i = n.a; i <= n.b; ++i)
                if (rows[i].levelDb0 >= r.sustainDb0 - 6.0f)
                    off = i;
            r.tOff = std::max (rows[off].t, r.tOn + dt);
        }

        float before = 1.0e9f;
        bool any = false;
        for (size_t i = on; i-- > 0 && rows[i].t >= r.tOn - 0.030;)
        {
            before = std::min (before, rows[i].levelDb0);
            any = true;
        }
        r.separated = ! any || before < r.sustainDb0 - 15.0f;
        notes.push_back (r);
    }
    return notes;
}

Metrics evaluate (const Take& take, const std::vector<RefNote>& refs, const Settings& candidate, double* cpuSec)
{
    const auto start = std::chrono::steady_clock::now();
    const detail::EvalDetail d = detail::evaluateDetail (take, refs, candidate, nullptr);
    if (cpuSec != nullptr)
        *cpuSec = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    return d.m;
}

float pickSmallestMinimal (const std::vector<float>& candidates, const std::function<int (float)>& errorsFor,
                           int marginSteps, Limit& limit, int* evaluated, float current)
{
    limit = Limit::none;
    if (evaluated != nullptr)
        *evaluated = 0;
    if (candidates.empty())
        return 0.0f;

    int best = -1, bestIndex = 0, cleanInARow = 0, count = 0, lastErrors = 0, atCurrent = -1;
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        const int e = errorsFor (candidates[i]);
        ++count;
        lastErrors = e;
        if (current >= 0.0f && detail::near (candidates[i], current))
            atCurrent = e;
        if (best < 0 || e < best)
        {
            best = e;
            bestIndex = (int) i;
        }
        cleanInARow = e == 0 ? cleanInARow + 1 : 0;
        if (cleanInARow >= 2)
            break;
    }
    if (evaluated != nullptr)
        *evaluated = count;
    if (count == (int) candidates.size() && lastErrors > 0)
        limit = Limit::high;
    const int index = std::min (bestIndex + std::max (marginSteps, 0), (int) candidates.size() - 1);
    if (current < 0.0f)
        return candidates[(size_t) index];

    // 2.2: measured error-free values: the smallest + the margin, as before. While errors remain at
    // every value, the current value stays unless a candidate has fewer errors (no evidence, no
    // change), and the protection is never lowered.
    if (best == 0)
        return candidates[(size_t) index];
    if (atCurrent < 0)
    {
        atCurrent = errorsFor (current);
        ++count;
        if (evaluated != nullptr)
            *evaluated = count;
    }
    if (best >= atCurrent)
        return current;
    return std::max (candidates[(size_t) index], current);
}

float deadZoneFrom (const std::vector<CameraSample>& camera, const std::vector<Take>& takes, int& samples,
                    float& p50, float& p95, Limit& limit)
{
    samples = 0;
    p50 = p95 = 0.0f;
    limit = Limit::none;

    const auto runTake = [&takes] (int t)
    {
        if (t < 0 || t >= (int) takes.size())
            return false;
        const Step s = takes[(size_t) t].id.step;
        return s == Step::runLegato || s == Step::runDetache || s == Step::runStaccato;
    };

    std::vector<float> xs, ys;
    for (const CameraSample& c : camera)
    {
        if (! c.valid || c.flick || ! runTake (c.take))
            continue;
        bool nearFlick = false;
        for (const CameraSample& f : camera)
            if (f.flick && f.take == c.take && std::abs (f.timeSec - c.timeSec) <= 0.3)
            {
                nearFlick = true;
                break;
            }
        if (nearFlick)
            continue;
        xs.push_back (c.dx);
        ys.push_back (c.dy);
    }
    samples = (int) xs.size();
    if (samples < 150)
        return -1.0f;   // not measured: the value stays

    const float mx = detail::median (xs), my = detail::median (ys);
    std::vector<float> r;
    r.reserve (xs.size());
    for (size_t i = 0; i < xs.size(); ++i)
        r.push_back (std::hypot (xs[i] - mx, ys[i] - my));
    p50 = detail::percentile (r, 50.0f);
    p95 = detail::percentile (r, 95.0f);

    const float wanted = p95 * 1.15f + 0.005f;
    if (wanted > ProfileValues::kMaxDeadZone)
    {
        limit = Limit::high;
        return ProfileValues::kMaxDeadZone;
    }
    return detail::clampF (detail::ceilTo (wanted, 0.01f), ProfileValues::kMinDeadZone, ProfileValues::kMaxDeadZone);
}

//==============================================================================
// The analysis

namespace
{
    using detail::EvalDetail;
    using detail::format;
    using detail::number;
    using detail::signedNumber;

    bool stringOfValid (const Instrument& inst, int s) noexcept   { return s >= 0 && s < inst.strings; }

    /** A share of the picture as "4,8 %". */
    std::string percent1 (float share)   { return number ((double) share * 100.0, 1) + " %"; }

    bool isStep (const Take& t, std::initializer_list<Step> steps) noexcept
    {
        for (Step s : steps)
            if (t.id.step == s)
                return true;
        return false;
    }

    struct Analysis
    {
        const Inputs& in;
        Analyzer::Control& ctl;
        int threads = 1;
        Result& r;

        std::vector<std::vector<MeasureRow>> rows;
        std::vector<std::vector<RefNote>> refs;
        std::vector<bool> forLevels, forPassB;
        float n0 = -120.0f;
        int noteCount = 0;

        bool cancelled() const noexcept   { return ctl.cancel.load(); }
        void progress (float p) noexcept  { ctl.progress.store (detail::clampF (p, 0.0f, 1.0f)); }

        std::vector<int> takesOf (std::initializer_list<Step> steps, bool passB = true) const
        {
            std::vector<int> list;
            for (size_t i = 0; i < in.takes.size(); ++i)
                if ((passB ? forPassB[i] : forLevels[i]) && isStep (in.takes[i], steps))
                    list.push_back ((int) i);
            return list;
        }

        int stringOf (int take) const noexcept   { return in.takes[(size_t) take].id.string; }

        Settings candidate (const DetectionValues& v) const
        {
            Settings s = detail::probeBase (in.before, v.lowestNote);
            v.applyTo (s);
            return s;
        }

        std::vector<EvalDetail> evalSet (const std::vector<int>& list, const Settings& s) const
        {
            std::vector<EvalDetail> out (list.size());
            detail::parallelFor ((int) list.size(), threads, [&] (int i)
            {
                const size_t t = (size_t) list[(size_t) i];
                out[(size_t) i] = detail::evaluateDetail (in.takes[t], refs[t], s, &ctl.cancel);
            });
            return out;
        }

        static std::vector<const EvalDetail*> pointers (const std::vector<EvalDetail>& v)
        {
            std::vector<const EvalDetail*> p;
            for (const auto& d : v)
                p.push_back (&d);
            return p;
        }

        void finding (const char* id, const char* area, Verdict v, int severity, std::string text, std::string dev,
                      std::string evidence = "{}")
        {
            Finding f;
            f.id = id;
            f.area = area;
            f.verdict = v;
            f.severity = severity;
            f.text = std::move (text);
            f.dev = std::move (dev);
            f.evidenceJson = std::move (evidence);
            r.findings.push_back (std::move (f));
        }

        std::string takeLabel (int t) const   { return takeName (in.takes[(size_t) t].id, in.instrument); }
    };

    /** The step a value needs that was left out, for "nicht gemessen". */
    int missingStep (const Analysis& a, std::initializer_list<Step> steps)
    {
        for (Step s : steps)
        {
            bool any = false;
            for (size_t i = 0; i < a.in.takes.size(); ++i)
                any = any || (a.forLevels[i] && a.in.takes[i].id.step == s);
            if (! any)
                return (int) s;
        }
        return 0;
    }

    void addChange (Result& r, const char* key, const char* unit, double before, double after, double wanted,
                    Limit limit, bool measured, std::string reason)
    {
        Change c;
        c.key = key;
        c.label = detail::changeLabel (key);
        c.unit = unit;
        c.before = before;
        c.after = after;
        c.wanted = wanted;
        c.limit = limit;
        c.measured = measured;
        c.changed = std::abs (after - before) > 1.0e-4;
        c.reason = std::move (reason);
        r.changes.push_back (std::move (c));
    }
}

Result Analyzer::run (const Inputs& in, Control& ctl, int threadCount)
{
    Result r;
    r.detectionBefore = DetectionValues::of (in.before, in.deadZoneBefore);
    r.detectionAfter = r.detectionBefore;
    r.soundBefore = SoundValues::of (in.before);
    r.soundAfter = r.soundBefore;
    ctl.progress.store (0.0f);
    ctl.phase.store (0);

    if (in.takes.empty())
    {
        r.error = "keine Aufnahmen";
        return r;
    }

    Analysis a { in, ctl, std::min (std::max (threadCount, 1), 6), r, {}, {}, {}, {}, -120.0f, 0 };
    const Instrument& inst = in.instrument;
    const size_t count = in.takes.size();
    a.forLevels.assign (count, false);
    a.forPassB.assign (count, false);
    for (size_t i = 0; i < count; ++i)
    {
        const Take& t = in.takes[i];
        // 2.2: the double stops are only recorded for later (no metrics yet); 2.4: the 3rd-position takes
        // are only for the tone fingerprints (analyseTone)
        a.forLevels[i] = ! t.skipped && t.audio.size() > (size_t) t.preroll + 256 && t.id.step != Step::doubleStop
                      && t.id.step != Step::thirdPosition;
        a.forPassB[i] = a.forLevels[i] && ! t.interrupted && t.lostSamples == 0;
    }

    // --- pass A: what was played
    Settings probe = in.before;
    probe.lowestNote = std::min (in.before.lowestNote, std::max (inst.lowest() - 1, kAbsLowestNote));
    a.rows.assign (count, {});
    detail::parallelFor ((int) count, a.threads, [&] (int i)
    {
        if (a.forLevels[(size_t) i])
            a.rows[(size_t) i] = detail::measure (in.takes[(size_t) i], probe, &ctl.cancel);
    });
    if (a.cancelled())
    {
        r.cancelled = true;
        return r;
    }
    a.progress (0.08f);

    // noise floor N0 (4.3.2)
    {
        std::vector<float> quiet, all;
        for (size_t i = 0; i < count; ++i)
        {
            const double from = detail::prerollSec (in.takes[i]) + 0.3;
            for (const MeasureRow& h : a.rows[i])
            {
                all.push_back (h.levelDb0);
                if (in.takes[i].id.step == Step::silence && h.t >= from)
                    quiet.push_back (h.levelDb0);
            }
        }
        a.n0 = ! quiet.empty() ? detail::percentile (quiet, 95.0f) : detail::percentile (all, 5.0f, -100.0f);
        r.noiseFloorDb0 = a.n0;
    }

    a.refs.assign (count, {});
    for (size_t i = 0; i < count; ++i)
    {
        if (! a.forLevels[i])
            continue;
        a.refs[i] = referenceNotes (a.rows[i], in.takes[i], inst, a.n0);
        for (RefNote& n : a.refs[i])
            n.take = (int) i;
        a.noteCount += (int) a.refs[i].size();
    }

    // --- per string, from pass A
    r.strings.assign ((size_t) inst.strings, StringReport());
    for (int s = 0; s < inst.strings; ++s)
        r.strings[(size_t) s].open = inst.open[s];

    std::vector<float> loudOf ((size_t) inst.strings, -1000.0f);
    for (size_t i = 0; i < count; ++i)
    {
        const Take& t = in.takes[i];
        if (! a.forLevels[i] || t.id.string < 0 || t.id.string >= inst.strings || a.refs[i].empty())
            continue;
        StringReport& sr = r.strings[(size_t) t.id.string];
        sr.played = true;
        if (t.id.step != Step::openLong)
            continue;

        // tuning, settling, octave squeak and (2.2) the forte level from the longest note: a short
        // reference made from the decaying tail must not pull the string's level down
        const RefNote* longest = &a.refs[i][0];
        for (const RefNote& n : a.refs[i])
            if (n.tOff - n.tOn > longest->tOff - longest->tOn)
                longest = &n;
        loudOf[(size_t) t.id.string] = longest->sustainDb0;
        sr.loudDb0 = loudOf[(size_t) t.id.string];
        const double mid0 = longest->tOn + 0.25 * (longest->tOff - longest->tOn);
        const double mid1 = longest->tOn + 0.75 * (longest->tOff - longest->tOn);
        std::vector<float> pitches;
        double settle = -1.0, squeak = 0.0, steadySince = -1.0;
        const float o = (float) sr.open;
        const double dt = a.rows[i].size() > 1 ? a.rows[i][1].t - a.rows[i][0].t : 1.0 / 750.0;
        for (const MeasureRow& h : a.rows[i])
        {
            if (h.t >= mid0 && h.t <= mid1 && h.voiced && h.clarity >= 0.8f)
                pitches.push_back (h.pitch);
            if (h.t < longest->tOn || settle >= 0.0 || h.t > longest->tOff)
                continue;
            const bool onPitch = h.voiced && std::abs (h.pitch - o) <= 0.3f;
            if (onPitch)
            {
                if (steadySince < 0.0)
                    steadySince = h.t;
                if (h.t - steadySince >= 0.010)
                    settle = steadySince - longest->tOn;
            }
            else
            {
                steadySince = -1.0;
                if (h.voiced && (std::abs (h.pitch - o - 12.0f) <= 0.4f || std::abs (h.pitch - o - 19.0f) <= 0.4f
                                 || std::abs (h.pitch - o - 24.0f) <= 0.4f))
                    squeak += dt;
            }
        }
        sr.tuningCents = pitches.empty() ? 0.0f : (detail::median (pitches) - o) * 100.0f;
        sr.settleMs = settle >= 0.0 ? (float) (settle * 1000.0) : -1.0f;
        sr.octaveSqueakMs = (float) (squeak * 1000.0);
    }

    DetectionValues v = r.detectionBefore;
    const DetectionValues was = r.detectionBefore;

    // --- clipping (4.3.1)
    for (size_t i = 0; i < count; ++i)
    {
        const Take& t = in.takes[i];
        if (t.skipped)
            continue;
        for (size_t k = (size_t) std::max (t.preroll, 0); k < t.audio.size(); ++k)
            if (std::abs (t.audio[k]) >= 0.98f)
            {
                const double at = (double) k / t.sampleRate;
                a.finding ("input-clipping", "setup", Verdict::setup, 3,
                           "Interface-Eingang \xc3\xbc" "bersteuert (" + a.takeLabel ((int) i) + ", " + number (at, 2)
                           + " s) \xe2\x80\x93 am Interface leiser stellen. Die Verst\xc3\xa4rkung in VioLogic kann das nicht beheben.",
                           "raw input sample >= 0.98 before the software gain",
                           format ("{\"take\":\"%s\",\"time\":%.3f}", a.takeLabel ((int) i).c_str(), at));
                i = count;   // one finding is enough
                break;
            }
    }

    // --- input gain (4.3.1)
    Limit gainLimit = Limit::none;
    float gainWanted = was.inputGainDb;
    float loud = -1000.0f, quietest = 1000.0f;
    int loudString = -1, quietString = -1;
    for (int s = 0; s < inst.strings; ++s)
    {
        const float l = loudOf[(size_t) s];
        if (l < -999.0f)
            continue;
        if (l > loud) { loud = l; loudString = s; }
        if (l < quietest) { quietest = l; quietString = s; }
    }
    const bool gainMeasured = loudString >= 0;
    if (gainMeasured)
    {
        gainWanted = -12.0f - loud;
        v.inputGainDb = detail::roundHalf (detail::clampF (gainWanted, -12.0f, 36.0f));
        if (gainWanted > 36.0f)
        {
            gainLimit = Limit::high;
            a.finding ("gain-high", "setup", Verdict::setup, 3,
                       "Signal zu leise \xe2\x80\x93 am Interface lauter stellen (gew\xc3\xbcnscht " + signedNumber (gainWanted, 1)
                       + " dB, m\xc3\xb6glich +36 dB).",
                       format ("forte level0 %.1f dB, wanted gain %.1f dB beyond the control's 36 dB", (double) loud, (double) gainWanted));
        }
        else if (gainWanted < -12.0f)
        {
            gainLimit = Limit::low;
            a.finding ("gain-low", "setup", Verdict::setup, 3,
                       "Signal sehr laut \xe2\x80\x93 am Interface leiser stellen (gew\xc3\xbcnscht " + signedNumber (gainWanted, 1)
                       + " dB, m\xc3\xb6glich " + signedNumber (-12.0, 0) + " dB).",
                       format ("forte level0 %.1f dB, wanted gain %.1f dB below -12 dB", (double) loud, (double) gainWanted));
        }
        if (loud - quietest > 12.0f && quietString != loudString)
            a.finding ("string-balance", "setup", Verdict::setup, 2,
                       "Saiten-Balance: " + stringName (inst.open[quietString]) + " ist " + number (loud - quietest, 0)
                       + " dB leiser \xe2\x80\x93 Tonabnehmer pr\xc3\xbc" "fen.",
                       format ("forte level0 spread %.1f dB over the strings; one gain cannot fit both", (double) (loud - quietest)));
    }
    addChange (r, "gainDb", "dB", was.inputGainDb, v.inputGainDb, gainWanted, gainLimit, gainMeasured,
               gainMeasured ? "Forte auf der lautesten Saite " + signedNumber (loud, 1) + " dB \xe2\x86\x92 Ziel "
                              + signedNumber (-12.0, 0) + " dB"
                            : detail::notMeasured (missingStep (a, { Step::openLong })));

    // --- lowest note (4.3.4); before the thresholds, so that pass B hears every string
    {
        int lowestString = -1;
        for (int s = 0; s < inst.strings && lowestString < 0; ++s)
            if (loudOf[(size_t) s] > -999.0f)
                lowestString = s;
        if (lowestString >= 0)
        {
            int note = inst.open[lowestString];
            if (r.strings[(size_t) lowestString].tuningCents < -45.0f)
                note -= 1;
            v.lowestNote = std::max (note, kAbsLowestNote);
            addChange (r, "lowestNote", "", was.lowestNote, v.lowestNote, v.lowestNote, Limit::none, true,
                       "tiefste gespielte Saite: " + stringName (inst.open[lowestString])
                       + (note < inst.open[lowestString] ? " (tiefer gestimmt)" : ""));
        }
        else
            addChange (r, "lowestNote", "", was.lowestNote, was.lowestNote, was.lowestNote, Limit::none, false,
                       detail::notMeasured (missingStep (a, { Step::openLong })));
    }
    a.progress (0.12f);
    if (a.cancelled()) { r.cancelled = true; return r; }

    // --- In and Out (4.3.3)
    {
        const float gain = v.inputGainDb;
        const float noise = a.n0 + gain;
        std::vector<float> soft10, soft2;
        for (int t : a.takesOf ({ Step::runLegato }, false))
        {
            std::vector<float> levels;
            for (const RefNote& n : a.refs[(size_t) t])
                for (const MeasureRow& h : a.rows[(size_t) t])
                    if (h.t >= n.tOn && h.t <= n.tOff)
                        levels.push_back (h.levelDb0);
            if (! levels.empty())
            {
                soft10.push_back (detail::percentile (levels, 10.0f));
                soft2.push_back (detail::percentile (levels, 2.0f));
                if (stringOfValid (inst, a.stringOf (t)))
                    r.strings[(size_t) a.stringOf (t)].softDb0 = soft10.back();
            }
        }
        const bool softKnown = ! soft10.empty();
        const float soft = softKnown ? *std::min_element (soft10.begin(), soft10.end()) + gain : 0.0f;
        const float softLow = softKnown ? *std::min_element (soft2.begin(), soft2.end()) + gain : 0.0f;

        std::vector<float> release;
        for (int t : a.takesOf ({ Step::openShort }, false))
            for (const RefNote& n : a.refs[(size_t) t])
            {
                const auto& rows = a.rows[(size_t) t];
                const auto it = std::lower_bound (rows.begin(), rows.end(), n.tOff + 0.06,
                                                  [] (const MeasureRow& h, double x) { return h.t < x; });
                if (it != rows.end())
                    release.push_back (it->levelDb0);
            }
        const bool relKnown = ! release.empty();
        const float rel = relKnown ? detail::median (release) + gain : 0.0f;

        float gateIn = noise + 12.0f;
        bool snrFinding = false;
        float snr = 99.0f;
        if (softKnown)
        {
            snr = soft - noise;
            if (snr < 20.0f)
            {
                gateIn = noise + snr / 2.0f;
                snrFinding = true;
            }
        }
        const float inWanted = gateIn;
        gateIn = detail::roundHalf (detail::clampF (gateIn, -70.0f, -20.0f));

        const bool outMeasured = relKnown || softKnown;
        float gateOut = gateIn - 6.0f;
        if (outMeasured)
        {
            gateOut = relKnown ? rel : 1.0e9f;
            if (softKnown)
                gateOut = std::min (gateOut, softLow - 6.0f);
            gateOut = std::max (gateOut, noise + 4.0f);
            gateOut = std::min (gateOut, gateIn - 3.0f);
        }
        else
            gateOut = std::min (was.gateOffDb, gateIn - 3.0f);
        gateOut = detail::roundHalf (detail::clampF (gateOut, -80.0f, gateIn));

        if (snrFinding)
            a.finding ("snr-low", "setup", Verdict::setup, 2,
                       "Rauschabstand nur " + number (snr, 0) + " dB \xe2\x80\x93 Kabel, Tonabnehmer, Interface-Verst\xc3\xa4rkung pr\xc3\xbc" "fen.",
                       format ("soft playing (P10 of step 4) %.1f dB, noise floor %.1f dB at the gain after", (double) soft, (double) noise));

        // checked with pass B
        v.gateDb = gateIn;
        v.gateOffDb = gateOut;
        int inUp = 0, inDown = 0, outUp = 0, outDown = 0;
        bool hangLeft = false, dropLeft = false;
        const std::vector<int> quietTakes = a.takesOf ({ Step::silence, Step::openShort, Step::openStaccato });
        const std::vector<int> missTakes = a.takesOf ({ Step::openShort, Step::openStaccato });
        const std::vector<int> hangTakes = a.takesOf ({ Step::openShort });
        const std::vector<int> softTakes = a.takesOf ({ Step::runLegato });
        std::vector<int> checkTakes = quietTakes;
        checkTakes.insert (checkTakes.end(), softTakes.begin(), softTakes.end());
        const float inCeiling = softKnown ? soft - 6.0f : -20.0f;
        int spuriousBefore = -1;
        bool raisedLast = false, raiseUseless = false;
        for (int round = 0; round < 10 && ! checkTakes.empty(); ++round)
        {
            const auto res = a.evalSet (checkTakes, a.candidate (v));
            if (a.cancelled()) { r.cancelled = true; return r; }
            int spurious = 0, missed = 0, outDrops = 0;
            std::vector<float> hang;
            for (size_t k = 0; k < checkTakes.size(); ++k)
            {
                const int t = checkTakes[k];
                const Step st = in.takes[(size_t) t].id.step;
                // 2.2: a ghost note as loud as played notes is a note played outside the task, which
                // no gate removes: only the quieter ones count for In
                if (st == Step::silence || st == Step::openShort || st == Step::openStaccato)
                    for (float peak : res[k].spuriousPeakDb)
                        spurious += ! softKnown || peak < inCeiling ? 1 : 0;
                if (st == Step::openShort || st == Step::openStaccato)
                    missed += res[k].m.missed;
                if (st == Step::openShort)
                    hang.insert (hang.end(), res[k].hangMs.begin(), res[k].hangMs.end());
                if (st == Step::runLegato)
                    outDrops += res[k].outDropouts;
            }
            const float hangP90 = detail::percentile (hang, 90.0f, 0.0f);
            hangLeft = hangP90 > 150.0f;
            dropLeft = outDrops > 0;

            // 2.2: a raise of In that removed no ghost note is taken back, and In rises no further
            // (notes played outside the task are loud; the gate cannot remove them)
            if (raisedLast && spurious >= spuriousBefore)
            {
                v.gateDb -= 2.0f;
                --inUp;
                raiseUseless = true;
                raisedLast = false;
                v.gateOffDb = std::min (v.gateOffDb, v.gateDb - 3.0f);
                continue;
            }
            raisedLast = false;
            spuriousBefore = spurious;

            bool changed = false;
            if (spurious > 0 && ! raiseUseless && inUp < 4 && v.gateDb + 2.0f <= inCeiling && v.gateDb + 2.0f <= -20.0f)
            {
                v.gateDb += 2.0f;
                ++inUp;
                changed = true;
                raisedLast = true;
            }
            else if (spurious == 0 && missed > 0 && inDown < 2 && v.gateDb - 2.0f >= noise + 6.0f && v.gateDb - 2.0f >= -70.0f)
            {
                v.gateDb -= 2.0f;
                ++inDown;
                changed = true;
            }
            if (hangLeft && outUp < 3 && v.gateOffDb + 2.0f <= v.gateDb - 3.0f)
            {
                v.gateOffDb += 2.0f;
                ++outUp;
                changed = true;
            }
            else if (! hangLeft && dropLeft && outDown < 2 && v.gateOffDb - 2.0f >= noise + 4.0f && v.gateOffDb - 2.0f >= -80.0f)
            {
                v.gateOffDb -= 2.0f;
                ++outDown;
                changed = true;
            }
            v.gateOffDb = std::min (v.gateOffDb, v.gateDb - 3.0f);
            if (! changed)
                break;
        }
        const bool hangAtCap = hangLeft && ! dropLeft && v.gateOffDb + 2.0f > v.gateDb - 3.0f;
        if (hangAtCap)
            a.finding ("hang-remaining", "detection", Verdict::parameter, 2,
                       "Offene Saiten klingen nach dem Bogen noch nach \xe2\x80\x93 die Out-Schwelle kann nicht h\xc3\xb6her "
                       "(sie muss 3 dB unter der In-Schwelle bleiben).",
                       "hang P90 above 150 ms in step 2 with Out at In - 3: the release is decided by the tracker's "
                       "relative drop (NoteTracker kRelativeDropDb / kCollapseDb), not by Out");
        if (hangLeft && dropLeft)
            a.finding ("hang-and-dropouts", "detection", Verdict::parameter, 2,
                       "Ausklingen offener Saiten und leises Spiel liegen gleich laut \xe2\x80\x93 eine feste 30-dB-Abfallschwelle "
                       "reicht hier nicht.",
                       "release of open strings and soft legato overlap in level: the fixed relative drop "
                       "(NoteTracker kRelativeDropDb 30 dB) as a control?");

        const bool inMeasured = a.n0 > -119.0f && missingStep (a, { Step::silence }) == 0;
        addChange (r, "gateDb", "dB", was.gateDb, v.gateDb, inWanted,
                   inWanted < -70.0f && snr < 20.0f ? Limit::low : (inWanted > -20.0f ? Limit::high : Limit::none),
                   inMeasured || softKnown,
                   "Rauschen " + signedNumber (noise, 1) + " dB" + (softKnown ? ", leises Spiel " + signedNumber (soft, 1) + " dB" : std::string()));
        addChange (r, "gateOffDb", "dB", was.gateOffDb, v.gateOffDb, v.gateOffDb, hangAtCap ? Limit::high : Limit::none, outMeasured,
                   outMeasured ? (relKnown ? "Ausklingen " + signedNumber (rel, 1) + " dB" : std::string ("leises Spiel"))
                               : detail::notMeasured (missingStep (a, { Step::openShort, Step::runLegato })));
    }
    a.progress (0.3f);
    if (a.cancelled()) { r.cancelled = true; return r; }

    // --- the octave guards (4.3.5, 4.3.6)
    const auto guardSearch = [&] (bool attack)
    {
        const std::vector<int> list = attack ? a.takesOf ({ Step::openLong, Step::openShort, Step::openStaccato, Step::runStaccato, Step::eHigh })
                                             : a.takesOf ({ Step::runLegato, Step::runDetache, Step::runStaccato, Step::eHigh });
        const char* keyOn = attack ? "octaveAttackGuard" : "octaveSustainGuard";
        const char* keyMs = attack ? "octaveAttackMs" : "octaveSustainMs";
        bool& on = attack ? v.octaveAttackGuard : v.octaveSustainGuard;
        float& ms = attack ? v.octaveAttackMs : v.octaveSustainMs;
        const bool wasOn = on;
        const float wasMs = ms;
        const auto errors = [&] (bool guard, float value)
        {
            DetectionValues c = v;
            (attack ? c.octaveAttackGuard : c.octaveSustainGuard) = guard;
            (attack ? c.octaveAttackMs : c.octaveSustainMs) = value;
            int e = 0;
            for (const auto& d : a.evalSet (list, a.candidate (c)))
                e += attack ? d.octaveOnset : d.octaveInside;
            return e;
        };
        if (list.empty())
        {
            addChange (r, keyMs, "ms", wasMs, wasMs, wasMs, Limit::none, false,
                       detail::notMeasured (attack ? missingStep (a, { Step::openLong, Step::openShort, Step::openStaccato })
                                                   : missingStep (a, { Step::runLegato, Step::runDetache })));
            return;
        }

        bool search = true;
        int offErrors = 0;
        if (! wasOn)
        {
            offErrors = errors (false, ms);
            search = offErrors > 0;
            if (search)
                on = true;
        }
        Limit limit = Limit::none;
        if (search)
        {
            const std::vector<float> candidates = attack ? std::vector<float> { 10, 20, 30, 40, 50, 60 }
                                                         : std::vector<float> { 5, 11, 20, 30, 45, 60, 80, 100 };
            ms = pickSmallestMinimal (candidates, [&] (float value) { return a.cancelled() ? 0 : errors (true, value); }, 1, limit,
                                      nullptr, wasOn ? wasMs : -1.0f);
            if (limit == Limit::high)
            {
                const int left = errors (true, ms);
                std::string times = "[";
                {
                    DetectionValues c = v;
                    const auto res = a.evalSet (list, a.candidate (c));
                    int shown = 0;
                    for (size_t k = 0; k < res.size() && shown < 8; ++k)
                        for (const auto& e : res[k].octaveEvents)
                            if (shown < 8)
                            {
                                times += (shown > 0 ? "," : "")
                                         + format ("{\"take\":\"%s\",\"time\":%.3f,\"note\":%d,\"expected\":%d}",
                                                   a.takeLabel (list[k]).c_str(), e.time, e.note, e.expected);
                                ++shown;
                            }
                }
                times += "]";
                a.finding (attack ? "octave-attack-remaining" : "octave-sustain-remaining", "detection", Verdict::program, 3,
                           attack ? "Oktavfehler am Tonanfang trotz Anstreich-Schutz 60 ms (" + std::to_string (left) + ")."
                                  : "Oktavspr\xc3\xbcnge im Ton trotz Oktavsprung-Sperre 100 ms (" + std::to_string (left) + ").",
                           attack ? "NoteTracker attack guard at its maximum still lets octave errors through at note starts; "
                                    "see the listed takes and times in the telemetry"
                                  : "NoteTracker sustain guard at 100 ms still lets octave jumps through inside notes",
                           "{\"events\":" + times + "}");
                if (attack)
                {
                    Settings safe = a.candidate (v);
                    safe.response = Response::Safe;
                    int safeErrors = 0;
                    for (const auto& d : a.evalSet (list, safe))
                        safeErrors += d.octaveOnset;
                    if (safeErrors == 0 && left > 0)
                        a.finding ("response-safe", "detection", Verdict::values, 1,
                                   "Ansprache \xe2\x80\x9eSicher\xe2\x80\x9c h\xc3\xa4tte " + std::to_string (left) + " Fehler vermieden.",
                                   "with response Safe and the attack guard at 60 ms pass B has no octave errors at onsets");
                }
            }
        }
        addChange (r, keyOn, "", wasOn ? 1.0 : 0.0, on ? 1.0 : 0.0, on ? 1.0 : 0.0, Limit::none, true,
                   ! wasOn && on ? "eingeschaltet: " + std::to_string (offErrors) + " Oktavfehler ohne Schutz" : std::string());
        const bool kept = wasOn && search && detail::near (ms, wasMs);
        addChange (r, keyMs, "ms", wasMs, ms, ms, limit, true,
                   kept ? std::string ("bleibt: kein anderer Wert hat weniger Fehler")
                   : limit == Limit::high ? std::string ("Fehler bleiben auch beim gr\xc3\xb6\xc3\x9ften Wert")
                                          : (search ? "kleinster fehlerfreier Wert + 1 Stufe" : std::string ("ohne Fehler, bleibt aus")));
    };
    guardSearch (true);
    a.progress (0.45f);
    if (a.cancelled()) { r.cancelled = true; return r; }
    guardSearch (false);
    a.progress (0.6f);
    if (a.cancelled()) { r.cancelled = true; return r; }

    // --- the bridge (4.3.7)
    {
        const std::vector<int> list = a.takesOf ({ Step::runLegato, Step::runDetache, Step::eHigh });
        const float wasMs = v.bridgeMs;
        if (list.empty())
            addChange (r, "bridgeMs", "ms", wasMs, wasMs, wasMs, Limit::none, false,
                       detail::notMeasured (missingStep (a, { Step::runLegato, Step::runDetache })));
        else
        {
            Limit limit = Limit::none;
            const auto errors = [&] (float value)
            {
                if (a.cancelled())
                    return 0;
                DetectionValues c = v;
                c.bridgeMs = value;
                int e = 0;
                for (const auto& d : a.evalSet (list, a.candidate (c)))
                    e += d.pitchDropouts;
                return e;
            };
            v.bridgeMs = pickSmallestMinimal ({ 10, 20, 30, 45, 60, 80, 100, 130, 160, 200 }, errors, 1, limit, nullptr, wasMs);
            if (limit == Limit::high)
                a.finding ("dropouts-remaining", "detection", Verdict::program, 3,
                           "Aussetzer beim Bogenwechsel trotz 200 ms \xc3\x9c" "berbr\xc3\xbc" "ckung.",
                           "pitch lost for longer than the bridge's maximum while the level stays above Out");
            addChange (r, "bridgeMs", "ms", wasMs, v.bridgeMs, v.bridgeMs, limit, true,
                       detail::near (v.bridgeMs, wasMs) ? std::string ("bleibt: kein anderer Wert hat weniger Aussetzer")
                       : limit == Limit::high ? std::string ("Aussetzer bleiben") : std::string ("kleinster aussetzerfreier Wert + 1 Stufe"));
        }

        // the unusable stretches inside the notes of steps 4 and 5, per string
        for (int t : a.takesOf ({ Step::runLegato, Step::runDetache }, false))
        {
            std::vector<float> gaps;
            const auto& rows = a.rows[(size_t) t];
            for (const RefNote& n : a.refs[(size_t) t])
            {
                double since = -1.0;
                for (const MeasureRow& h : rows)
                {
                    if (h.t < n.tOn || h.t > n.tOff)
                        continue;
                    const bool unusable = ! h.voiced || h.clarity < 0.55f;
                    if (unusable && since < 0.0)
                        since = h.t;
                    else if (! unusable && since >= 0.0)
                    {
                        gaps.push_back ((float) ((h.t - since) * 1000.0));
                        since = -1.0;
                    }
                }
            }
            const int s = a.stringOf (t);
            if (stringOfValid (inst, s))
                r.strings[(size_t) s].bridgeGapP95Ms = std::max (r.strings[(size_t) s].bridgeGapP95Ms,
                                                                 detail::percentile (gaps, 95.0f, 0.0f));
        }
    }
    a.progress (0.68f);
    if (a.cancelled()) { r.cancelled = true; return r; }

    // --- the jump guard (4.3.8)
    {
        const std::vector<int> list = a.takesOf ({ Step::runLegato, Step::runDetache, Step::runStaccato });
        const DetectionValues before = v;
        int notes = 0;
        for (int t : list)
            notes += (int) a.refs[(size_t) t].size();
        const auto blipsWith = [&] (const DetectionValues& c, double* latency)
        {
            std::vector<detail::Blip> all;
            double sum = 0.0;
            int n = 0;
            for (const auto& d : a.evalSet (list, a.candidate (c)))
            {
                all.insert (all.end(), d.blips.begin(), d.blips.end());
                sum += d.latencySumMs;
                n += d.latencyCount;
            }
            if (latency != nullptr)
                *latency = n > 0 ? sum / n : 0.0;
            return all;
        };
        Limit limit = Limit::none;
        std::string reason;
        if (list.empty())
            reason = detail::notMeasured (missingStep (a, { Step::runLegato, Step::runDetache, Step::runStaccato }));
        else
        {
            double latencyBefore = 0.0;
            std::vector<detail::Blip> blips = blipsWith (v, &latencyBefore);
            const int found = (int) blips.size();
            if (! v.jumpGuard)
            {
                if (found >= 2 && (float) found >= 0.02f * (float) std::max (notes, 1))
                {
                    int interval = 24;
                    std::vector<float> since, length;
                    for (const auto& b : blips)
                    {
                        interval = std::min (interval, b.interval);
                        since.push_back ((float) (b.sinceNoteStart * 1000.0));
                        length.push_back ((float) (b.duration * 1000.0));
                    }
                    v.jumpGuard = true;
                    v.jumpIntervalSemis = std::min (std::max (interval, 5), 24);
                    v.jumpWindowMs = detail::clampF (detail::ceilTo (detail::percentile (since, 90.0f) + 20.0f, 10.0f), 10.0f, 200.0f);
                    v.jumpLockMs = detail::clampF (detail::ceilTo (detail::percentile (length, 90.0f) + 10.0f, 10.0f), 20.0f, 150.0f);
                    reason = std::to_string (found) + " kurze Fehlt\xc3\xb6ne nach dem Tonanfang";

                    double latencyAfter = 0.0;
                    blips = blipsWith (v, &latencyAfter);
                    if (latencyAfter - latencyBefore > 15.0)
                    {
                        // the smallest lock that still removes the blips
                        DetectionValues c = v;
                        while (c.jumpLockMs > 20.0f)
                        {
                            DetectionValues less = c;
                            less.jumpLockMs = std::max (20.0f, c.jumpLockMs - 10.0f);
                            if (! blipsWith (less, nullptr).empty())
                                break;
                            c = less;
                        }
                        v = c;
                        a.finding ("jump-latency", "detection", Verdict::values, 2,
                                   "Der Sprungschutz verz\xc3\xb6gert gewollte T\xc3\xb6ne um " + number (latencyAfter - latencyBefore, 0)
                                   + " ms \xe2\x80\x93 kleinere Sperrzeit gew\xc3\xa4hlt.",
                                   format ("mean latency %.1f -> %.1f ms with the jump guard", latencyBefore, latencyAfter));
                        blips = blipsWith (v, nullptr);
                    }
                }
                else
                    reason = found > 0 ? std::to_string (found) + " Fehlton/-t\xc3\xb6ne, zu wenige f\xc3\xbcr eine \xc3\x84nderung"
                                       : std::string ("keine Fehlt\xc3\xb6ne");
            }
            else
                reason = found > 0 ? "Fehlt\xc3\xb6ne trotz Sprungschutz" : std::string ("keine Fehlt\xc3\xb6ne");

            // blips left with the guard on: longer lock and window, up to four rounds; the round
            // with the fewest errors overall wins (a longer lock can also cost wanted notes)
            if (v.jumpGuard && ! blips.empty())
            {
                const auto scoreWith = [&] (const DetectionValues& c, size_t& blipCount)
                {
                    int e = 0;
                    blipCount = 0;
                    for (const auto& d : a.evalSet (list, a.candidate (c)))
                    {
                        e += detail::score (d.m);
                        blipCount += d.blips.size();
                    }
                    return e;
                };
                size_t bestBlips = 0;
                int bestScore = scoreWith (v, bestBlips);
                DetectionValues c = v;
                for (int round = 0; round < 4 && bestBlips > 0 && ! a.cancelled(); ++round)
                {
                    if (c.jumpLockMs >= 150.0f && c.jumpWindowMs >= 200.0f)
                        break;
                    c.jumpLockMs = std::min (150.0f, c.jumpLockMs + 20.0f);
                    c.jumpWindowMs = std::min (200.0f, c.jumpWindowMs + 40.0f);
                    size_t n = 0;
                    const int e = scoreWith (c, n);
                    if (e < bestScore || (e == bestScore && n < bestBlips))
                    {
                        bestScore = e;
                        bestBlips = n;
                        v = c;
                    }
                }
                blips = blipsWith (v, nullptr);
            }
            if (v.jumpGuard && ! blips.empty())
            {
                limit = Limit::high;
                a.finding ("jump-blips-remaining", "detection", Verdict::program, 2,
                           std::to_string (blips.size()) + " kurze Fehlt\xc3\xb6ne bleiben trotz Sprungschutz.",
                           "short wide leaps right after note starts survive the jump guard");
            }
        }
        addChange (r, "jumpGuard", "", before.jumpGuard ? 1.0 : 0.0, v.jumpGuard ? 1.0 : 0.0, v.jumpGuard ? 1.0 : 0.0,
                   Limit::none, ! list.empty(), reason);
        addChange (r, "jumpIntervalSemis", "", before.jumpIntervalSemis, v.jumpIntervalSemis, v.jumpIntervalSemis, Limit::none, ! list.empty(), {});
        addChange (r, "jumpWindowMs", "ms", before.jumpWindowMs, v.jumpWindowMs, v.jumpWindowMs, limit, ! list.empty(), {});
        addChange (r, "jumpLockMs", "ms", before.jumpLockMs, v.jumpLockMs, v.jumpLockMs, limit, ! list.empty(), {});
    }
    a.progress (0.75f);
    if (a.cancelled()) { r.cancelled = true; return r; }

    // --- the camera dead zone (4.3.9)
    {
        int samples = 0;
        float p50 = 0.0f, p95 = 0.0f;
        Limit limit = Limit::none;
        float dz = -1.0f;
        if (in.cameraRan)
            dz = deadZoneFrom (in.camera, in.takes, samples, p50, p95, limit);
        r.camera.samples = samples;
        r.camera.p50 = p50;
        r.camera.p95 = p95;
        if (dz > 0.0f)
        {
            v.deadZone = dz;
            r.deadZoneMeasured = true;
            std::vector<float> xs, ys;
            for (const CameraSample& c : in.camera)
                if (c.valid && ! c.flick)
                {
                    xs.push_back (c.dx);
                    ys.push_back (c.dy);
                }
            r.camera.zeroX = detail::median (xs, 0.0f);
            r.camera.zeroY = detail::median (ys, 0.0f);
            if (limit == Limit::high)
                a.finding ("deadzone-high", "camera", Verdict::setup, 2,
                           "Die Schnecke bewegt sich beim Spielen bis " + percent1 (p95)
                           + " \xe2\x80\x93 mehr als die gr\xc3\xb6\xc3\x9fte Totzone (25 %). Das Pad l\xc3\xa4uft beim Spielen mit; "
                             "Farb-Marker oder ruhigere Haltung.",
                           format ("P95 of the scroll's spread %.3f; wanted dead zone %.3f > 0.25", (double) p95, (double) (p95 * 1.15f + 0.005f)));
            if (std::hypot (r.camera.zeroX, r.camera.zeroY) > 0.5f * dz)
                a.finding ("deadzone-zero", "camera", Verdict::setup, 1,
                           "Die Spielhaltung liegt " + percent1 (std::hypot (r.camera.zeroX, r.camera.zeroY))
                           + " neben dem Nullpunkt \xe2\x80\x93 \xe2\x80\x9eNullpunkt setzen\xe2\x80\x9c in Spielhaltung benutzen "
                             "(nicht \xe2\x80\x9eTotzone mittig setzen\xe2\x80\x9c).",
                           "median scroll offset during the runs is more than half the dead zone away from the pad's zero");
        }
        addChange (r, "padDeadZone", "%", was.deadZone * 100.0, v.deadZone * 100.0, (double) (p95 * 1.15f + 0.005f) * 100.0,
                   limit, dz > 0.0f,
                   dz > 0.0f ? "Bewegung beim Spielen bis " + percent1 (p95) + " (95 %)"
                             : (in.cameraRan ? std::string ("zu wenige Kamerabilder") : std::string ("Kamera aus")));
    }

    // --- tuning (info)
    for (const StringReport& sr : r.strings)
        if (sr.played && std::abs (sr.tuningCents) > 30.0f)
            a.finding ("tuning", "setup", Verdict::setup, 1,
                       stringName (sr.open) + " ist " + number (std::abs (sr.tuningCents), 0) + " Cent zu "
                       + (sr.tuningCents > 0.0f ? "hoch" : "tief") + ".",
                       format ("open string %d measured %.0f cents off", sr.open, (double) sr.tuningCents));

    // --- before and after on every usable take (4.3.10)
    v = v.clamped();
    v.gateOffDb = std::min (v.gateOffDb, v.gateDb - 3.0f);
    r.detectionAfter = v;
    {
        std::vector<int> all;
        for (size_t i = 0; i < count; ++i)
            if (a.forPassB[i])
                all.push_back ((int) i);
        const auto before = a.evalSet (all, a.candidate (was));
        if (a.cancelled()) { r.cancelled = true; return r; }
        a.progress (0.8f);
        const auto after = a.evalSet (all, a.candidate (v));
        if (a.cancelled()) { r.cancelled = true; return r; }
        r.before = detail::combine (Analysis::pointers (before));
        r.after = detail::combine (Analysis::pointers (after));
        for (int s = 0; s < inst.strings; ++s)
        {
            std::vector<const EvalDetail*> b, f;
            std::vector<float> hang;
            for (size_t k = 0; k < all.size(); ++k)
                if (a.stringOf (all[k]) == s && in.takes[(size_t) all[k]].id.step != Step::eHigh)
                {
                    b.push_back (&before[k]);
                    f.push_back (&after[k]);
                    if (in.takes[(size_t) all[k]].id.step == Step::openShort)
                        hang.insert (hang.end(), after[k].hangMs.begin(), after[k].hangMs.end());
                }
            r.strings[(size_t) s].before = detail::combine (b);
            r.strings[(size_t) s].after = detail::combine (f);
            r.strings[(size_t) s].releaseMs = detail::median (hang, -1.0f);
        }

        // missed re-bows after (Profimodus finding, 4.4.7)
        if (in.professional)
        {
            int missedRebows = 0;
            std::vector<float> dips;
            for (size_t k = 0; k < all.size(); ++k)
                if (isStep (in.takes[(size_t) all[k]], { Step::openShort, Step::openStaccato, Step::runStaccato }))
                {
                    missedRebows += after[k].m.missedRetriggers;
                    dips.insert (dips.end(), after[k].retriggerDips.begin(), after[k].retriggerDips.end());
                }
            if (missedRebows > 0)
            {
                std::string list = "[";
                for (size_t k = 0; k < dips.size(); ++k)
                    list += (k > 0 ? "," : "") + format ("%.1f", (double) dips[k]);
                list += "]";
                a.finding ("missed-rebows", "detection", Verdict::parameter, 2,
                           "Neuanschlag nicht erkannt bei Pegeleinbr\xc3\xbc" "chen von " + number (detail::median (dips, 0.0f), 1)
                           + " dB \xe2\x80\x93 heute fest 9 dB.",
                           "re-bow dips shallower than NoteTracker kDipDb (9 dB) are not taken as new strokes",
                           "{\"count\":" + std::to_string (missedRebows) + ",\"dipsDb\":" + list + "}");
            }
        }
    }

    // note lengths of the detache runs (Hybrid passing notes, report only)
    {
        std::vector<float> lengths;
        for (int t : a.takesOf ({ Step::runDetache }, false))
            for (const RefNote& n : a.refs[(size_t) t])
                lengths.push_back ((float) ((n.tOff - n.tOn) * 1000.0));
        r.detacheMedianMs = detail::median (lengths);
        r.detacheP90Ms = detail::percentile (lengths, 90.0f);
        if (in.professional && ! lengths.empty())
        {
            int above = 0;
            for (float l : lengths)
                if (l > in.before.hybridLockMs)
                    ++above;
            const double share = (double) above / (double) lengths.size();
            a.finding ("passing-notes", "detection", Verdict::ok, 1,
                       "Durchgangst\xc3\xb6ne (d\xc3\xa9tach\xc3\xa9): Median " + number (r.detacheMedianMs, 0) + " ms; "
                       + detail::percent (share) + " l\xc3\xa4nger als die Hybrid-B-Zeit (" + number (in.before.hybridLockMs, 0) + " ms).",
                       "note lengths in step 5 against Settings::hybridLockMs",
                       format ("{\"medianMs\":%.1f,\"p90Ms\":%.1f,\"shareAboveHybridSnap\":%.4f,\"hybridLockMs\":%.1f}",
                               (double) r.detacheMedianMs, (double) r.detacheP90Ms, share, (double) in.before.hybridLockMs));
        }
    }

    // --- the harmonizer (4.4)
    if (in.measureSound)
    {
        ctl.phase.store (1);
        detail::SoundInputs si;
        si.in = &in;
        si.refs = &a.refs;
        si.usable = &a.forPassB;
        si.afterDetection = in.before;
        r.detectionAfter.applyTo (si.afterDetection);
        si.threads = a.threads;
        si.cancel = &ctl.cancel;
        si.progress = [&a] (float p) { a.progress (0.85f + 0.14f * p); };
        detail::analyseSound (si, r);
        if (a.cancelled()) { r.cancelled = true; return r; }
    }
    // 2.2: the level per string belongs to the Geigen-Preset: the profile carries the measured curve,
    // so saving the detection values never writes the old one back
    r.detectionAfter.levelCurve = r.soundAfter.level;

    // 2.4: the open strings' pitch and decay and the tone fingerprints (the Geigen-Preset's string data)
    {
        detail::ToneInputs ti;
        ti.in = &in;
        ti.rows = &a.rows;
        ti.usable = &a.forLevels;
        ti.noiseDb0 = a.n0;
        ti.threads = a.threads;
        ti.cancel = &ctl.cancel;
        detail::analyseTone (ti, r);
        if (a.cancelled()) { r.cancelled = true; return r; }
    }

    ctl.phase.store (2);
    a.progress (1.0f);
    r.ok = true;
    return r;
}

} // namespace calib
} // namespace vm
