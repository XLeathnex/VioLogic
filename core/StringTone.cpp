// ViolinMIDI core - 2.4: the tone of a string in a position (see StringTone.h).
#include "StringTone.h"

#include "Biquad.h"
#include "Types.h"

#include <algorithm>
#include <cmath>

namespace vm
{
namespace tone
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kMinFundamentalDb = -100.0f;

    inline float clampF (float v, float lo, float hi) noexcept   { return std::min (hi, std::max (lo, v)); }
    inline bool near (float a, float b) noexcept                 { return std::abs (a - b) < 1.0e-3f; }
}

bool samePrint (const Print& a, const Print& b) noexcept
{
    if (! near (a.f0Hz, b.f0Hz) || ! near (a.centroidHz, b.centroidHz) || ! near (a.hfRatioDb, b.hfRatioDb))
        return false;
    for (int k = 0; k < kHarmonics - 1; ++k)
        if (! near (a.harmonicDb[k], b.harmonicDb[k]))
            return false;
    return true;
}

int windowLength (double fs, double f0Hz) noexcept
{
    const double periods = f0Hz > 1.0 ? 4.0 * fs / f0Hz : 0.09 * fs;
    return (int) std::lround (std::min (std::max (periods, 0.023 * fs), 0.09 * fs));
}

bool measureWindow (const float* x, int n, double fs, double f0Hz, float* scratch, Features& out) noexcept
{
    out = Features();
    if (x == nullptr || scratch == nullptr || n < 64 || ! (f0Hz > 20.0) || fs < 8000.0)
        return false;

    // Hann window from a rotating phasor (no cosine per sample)
    const double step = 2.0 * kPi / (double) (n - 1);
    const double cw = std::cos (step), sw = std::sin (step);
    double c = 1.0, s = 0.0, sumW = 0.0, sumW2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * c;
        const float xi = std::isfinite (x[i]) ? x[i] : 0.0f;
        scratch[i] = (float) (xi * w);
        sumW += w;
        sumW2 += w * w;
        const double c2 = c * cw - s * sw;
        s = s * cw + c * sw;
        c = c2;
    }
    if (sumW <= 0.0 || sumW2 <= 0.0)
        return false;

    // Goertzel at the harmonics: mean power of each partial (A^2 / 2)
    double powerSum = 0.0, weighted = 0.0;
    for (int k = 0; k < kHarmonics; ++k)
    {
        const double fk = (double) (k + 1) * f0Hz;
        if (fk >= 0.45 * fs)
        {
            out.levelDb[k] = -200.0f;
            continue;
        }
        const double coeffK = 2.0 * std::cos (2.0 * kPi * fk / fs);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s0 = (double) scratch[i] + coeffK * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        const double mag2 = std::max (0.0, s1 * s1 + s2 * s2 - coeffK * s1 * s2);
        const double p = 2.0 * mag2 / (sumW * sumW);
        out.levelDb[k] = (float) (10.0 * std::log10 (std::max (p, 1.0e-20)));
        powerSum += p;
        weighted += p * fk;
    }

    // the energy above 2.5 kHz: fourth-order Butterworth high-pass on the windowed signal
    Biquad hp1, hp2;
    const double edge = std::min ((double) kHighBandHz, 0.45 * fs);
    hp1.setHighpass (fs, edge, 0.54119610);
    hp2.setHighpass (fs, edge, 1.30656296);
    double high = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double y = hp2.process (hp1.process ((double) scratch[i]));
        high += y * y;
    }
    out.highDb = (float) (10.0 * std::log10 (std::max (high / sumW2, 1.0e-20)));

    out.f0Hz = (float) f0Hz;
    out.centroidHz = powerSum > 0.0 ? (float) (weighted / powerSum) : (float) f0Hz;
    out.hfRatioDb = clampF (out.highDb - out.levelDb[0], -100.0f, 100.0f);
    for (int k = 1; k < kHarmonics; ++k)
        out.harmonicDb[k - 1] = clampF (out.levelDb[k] - out.levelDb[0], kFloorDb, 60.0f);
    out.valid = out.levelDb[0] > kMinFundamentalDb;
    return out.valid;
}

void Accumulator::add (const Features& f) noexcept
{
    if (! f.valid || ! (f.f0Hz > 0.0f))
        return;
    ++n;
    centroidRatio += (double) (f.centroidHz / f.f0Hz);
    hf += (double) f.hfRatioDb;
    for (int k = 0; k < kHarmonics - 1; ++k)
        harmonics[k] += (double) f.harmonicDb[k];
    f0s.push_back (f.f0Hz);
}

Print Accumulator::print (int minWindows) const
{
    Print p;
    if (n < std::max (minWindows, 1) || f0s.empty())
        return p;
    std::vector<float> sorted (f0s);
    std::nth_element (sorted.begin(), sorted.begin() + (long) (sorted.size() / 2), sorted.end());
    const float f0 = sorted[sorted.size() / 2];
    p.f0Hz = f0;
    p.centroidHz = (float) (centroidRatio / n) * f0;
    p.hfRatioDb = (float) (hf / n);
    for (int k = 0; k < kHarmonics - 1; ++k)
        p.harmonicDb[k] = (float) (harmonics[k] / n);
    return p;
}

float distance (const Features& f, const Print& r) noexcept
{
    if (! f.valid || ! r.measured() || ! (f.f0Hz > 0.0f))
        return 0.0f;
    double sum = 0.0, weight = 0.0;
    for (int k = 0; k < kHarmonics - 1; ++k)
    {
        const float a = f.harmonicDb[k], b = r.harmonicDb[k];
        if (a <= kFloorDb + 1.0f && b <= kFloorDb + 1.0f)
            continue;   // neither has this partial
        const double d = clampF (a - b, -24.0f, 24.0f) / 6.0;
        sum += d * d;
        weight += 1.0;
    }
    const double dh = clampF (f.hfRatioDb - r.hfRatioDb, -24.0f, 24.0f) / 5.0;
    sum += 1.5 * dh * dh;
    weight += 1.5;
    const double dc = ((double) f.centroidHz / f.f0Hz - (double) r.centroidHz / r.f0Hz) / 0.6;
    sum += dc * dc;
    weight += 1.0;
    return (float) (sum / weight);
}

float stringBase (int openNote) noexcept
{
    return clampF ((float) (openNote - 52) / 24.0f, 0.0f, 1.0f);
}

} // namespace tone

//==============================================================================
namespace
{
    constexpr int kOpen[7] = { 34, 41, 48, 55, 62, 69, 76 };   // B-flat 1 .. E5, as calib::kOpenNotes
    constexpr float kBiasHigh = 0.3f;       // without other evidence: the 1st position on the higher string
    constexpr float kMaxSpectralLlr = 3.0f;
    constexpr float kBrightRange = 0.15f;   // a sharp or soft stroke moves the index this far from the string's own
}

void StringToneEstimator::prepare (double sampleRate)
{
    fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
    int size = 1;
    while (size < (int) std::ceil (0.1 * fs) + 16)
        size <<= 1;
    ring.assign ((size_t) size, 0.0f);
    window.assign ((size_t) size, 0.0f);
    scratch.assign ((size_t) size, 0.0f);
    mask = size - 1;
    coeffHop = -1.0;
    reset();
}

void StringToneEstimator::reset() noexcept
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    pos = 0;
    noteOn = false;
    note = hiString = loString = -1;
    noteAttack = 0;
    sinceNote = sinceAnalysis = 0.0;
    llrSum = hfDevSum = 0.0;
    llrCount = hfDevCount = 0;
    contextLlr = 0.0f;
    onHigh = true;
    spectral = false;
    chosen = chosenOpen = -1;
    pos3 = 0;
    target = smoothed = 0.5f;
    last = tone::Features();
    pastCount = pastHead = 0;
}

void StringToneEstimator::hop (const Settings& s, bool active, int trackerNote, float pitch, unsigned attack, double hopSec) noexcept
{
    if (! active || trackerNote < 0 || ! (pitch > 0.0f))
    {
        if (noteOn)
            endNote();
    }
    else
    {
        if (! noteOn || trackerNote != note || attack != noteAttack)
        {
            if (noteOn)
                endNote();
            noteAttack = attack;
            startNote (s, trackerNote);
        }
        sinceNote += hopSec;
        sinceAnalysis += hopSec;
        if (sinceNote >= kSettleSec && sinceAnalysis >= kAnalysisSec)
        {
            sinceAnalysis = 0.0;
            analyse (s, pitch);
        }
    }

    if (hopSec != coeffHop)
    {
        coeffHop = hopSec;
        coeff = 1.0 - std::exp (-std::max (hopSec, 0.0) / kSmoothSec);
    }
    smoothed += (float) ((double) (target - smoothed) * coeff);
}

void StringToneEstimator::startNote (const Settings& s, int n)
{
    // the instrument as the profile's lowest note gives it (calib::Instrument::fromLowestNote)
    const int lowest = s.lowestNote;
    strings = 4 + (lowest <= 49 ? 1 : 0) + (lowest <= 42 ? 1 : 0) + (lowest <= 35 ? 1 : 0);
    for (int i = 0; i < strings; ++i)
        open[i] = kOpen[7 - strings + i];

    noteOn = true;
    note = n;
    sinceNote = sinceAnalysis = 0.0;
    llrSum = hfDevSum = 0.0;
    llrCount = hfDevCount = 0;

    // the candidates: the highest string that reaches the note (1st position), and the string below
    // while the note lies in its 3rd position (up to the 4th finger, a fifth plus a fourth)
    hiString = 0;
    for (int i = 0; i < strings; ++i)
        if (open[i] <= n)
            hiString = i;
    loString = hiString >= 1 && n >= open[hiString] && n <= open[hiString - 1] + 12 ? hiString - 1 : -1;

    contextLlr = loString >= 0 ? contextFor (n) : 0.0f;
    onHigh = contextLlr + kBiasHigh >= 0.0f;
    decide (s);
}

float StringToneEstimator::contextFor (int n) const noexcept
{
    // the last notes: low on the lower string (1st position) speaks for the higher string; a note
    // only the higher string reaches too; one in the shared band for the string it was found on
    const int oL = open[loString], oH = open[hiString];
    float forHigh = 0.5f, forLow = 0.5f, w = 1.0f;
    for (int k = 0; k < pastCount; ++k)
    {
        const Past& p = past[(pastHead - 1 - k + 2 * kContext) % kContext];
        if (p.note < 0)
            continue;
        if (p.note < oL + 5)
            forHigh += 0.7f * w;
        else if (p.note < oH)
            forLow += 0.1f * w;   // a fourth or more up the lower string: 1st position (4th finger) as often as 3rd
        else if (p.note <= oL + 12)
            (p.string == loString ? forLow : forHigh) += w;
        else
            forHigh += w;
        w *= 0.8f;
    }
    (void) n;
    return tone::clampF (std::log (forHigh / forLow), -2.0f, 2.0f);
}

void StringToneEstimator::endNote() noexcept
{
    if (note >= 0)
    {
        past[pastHead] = { note, chosen };
        pastHead = (pastHead + 1) % kContext;
        pastCount = std::min (pastCount + 1, (int) kContext);
    }
    noteOn = false;
}

void StringToneEstimator::analyse (const Settings& s, float pitch) noexcept
{
    const int kAbs = 7 - strings;   // the calibration keeps the string data per absolute string (index 0 = B-flat 1)
    const double a4 = std::min (std::max ((double) s.a4Hz, (double) kMinA4Hz), (double) kMaxA4Hz);
    const double f0 = a4 * std::pow (2.0, ((double) pitch - 69.0) / 12.0);
    const int n = std::min (tone::windowLength (fs, f0), (int) ring.size());
    // the newest n samples, oldest first
    int from = (pos - n + (int) ring.size()) & mask;
    for (int i = 0; i < n; ++i)
    {
        window[(size_t) i] = ring[(size_t) from];
        from = (from + 1) & mask;
    }
    if (! tone::measureWindow (window.data(), n, fs, f0, scratch.data(), last))
        return;

    // the A/B matrix: 1st position on the higher string against 3rd position on the lower one
    if (loString >= 0)
    {
        const tone::Print& high = s.stringTone[kAbs + hiString][0];   // kept per absolute string
        const tone::Print& low = s.stringTone[kAbs + loString][1];
        if (high.measured() && low.measured())
        {
            const float llr = 2.0f * (tone::distance (last, low) - tone::distance (last, high));
            llrSum += (double) tone::clampF (llr, -kMaxSpectralLlr, kMaxSpectralLlr);
            ++llrCount;
        }
    }
    const int before = chosen;
    decide (s);
    if (chosen != before)
    {
        hfDevSum = 0.0;
        hfDevCount = 0;
    }

    // the stroke: brighter or darker than the fingerprint of that string and position
    if (chosen >= 0)
    {
        const tone::Print& ref = s.stringTone[kAbs + chosen][pos3 == 1 ? 0 : 1];
        if (ref.measured())
        {
            hfDevSum += (double) tone::clampF (last.hfRatioDb - ref.hfRatioDb, -24.0f, 24.0f);
            ++hfDevCount;
            decide (s);
        }
    }
}

void StringToneEstimator::decide (const Settings&) noexcept
{
    if (hiString < 0)
        return;
    int c = hiString;
    spectral = false;
    if (loString >= 0)
    {
        float llr = contextLlr + kBiasHigh;
        if (llrCount > 0)
        {
            llr += (float) (llrSum / llrCount);
            spectral = true;
        }
        const float p = 1.0f / (1.0f + std::exp (-llr));
        if (onHigh && p < 0.35f)
            onHigh = false;
        else if (! onHigh && p > 0.65f)
            onHigh = true;
        c = onHigh ? hiString : loString;
    }
    chosen = c;
    chosenOpen = open[c];
    const int d = note - open[c];
    pos3 = c == loString ? 3 : (d <= 7 ? 1 : (d <= 12 ? 3 : 5));
    const float dev = hfDevCount > 0 ? (float) (hfDevSum / hfDevCount) : 0.0f;
    target = tone::clampF (tone::stringBase (chosenOpen) + kBrightRange * std::tanh (dev / 6.0f), 0.0f, 1.0f);
}

} // namespace vm
