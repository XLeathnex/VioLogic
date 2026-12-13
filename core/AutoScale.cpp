// Auto-Scale (2.4), see AutoScale.h.
#include "AutoScale.h"

#include "Scale.h"

#include <algorithm>
#include <cmath>

namespace vm
{

namespace
{
    constexpr int   kCandidates = 12 * AutoScale::kModeCount;
    constexpr float kProfileWeight = 0.35f;   // the key profile next to the share in the scale
    constexpr float kTonicWeight = 0.8f;      // the tonic evidence
    constexpr float kTemperature = 0.035f;    // softmax of the scores
    constexpr float kOwnNotesWeight = 0.6f;   // the duration-weight the new key's own notes need together
    constexpr double kLongSec = 0.6;          // a long note is tonic evidence
    constexpr double kOnsetSec = 0.03;        // the accent is the highest level in this time after the start
    constexpr double kFullWeightSec = 0.25;   // a note this long weighs 1; shorter ones less, longer ones up to:
    constexpr float kMaxDurationWeight = 2.5f;

    /** Degree weights of a key profile: tonic, fifth, third, the mode's own colour, other scale notes. */
    float profile (int mode, int degree) noexcept
    {
        const unsigned m = scale::mask (0, mode, false);
        if (((m >> degree) & 1u) == 0)
            return 0.0f;
        if (degree == 0)
            return 1.0f;
        if (degree == 7)
            return 0.6f;
        if (degree == 3 || degree == 4)
            return 0.5f;
        // the colour of the mode: Dorian's sixth, Mixolydian's seventh, the minor scales' leading note
        if ((mode == 1 && degree == 9) || (mode == 4 && degree == 10) || (mode == 8 && degree == 9))
            return 0.3f;
        if ((mode == 7 || mode == 8) && degree == 11)
            return 0.35f;
        return 0.25f;
    }

    struct Table
    {
        float p[scale::kScaleCount][12];
        Table() noexcept
        {
            for (int m = 0; m < scale::kScaleCount; ++m)
                for (int d = 0; d < 12; ++d)
                    p[m][d] = profile (m, d);
        }
    };

    const Table& profiles() noexcept
    {
        static const Table t;   // built once, before the audio thread needs it (AutoScale::prepare)
        return t;
    }

    float scoreKey (int root, int mode, const float (&w)[12], const float (&cue)[12], float total) noexcept
    {
        if (total <= 0.0f)
            return 0.0f;
        const unsigned m = scale::mask (root, mode, false);
        const auto& p = profiles().p[scale::clampMode (mode)];
        float in = 0.0f, fit = 0.0f;
        for (int pc = 0; pc < 12; ++pc)
        {
            if (((m >> pc) & 1u) != 0)
                in += w[pc];
            fit += w[pc] * p[(pc - root + 12) % 12];
        }
        const float tonic = cue[root] + 0.25f * cue[(root + 7) % 12];
        return (in + kProfileWeight * fit + kTonicWeight * tonic) / total;
    }
}

AutoScale::Config AutoScale::configFor (const Settings& s) noexcept
{
    Config c;
    c.notes = std::clamp (s.autoScaleNotes, kMinWindow, kMaxNotes);
    c.confidence = std::clamp (s.autoScaleConfidence, 0.3f, 0.95f);
    c.lock = s.autoScaleLock;
    return c;
}

void AutoScale::prepare (double hopsPerSecond) noexcept
{
    hopRate = hopsPerSecond > 1.0 ? hopsPerSecond : 750.0;
    phraseRestHops = std::max (1, (int) std::lround (kPhraseRestSec * hopRate));
    longHops = std::max (1, (int) std::lround (kLongSec * hopRate));
    onsetHops = std::max (1, (int) std::lround (kOnsetSec * hopRate));
    (void) profiles();
}

void AutoScale::reset (int root, int mode) noexcept
{
    for (auto& n : ring)
        n = Note();
    ringHead = ringCount = 0;
    curActive = false;
    curNote = -1;
    curHops = 0;
    curFirst = true;
    restHops = 1 << 20;
    pendingEnd = false;
    haveAvg = false;
    keyRoot = scale::pitchClass (root);
    keyMode = scale::clampMode (mode);
    keyConfidence = 0.0f;
    heard = 0;
    withNote = false;
    streak = 0;
    streakRoot = streakMode = -1;
}

void AutoScale::forgetNote() noexcept
{
    curActive = false;
    curNote = -1;
    curHops = 0;
    pendingEnd = false;
    restHops = 1 << 20;
}

float AutoScale::durationWeight (int hops) const noexcept
{
    const double sec = (double) hops / hopRate;
    if (sec <= kFullWeightSec)
        return (float) std::max (0.05, sec / kFullWeightSec);
    return (float) std::min ((double) kMaxDurationWeight, std::sqrt (sec / kFullWeightSec));
}

float AutoScale::accentOf (float onsetDb) const noexcept
{
    if (! haveAvg)
        return 1.0f;
    return std::clamp (1.0f + (onsetDb - avgOnsetDb) / 12.0f, 0.6f, 1.5f);
}

void AutoScale::finish() noexcept
{
    Note n;
    n.note = curNote;
    n.weight = durationWeight (curHops) * accentOf (curOnsetDb);
    n.first = curFirst;
    n.longNote = curHops >= longHops;
    n.serial = serial;
    ring[ringHead] = n;
    ringHead = (ringHead + 1) % kMaxNotes;
    ringCount = std::min (ringCount + 1, kMaxNotes);

    avgOnsetDb = haveAvg ? avgOnsetDb + 0.25f * (curOnsetDb - avgOnsetDb) : curOnsetDb;
    haveAvg = true;
    curActive = false;
    curNote = -1;
}

void AutoScale::gather (float (&w)[12], float (&cue)[12], float& total, int& count) const noexcept
{
    for (int i = 0; i < 12; ++i)
        w[i] = cue[i] = 0.0f;
    total = 0.0f;

    const int window = std::clamp (cfg.notes, kMinWindow, kMaxNotes);
    const int finished = std::min (ringCount, window - (curActive ? 1 : 0));
    count = finished + (curActive ? 1 : 0);
    if (count == 0)
        return;

    // newest first; the oldest note of a full window weighs 0.6
    int lowest = 128, lowestPc = -1;
    float lowestWeight = 0.0f;
    const auto add = [&] (int note, float weight, bool first, bool last, bool longNote, int rank)
    {
        const float recency = window > 1 ? 1.0f - 0.4f * (float) rank / (float) (window - 1) : 1.0f;
        const float x = weight * recency;
        const int pc = scale::pitchClass (note);
        w[pc] += x;
        total += x;
        cue[pc] += x * ((last ? 0.6f : 0.0f) + (first ? 0.3f : 0.0f) + (longNote ? 0.3f : 0.0f));
        if (note < lowest)
        {
            lowest = note;
            lowestPc = pc;
            lowestWeight = x;
        }
    };

    int rank = 0;
    if (curActive)
        add (curNote, durationWeight (curHops) * accentOf (curOnsetDb), curFirst, false, curHops >= longHops, rank++);
    for (int i = 0; i < finished; ++i)
    {
        const Note& n = ring[(ringHead - 1 - i + 2 * kMaxNotes) % kMaxNotes];
        add (n.note, n.weight, n.first, n.last, n.longNote, rank++);
    }
    if (lowestPc >= 0)
        cue[lowestPc] += 0.3f * lowestWeight;   // the lowest note: often the tonic (or its fifth)
}

AutoScale::Result AutoScale::analyse() const noexcept
{
    Result r;
    r.root = keyRoot;
    r.mode = keyMode;

    float w[12], cue[12], total = 0.0f;
    int count = 0;
    gather (w, cue, total, count);
    if (total <= 0.0f)
        return r;

    // every candidate, and the key in force if it is not one (a start key such as Lydian or a pentatonic)
    float score[kCandidates + 1];
    unsigned set[kCandidates + 1];
    int current = -1;
    for (int k = 0; k < kCandidates; ++k)
    {
        const int root = k / kModeCount, mode = kModes[k % kModeCount];
        score[k] = scoreKey (root, mode, w, cue, total);
        set[k] = scale::mask (root, mode, false);
        if (root == keyRoot && mode == keyMode)
            current = k;
    }
    int n = kCandidates;
    if (current < 0)
    {
        current = n++;
        score[current] = scoreKey (keyRoot, keyMode, w, cue, total);
        set[current] = scale::mask (keyRoot, keyMode, false);
    }
    r.currentScore = score[current];
    score[current] += kBias;

    int best = current;
    for (int k = 0; k < n; ++k)
        if (score[k] > score[best])
            best = k;

    // softmax; a key's confidence is the share of its set of notes
    float sum = 0.0f;
    float p[kCandidates + 1];
    for (int k = 0; k < n; ++k)
        sum += (p[k] = std::exp ((score[k] - score[best]) / kTemperature));
    float bestShare = 0.0f, currentShare = 0.0f;
    for (int k = 0; k < n; ++k)
    {
        if (set[k] == set[best])
            bestShare += p[k];
        if (set[k] == set[current])
            currentShare += p[k];
    }

    r.root = best < kCandidates ? best / kModeCount : keyRoot;
    r.mode = best < kCandidates ? kModes[best % kModeCount] : keyMode;
    r.score = score[best] - (best == current ? kBias : 0.0f);
    r.confidence = bestShare / sum;
    r.currentConfidence = currentShare / sum;
    return r;
}

void AutoScale::decide (unsigned noteSerial, bool atNoteStart) noexcept
{
    float w[12], cue[12], total = 0.0f;
    gather (w, cue, total, heard);
    const Result r = analyse();
    keyConfidence = r.currentConfidence;

    const bool other = r.root != keyRoot || r.mode != keyMode;
    bool wins = other && ! cfg.lock && heard >= kMinNotes && r.confidence >= cfg.confidence
             && r.score - (r.currentScore + kBias) >= kMargin;

    // A new set of notes needs two notes of its own (not in the key in force) with some duration.
    if (wins)
    {
        const unsigned own = scale::mask (r.root, r.mode, false) & ~scale::mask (keyRoot, keyMode, false);
        if (own != 0)
        {
            int notes = 0;
            float weight = 0.0f;
            const int window = std::clamp (cfg.notes, kMinWindow, kMaxNotes);
            const int finished = std::min (ringCount, window - (curActive ? 1 : 0));
            if (curActive && ((own >> scale::pitchClass (curNote)) & 1u) != 0)
            {
                ++notes;
                weight += durationWeight (curHops);
            }
            for (int i = 0; i < finished; ++i)
            {
                const Note& n = ring[(ringHead - 1 - i + 2 * kMaxNotes) % kMaxNotes];
                if (((own >> scale::pitchClass (n.note)) & 1u) != 0)
                {
                    ++notes;
                    weight += n.weight;
                }
            }
            wins = notes >= 2 && weight >= kOwnNotesWeight;
        }
    }

    if (! wins)
    {
        streak = 0;
        streakRoot = streakMode = -1;
        return;
    }

    if (r.root != streakRoot || r.mode != streakMode)
    {
        streakRoot = r.root;
        streakMode = r.mode;
        streak = 1;
        streakSerial = noteSerial;
    }
    else if (noteSerial != streakSerial)
    {
        ++streak;
        streakSerial = noteSerial;
    }

    if (streak >= 2)
    {
        keyRoot = r.root;
        keyMode = r.mode;
        keyConfidence = r.confidence;
        withNote = atNoteStart;
        ++changeCount;
        streak = 0;
        streakRoot = streakMode = -1;
    }
}

bool AutoScale::hop (const MidiEvent* events, int count, float levelDb, const Config& c) noexcept
{
    cfg = c;
    isLocked = c.lock;
    const unsigned before = changeCount;

    for (int i = 0; i < count; ++i)
    {
        const MidiEvent& e = events[i];
        const int status = e.bytes[0] & 0xF0;
        const int note = e.bytes[1] & 0x7F;
        const bool on = status == 0x90 && e.bytes[2] > 0;
        const bool off = status == 0x80 || (status == 0x90 && e.bytes[2] == 0);

        if (on)
        {
            bool first = ringCount == 0 && ! curActive;
            if (curActive)
                finish();                    // a legato change
            else
                first = first || restHops >= phraseRestHops;
            curActive = true;
            curNote = note;
            curHops = 0;
            curOnsetDb = levelDb;
            curFirst = first;
            pendingEnd = false;
            ++serial;
            decide (serial, true);
        }
        else if (off && curActive && note == curNote)
        {
            finish();
            restHops = 0;
            pendingEnd = true;
        }
    }

    if (curActive)
    {
        if (curHops < onsetHops)
            curOnsetDb = std::max (curOnsetDb, levelDb);
        ++curHops;
    }
    else if (restHops < (1 << 20))
    {
        ++restHops;
        if (pendingEnd && restHops >= phraseRestHops)
        {
            // the phrase ended on the last note: tonic evidence, decided now (no note sounds)
            pendingEnd = false;
            if (ringCount > 0)
                ring[(ringHead - 1 + kMaxNotes) % kMaxNotes].last = true;
            decide (serial, false);
        }
    }

    return changeCount != before;
}

} // namespace vm
