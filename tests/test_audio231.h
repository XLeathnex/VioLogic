// Tests for 2.3.1, from the violinist's diagnosis of 2.3.0:
//  1. "Ganz sicher" fluttered the harmony while a note rang out between In and Out (CertainGate,
//     NoteTracker::ringing()).
//  2. The note rings out under In: a flip of the estimate to an overtone or a multiple of the period
//     neither ends nor changes it (NoteTracker ringing hold).
//  3. An open string plucked while its neighbour a fifth above still rings was read an octave low
//     (PitchDetector::openStringCheck, the common period of the two strings).
//  4. Total Free Voicing and an edited preset ("FV") in the audio harmonizer with the MIDI outputs off.
//  5./6. From the review of 2.3.1: other pairs at a common period, the exact note under it, an open
//     double stop; the ringing hold leaves a soft legato change and a foreign sound alone.
// Uses the helpers of test_harmonizer.h and test_integration22.h.
#pragma once

namespace
{

// A bowed note left to ring out: after the stroke the fundamental fades faster than the overtones, over
// a noise floor; optionally a second string ringing along.
inline std::vector<float> a231Ring (double fs, double note, double fundDecay, double overDecay, double noise,
                                    double alongSemis = 0.0, double alongDb = -200.0, double alongDecay = 3.0)
{
    const double f0 = 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
    const double f2 = f0 * std::pow (2.0, alongSemis / 12.0);
    std::vector<float> x ((size_t) (5.0 * fs));
    std::mt19937 rng (3);
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs;
        double v = 0.0;
        if (t >= 0.2)
        {
            const double tt = t - 0.2;
            const double att = std::min (1.0, tt / 0.03);
            for (int k = 1; k <= 10; ++k)
            {
                const double decay = k == 1 ? fundDecay : overDecay + 0.5 * k;
                const double db = tt < 0.8 ? 0.0 : -decay * (tt - 0.8);
                v += att * std::pow (10.0, db / 20.0) / k
                   * std::sin (2.0 * M_PI * f0 * k * std::sqrt (1.0 + 0.0003 * k * k) * tt + 0.3 * k);
            }
            const double adb = alongDb - (tt < 0.8 ? 0.0 : alongDecay * (tt - 0.8));
            for (int k = 1; k <= 6; ++k)
                v += att * std::pow (10.0, adb / 20.0) / (k * k) * std::sin (2.0 * M_PI * f2 * k * tt + 1.1 * k);
            v *= 0.12;
        }
        x[i] = (float) (v + noise * gauss (rng));
    }
    return x;
}

struct A231Decay
{
    int band = 0, audioOn = 0, toggles = 0, changes = 0, ends = 0;
    int firstNote = -1;
    double lastActiveDb = 0.0;
};

// What happens between In and Out: hops with the note on, the harmonizer's voices switching on or off
// within the same note, note changes, ends.
inline A231Decay a231Decay (const std::vector<float>& x, double fs, vm::Settings s)
{
    vm::Engine e;
    e.prepare (fs);
    std::vector<float> left (x.size()), right (x.size());
    vm::MidiEventList ev;
    ev.reserve (1 << 14);
    const int block = e.hopSize();
    A231Decay d;
    bool wasActive = false;
    int lastNote = -1, lastAudio = -1;
    for (size_t pos = 0; pos + (size_t) block <= x.size(); pos += (size_t) block)
    {
        ev.clear();
        e.process (x.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
        const auto& m = e.meter();
        const bool inBand = m.levelDb < s.gateDb && m.levelDb > s.gateOffDb;
        const int audio = m.audioVoiceCount > 0 ? 1 : 0;
        if (m.active)
        {
            d.lastActiveDb = m.levelDb;
            if (d.firstNote < 0)
                d.firstNote = m.note;
        }
        if (inBand && m.active)
        {
            ++d.band;
            d.audioOn += audio;
            if (wasActive && lastNote == m.note && lastAudio >= 0 && lastAudio != audio)
                ++d.toggles;
            if (wasActive && lastNote != m.note)
                ++d.changes;
        }
        if (wasActive && ! m.active && inBand)
            ++d.ends;
        wasActive = m.active;
        lastNote = m.note;
        lastAudio = audio;
    }
    return d;
}

inline vm::Settings a231Settings()
{
    vm::Settings s = int22Settings();
    s.response = vm::Response::Certain;
    s.gateDb = -39.0f;      // the violinist's In and Out
    s.gateOffDb = -52.0f;
    s.lowestNote = 34;
    return s;
}

// 1. "Ganz sicher", a note ringing out between In (-39) and Out (-52) over a noise floor: as clarity
// drops the gate closed and opened again, the voices stuttered (2.3.0: A4 21 and D4 37 switches,
// voices on half of the time). The note only rings there: the gate stays open until Out.
inline void audio231RingingGate()
{
    const double fs = 48000.0;
    for (double note : { 57.0, 62.0, 48.0 })
    {
        const auto x = a231Ring (fs, note, 20.0, 6.0, 0.002);
        const A231Decay d = a231Decay (x, fs, a231Settings());
        info ("note %.0f rings out: %d hops between In and Out, voices on %d, %d switches, %d note changes, %d ends; last note level %.1f dB",
              note, d.band, d.audioOn, d.toggles, d.changes, d.ends, d.lastActiveDb);
        check (d.band > 500, "note %.0f: the note does not ring out between In and Out (%d hops)", note, d.band);
        check (d.toggles == 0, "note %.0f: the voices switch %d times while the note rings out", note, d.toggles);
        check (d.audioOn >= d.band - 2, "note %.0f: the voices are off in %d of %d hops", note, d.band - d.audioOn, d.band);
        check (d.changes == 0 && d.ends == 0, "note %.0f: the note changes (%d) or ends (%d) above Out", note, d.changes, d.ends);
    }
}

// 2. The ringing hold: C3 with its octave ringing along (another string, -10 dB). Under In the estimate
// flips to C4 as the fundamental fades; 2.3.0 ended the note at -41 dB, 11 dB above Out, and the voices
// with it. Now it holds C3 until Out (or the end of the recording). The same for G3 and its octave.
inline void audio231RingingHold()
{
    const double fs = 48000.0;
    const struct { double note, alongDb; } cases[] = { { 48.0, -10.0 }, { 55.0, -12.0 } };
    for (const auto& c : cases)
    {
        const auto x = a231Ring (fs, c.note, 16.0, 8.0, 0.0008, 12.0, c.alongDb, 3.0);
        for (vm::Response r : { vm::Response::Certain, vm::Response::Safe })
        {
            vm::Settings s = a231Settings();
            s.response = r;
            const A231Decay d = a231Decay (x, fs, s);
            info ("note %.0f with its octave along, response %d: %d hops between In and Out, %d changes, %d ends, "
                  "voices on %d, last note level %.1f dB", c.note, (int) r, d.band, d.changes, d.ends, d.audioOn, d.lastActiveDb);
            check (d.firstNote == (int) c.note, "note %.0f: the note played is %d", c.note, d.firstNote);
            check (d.changes == 0, "note %.0f, response %d: %d note changes while it rings out", c.note, (int) r, d.changes);
            check (d.ends == 0, "note %.0f, response %d: the note ends above Out (last at %.1f dB)", c.note, (int) r, d.lastActiveDb);
            check (d.band > 1000, "note %.0f, response %d: only %d hops between In and Out", c.note, (int) r, d.band);
            if (r == vm::Response::Certain)
            {
                check (d.toggles == 0, "note %.0f: the voices switch %d times", c.note, d.toggles);
                check (d.audioOn >= d.band - 2, "note %.0f: the voices are off in %d of %d hops", c.note, d.band - d.audioOn, d.band);
            }
        }
    }
}

// 3. Open G3 plucked while open D4, a pure fifth above, still rings (7 strings, A#1 lowest). Together they
// repeat only at their common period, G2, and 2.3.0 read G2 with clarity 1.0: the zigzag D4/G3 <-> G2
// of the diagnosis (G2 has no energy of its own, 45-58 dB under G3). Now: G3, or D4 where that string
// is the louder one, never G2.
inline std::vector<float> a231Pluck (double fs, double along)
{
    const auto pluck = [fs] (std::vector<float>& x, double f0, double start, double peak, double decayDbS)
    {
        for (size_t i = (size_t) (start * fs); i < x.size(); ++i)
        {
            const double t = (double) i / fs - start;
            const double env = std::min (1.0, t / 0.002) * std::pow (10.0, -decayDbS * t / 20.0);
            double v = 0.0;
            for (int k = 1; k <= 12; ++k)
                v += std::pow (10.0, -1.5 * (k - 1) * t / 20.0) / std::pow ((double) k, 1.3)
                   * std::sin (2.0 * M_PI * f0 * k * std::sqrt (1.0 + 0.0002 * k * k) * t + 0.7 * k);
            x[i] += (float) (peak * env * v);
        }
    };
    std::vector<float> x ((size_t) (3.0 * fs));
    const double g3 = 440.0 * std::pow (2.0, -14.0 / 12.0);
    pluck (x, 1.5 * g3, 0.2, 0.25, 6.0);                             // D4
    const double dAt = 0.25 * std::pow (10.0, -6.0 * 0.6 / 20.0);     // D4's level when G3 is plucked
    pluck (x, g3, 0.8, dAt / along, 8.0);                            // G3
    std::mt19937 rng (7);
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    for (auto& v : x)
        v += 0.0002f * gauss (rng);
    return x;
}

inline void audio231OpenFifth()
{
    const double fs = 48000.0;
    for (double along : { 0.3, 0.5, 0.8, 1.0 })
        for (vm::Response r : { vm::Response::Safe, vm::Response::Normal })
        {
            const auto x = a231Pluck (fs, along);
            vm::Settings s;   // the diagnosis: "Sicher", A#1, 60 ms jump guard, strong articulation
            s.lowestNote = 34;
            s.response = r;
            s.gateDb = -46.0f;
            s.gateOffDb = -49.0f;
            s.articulation = vm::Articulation::Strong;
            s.jumpGuard = true;
            s.jumpWindowMs = 60.0f;
            s.overlapMs = 190.0f;
            s.releaseMs = 340.0f;
            vm::Engine e;
            e.prepare (fs);
            vm::MidiEventList ev;
            ev.reserve (1 << 14);
            const int block = e.hopSize();
            int voiced = 0, low = 0, active = 0, lowNotes = 0, g3 = 0, hops = 0, other = 0;
            for (size_t pos = 0; pos + (size_t) block <= x.size(); pos += (size_t) block)
            {
                ev.clear();
                e.process (x.data() + pos, block, s, ev);
                const double t = (double) pos / fs;
                if (t < 0.85 || t > 2.3)
                    continue;
                const auto& m = e.meter();
                ++hops;
                if (m.voiced)
                {
                    ++voiced;
                    low += m.pitch < 47.0f ? 1 : 0;
                }
                if (m.active)
                {
                    ++active;
                    lowNotes += m.note < 47 ? 1 : 0;
                    g3 += m.note == 55 ? 1 : 0;
                    other += m.note != 55 && m.note != 62 ? 1 : 0;
                }
            }
            info ("G3 plucked, D4 ringing at %.1f of it, response %d: %d of %d estimates under B2, %d of %d note hops under B2, %d on G3",
                  along, (int) r, low, voiced, lowNotes, active, g3);
            check (low == 0, "D4 at %.1f, response %d: %d estimates an octave low", along, (int) r, low);
            check (lowNotes == 0, "D4 at %.1f, response %d: the note is an octave low in %d hops", along, (int) r, lowNotes);
            if (along <= 0.5)
                check (g3 >= active - 45 && active > 900, "D4 at %.1f, response %d: G3 in only %d of %d note hops", along, (int) r, g3, active);
            // Nearly as loud, D4 may keep the note (the sounding one stays until the other string is
            // clearly stronger), but a note sounds throughout and it is one of the two strings.
            check (active == hops && other == 0, "D4 at %.1f, response %d: a note in %d of %d hops, %d of them neither G3 nor D4",
                   along, (int) r, active, hops, other);
        }
}

// 4. "Feste Harmonien" with the audio harmonizer alone (both MIDI outputs off, as the violinist plays):
// Total Free Voicing and an edited preset voicing ("Dreiklang FV") reach the harmonizer, hop by hop the
// voices are the harmony the stage computes, and they sound.
inline void audio231FreeVoicing()
{
    const double fs = 48000.0;
    Synth synth (fs, 23);
    const Signal sig = synth.render ({ rest (0.2), tone (62.0, 1.2, -20, 0.03), rest (0.3) }, Timbre());
    for (int kind = 0; kind < 3; ++kind)
    {
        vm::Settings s = int22Settings();
        s.midiMain = false;
        s.midiHarmony = false;
        s.harmonySource = vm::HarmonySource::FixedKey;
        if (kind == 0)
        {
            s.voicing = vm::scale::kFreeVoicing;   // an octave below, the fifth, the octave above
            s.freeVoicing = vm::scale::maskBit (-12) | vm::scale::maskBit (7) | vm::scale::maskBit (12);
        }
        else
        {
            s.voicing = 0;                         // the triad, edited: and the octave above
            s.voicingEdited = true;
            s.voicingVoices = vm::scale::presetMask (0) | vm::scale::maskBit (12);
            s.rootInHarmony = kind == 2;
        }
        vm::Engine e;
        e.prepare (fs);
        std::vector<float> left (sig.samples.size()), right (sig.samples.size());
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        int steady = 0, same = 0, most = 0, midi = 0;
        for (size_t pos = 0; pos + (size_t) block <= sig.samples.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (sig.samples.data() + pos, block, s, ev, left.data() + pos, right.data() + pos);
            midi += (int) ev.size();
            const double t = (double) pos / fs;
            if (t < 0.5 || t > 1.3)
                continue;
            const auto& m = e.meter();
            ++steady;
            most = std::max (most, m.audioVoiceCount);
            // the harmony as notes: the stage's voices, the root too where it joins
            std::vector<int> want (m.triad, m.triad + std::max (0, m.triadCount));
            std::vector<int> got;
            for (int i = 0; i < m.audioVoiceCount; ++i)
                got.push_back ((int) std::lround (m.audioVoice[i]));
            std::sort (want.begin(), want.end());
            std::sort (got.begin(), got.end());
            want.erase (std::unique (want.begin(), want.end()), want.end());
            got.erase (std::unique (got.begin(), got.end()), got.end());
            same += ! want.empty() && want == got ? 1 : 0;
        }
        const double out = hzRms (left, (long long) (0.5 * fs), (long long) (1.3 * fs));
        info ("voicing kind %d: %d of %d steady hops with the harmony's voices (at most %d), out %.4f, %d MIDI events",
              kind, same, steady, most, out, midi);
        check (midi == 0, "kind %d: %d MIDI events with both outputs off", kind, midi);
        check (same >= steady - 2, "kind %d: the audio voices differ from the harmony in %d of %d hops", kind, steady - same, steady);
        check (most == (kind == 2 ? 4 : 3), "kind %d: %d voices", kind, most);   // the triad's root joins only with rootInHarmony
        check (out > 0.01, "kind %d: the voices are silent (%.4f)", kind, out);
    }
}

// 5. Review of 2.3.1: other pairs repeat at an open pair's common period too. A note a fourth above the
// upper string (G4 while D4 rings) or below the lower one (E4 while A4 rings, A3 while D4 rings) must not
// be read as the ringing string or the octave of the note: the estimate is the note, or a subharmonic of
// it (the tracker's guards know that one). E5 with A4 ringing comes out exact, not up to F5. An open
// double stop G3 + D4 keeps the note already sounding.
inline float a231Estimate (double fs, double played, double ringing, double ringAmp, double hint, double partialExp,
                           int analyses, std::vector<float>* all = nullptr)
{
    const auto hz = [] (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); };
    const int hop = (int) std::lround (fs / 750.0);
    vm::PitchDetector d;
    d.prepare (fs, (float) hz (26.8) * 0.97f, (float) hz (109.2) * 1.03f, hop);
    d.setRange ((float) hz (34.0 - 1.2), (float) hz (105.0 + 1.2));
    float open[7];
    const int openNotes[7] = { 34, 41, 48, 55, 62, 69, 76 };
    for (int i = 0; i < 7; ++i)
        open[i] = (float) hz (openNotes[i]);
    d.setOpenStrings (open, 7);
    d.setWindow (1.25f, 4.0f);
    std::vector<float> buf ((size_t) hop);
    const double f1 = hz (played), f2 = hz (ringing);
    const auto tone = [partialExp] (double f, double t)
    {
        double v = 0.0;
        for (int k = 1; k <= 30 && k * f < 5000.0; ++k)
            v += std::sin (2.0 * M_PI * k * f * t + 0.3 * k) / std::pow ((double) k, partialExp);
        return v;
    };
    float last = 0.0f;
    long long i = 0;
    for (int h = 0; h < 200 + analyses; ++h)
    {
        for (int j = 0; j < hop; ++j, ++i)
        {
            const double t = (double) i / fs;
            buf[(size_t) j] = (float) (0.1 * (tone (f1, t) + ringAmp * tone (f2, t)));
        }
        d.push (buf.data(), hop);
        if (h < 200)
            continue;
        const auto r = d.analyse (hint > 0.0 ? (float) (fs / hz (hint)) : 0.0f, hint > 0.0);
        last = r.valid ? (float) (69.0 + 12.0 * std::log2 (fs / r.period / 440.0)) : 0.0f;
        if (all != nullptr)
            all->push_back (last);
    }
    return last;
}

inline void audio231OpenPairs()
{
    const double fs = 48000.0;
    const struct { double played, ringing; } fourths[] = { { 67.0, 62.0 }, { 64.0, 69.0 }, { 57.0, 62.0 } };
    for (const auto& c : fourths)
        for (double amp : { 0.5, 0.8, 1.0, 1.2 })
        {
            std::vector<float> est;
            a231Estimate (fs, c.played, c.ringing, amp, c.played, 2.0, 40, &est);
            int wrong = 0, under = 0;
            for (float e : est)
            {
                wrong += std::abs (e - (float) c.ringing) < 0.5f || std::abs (e - (float) c.played - 12.0f) < 0.5f ? 1 : 0;
                const float below = (float) c.played - e;
                under += std::abs (below) < 0.5f || std::abs (below - 12.0f) < 0.5f || std::abs (below - 19.02f) < 0.5f
                       || std::abs (below - 24.0f) < 0.5f ? 1 : 0;
            }
            info ("%.0f played, %.0f ringing at %.1f: %d of %zu estimates the ringing string or the octave above, %d the note or under it",
                  c.played, c.ringing, amp, wrong, est.size(), under);
            // (the rest, a lag pulled aside by the other string, is exactly as in 2.3.0)
            check (wrong == 0, "%.0f with %.0f ringing at %.1f: %d estimates at the ringing string or the octave", c.played, c.ringing, amp, wrong);
        }

    for (double rate : { 48000.0, 44100.0 })
        for (double amp : { 0.8, 1.0, 1.2 })
        {
            std::vector<float> est;
            a231Estimate (rate, 76.0, 69.0, 1.0 / amp, 76.0, 2.0, 40, &est);
            float worst = 0.0f;
            for (float e : est)
                worst = std::max (worst, std::min (std::abs (e - 76.0f), std::abs (e - 69.0f)));
            info ("E5 played with A4 ringing (E5 %.1f times as loud), %.0f Hz: furthest estimate %.2f semitones from either string",
                  amp, rate, worst);
            check (worst < 0.25f, "E5 with A4 ringing, %.0f Hz: an estimate %.2f semitones off", rate, worst);
        }

    for (double hint : { 55.0, 62.0 })
    {
        std::vector<float> est;
        a231Estimate (fs, 55.0, 62.0, 1.0, hint, 1.0, 400, &est);
        int same = 0, low = 0;
        for (float e : est)
        {
            same += std::abs (e - (float) hint) < 0.5f ? 1 : 0;
            low += e < 47.0f ? 1 : 0;
        }
        // (2.3.0: G2 in 370 of 400; the rest, where the correlation picks another lag, is unchanged)
        info ("open double stop G3 + D4, balanced, %.0f sounding: %d of %zu estimates that note, %d under B2", hint, same, est.size(), low);
        check (same >= (int) est.size() * 9 / 10 && low == 0, "double stop with %.0f sounding: %d of %zu estimates that note, %d under B2",
               hint, same, est.size(), low);
    }
}

// 6. Review of 2.3.1: the ringing hold is no more than that. A soft legato change under In (a fifth up,
// an octave down or up, the level held there) is a change of note as in 2.3.0, and a foreign sound that
// keeps the level between Out and In does not keep a note that has rung out.
inline std::vector<float> a231Slur (double fs, double from, double to, double toAt)
{
    std::vector<float> x ((size_t) (3.5 * fs));
    std::mt19937 rng (11);
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    double phase = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs;
        double db = -120.0;
        if (t >= 0.2)
            db = t < 1.0 ? -33.0 : t < 1.5 ? -33.0 - 10.0 * (t - 1.0) / 0.5 : -43.0;
        const double att = std::min (1.0, std::max (0.0, (t - 0.2) / 0.03));
        const double note = t < toAt ? from : to;
        phase += 2.0 * M_PI * 440.0 * std::pow (2.0, (note - 69.0) / 12.0 + 0.1 / 12.0 * std::sin (2.0 * M_PI * 5.5 * t) / 12.0) / fs;
        double v = 0.0;
        for (int k = 1; k <= 12; ++k)
            v += std::sin (k * phase + 0.4 * k) / k;
        x[i] = (float) (att * std::pow (10.0, db / 20.0) / 0.906 * v + 0.0002 * gauss (rng));
    }
    return x;
}

inline void audio231RingingRelease()
{
    const double fs = 48000.0;
    for (double step : { 7.0, -12.0, 12.0 })
        for (vm::Response r : { vm::Response::Safe, vm::Response::Certain })
        {
            const auto x = a231Slur (fs, 62.0, 62.0 + step, 1.8);
            vm::Settings s = a231Settings();
            s.response = r;
            vm::Engine e;
            e.prepare (fs);
            vm::MidiEventList ev;
            ev.reserve (1 << 14);
            const int block = e.hopSize();
            int ringingHops = 0, newHops = 0, after = 0;
            for (size_t pos = 0; pos + (size_t) block <= x.size(); pos += (size_t) block)
            {
                ev.clear();
                e.process (x.data() + pos, block, s, ev);
                const double t = (double) pos / fs;
                const auto& m = e.meter();
                if (t > 1.6 && t < 1.8 && m.active && m.levelDb < s.gateDb)
                    ++ringingHops;
                if (t > 2.3 && t < 3.3)
                {
                    ++after;
                    newHops += m.active && m.note == (int) (62.0 + step) ? 1 : 0;
                }
            }
            info ("D4 held soft under In, legato %+.0f, response %d: %d hops under In before, the new note in %d of %d hops after",
                  step, (int) r, ringingHops, newHops, after);
            check (ringingHops > 20, "legato %+.0f, response %d: the note is not under In before the change", step, (int) r);
            check (newHops >= after - 5, "legato %+.0f, response %d: the new note in only %d of %d hops", step, (int) r, newHops, after);
        }

    // A4 rings out (15 dB/s) into a foreign sound (C#3, not one of its partials) that stays at -46 dB.
    std::vector<float> x ((size_t) (4.0 * fs));
    std::mt19937 rng (5);
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs;
        double v = 0.0;
        if (t >= 0.2)
        {
            const double db = t < 1.0 ? -30.0 : -30.0 - 15.0 * (t - 1.0);
            for (int k = 1; k <= 10; ++k)
                v += std::pow (10.0, db / 20.0) / 0.906 / k * std::sin (2.0 * M_PI * 440.0 * k * (t - 0.2) + 0.2 * k);
        }
        if (t >= 2.0)
            for (int k = 1; k <= 10; ++k)
                v += std::pow (10.0, -46.0 / 20.0) / 0.906 / k * std::sin (2.0 * M_PI * 138.59 * k * (t - 2.0) + 0.5 * k);
        x[i] = (float) (v + 0.0002 * gauss (rng));
    }
    for (vm::Response r : { vm::Response::Safe, vm::Response::Certain })
    {
        vm::Settings s = a231Settings();
        s.response = r;
        vm::Engine e;
        e.prepare (fs);
        vm::MidiEventList ev;
        ev.reserve (1 << 14);
        const int block = e.hopSize();
        int a4Late = 0, late = 0;
        double lowest = 0.0;
        for (size_t pos = 0; pos + (size_t) block <= x.size(); pos += (size_t) block)
        {
            ev.clear();
            e.process (x.data() + pos, block, s, ev);
            const double t = (double) pos / fs;
            const auto& m = e.meter();
            if (t > 3.0)
            {
                ++late;
                a4Late += m.active && m.note == 69 ? 1 : 0;
                lowest = std::min (lowest, (double) m.levelDb);
            }
        }
        info ("A4 rung out into a foreign sound, response %d: A4 still on in %d of %d hops from 3 s (level from %.1f dB)",
              (int) r, a4Late, late, lowest);
        check (lowest > s.gateOffDb, "the foreign sound does not keep the level above Out (%.1f dB)", lowest);
        check (a4Late == 0, "response %d: A4 held in %d of %d hops over a foreign sound", (int) r, a4Late, late);
    }
}

} // namespace
