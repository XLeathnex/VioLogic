// ViolinMIDI core - calibration (2.2): the sound examples (see CalibrationExample.h).
#include "CalibrationExample.h"

#include "Biquad.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace calib
{

namespace
{
    // the dynamics of the instructions: forte, mezzoforte ("mittlere / normale Lautstaerke"), piano ("leise")
    constexpr float kForte = 0.30f, kMezzo = 0.20f, kPiano = 0.11f;
    constexpr float kVibratoCents = 14.0f;
    constexpr double kStart = 0.1;   // a little silence before the first note

    int openOf (const TakeId& id, const Instrument& in) noexcept
    {
        if (id.step == Step::eHigh)
            return kOpenNotes[kMaxStrings - 1];
        return id.string >= 0 && id.string < in.strings ? in.open[id.string] : -1;
    }

    /** Separate strokes on one note (or a list of notes): length, spacing, level, attack, release. */
    void strokes (ExamplePlan& p, const std::vector<int>& notes, double length, double spacing, float level,
                  float attack, float release, bool openString)
    {
        double t = kStart;
        for (int n : notes)
        {
            ExampleNote e;
            e.note = (float) n;
            e.on = t;
            e.off = t + length;
            e.level = level;
            e.attackSec = attack;
            e.releaseSec = release;
            e.vibratoCents = openString || length < 0.2 ? 0.0f : kVibratoCents;
            p.notes.push_back (e);
            t += spacing;
        }
        p.seconds = t - spacing + length + 0.3;
    }

    /** The notes of one bow: slurred, gliding from one to the next. */
    void slurred (ExamplePlan& p, const std::vector<int>& notes, double each, float level, int open)
    {
        double t = kStart;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            ExampleNote e;
            e.note = (float) notes[i];
            e.on = t;
            e.off = t + each;
            e.level = level;
            e.attackSec = 0.12f;
            e.releaseSec = 0.2f;
            e.vibratoCents = notes[i] == open ? 0.0f : kVibratoCents;
            e.slurToNext = i + 1 < notes.size();
            p.notes.push_back (e);
            t += each;
        }
        p.seconds = t + 0.35;
    }

    /** A run up and down twice over the notes (17): the take wants 12 counted notes (goalFor), and the
        live counter hears some slurred steps as one bend, so a player who copies the example completes it. */
    std::vector<int> twice (const std::vector<int>& up)
    {
        std::vector<int> run;
        for (int round = 0; round < 2; ++round)
        {
            for (size_t i = round == 0 ? 0 : 1; i < up.size(); ++i)
                run.push_back (up[i]);
            for (size_t i = up.size() - 1; i-- > 0;)
                run.push_back (up[i]);
        }
        return run;
    }

    /** First position: open, whole tone, major third, fourth, fifth (the goal's range), up and down twice. */
    std::vector<int> scaleOn (int open)
    {
        return twice ({ open, open + 2, open + 4, open + 5, open + 7 });
    }

    double noteHz (double note) noexcept   { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

    /** The band-limiting correction of a saw at the wrap (PolyBLEP). */
    double polyBlep (double t, double dt) noexcept
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0;
        }
        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }
}

ExamplePlan examplePlan (const TakeId& id, const Instrument& in)
{
    ExamplePlan p;
    const int open = openOf (id, in);
    switch (id.step)
    {
        case Step::silence:
            break;
        case Step::openLong:        // forte, whole bow, held longer than the 3 s the take wants
            strokes (p, { open }, 3.4, 0.0, kForte, 0.15f, 0.3f, true);
            break;
        case Step::openShort:       // the 6 separated strokes of the instruction, a short pause between, mezzoforte
            strokes (p, { open, open, open, open, open, open }, 0.4, 0.6, kMezzo, 0.04f, 0.08f, true);
            break;
        case Step::openStaccato:    // short, crisp strokes
            strokes (p, { open, open, open, open, open, open, open, open }, 0.09, 0.28, kMezzo, 0.006f, 0.04f, true);
            break;
        case Step::runLegato:       // first position up and down twice, slurred, soft
            slurred (p, scaleOn (open), 0.22, kPiano, open);
            break;
        case Step::runDetache:      // one bow change per note, normal level
            strokes (p, scaleOn (open), 0.2, 0.23, kMezzo, 0.03f, 0.03f, false);
            break;
        case Step::runStaccato:     // the same run, every note short
            strokes (p, scaleOn (open), 0.09, 0.22, kMezzo, 0.006f, 0.03f, false);
            break;
        case Step::thirdPosition:   // 2.4: the 3rd position (fourth .. octave), once up and down, one bow per note
        {
            const std::vector<int> up { open + 5, open + 7, open + 9, open + 10, open + 12 };
            std::vector<int> run (up);
            for (size_t i = up.size() - 1; i-- > 0;)
                run.push_back (up[i]);
            strokes (p, run, 0.32, 0.36, kMezzo, 0.03f, 0.04f, false);
            break;
        }
        case Step::eHigh:           // A5 to E6 in the 3rd position, up and down twice, as the variant asks
        {
            const std::vector<int> run = twice ({ 81, 83, 85, 86, 88 });
            if (id.variant <= 0)
                slurred (p, run, 0.22, kPiano, -1);
            else if (id.variant == 1)
                strokes (p, run, 0.2, 0.23, kMezzo, 0.03f, 0.03f, false);
            else
                strokes (p, run, 0.09, 0.22, kMezzo, 0.006f, 0.03f, false);
            break;
        }
        case Step::doubleStop:      // held double stops, mezzoforte, together longer than the 3 s the take wants
        {
            const DoubleStop ds = doubleStopOf (id, in);
            const double each = ds.count > 1 ? 1.6 : 3.3;
            double t = kStart;
            for (int k = 0; k < ds.count; ++k)
            {
                ExampleNote e;
                e.note = (float) ds.low[k];
                e.note2 = (float) ds.high[k];
                e.on = t;
                e.off = t + each;
                e.level = kMezzo;
                e.attackSec = 0.1f;
                e.releaseSec = 0.2f;
                p.notes.push_back (e);
                t += each + 0.15;
            }
            p.seconds = t - 0.15 + 0.35;
            break;
        }
    }
    p.seconds = std::min (p.seconds, kExampleMaxSec);
    return p;
}

int exampleLength (const TakeId& id, const Instrument& in, double sampleRate)
{
    if (sampleRate < 1000.0)
        return 0;
    const ExamplePlan p = examplePlan (id, in);
    return p.notes.empty() ? 0 : (int) std::ceil (p.seconds * sampleRate);
}

int renderPlan (const ExamplePlan& plan, double fs, float* out, int capacity)
{
    if (out == nullptr || capacity <= 0 || fs < 1000.0 || plan.notes.empty())
        return 0;
    const int length = std::min (capacity, (int) std::ceil (std::min (plan.seconds, kExampleMaxSec) * fs));
    std::fill (out, out + length, 0.0f);

    const auto& notes = plan.notes;
    bool doubleStops = false;
    for (const auto& n : notes)
        doubleStops = doubleStops || n.note2 > 0.0f;
    const double gain = doubleStops ? 0.7 : 1.0;
    const double glide = 1.0 - std::exp (-1.0 / (0.012 * fs));   // the slur's glide, 12 ms

    for (int voice = 0; voice < (doubleStops ? 2 : 1); ++voice)
    {
        double phase = 0.0, freq = 0.0, env = 0.0;
        Biquad lp;
        size_t k = 0;
        int started = -1;   // the note whose pitch the voice has taken
        for (int i = 0; i < length; ++i)
        {
            const double t = (double) i / fs;
            while (k + 1 < notes.size() && notes[k + 1].on <= t)
                ++k;
            const ExampleNote& n = notes[k];
            const bool inNote = n.on <= t && t < n.off;
            const float pitch = voice == 0 ? n.note : n.note2;
            const bool sounding = inNote && pitch > 0.0f;

            if (sounding && started != (int) k)
            {
                // a new note: a slur glides there, a new stroke starts on it
                const bool slur = k > 0 && notes[k - 1].slurToNext && started == (int) k - 1;
                if (! slur || freq <= 0.0)
                    freq = noteHz ((double) pitch);
                lp.setLowpass (fs, std::min (std::max (2000.0 + 4.0 * noteHz ((double) pitch), 1500.0), 0.4 * fs), 0.6);
                started = (int) k;
            }
            if (sounding)
                freq += (noteHz ((double) pitch) - freq) * glide;

            // the bow: towards the note's level while it sounds, then the release
            const double target = sounding ? (double) n.level : 0.0;
            const double tau = std::max (1.0e-3, (double) (sounding ? n.attackSec : n.releaseSec) / 3.0);
            env += (target - env) * (1.0 - std::exp (-1.0 / (tau * fs)));

            if (freq <= 0.0)
                continue;
            double f = freq;
            if (sounding && n.vibratoCents > 0.0f)
            {
                const double since = t - n.on;
                const double depth = (double) n.vibratoCents * std::min (1.0, std::max (0.0, (since - 0.15) / 0.2));
                f *= std::pow (2.0, depth * std::sin (2.0 * 3.141592653589793 * 5.5 * since) / 1200.0);
            }
            const double dt = std::min (f / fs, 0.45);
            const double saw = 2.0 * phase - 1.0 - polyBlep (phase, dt);
            phase += dt;
            if (phase >= 1.0)
                phase -= 1.0;
            out[i] += (float) (lp.process (saw * env * gain));
        }
    }

    // a short fade at the end, then the peak limit (the dynamics stay as planned below it)
    const int fade = std::min (length, (int) (0.005 * fs));
    for (int i = 0; i < fade; ++i)
        out[length - 1 - i] *= (float) i / (float) fade;
    float peak = 0.0f;
    for (int i = 0; i < length; ++i)
        peak = std::max (peak, std::abs (out[i]));
    if (peak > kExamplePeak)
        for (int i = 0; i < length; ++i)
            out[i] *= kExamplePeak / peak;
    return length;
}

int renderExample (const TakeId& id, const Instrument& in, double sampleRate, float* out, int capacity)
{
    return renderPlan (examplePlan (id, in), sampleRate, out, capacity);
}

} // namespace calib
} // namespace vm
