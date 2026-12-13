// ViolinMIDI core - calibration: instrument, protocol, goals, take names and the
// live counter (see Calibration.h).
#include "Calibration.h"

#include "CalibrationInternal.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace calib
{

//==============================================================================
Instrument Instrument::fromLowestNote (int lowestNote) noexcept
{
    // one semitone of tolerance below each open string
    const int count = 4 + (lowestNote <= 49 ? 1 : 0) + (lowestNote <= 42 ? 1 : 0) + (lowestNote <= 35 ? 1 : 0);
    return withStrings (count);
}

Instrument Instrument::withStrings (int count) noexcept
{
    Instrument in;
    in.strings = std::min (std::max (count, 4), kMaxStrings);
    for (int i = 0; i < in.strings; ++i)
        in.open[i] = kOpenNotes[kMaxStrings - in.strings + i];
    return in;
}

std::vector<TakeId> protocol (const Instrument& in, bool professional)
{
    std::vector<TakeId> list;
    list.push_back (TakeId());
    for (int step = 1; step <= 6; ++step)
        for (int s = 0; s < in.strings; ++s)
        {
            TakeId id;
            id.step = static_cast<Step> (step);
            id.string = s;
            list.push_back (id);
        }
    for (int variant = 0; variant < 3; ++variant)
    {
        TakeId id;
        id.step = Step::eHigh;
        id.string = in.strings - 1;
        id.variant = variant;
        list.push_back (id);
    }
    // 2.4: the 3rd position on every string below E (the E string's is step 7), lowest first
    for (int s = 0; s + 1 < in.strings; ++s)
    {
        TakeId id;
        id.step = Step::thirdPosition;
        id.string = s;
        list.push_back (id);
    }
    // 2.2: the double stops, Profimodus only
    if (professional)
        for (int variant = 0; variant < kDoubleStopVariants; ++variant)
        {
            TakeId id;
            id.step = Step::doubleStop;
            id.string = -1;
            id.variant = variant;
            list.push_back (id);
        }
    return list;
}

int lastStep (const std::vector<TakeId>& takes) noexcept
{
    int last = 0;
    for (const TakeId& t : takes)
        last = std::max (last, (int) t.step);
    return last;
}

std::vector<Step> stepOrder (const std::vector<TakeId>& takes)
{
    std::vector<Step> order { Step::silence };
    for (const TakeId& t : takes)
        if (std::find (order.begin(), order.end(), t.step) == order.end())
            order.push_back (t.step);
    return order;
}

int stepCount (const std::vector<TakeId>& takes)
{
    return (int) stepOrder (takes).size() - 1;
}

DoubleStop doubleStopOf (const TakeId& id, const Instrument& in) noexcept
{
    // the four upper strings, G D A E on any instrument
    const int n = std::min (std::max (in.strings, 4), kMaxStrings);
    const int g = in.open[n - 4], d = in.open[n - 3], a = in.open[n - 2];
    DoubleStop ds;
    if (id.step != Step::doubleStop)
        return ds;
    switch (std::min (std::max (id.variant, 0), kDoubleStopVariants - 1))
    {
        case 0:  ds.count = 1; ds.low[0] = d; ds.high[0] = a; break;                  // open fifth D4 + A4
        case 1:  ds.count = 1; ds.low[0] = g; ds.high[0] = d + 5; break;              // octave G3 + G4
        default: ds.count = 2; ds.low[0] = d + 3; ds.high[0] = a;                     // major third F4 + A4
                 ds.low[1] = g + 3; ds.high[1] = d + 5; break;                        // major sixth B-flat 3 + G4
    }
    return ds;
}

namespace
{
    int openOf (const TakeId& id, const Instrument& in) noexcept
    {
        if (id.step == Step::eHigh)
            return kOpenNotes[kMaxStrings - 1];
        if (id.step == Step::doubleStop)
            return doubleStopOf (id, in).low[0];
        if (id.string < 0 || id.string >= in.strings)
            return -1;
        return in.open[id.string];
    }
}

Goal goalFor (const TakeId& id, const Instrument& in) noexcept
{
    Goal g;
    const float o = (float) openOf (id, in);
    switch (id.step)
    {
        case Step::silence:      g.sustainSec = 3.0f; break;
        case Step::openLong:     g.lowNote = o - 0.5f; g.highNote = o + 0.5f; g.sustainSec = 3.0f; break;
        case Step::openShort:    g.lowNote = o - 0.5f; g.highNote = o + 0.5f; g.notes = 6;
                                 g.minNoteSec = 0.15f; g.maxNoteSec = 0.8f; g.separated = true; break;
        case Step::openStaccato: g.lowNote = o - 0.5f; g.highNote = o + 0.5f; g.notes = 8;
                                 g.minNoteSec = 0.03f; g.maxNoteSec = 0.25f; g.separated = true; break;
        case Step::runLegato:
        case Step::runDetache:   g.lowNote = o - 1.0f; g.highNote = o + 10.0f; g.notes = 12; break;
        case Step::runStaccato:  g.lowNote = o - 1.0f; g.highNote = o + 10.0f; g.notes = 12; g.separated = true; break;
        // 2.4: one run up and down in the 3rd position (G to D on the D string), a low first finger allowed
        case Step::thirdPosition: g.lowNote = o + 3.5f; g.highNote = o + 13.5f; g.notes = 8; break;
        case Step::eHigh:        g.lowNote = 79.0f; g.highNote = 90.0f; g.notes = 10; g.separated = id.variant == 2; break;
        case Step::doubleStop:
        {
            // any detected note counts: the detector follows one string or the common period
            const DoubleStop ds = doubleStopOf (id, in);
            g.lowNote = (float) ds.low[0] - 13.0f;
            g.highNote = (float) ds.high[0] + 13.0f;
            g.sustainSec = 3.0f;
            break;
        }
    }
    return g;
}

std::string takeName (const TakeId& id, const Instrument& in)
{
    if (id.step == Step::silence)
        return "s0-ruhe";

    static const char* const letters[kMaxStrings] = { "b", "f", "c", "g", "d", "a", "e" };   // B = B-flat
    const int open = openOf (id, in);
    const char* letter = "x";
    for (int i = 0; i < kMaxStrings; ++i)
        if (kOpenNotes[i] == open)
            letter = letters[i];

    if (id.step == Step::doubleStop)
    {
        static const char* const variants[kDoubleStopVariants] = { "s8-doppel-quinte", "s8-doppel-oktave", "s8-doppel-terz-sexte" };
        return variants[std::min (std::max (id.variant, 0), kDoubleStopVariants - 1)];
    }

    std::string name = "s" + std::to_string ((int) id.step) + "-" + letter;
    if (id.step == Step::eHigh)
    {
        static const char* const variants[3] = { "-legato", "-detache", "-staccato" };
        name += variants[std::min (std::max (id.variant, 0), 2)];
    }
    return name;
}

//==============================================================================
// TakeFlow

namespace detail
{

void TakeFlow::reset (const std::vector<TakeId>& protocol)
{
    takes = protocol;
    states.assign (takes.size(), State::open);
    // 2.4: the steps in playing order; a take's step is its index there (Step values are not consecutive)
    order = stepOrder (takes);
    stageOf.assign (takes.size(), 0);
    for (size_t i = 0; i < takes.size(); ++i)
        stageOf[i] = (int) (std::find (order.begin(), order.end(), takes[i].step) - order.begin());
    cur = -1;
    reached = 0;
}

void TakeFlow::start()
{
    reached = 0;
    cur = takes.empty() ? -1 : 0;
    if (cur >= 0)
        states[0] = State::current;
}

int TakeFlow::stepOf (int index) const noexcept
{
    return index >= 0 && index < (int) stageOf.size() ? stageOf[(size_t) index] : -1;
}

Step TakeFlow::stepAt (int stage) const noexcept
{
    return stage >= 0 && stage < (int) order.size() ? order[(size_t) stage] : Step::silence;
}

TakeFlow::State TakeFlow::state (int index) const noexcept
{
    return index >= 0 && index < (int) states.size() ? states[(size_t) index] : State::open;
}

void TakeFlow::advance()
{
    cur = -1;
    for (size_t i = 0; i < takes.size(); ++i)
        if (states[i] == State::open && stageOf[i] <= reached)
        {
            cur = (int) i;
            states[i] = State::current;
            return;
        }
}

void TakeFlow::finishCurrent()
{
    if (cur < 0)
        return;
    states[(size_t) cur] = State::done;
    advance();
}

void TakeFlow::skipCurrent()
{
    if (cur < 0)
        return;
    states[(size_t) cur] = State::skipped;
    advance();
}

bool TakeFlow::redo (int index)
{
    if (index < 0 || index >= (int) takes.size() || stepOf (index) > reached)
        return false;
    const State s = states[(size_t) index];
    if (s != State::done && s != State::skipped)
        return false;
    if (cur >= 0 && cur != index)
        states[(size_t) cur] = State::open;
    cur = index;
    states[(size_t) index] = State::current;
    return true;
}

bool TakeFlow::canGoOn() const noexcept
{
    if (cur >= 0 || takes.empty())
        return false;
    for (size_t i = 0; i < takes.size(); ++i)
        if (stageOf[i] == reached && states[i] != State::done && states[i] != State::skipped)
            return false;
    return true;
}

bool TakeFlow::complete() const noexcept
{
    return reached >= stages() - 1 && canGoOn();
}

bool TakeFlow::next()
{
    if (! canGoOn() || reached >= stages() - 1)
        return false;
    ++reached;
    advance();
    return true;
}

} // namespace detail

//==============================================================================
// LiveCounter

struct LiveCounter::Impl
{
    Engine engine;
    Settings probe;
    TakeId take;
    Goal goal;
    Instrument instrument;
    double fs = 48000.0;
    float noise = -120.0f;
    int open = -1;

    std::vector<Engine::TraceRow> trace;
    MidiEventList events;
    long long samples = 0;

    // the note the engine sends now
    int    note = -1;
    double noteOn = 0.0, lastOff = -1.0;
    bool   noteLegato = false, noteCounted = false, noteWrong = false;
    float  noteMaxLevel = -120.0f;

    float  runningMin = 1.0e9f;
    double quietRun = 0.0, steady = 0.0, steadyBest = 0.0, lastHeard = -1.0, quietSince = 0.0;
};

LiveCounter::LiveCounter() : impl (std::make_unique<Impl>()) {}
LiveCounter::~LiveCounter() = default;

Settings LiveCounter::probeSettings (const Instrument& in, float noiseFloorDb0) noexcept
{
    Settings s = detail::probeBase (Settings(), std::max (in.lowest() - 1, kAbsLowestNote));
    s.inputGainDb = 0.0f;
    s.gateDb = noiseFloorDb0 > -119.0f ? detail::clampF (noiseFloorDb0 + 15.0f, -90.0f, -20.0f) : -60.0f;
    s.gateOffDb = s.gateDb - 6.0f;
    s.response = Response::Normal;
    s.octaveAttackGuard = true;  s.octaveAttackMs = 50.0f;
    s.octaveSustainGuard = true; s.octaveSustainMs = 11.0f;
    s.jumpGuard = false;
    s.bridgeMs = 30.0f;
    s.triad = false;
    s.audioHarmony = false;
    return s;
}

void LiveCounter::begin (const TakeId& id, const Instrument& in, double sampleRate, float noiseFloorDb0)
{
    Impl& d = *impl;
    d.take = id;
    d.instrument = in;
    d.goal = goalFor (id, in);
    d.fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
    d.noise = noiseFloorDb0;
    d.open = id.step == Step::silence ? -1 : openOf (id, in);
    d.probe = probeSettings (in, noiseFloorDb0);
    d.engine.prepare (d.fs);
    d.engine.setTrace (&d.trace);
    d.trace.clear();
    d.trace.reserve (2048);
    d.events.clear();
    d.events.reserve ((size_t) d.engine.maxEventsFor (256) + 16);
    d.samples = 0;
    d.note = -1;
    d.noteOn = 0.0;
    d.lastOff = -1.0;
    d.noteLegato = d.noteCounted = d.noteWrong = false;
    d.noteMaxLevel = -120.0f;
    d.runningMin = 1.0e9f;
    d.quietRun = d.steady = d.steadyBest = 0.0;
    d.lastHeard = -1.0;
    d.quietSince = 0.0;

    state = Progress();
    state.needed = d.goal.notes;
}

namespace
{
    bool inRange (const Goal& g, int note) noexcept
    {
        // open strings: the string's own semitone; runs: the whole semitones of the range
        if (g.highNote - g.lowNote < 1.5f)
            return std::abs ((float) note - 0.5f * (g.lowNote + g.highNote)) < 0.5f;
        return (float) note >= std::ceil (g.lowNote) && (float) note <= std::floor (g.highNote);
    }
}

void LiveCounter::push (const float* samples, int count)
{
    Impl& d = *impl;
    const Goal& g = d.goal;
    const bool silenceTake = d.take.step == Step::silence;
    const bool strokes = d.take.step == Step::openShort || d.take.step == Step::openStaccato;
    const bool sustainGoal = g.sustainSec > 0.0f && ! silenceTake;
    const bool doubleStop = d.take.step == Step::doubleStop;   // 2.2: any sounding note counts
    const double dt = (double) d.engine.hopSize() * (double) d.engine.decimation() / d.fs;

    for (int pos = 0; pos < count; pos += 256)
    {
        const int n = std::min (256, count - pos);
        for (int i = 0; i < n; ++i)
            if (std::abs (samples[pos + i]) >= 0.98f)
                state.clipped = true;

        d.trace.clear();
        d.events.clear();
        d.engine.process (samples + pos, n, d.probe, d.events);
        const double blockStart = (double) d.samples / d.fs;
        d.samples += n;

        // notes on the main channel
        for (const MidiEvent& e : d.events)
        {
            const int status = e.bytes[0] & 0xF0;
            if ((e.bytes[0] & 0x0F) != 0 || (status != 0x90 && status != 0x80))
                continue;
            const double t = blockStart + (double) e.sampleOffset / d.fs;
            const bool on = status == 0x90 && e.bytes[2] > 0;
            if (on)
            {
                d.noteLegato = d.note >= 0 || (d.lastOff >= 0.0 && t - d.lastOff < 0.03);
                d.note = e.bytes[1];
                d.noteOn = t;
                d.noteCounted = d.noteWrong = false;
                d.noteMaxLevel = -120.0f;
                if (silenceTake)
                    state.playedInSilence = true;
            }
            else if (e.bytes[1] == d.note)
            {
                const double length = t - d.noteOn;
                if (strokes && ! d.noteCounted && inRange (g, d.note) && ! d.noteLegato
                    && length >= (double) g.minNoteSec && length <= (double) g.maxNoteSec * 1.25)
                {
                    ++state.notes;
                    d.noteCounted = true;
                }
                if (d.noteMaxLevel > -119.0f && d.noise > -119.0f)
                    state.tooQuiet = d.noteMaxLevel < d.noise + 20.0f;
                d.note = -1;
                d.lastOff = t;
            }
        }

        // the hops of the block
        const double t = blockStart + (double) n / d.fs;   // the block's end: close enough for the page
        for (const Engine::TraceRow& row : d.trace)
        {
            const float level = row.levelDb;
            state.levelDb0 = level;
            if (d.samples > (long long) (0.05 * d.fs))
                d.runningMin = std::min (d.runningMin, level);

            const float floorRef = d.noise > -119.0f ? d.noise : std::min (d.runningMin, -60.0f);
            const bool clear = row.voiced && row.clarity >= 0.8f && level > floorRef + 15.0f;
            if (clear)
            {
                state.heardPitch = row.pitch;
                d.lastHeard = t;
            }
            else if (d.lastHeard < 0.0 || t - d.lastHeard > 0.3)
                state.heardPitch = -1.0f;

            if (level > floorRef + 10.0f)
                d.quietSince = t;
            state.quietSec = (float) (t - d.quietSince);

            if (d.note >= 0)
                d.noteMaxLevel = std::max (d.noteMaxLevel, level);

            if (silenceTake)
            {
                const bool played = (row.voiced && row.clarity >= 0.8f && level > d.runningMin + 25.0f) || d.note >= 0;
                if (played)
                {
                    d.quietRun = 0.0;
                    state.playedInSilence = true;
                }
                else
                    d.quietRun += dt;
                state.sustainSec = (float) d.quietRun;
            }
            else if (sustainGoal)
            {
                // 2.2: a double stop counts while it sounds; the detector may follow either string, the
                // common period below the lowest note, or nothing
                if (doubleStop ? level > floorRef + 20.0f : (row.active && row.note == d.open))
                    d.steady += dt;
                else
                    d.steady = 0.0;
                d.steadyBest = std::max (d.steadyBest, d.steady);
                state.sustainSec = (float) d.steadyBest;
            }

            // a note out of range counts once it has lasted 100 ms; a run note in range after 40 ms
            if (d.note >= 0 && ! silenceTake)
            {
                const double length = t - d.noteOn;
                if (! inRange (g, d.note) && ! doubleStop)
                {
                    if (! d.noteWrong && length >= 0.1)
                    {
                        ++state.wrongNotes;
                        d.noteWrong = true;
                    }
                }
                else if (! strokes && ! sustainGoal && ! d.noteCounted && length >= 0.04 && (! g.separated || ! d.noteLegato))
                {
                    ++state.notes;
                    d.noteCounted = true;
                }
                if (d.noteMaxLevel > -119.0f && d.noise > -119.0f && length >= 0.1)
                    state.tooQuiet = d.noteMaxLevel < d.noise + 20.0f;
            }
        }
    }

    state.seconds = (float) ((double) d.samples / d.fs);
    if (g.sustainSec > 0.0f)
        state.fraction = std::min (1.0f, state.sustainSec / g.sustainSec);
    else
        state.fraction = g.notes > 0 ? std::min (1.0f, (float) state.notes / (float) g.notes) : 0.0f;
    state.done = state.fraction >= 1.0f;
}

} // namespace calib
} // namespace vm
