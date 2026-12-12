// ViolinMIDI - tests for the 2.3 double-string repair: realistic double stops (weak low
// fundamentals, unequal strings, a coloured pickup) are played as two notes, the second note
// can go to a channel of its own, and an octave of the main note or the note before a step
// is no second note.
//
// Included by test_main.cpp after test_doublestring.h (dsRun, dsSounding, dsSettings).
#pragma once

namespace
{

/** A bowed double stop as a piezo delivers it: sawtooth partials shaped by a pickup and body
    response (weak fundamentals of low notes, a bridge hill), a few dB of random level per
    partial, a shared vibrato, the upper string `upperDb` weaker, a little bow noise. */
inline Signal ds23Signal (std::initializer_list<double> notes, double upperDb, unsigned seed, double seconds = 1.5)
{
    const double fs = 44100.0;
    Signal sig;
    sig.sampleRate = fs;
    const size_t lead = (size_t) (0.1 * fs), n = (size_t) (seconds * fs);
    sig.samples.assign (lead + n + lead, 0.0f);
    sig.truePitch.assign (sig.samples.size(), -1.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> unit (0.0, 1.0);
    const auto pickup = [] (double f) {
        double g = 1.0 / (1.0 + (120.0 / f) * (120.0 / f));
        const double modes[4][3] = { { 280, 4, 6 }, { 450, 5, 4 }, { 1100, 3, 3 }, { 2500, 1.5, 8 } };
        for (const auto& m : modes)
        {
            const double d = std::log2 (f / m[0]) * m[1];
            g *= std::pow (10.0, m[2] * std::exp (-0.5 * d * d) / 20.0);
        }
        return g;
    };
    const double vibRate = 5.6, vibPhase = 2.0 * kPi * unit (rng);
    int index = 0;
    for (double note : notes)
    {
        const double f0 = noteToHz (note), amp = 0.012 * std::pow (10.0, (index++ == 0 ? 0.0 : upperDb) / 20.0);
        double gains[64], offsets[64];
        for (int k = 1; k < 64; ++k)
        {
            gains[k] = pickup (k * f0) / k * std::pow (10.0, (10.0 * unit (rng) - 5.0) / 20.0);
            offsets[k] = 2.0 * kPi * unit (rng);
        }
        std::vector<float> y (n, 0.0f);
        double ph = 0.0, power = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / fs;
            const double vib = 0.2 * std::sin (2.0 * kPi * vibRate * t + vibPhase) * std::min (1.0, t / 0.3);
            ph += 2.0 * kPi * f0 * std::exp2 (vib / 12.0) / fs;
            double v = 0.0;
            for (int k = 1; k < 64 && k * f0 < 8000.0; ++k)
                v += gains[k] * std::sin (k * ph + offsets[k]);
            y[i] = (float) v;
            power += v * v;
        }
        const double norm = amp / std::sqrt (power / (double) n + 1.0e-12);
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / fs;
            const double env = std::min (1.0, t / 0.06) * std::min (1.0, (seconds - t) / 0.04);
            sig.samples[lead + i] += (float) (norm * env * y[i]);
        }
    }
    std::normal_distribution<double> noise (0.0, 0.0003);
    for (size_t i = 0; i < n; ++i)
    {
        sig.samples[lead + i] += (float) noise (rng);
        sig.truePitch[lead + i] = (float) *notes.begin();
    }
    return sig;
}

inline vm::Settings ds23Settings()
{
    vm::Settings s = dsSettings();
    s.inputGainDb = 21.5f;   // the violinist's 2.2 settings (Einmessen 2026-11-30)
    s.gateDb = -40.5f;
    s.gateOffDb = -45.5f;
    s.response = vm::Response::Safe;
    return s;
}

/** Share of the sustained blocks (0.45 s after the start to 0.1 s before the end) with exactly `want` sounding on `channels`. */
inline double ds23Both (const DsRun& r, double fs, std::initializer_list<int> channels, const std::set<int>& want, double seconds)
{
    int both = 0, blocks = 0;
    for (size_t i = 0; i < r.time.size(); i += 4)
    {
        if (r.time[i] < 0.1 + 0.45 || r.time[i] > 0.1 + seconds - 0.1)
            continue;
        ++blocks;
        std::set<int> on;
        for (int ch : channels)
            for (int x : dsSounding (r, fs, ch, r.time[i]))
                on.insert (x);
        both += on == want ? 1 : 0;
    }
    return (double) both / std::max (1, blocks);
}

//==============================================================================
void doubleString23Realistic()
{
    // Thirds, fourths, fifths and sixths over the range, upper string 0, 4 or 8 dB weaker.
    // 2.2 played many of these as nothing at all: the blurred single period kept the tracker
    // from starting (G3 + Bb3, F2 + A2) or it took their common subharmonic (D4 + F#4 -> D2).
    const int cases[][2] = { { 41, 45 }, { 45, 48 }, { 48, 57 }, { 55, 58 }, { 55, 60 }, { 59, 64 },
                             { 62, 66 }, { 62, 69 }, { 66, 71 }, { 69, 77 }, { 74, 79 }, { 52, 56 } };
    double sum = 0.0;
    int silent = 0, k = 0;
    for (const auto& c : cases)
    {
        const double upperDb = -4.0 * (k % 3);
        const Signal sig = ds23Signal ({ (double) c[0], (double) c[1] }, upperDb, 100u + (unsigned) k);
        ++k;
        const DsRun r = dsRun (sig, ds23Settings());
        const double both = ds23Both (r, sig.sampleRate, { 14 }, { c[0], c[1] }, 1.5);
        sum += both;
        silent += dsSounding (r, sig.sampleRate, 14, 1.0).empty() ? 1 : 0;
        if (both < 0.5)
            info ("%d + %d (upper %.0f dB): both notes %.0f %% of the time", c[0], c[1], upperDb, 100.0 * both);
        check (r.unbalanced == 0, "%d + %d: %d unbalanced note-on/off", c[0], c[1], r.unbalanced);
    }
    const double mean = sum / (double) std::size (cases);
    info ("realistic double stops: both notes %.0f %% of the sustained time, %d of %d silent at 1.0 s",
          100.0 * mean, silent, (int) std::size (cases));
    check (mean >= 0.7, "both notes only %.0f %% of the sustained time (2.2: 17 %%, 8 of 12 silent)", 100.0 * mean);
    check (silent == 0, "%d double stops sound no note at all", silent);
}

void doubleString23NoFalseSecond()
{
    // A single note an open string rings along with, an octave double stop and plain single notes:
    // no second note (an octave of the main note would only double its octave voices).
    int falseBlocks = 0, blocks = 0;
    const double singles[][2] = { { 64, 55 }, { 67, 62 }, { 57, 69 }, { 72, -1 }, { 79, -1 }, { 50, -1 } };
    unsigned seed = 300;
    for (const auto& c : singles)
    {
        const Signal sig = c[1] < 0 ? ds23Signal ({ c[0] }, 0.0, seed++) : ds23Signal ({ c[0], c[1] }, -14.0, seed++);
        const DsRun r = dsRun (sig, ds23Settings());
        for (size_t i = 0; i < r.time.size(); ++i)
        {
            blocks += r.note[i] >= 0 ? 1 : 0;
            falseBlocks += r.note[i] >= 0 && r.note2[i] >= 0 ? 1 : 0;
        }
    }
    for (const int octave : { 57, 62 })
    {
        const Signal sig = ds23Signal ({ (double) octave, (double) (octave + 12) }, -3.0, seed++);
        const DsRun r = dsRun (sig, ds23Settings());
        for (size_t i = 0; i < r.time.size(); ++i)
        {
            blocks += r.note[i] >= 0 ? 1 : 0;
            falseBlocks += r.note[i] >= 0 && r.note2[i] >= 0 && std::abs (r.note2[i] - r.note[i]) % 12 == 0 ? 1 : 0;
        }
    }
    info ("single notes, ringing open strings and octaves: a second note in %d of %d sounding blocks", falseBlocks, blocks);
    check (falseBlocks <= blocks / 50, "a false second note in %d of %d blocks", falseBlocks, blocks);
}

void doubleString23OwnChannel()
{
    // Settings::doubleChannel: the second note on a channel of its own, the main channel keeps one
    // note (a mono patch there plays it); 0 keeps 2.2's main channel; MIDI-Hauptstimme aus silences it.
    const Signal sig = dsSignal ({ 55.0, 62.0 });
    vm::Settings s = dsSettings();
    s.doubleChannel = 3;
    const DsRun own = dsRun (sig, s);
    const std::set<int> mainOn = dsSounding (own, sig.sampleRate, 14, 1.1), secondOn = dsSounding (own, sig.sampleRate, 2, 1.1);
    info ("doubleChannel 3: main channel %s, channel 3 %s", toString (std::vector<int> (mainOn.begin(), mainOn.end())).c_str(),
          toString (std::vector<int> (secondOn.begin(), secondOn.end())).c_str());
    check (mainOn.size() == 1 && secondOn.size() == 1, "main channel %d notes, channel 3 %d notes", (int) mainOn.size(), (int) secondOn.size());
    check (! mainOn.empty() && ! secondOn.empty() && std::set<int> { *mainOn.begin(), *secondOn.begin() } == std::set<int> { 55, 62 },
           "the two notes are not G3 and D4");
    check (own.unbalanced == 0, "doubleChannel 3: %d unbalanced note-on/off", own.unbalanced);

    s.doubleChannel = 0;
    const DsRun main = dsRun (sig, s);
    check (dsSounding (main, sig.sampleRate, 14, 1.1) == std::set<int> { 55, 62 }, "doubleChannel 0: not both on the main channel");

    s.doubleChannel = 3;
    s.midiMain = false;
    const DsRun off = dsRun (sig, s);
    int onCount = 0;
    for (const TimedEvent& te : off.events)
        onCount += (te.event.bytes[0] & 0xF0) == 0x90 && te.event.bytes[2] > 0 && (te.event.bytes[0] & 0x0F) != 15 ? 1 : 0;
    check (onCount == 0, "MIDI-Hauptstimme aus: %d note-ons outside the harmony channel", onCount);

    // A change of the channel mid-note ends the second note where it was started.
    s.midiMain = true;
    const DsRun moved = dsRun (sig, s, [] (double t, vm::Settings& x) { x.doubleChannel = t < 0.9 ? 3 : 5; });
    check (moved.unbalanced == 0, "channel change: %d unbalanced note-on/off", moved.unbalanced);
    check (dsSounding (moved, sig.sampleRate, 2, 1.3).empty() && dsSounding (moved, sig.sampleRate, 4, 1.3).size() == 1,
           "channel change: the second note did not move from channel 3 to 5");

    // The harmony channel chosen for the second note: it belongs to MIDI-Hauptstimme there too, so it
    // sounds with MIDI-Harmonien off (review 2.3).
    s.doubleChannel = s.triadChannel;
    s.midiHarmony = false;
    const DsRun onHarmony = dsRun (sig, s);
    const std::set<int> second16 = dsSounding (onHarmony, sig.sampleRate, s.triadChannel - 1, 1.1);
    info ("second note on the harmony channel, MIDI-Harmonien aus: %s", toString (std::vector<int> (second16.begin(), second16.end())).c_str());
    check (second16.size() == 1 && (*second16.begin() == 55 || *second16.begin() == 62),
           "second note on the harmony channel with MIDI-Harmonien off: %d notes", (int) second16.size());
    check (onHarmony.unbalanced == 0, "second note on the harmony channel: %d unbalanced note-on/off", onHarmony.unbalanced);
}

} // namespace
