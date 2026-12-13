// Tests for 2.4, area T: the target-note and intonation display (core/Intonation, the engine's meter).
#pragma once

#include "../core/Intonation.h"

namespace
{

constexpr double kT24Hops = 750.0;   // the engine's analysis rate

/** Feeds `seconds` of a pitch curve (fractional MIDI note per time, <= 0 unvoiced) and calls `each`
    after every hop with the time and the reading. */
template <typename Curve, typename Each>
void t24Feed (vm::Intonation& meter, double from, double seconds, Curve curve, Each each,
              vm::Intonation::Key key = {}, vm::Intonation::Reference ref = vm::Intonation::Reference::Tempered,
              float a4 = 440.0f)
{
    const int hops = (int) std::lround (seconds * kT24Hops);
    for (int i = 0; i < hops; ++i)
    {
        const double t = from + (double) i / kT24Hops;
        const double p = curve (t);
        vm::Intonation::Input in;
        in.voiced = p > 0.0;
        in.pitch = p > 0.0 ? (float) p : 0.0f;
        in.a4Hz = a4;
        in.key = key;
        in.reference = ref;
        each (t, meter.update (in));
    }
}

const char* t24State (vm::Intonation::State s)
{
    switch (s)
    {
        case vm::Intonation::State::Flat:   return "flat";
        case vm::Intonation::State::InTune: return "in tune";
        case vm::Intonation::State::Sharp:  return "sharp";
        default:                            return "none";
    }
}

void intonation24Steady()
{
    struct Case { double cents; vm::Intonation::State expected; };
    const Case cases[] = { { 3.0, vm::Intonation::State::InTune }, { -3.0, vm::Intonation::State::InTune },
                           { 12.0, vm::Intonation::State::Sharp }, { -12.0, vm::Intonation::State::Flat },
                           { 0.0, vm::Intonation::State::InTune }, { 30.0, vm::Intonation::State::Sharp } };
    for (const Case& c : cases)
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        const double pitch = 62.0 + c.cents / 100.0;
        int wrongState = 0, wrongNote = 0, unsettled = 0;
        t24Feed (meter, 0.0, 1.0, [&] (double) { return pitch; }, [&] (double t, const vm::Intonation::Reading& r)
        {
            wrongNote += r.note != 62 ? 1 : 0;
            if (t >= 0.2)   // the first average full (1/6 s): without vibrato the verdict is there at once
            {
                unsettled += r.settled ? 0 : 1;
                wrongState += r.state != c.expected ? 1 : 0;
            }
        });
        const auto& r = meter.reading();
        check (wrongNote == 0, "%+.0f ct: the target left D4 in %d hops", c.cents, wrongNote);
        check (wrongState == 0 && unsettled == 0, "%+.0f ct: %d hops not %s, %d unsettled", c.cents, wrongState, t24State (c.expected), unsettled);
        check (std::abs (r.cents - (float) c.cents) < 0.05f, "%+.0f ct: reads %.2f ct", c.cents, r.cents);
        check (r.vibrato < 0.5f, "%+.0f ct: a steady tone reads %.2f ct of vibrato", c.cents, r.vibrato);
        check (std::string (vm::Intonation::pitchName (r.note)) == "D" && vm::Intonation::octaveOf (r.note) == 4,
               "the name of note 62 is %s%d", vm::Intonation::pitchName (r.note), vm::Intonation::octaveOf (r.note));
    }

    // the state's hysteresis: in tune holds to 6 cents, enters at 5
    using S = vm::Intonation::State;
    check (vm::Intonation::classify (5.0f, S::None) == S::InTune, "5 ct from nothing is in tune");
    check (vm::Intonation::classify (5.6f, S::None) == S::Sharp, "5.6 ct from nothing is sharp");
    check (vm::Intonation::classify (5.6f, S::InTune) == S::InTune, "5.6 ct stays in tune");
    check (vm::Intonation::classify (-6.5f, S::InTune) == S::Flat, "-6.5 ct leaves in tune");
    // with slack (the first average alone, a vibrato still moving the mean): only verdicts it cannot change
    check (vm::Intonation::classify (3.0f, S::None, 1.5f) == S::InTune, "3 ct, slack 1.5: in tune");
    check (vm::Intonation::classify (3.0f, S::None, 4.0f) == S::None, "3 ct, slack 4: no verdict yet");
    check (vm::Intonation::classify (-20.0f, S::None, 8.0f) == S::Flat, "-20 ct, slack 8: flat");
    check (vm::Intonation::classify (9.0f, S::None, 5.0f) == S::None, "9 ct, slack 5: no verdict yet");
}

void intonation24Vibrato()
{
    // the spec's case: 6 Hz, +-40 cents around +2 cents: in tune all the time, the note stays
    struct Case { double rate, width, centre; bool inTune; };
    const Case cases[] = { { 6.0, 0.40, 0.02, true }, { 4.5, 0.40, 0.02, true }, { 5.0, 0.40, -0.02, true },
                           { 7.0, 0.40, 0.02, true }, { 6.0, 0.50, 0.00, true },
                           { 6.0, 0.40, 0.30, false },   // wide vibrato 30 cents sharp: next to the border, no flip
                           { 4.5, 0.40, -0.35, false } };
    for (const Case& c : cases)
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        int noteChanges = 0, last = -1, outOfTune = 0, settledOff = 0;
        float worst = 0.0f, widthSeen = 0.0f;
        unsigned serialAfterStart = 0;
        t24Feed (meter, 0.0, 4.0, [&] (double t) { return 69.0 + c.centre + c.width * std::sin (2.0 * kPi * c.rate * t); },
                 [&] (double t, const vm::Intonation::Reading& r)
        {
            if (last >= 0 && r.note != last)
                ++noteChanges;
            last = r.note;
            if (t < 0.01)
                serialAfterStart = r.serial;
            // from the first settled hop on: never a wrong verdict while the vibrato still moves the mean
            // (no verdict yet is fine), and in tune once both averages are full
            if (r.settled && (r.state == vm::Intonation::State::Sharp || r.state == vm::Intonation::State::Flat || (t >= 0.4 && r.state != vm::Intonation::State::InTune)))
                ++settledOff;
            if (t >= 0.5)
            {
                outOfTune += r.state != vm::Intonation::State::InTune ? 1 : 0;
                worst = std::max (worst, std::abs (r.cents - (float) (c.centre * 100.0)));
                widthSeen = r.vibrato;
            }
        });
        check (noteChanges == 0 && meter.reading().note == 69 && meter.reading().serial == serialAfterStart,
               "%.1f Hz +-%.0f ct around %+.0f ct: the target changed %d times (now %d)", c.rate, c.width * 100.0, c.centre * 100.0,
               noteChanges, meter.reading().note);
        check (worst < 3.0f, "%.1f Hz +-%.0f ct around %+.0f ct: the mean strays %.2f ct", c.rate, c.width * 100.0, c.centre * 100.0, worst);
        if (c.inTune)
        {
            check (outOfTune == 0, "%.1f Hz +-%.0f ct around %+.0f ct: %d hops not in tune", c.rate, c.width * 100.0, c.centre * 100.0, outOfTune);
            check (settledOff == 0, "%.1f Hz +-%.0f ct around %+.0f ct: %d settled hops not in tune right after the start", c.rate,
                   c.width * 100.0, c.centre * 100.0, settledOff);
        }
        check (std::abs (widthSeen - (float) (c.width * 100.0)) < 0.15f * (float) (c.width * 100.0),
               "%.1f Hz: vibrato width %.1f ct, played %.0f", c.rate, widthSeen, c.width * 100.0);
        if (gVerbose)
            info ("%.1f Hz +-%.0f ct around %+.0f ct: mean within %.2f ct, width %.1f ct", c.rate, c.width * 100.0, c.centre * 100.0, worst, widthSeen);
    }
}

// review 2.4: the verdict comes early, never contradicts the needle and is never wrong for a steady vibrato.
struct T24Judged
{
    bool judged = false, gone = false, wrong = false, against = false, again = false;
    double firstAt = -1.0;
    std::string firstWrong;
};

/** One note (pitch curve in cents around A4, <= -1000 = unvoiced) through a fresh meter: its verdicts against
    the played deviation `centre` (wrong beyond `tol`) and against the needle. From `judgeFrom` s on. */
template <typename Cents>
T24Judged t24Judge (vm::Intonation& meter, double seconds, double centre, double tol, Cents cents, double judgeFrom = 0.0)
{
    using S = vm::Intonation::State;
    T24Judged j;
    meter.reset();
    unsigned serial = 0;
    t24Feed (meter, 0.0, seconds, [&] (double t) { const double c = cents (t); return c <= -1000.0 ? 0.0 : 69.0 + c / 100.0; },
             [&] (double t, const vm::Intonation::Reading& r)
    {
        if (t == 0.0)
            serial = r.serial;
        if (! r.settled || ! r.active)
            return;
        // the label and the needle: in tune within 6 ct (hysteresis), sharp/flat beyond 5
        j.against = j.against || (r.state == S::InTune && std::abs (r.cents) > 6.0f) || (r.state == S::Sharp && r.cents <= 5.0f)
                    || (r.state == S::Flat && r.cents >= -5.0f);
        if (t < judgeFrom)
            return;
        if (r.state != S::None && ! j.judged)
        {
            j.judged = true;
            j.firstAt = t;
        }
        j.gone = j.gone || (j.judged && r.state == S::None);
        const bool wrongHere = (r.state == S::InTune && std::abs (centre) > 6.0 + tol) || (r.state == S::Sharp && centre < 5.0 - tol)
                            || (r.state == S::Flat && centre > -5.0 + tol);
        if (wrongHere && ! j.wrong)
        {
            char b[200];
            std::snprintf (b, sizeof (b), "%s at %.3f s (needle %.2f ct, vibrato %.1f, slack %.2f%s)", t24State (r.state), t, r.cents, r.vibrato,
                           r.slack(), r.provisional ? ", provisional" : "");
            j.firstWrong = b;
        }
        j.wrong = j.wrong || wrongHere;
    });
    // a vibrato reaching beyond 0.6 semitones may move the target (then the averages start again)
    j.again = meter.reading().serial != serial;
    return j;
}

void intonation24Sweep()
{
    const double rates[] = { 4.5, 5.0, 5.5, 6.0, 6.5, 7.0 };
    const double widths[] = { 0.0, 5.0, 10.0, 15.0, 20.0, 30.0, 40.0, 50.0 };
    constexpr int kPhases = 12;
    vm::Intonation meter;
    meter.prepare (kT24Hops);

    // a steady vibrato from the start: early, never wrong, judged by 0.385 s, steady notes at once
    {
        long long notes = 0, wrong = 0, gone = 0, against = 0, late = 0, early = 0, steadyLate = 0, restarted = 0;
        std::string firstWrong;
        for (double rate : rates)
            for (double width : widths)
                for (int ci = -24; ci <= 24; ++ci)
                    for (int ph = 0; ph < (width > 0.0 ? kPhases : 1); ++ph)
                    {
                        const double centre = ci * 0.5, phase = 2.0 * kPi * ph / kPhases;
                        const auto j = t24Judge (meter, 0.6, centre, 0.03 * width + 0.25,
                                                 [&] (double t) { return centre + width * std::sin (2.0 * kPi * rate * t + phase); });
                        ++notes;
                        wrong += j.wrong ? 1 : 0;
                        gone += j.gone ? 1 : 0;
                        against += j.against ? 1 : 0;
                        restarted += j.again ? 1 : 0;
                        late += ! j.again && (! j.judged || j.firstAt > 0.385) ? 1 : 0;
                        early += j.judged && j.firstAt < 0.2 ? 1 : 0;
                        steadyLate += width == 0.0 && (! j.judged || j.firstAt > 0.17) ? 1 : 0;
                        if (j.wrong && firstWrong.empty())
                            firstWrong = std::to_string (rate) + " Hz +-" + std::to_string ((int) width) + " ct around " + std::to_string (centre)
                                         + " ct: " + j.firstWrong;
                    }
        info ("steady vibrato, %lld notes: %lld judged before 0.2 s; wrong %lld, against the needle %lld, back to none %lld, "
              "not judged by 0.385 s %lld (%lld with a new target: +-50 ct beside the centre)", notes, early, wrong, against, gone, late, restarted);
        check (wrong == 0, "%lld notes with a wrong settled verdict, the first: %s", wrong, firstWrong.c_str());
        check (against == 0, "%lld notes with a verdict against the needle", against);
        check (gone * 1000 <= notes, "%lld notes whose verdict went back to none (the needle crossed the border)", gone);
        check (late == 0, "%lld notes without a verdict by 0.385 s", late);
        check (steadyLate == 0, "%lld steady notes judged after the first average", steadyLate);
    }

    // starts that are not steady (a scoop into the note, a vibrato that grows): the needle lags there, but the
    // label never contradicts it
    {
        long long notes = 0, against = 0;
        for (double rate : { 4.5, 5.5, 6.5 })
            for (double width : { 0.0, 20.0, 40.0 })
                for (int ci = -12; ci <= 12; ++ci)
                    for (int ph = 0; ph < 6; ++ph)
                    {
                        const double centre = ci, phase = 2.0 * kPi * ph / 6.0;
                        const auto scoop = t24Judge (meter, 0.6, centre, 0.0, [&] (double t)
                        {
                            return centre - (t < 0.1 ? 40.0 * (1.0 - t / 0.1) : 0.0) + width * std::sin (2.0 * kPi * rate * t + phase);
                        });
                        const auto grow = t24Judge (meter, 0.6, centre, 0.0, [&] (double t)
                        {
                            return centre + width * std::min (1.0, std::max (0.0, (t - 0.05) / 0.1)) * std::sin (2.0 * kPi * rate * t + phase);
                        });
                        notes += 2;
                        against += (scoop.against ? 1 : 0) + (grow.against ? 1 : 0);
                    }
        info ("scoops and growing vibrato, %lld notes: against the needle %lld", notes, against);
        check (against == 0, "%lld notes with a verdict against the needle", against);
    }

    // a bow change (a gap of 30 to 100 ms) inside a held vibrato note: the averages stay in step, no wrong verdict
    {
        long long notes = 0, wrong = 0, against = 0;
        std::string firstWrong;
        for (double rate : rates)
            for (double width : { 10.0, 20.0, 30.0, 40.0 })
                for (double gap : { 0.03, 0.06, 0.1 })
                    for (int ci = -10; ci <= 10; ++ci)
                        for (int pos = 0; pos < 6; ++pos)
                        {
                            const double centre = ci, at = 0.6 + 0.07 * pos;
                            const auto j = t24Judge (meter, 1.6, centre, 0.03 * width + 0.25, [&] (double t)
                            {
                                return t >= at && t < at + gap ? -1000.0 : centre + width * std::sin (2.0 * kPi * rate * t);
                            }, 0.4);
                            ++notes;
                            wrong += j.wrong ? 1 : 0;
                            against += j.against ? 1 : 0;
                            if (j.wrong && firstWrong.empty())
                                firstWrong = std::to_string (rate) + " Hz +-" + std::to_string ((int) width) + " ct around " + std::to_string (centre)
                                             + " ct, gap " + std::to_string ((int) (gap * 1000)) + " ms at " + std::to_string (at) + " s: " + j.firstWrong;
                        }
        info ("a gap in a vibrato note, %lld notes: wrong %lld, against the needle %lld", notes, wrong, against);
        check (wrong == 0, "%lld notes with a wrong verdict after a gap, the first: %s", wrong, firstWrong.c_str());
        check (against == 0, "%lld notes with a verdict against the needle", against);
    }
}

void intonation24Changes()
{
    // a slow glide across one border: the target switches once, never back
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        std::vector<int> targets;
        t24Feed (meter, 0.0, 3.0, [] (double t) { return t < 0.5 ? 60.1 : (t < 2.5 ? 60.1 + 0.8 * (t - 0.5) / 2.0 : 60.9); },
                 [&] (double, const vm::Intonation::Reading& r) { if (targets.empty() || targets.back() != r.note) targets.push_back (r.note); });
        check (targets.size() == 2 && targets[0] == 60 && targets[1] == 61, "a glide 60.1 -> 60.9: targets %s", toString (targets).c_str());
    }
    // a glide over two borders, with vibrato: each border once
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        std::vector<int> targets;
        t24Feed (meter, 0.0, 5.0, [] (double t) { return 60.0 + 0.4 * t + 0.25 * std::sin (2.0 * kPi * 5.5 * t); },
                 [&] (double, const vm::Intonation::Reading& r) { if (targets.empty() || targets.back() != r.note) targets.push_back (r.note); });
        check (targets == std::vector<int> ({ 60, 61, 62 }), "a vibrato glide 60 -> 62: targets %s", toString (targets).c_str());
    }
    // legato steps: the name follows at once, the mean starts over
    struct Step { double to; double maxMs; };
    const Step steps[] = { { 62.0, 22.0 }, { 59.0, 22.0 }, { 60.75, 52.0 }, { 72.0, 22.0 } };
    for (const Step& st : steps)
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        double switched = -1.0;
        unsigned serialBefore = 0;
        float centsAfter = 0.0f;
        t24Feed (meter, 0.0, 1.5, [&] (double t) { return t < 0.8 ? 60.0 : st.to; }, [&] (double t, const vm::Intonation::Reading& r)
        {
            if (t < 0.8)
                serialBefore = r.serial;
            else if (switched < 0.0 && r.note == (int) std::lround (st.to))
                switched = t;
            centsAfter = r.cents;
        });
        const double ms = (switched - 0.8) * 1000.0;
        check (switched > 0.0 && ms <= st.maxMs, "step 60 -> %.2f: the name follows after %.1f ms (at most %.0f)", st.to, ms, st.maxMs);
        check (meter.reading().serial == serialBefore + 1, "step 60 -> %.2f: the mean restarted %u times", st.to, meter.reading().serial - serialBefore);
        check (std::abs (centsAfter - (float) ((st.to - std::round (st.to)) * 100.0)) < 0.1f, "step 60 -> %.2f: reads %.2f ct", st.to, centsAfter);
        if (gVerbose)
            info ("step 60 -> %.2f: name after %.1f ms", st.to, ms);
    }
    // short detector errors (an octave up, a period error down; 1 hop to 15 ms) change nothing: not the
    // target, not the needle, not the vibrato width
    for (const double errorTo : { 81.02, 57.02, 50.0 })
        for (const double errorMs : { 1.4, 4.0, 12.0, 15.0 })
        {
            vm::Intonation meter;
            meter.prepare (kT24Hops);
            int changes = 0, last = -1;
            float worstCents = 0.0f, worstVibrato = 0.0f;
            const double until = 0.5 + errorMs * 0.001;
            t24Feed (meter, 0.0, 1.0, [&] (double t) { return t > 0.5 && t < until ? errorTo : 69.02; },
                     [&] (double t, const vm::Intonation::Reading& r)
            {
                changes += last >= 0 && r.note != last ? 1 : 0;
                last = r.note;
                if (t > 0.45)
                {
                    worstCents = std::max (worstCents, std::abs (r.cents - 2.0f));
                    worstVibrato = std::max (worstVibrato, r.vibrato);
                }
            });
            check (changes == 0 && worstCents < 1.0f && worstVibrato < 5.0f,
                   "a %.1f ms error to %.2f: the target moved %d times, the needle %.2f ct, vibrato %.1f ct", errorMs, errorTo,
                   changes, worstCents, worstVibrato);
        }
    // gaps: a short one keeps the reading, a pause ends it, the next note is there at once
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        bool lostInShortGap = false, endedInPause = false;
        int firstNewNote = -1;
        t24Feed (meter, 0.0, 2.0, [] (double t) { return (t > 0.6 && t < 0.65) || (t > 1.0 && t < 1.4) ? 0.0 : (t < 1.0 ? 64.0 : 67.0); },
                 [&] (double t, const vm::Intonation::Reading& r)
        {
            if (t > 0.6 && t < 0.66)
                lostInShortGap = lostInShortGap || ! r.active || ! r.settled || r.note != 64;
            if (t > 1.3 && t < 1.4)
                endedInPause = ! r.active && r.note == 64;
            if (t >= 1.4 && firstNewNote < 0)
                firstNewNote = r.note;
        });
        check (! lostInShortGap, "a 50 ms gap lost the reading");
        check (endedInPause, "a 400 ms pause did not end the reading (the last target staying)");
        check (firstNewNote == 67, "the first hop after the pause reads %d, not G4", firstNewNote);
    }
    // an attack the caller reports: a new target at once
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        vm::Intonation::Input in;
        in.voiced = true;
        in.pitch = 64.0f;
        for (int i = 0; i < 400; ++i)
            meter.update (in);
        in.pitch = 65.0f;
        in.onset = true;
        check (meter.update (in).note == 65, "an onset at F4 reads %d", meter.reading().note);
    }
}

void intonation24Just()
{
    using R = vm::Intonation::Reference;
    const auto cMajor = vm::Intonation::keyOf (0, 0);

    // E in C major: the major third 5/4, 386.3 cents above C, 13.7 cents under the tempered E
    check (std::abs (vm::Intonation::justOffsetCents (64, cMajor) + 13.686f) < 0.01f, "E4 in C major: %.3f ct", vm::Intonation::justOffsetCents (64, cMajor));
    check (std::abs (vm::Intonation::justCents (4) - 386.314f) < 0.01f, "the just major third: %.3f ct", vm::Intonation::justCents (4));
    check (std::abs (vm::Intonation::justOffsetCents (67, cMajor) - 1.955f) < 0.01f, "G4 in C major: %.3f ct", vm::Intonation::justOffsetCents (67, cMajor));
    check (vm::Intonation::justOffsetCents (63, cMajor) == 0.0f, "E-flat is not in C major: tempered");
    check (vm::Intonation::justOffsetCents (64, vm::Intonation::Key()) == 0.0f, "no key: tempered");
    // A minor (natural): C is its minor third 6/5
    check (std::abs (vm::Intonation::justOffsetCents (72, vm::Intonation::keyOf (9, 5)) - 15.641f) < 0.01f, "C in A minor: %.3f ct",
           vm::Intonation::justOffsetCents (72, vm::Intonation::keyOf (9, 5)));
    // a chord scale (Chord.h): G mixolydian, B is its major third
    const int8_t mixolydian[7] = { 0, 2, 4, 5, 7, 9, 10 };
    check (std::abs (vm::Intonation::justOffsetCents (71, vm::Intonation::keyOf (7, mixolydian, 7)) + 13.686f) < 0.01f, "B in G mixolydian");

    // a just E4 (386.3 cents above C4) reads in tune against "Rein", 13.7 flat against "Temperiert"
    const double justE = 60.0 + 386.314 / 100.0;
    for (const R ref : { R::Just, R::Tempered })
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        t24Feed (meter, 0.0, 1.0, [&] (double) { return justE; }, [] (double, const vm::Intonation::Reading&) {}, cMajor, ref);
        const auto& r = meter.reading();
        const bool just = ref == R::Just;
        check (r.note == 64 && r.inScale && r.keyRoot == 0, "just E4: target %d, in scale %d, key %d", r.note, (int) r.inScale, r.keyRoot);
        check (std::abs (r.cents - (just ? 0.0f : -13.686f)) < 0.05f, "just E4 against %s: %.2f ct", just ? "Rein" : "Temperiert", r.cents);
        check (r.state == (just ? vm::Intonation::State::InTune : vm::Intonation::State::Flat), "just E4 against %s: %s",
               just ? "Rein" : "Temperiert", t24State (r.state));
        check (std::abs (r.centsFor (R::Tempered) + 13.686f) < 0.05f && std::abs (r.centsFor (R::Just)) < 0.05f, "centsFor");
        check (std::abs (r.targetHz - (just ? 327.032f : 329.628f)) < 0.02f, "the target against %s: %.3f Hz", just ? "Rein" : "Temperiert", r.targetHz);
    }

    // a note outside the scale falls back to tempered
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        t24Feed (meter, 0.0, 0.5, [] (double) { return 63.02; }, [] (double, const vm::Intonation::Reading&) {}, cMajor, R::Just);
        check (! meter.reading().inScale && std::abs (meter.reading().cents - 2.0f) < 0.05f, "D-sharp in C major against Rein: %.2f ct",
               meter.reading().cents);
    }
}

void intonation24A4()
{
    // core: a pitch measured from 442 Hz is A4 exactly, its target 442 Hz (also just, A in C major is 5/3)
    {
        vm::Intonation meter;
        meter.prepare (kT24Hops);
        const double pitch = hzToNote (442.0, 442.0);
        t24Feed (meter, 0.0, 0.5, [&] (double) { return pitch; }, [] (double, const vm::Intonation::Reading&) {}, {}, vm::Intonation::Reference::Tempered, 442.0f);
        check (meter.reading().note == 69 && std::abs (meter.reading().cents) < 0.01f, "442 Hz at a4 = 442: note %d, %.2f ct", meter.reading().note, meter.reading().cents);
        check (std::abs (meter.reading().targetHz - 442.0f) < 0.01f, "the target at a4 = 442: %.3f Hz", meter.reading().targetHz);
    }

    // the engine: a violin tone at 442 Hz reads in tune with Kammerton 442, 7.9 cents sharp with 440
    for (const float a4 : { 442.0f, 440.0f })
    {
        vm::Settings s = baseSettings();
        s.a4Hz = a4;
        Timbre timbre;
        timbre.jitterCents = 0.0;
        Synth synth (48000.0, 7);
        const Signal x = synth.render ({ tone (hzToNote (442.0), 1.5, -20.0) }, timbre);
        vm::Engine engine;
        engine.prepare (48000.0);
        vm::MidiEventList events;
        events.reserve ((size_t) engine.maxEventsFor (64));
        for (size_t pos = 0; pos + 64 <= x.samples.size(); pos += 64)
        {
            events.clear();
            engine.process (x.samples.data() + pos, 64, s, events);
        }
        const auto r = vm::Intonation::unpack (engine.meter().tune);
        const float expected = a4 > 441.0f ? 0.0f : 7.85f;
        check (r.active && r.settled && r.note == 69, "a4 = %.0f: the engine reads note %d (active %d, settled %d)", a4, r.note, (int) r.active, (int) r.settled);
        check (std::abs (r.temperedCents - expected) < 1.5f, "a4 = %.0f: the engine reads %.2f ct, expected %.2f", a4, r.temperedCents, expected);
        check (vm::Intonation::classify (r.temperedCents, vm::Intonation::State::None)
                   == (a4 > 441.0f ? vm::Intonation::State::InTune : vm::Intonation::State::Sharp), "a4 = %.0f: state", a4);
    }
}

void intonation24Engine()
{
    // through the whole engine: a vibrato of +-40 cents at 6 Hz around +2 cents reads in tune, the note
    // stays; then a legato step a whole tone up, read within a few hops of the detector
    vm::Settings s = baseSettings();
    Timbre timbre;
    timbre.jitterCents = 0.0;
    Synth synth (48000.0, 11);
    Segment vib = tone (64.02, 2.0, -20.0);
    vib.vibratoDepth = 0.40;
    vib.vibratoRateHz = 6.0;
    Segment next = tone (66.0, 1.0, -20.0, 0.0);
    const Signal x = synth.render ({ vib, next }, timbre);

    vm::Engine engine;
    engine.prepare (48000.0);
    vm::MidiEventList events;
    events.reserve ((size_t) engine.maxEventsFor (64));
    int outOfTune = 0, otherNotes = 0, hops = 0;
    double stepRead = -1.0;
    for (size_t pos = 0; pos + 64 <= x.samples.size(); pos += 64)
    {
        events.clear();
        engine.process (x.samples.data() + pos, 64, s, events);
        const double t = (double) (pos + 64) / 48000.0;
        const auto r = vm::Intonation::unpack (engine.meter().tune);
        if (t > 0.5 && t < 2.0)
        {
            ++hops;
            outOfTune += vm::Intonation::classify (r.temperedCents, vm::Intonation::State::InTune) != vm::Intonation::State::InTune ? 1 : 0;
            otherNotes += r.note != 64 ? 1 : 0;
        }
        if (t > 2.0 && stepRead < 0.0 && r.note == 66)
            stepRead = t - 2.0;
    }
    check (hops > 0 && outOfTune == 0, "engine, vibrato around +2 ct: %d of %d blocks not in tune", outOfTune, hops);
    check (otherNotes == 0, "engine, vibrato: %d blocks with another target", otherNotes);
    check (stepRead > 0.0 && stepRead < 0.06, "engine, legato step E4 -> F#4: read after %.1f ms", stepRead * 1000.0);
    if (gVerbose)
        info ("engine: step read after %.1f ms", stepRead * 1000.0);

    // off: the master switch clears the reading
    s.enabled = false;
    events.clear();
    engine.process (x.samples.data(), 64, s, events);
    check (engine.meter().tune == 0, "the master switch off leaves a reading");
}

void intonation24Pack()
{
    vm::Intonation::Reading r;
    r.note = 71;
    r.active = true;
    r.settled = true;
    r.inScale = true;
    r.keyRoot = 7;
    r.temperedCents = -13.69f;
    r.justOffset = -13.69f;
    r.vibrato = 37.25f;
    const auto u = vm::Intonation::unpack (vm::Intonation::pack (r));
    check (u.note == 71 && u.active && u.settled && u.inScale && u.keyRoot == 7, "pack: flags");
    check (std::abs (u.temperedCents + 13.69f) < 0.006f && std::abs (u.justOffset + 13.69f) < 0.006f && std::abs (u.vibrato - 37.25f) < 0.006f,
           "pack: %.3f %.3f %.3f", u.temperedCents, u.justOffset, u.vibrato);
    check (vm::Intonation::pack (vm::Intonation::Reading()) == 0 && vm::Intonation::unpack (0).note == -1, "pack: none is 0");
    r.keyRoot = -1;
    r.temperedCents = 400.0f;   // clamped, never wraps
    check (vm::Intonation::unpack (vm::Intonation::pack (r)).keyRoot == -1 && vm::Intonation::unpack (vm::Intonation::pack (r)).temperedCents > 300.0f, "pack: limits");

    // cost: well under a microsecond per hop
    vm::Intonation meter;
    meter.prepare (kT24Hops);
    const auto start = std::chrono::steady_clock::now();
    float sink = 0.0f;
    t24Feed (meter, 0.0, 60.0, [] (double t) { return 69.0 + 0.3 * std::sin (2.0 * kPi * 6.0 * t); },
             [&] (double, const vm::Intonation::Reading& rd) { sink += rd.cents; }, vm::Intonation::keyOf (0, 0), vm::Intonation::Reference::Just);
    const double ns = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - start).count() / (60.0 * kT24Hops);
    check (ns < 1000.0 && std::isfinite (sink), "%.0f ns per hop", ns);
    if (gVerbose)
        info ("%.0f ns per hop (with the test's own pitch curve)", ns);
}

} // namespace
