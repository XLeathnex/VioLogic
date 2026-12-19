// ViolinMIDI core - the harmony as sound (see Harmonizer.h).
//
// Method: pitch-synchronous overlap-add (TD-PSOLA). Every voice is built from
// short grains of the input, each two periods long, Hann-windowed and centred
// on a "mark" of the waveform. Placing the grains one *output* period apart
// (input period / pitch ratio) sets the new pitch; what is inside a grain - the
// shape of one period, i.e. the body resonance - is kept. Reading a grain
// faster or slower than real time (resampling factor f) moves that resonance
// by f, so the formant control costs nothing extra:
//
//     pitch ratio r = 2^(semitones / 12),   f = r^(1 - bodyKeep)
//
// f = 1 keeps the body where it is (classic PSOLA), f = r is plain resampling
// (the cello effect an octave down). bodyKeep is not one number: since 2.2 every
// voice reads it from Settings::formantCurve at its own target pitch, and so
// the cut-off of its own low-pass (Settings::hiCutCurve), smoothed over ~25 ms.
// A voice on the played tone itself (the unison of a frozen chord) is neither
// shifted in resonance nor filtered; a live unison is the violin itself
// (Frame::root), added unprocessed.
//
// Ensemble decoupling (Settings::ensemble). The voices are the violin's own
// tone, so played exactly in time with it they comb-filter against it and
// against each other. Each voice therefore comes a little late (odd voices
// 8..12 ms, even ones 16..22 ms, through a delay line after the grains, so it
// never reads the previous note) and is detuned by a slow sine of 4..6 cents
// at 0.2..0.5 Hz; the values are drawn for each new chord. A layer that has
// faded out keeps running until its delay lines are empty.
//
// Marks. A bowed string has no glottal-pulse-like epochs, so the marks are a
// phase grid one period apart: every period a new mark is placed one period
// after the last and moved to where the waveform correlates best with the
// period around the last mark. The grid therefore stays locked to the wave
// even when the period estimate is a little off, and the spacing it measures
// is the pitch the voices are built on. Voices may use grid points predicted
// beyond the last refined mark, so a grain can start as soon as its first
// sample exists: the voices lag the input by half a period on average.
//
// Changes of chord (2.1). When the melody moves, the new voices start in a new
// layer and the old ones ring on for the overlap time. When only the chord
// moves under a sounding note (Frame::revoice, external chords), the same
// number of voices glides in place: each voice takes its new interval at its
// next grain, a windowed pitch step without a click, and a voice that stays is
// untouched. A different number of voices crossfades in 10 ms instead, and
// chords that still ring on end within 30 ms. A new attack of the violin on the
// same note (Frame::attack, the bow cue's re-strike) starts the voices anew in
// a new layer; it wins over a glide in the same frame.
//
// Loops. Release, overlap at a change of chord and freeze all need a tone that
// is no longer coming in. The best stretch of recent marks (stable period,
// loud, 4..6 periods or 120..230 ms) is copied away and the grains then walk
// back and forth through it at real-time speed, turning at random points: no
// splice, no fixed loop length, the natural vibrato and bow movement go on.
//
// Level (2.2). A loop's level match (no bump when it comes from a louder moment)
// is ramped in over 25 ms after 40 ms, never switched: the switch was the
// crackle at short gaps of the note tracking (wet-only clicks in nine takes of
// the 2026-11-30 calibration 48 -> 29; a ramp at once: 53, as the voices then
// dip and come back with the next note). Freeze engages and releases as a 60 ms crossfade.
// At a bow lift the loop never comes back louder than the voices just were: it holds the
// level of the last 30 ms, then goes to the smoothed level of the lift if that is lower
// (it swelled by 9..20 dB at most bow lifts; 45 takes: swells > 6 dB 96 -> 11 of 582 lifts,
// wet-only clicks 107 -> 97 with the root off, 33 -> 29 with it).
// The wet sum goes through a soft limiter that leaves everything below about
// -3 dBFS untouched; the trimmed input, the wet sum and the output light the clip LED.
//
// 2.3: while a jump of the period waits to be believed (the octave filter), the voices keep the
// intervals of the period still in use: they came with the jump and were measured from it, so 2.2
// started a new layer for every stray hop. Frame::mute ("Ganz sicher") ends the voices within 5 ms;
// they come back over 15 ms. (The cause of most crackle in 2.2.0 was the Engine's input pitch during
// a held leap, see AudioGuards.h.)
//
// Real time: process() and setFrame() only touch memory allocated in prepare().
// std::pow / exp2 appear once per grain or per block, never per sample.

#include "Harmonizer.h"

#include "Biquad.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vm
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;

    // --- interpolation: windowed sinc, 8 taps, 1024 sub-sample phases (phase
    // error below -60 dB up to 10 kHz). One table per anti-alias cutoff: a grain
    // read faster than real time (f > 1) would fold everything above fs / 2f
    // back into the audio band, so it uses a kernel cut off there.
    constexpr int kTaps = 8;
    constexpr int kTapsBefore = 3;                 // taps at i-3 .. i+4
    constexpr int kPhases = 1024;
    constexpr int kKernelTables = 7;               // f = 1, 2^(1/3) .. 4
    constexpr double kKaiserBeta = 6.0;
    constexpr double kCutoffMargin = 0.92;         // of the (reduced) Nyquist frequency

    constexpr int kWindowSize = 4096;              // Hann table

    // A grain reads the input this far behind the newest sample (the taps after i).
    constexpr double kReadMargin = 5.0;

    // Grains per voice: overlap is 2 r^bodyKeep, so +24 semitones with the body
    // kept needs 8. More than this (garbage intervals) and grains are skipped.
    constexpr int kMaxGrains = 12;

    // Live chord + up to four ringing ones + one being replaced.
    constexpr int kLayers = 6;
    constexpr int kSlots = kLayers + 1;

    constexpr double kMinHz = 30.0, kMaxHz = 4500.0;  // valid tone (E7 is 2637 Hz)
    constexpr float  kMaxSemis = 48.0f;
    constexpr float  kChordJumpSemis = 0.7f;       // larger hop-to-hop jump of a voice = new chord, not vibrato
    constexpr double kOctaveJumpOct = 0.55;        // period jumps larger than this must last ...
    constexpr int    kOctaveJumpHops = 3;          // ... this many hops (about 4 ms) before they are believed

    constexpr double kRingSec = 1.2;               // input history
    constexpr int    kHistory = 4096;              // refined marks remembered (0.9 s at 4.5 kHz)
    constexpr double kSearchSec = 0.6;             // how far back a loop may come from
    constexpr double kCaptureSec = 0.3;            // storage per loop
    constexpr double kLoopTargetSec = 0.2;         // preferred loop length ...
    constexpr double kLoopTargetPeriods = 6.0;     // ... but at least this many periods
    constexpr float  kJoinPeriodJump = 0.04f;
    // A loop replays its vibrato in random order, so its pitch would wander by
    // the vibrato depth around a centre that depends on where the loop came
    // from. Half of each grain's deviation from the loop's mean period is kept:
    // the tone still moves, the chord stays in tune.
    constexpr double kLoopVibrato = 0.5;      // marks further apart in period than this break a loop region
    constexpr float  kGoodCorrelation = 0.7f;
    constexpr float  kUsableCorrelation = 0.5f;

    // Bow lifted: the engine ends a note only once the string has rung down below
    // the gate, by then the voices would have faded with it and a release would
    // start from almost nothing. So a fast drop of the level (9 dB below the
    // peak of the last moments, which itself falls 10 dB/s) ends the live voices
    // at once and starts the release from there. Played again (back within 6 dB
    // of that peak, or a new chord) or still bowing after all (the level holds:
    // less than 1.5 dB lost in 100 ms, a sudden piano rather than a ring-down):
    // live voices return.
    constexpr double kBowLevelSec = 0.02;
    constexpr double kPeakFallDbPerSec = 10.0;
    constexpr double kBowStopDb = 9.0;
    constexpr double kBowBackDb = 6.0;
    constexpr double kBowHoldSec = 0.1;
    constexpr double kBowHoldDb = 1.5;

    constexpr double kShortFadeMs = 10.0;          // chord change with overlap 0, freeze off; a re-voicing with another voice count
    constexpr double kChordCutMs = 30.0;           // a re-voicing ends what still rings on within this
    constexpr double kStartFadeMs = 5.0;           // voices of a new note
    constexpr double kMinReleaseMs = 5.0;
    constexpr double kHallSourceFadeMs = 12.0;    // only a short live anti-click fade; the hall supplies the decay
    constexpr double kGainSmoothMs = 5.0;
    constexpr double kDryRampMs = 10.0;

    // 2.2
    constexpr double kLoopGainRampMs = 25.0;       // a loop's level match is ramped in over this, never switched ...
    constexpr double kLoopGainWaitMs = 40.0;       // ... after this long at the live level (short gaps of the tracking)
    constexpr double kLoopHoldRampMs = 5.0;        // a bow lift's hold below the loop's own level is reached within this ...
    constexpr double kLoopHoldSec = 0.03;          // ... and is the loudest mark of this last stretch
    constexpr double kResumeFadeMs = 15.0;         // live voices back after a bow stop that was none (a re-bow)
    constexpr double kFreezeFadeMs = 60.0;         // freeze engage and release: crossfade
    constexpr float  kUnisonSemis = 0.5f;          // closer to the played tone: the unison, no formant shift, no high-cut
    constexpr float  kToneRetuneSemis = 0.02f;     // a voice's curves are read again when its target moves this far
    constexpr double kClipHoldSec = 0.3;           // the clip LED stays on this long
    constexpr double kLimitKnee = 0.70794578;      // soft limiter on the wet sum: untouched below -3 dBFS, ...
    constexpr double kLimitCeiling = 0.98;         // ... never above this (-0.2 dBFS) ...
    constexpr double kLimitReleaseMs = 80.0;       // ... and its gain recovers over about this time
    constexpr float  kClipLevel = 0.999f;          // full scale
    constexpr double kRootRiseMs = 15.0;           // the violin as the root comes in over at least this
    constexpr double kMuteFadeMs = 5.0;            // 2.3: Frame::mute ("Ganz sicher"): the voices are gone within this

    // Ensemble decoupling at 1: odd voices (1, 3, ...) 8..12 ms late, even ones
    // 16..22 ms; each detuned by a sine of 4..6 cents at 0.2..0.5 Hz.
    constexpr double kEnsembleDelayMs[2][2] = { { 8.0, 12.0 }, { 16.0, 22.0 } };
    constexpr double kEnsembleMaxDelayMs = 22.0;
    constexpr double kDetuneCentsLow = 4.0, kDetuneCentsHigh = 6.0;
    constexpr double kDetuneHzLow = 0.2, kDetuneHzHigh = 0.5;

    // The key-tracked low-pass moves to a new cut-off over about this time.
    constexpr double kHiCutSmoothMs = 25.0;
    constexpr double kReferenceA4 = 440.0;    // for the key note of a period (curves are coarse)

    inline double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (x * 0.5 / (double) k) * (x * 0.5 / (double) k);
            sum += term;
            if (term < 1.0e-12 * sum)
                break;
        }
        return sum;
    }

    inline float smoothstep (double x) noexcept { return (float) (x * x * (3.0 - 2.0 * x)); }

    /** Exactly `a != b`, written so that it does not read as an accidental float comparison. */
    inline bool differs (float a, float b) noexcept { return ! (a <= b && a >= b); }

    inline uint32_t xorshift (uint32_t& s) noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }

    inline double random01 (uint32_t& s) noexcept { return (double) (xorshift (s) >> 8) * (1.0 / 16777216.0); }

    inline uint32_t nextPow2 (uint32_t n) noexcept
    {
        uint32_t p = 1;
        while (p < n)
            p <<= 1;
        return p;
    }
}

//==============================================================================
struct Harmonizer::Impl
{
    struct Mark
    {
        double pos = 0.0;       // absolute input sample index (fractional)
        float  period = 0.0f;   // measured distance to the previous mark
        float  energy = 0.0f;   // mean square over one period around the mark
        bool   joined = false;  // continuous with the previous mark (same tone, good correlation)
    };

    struct Grain
    {
        const float* buf = nullptr;
        uint32_t mask = 0;
        const float* kernels = nullptr;   // table for this grain's anti-alias cutoff
        double pos = 0.0, step = 1.0;     // source position and advance per output sample
        double phase = 0.0, phaseInc = 0.0;
        float gain = 1.0f;
        int remaining = 0;
    };

    struct Capture
    {
        std::vector<float> data;
        uint32_t mask = 0;
        std::vector<double> pos;
        std::vector<float> period;
        int marks = 0;
        double lo = 0.0, hi = 0.0;
        double meanPeriod = 100.0;
        float gain = 1.0f;
        float hold = 1.0f, smooth = 1.0f;   // 2.2: the voices' level over the last 30 ms and smoothed (20 ms), same scale
        int users = 0;
    };

    struct Voice
    {
        float semis = 0.0f;
        Grain grains[kMaxGrains];
        int grainCount = 0;
        bool started = false;
        double nextS = 0.0;      // output time of the next grain centre
        double nextStart = 0.0;  // when to look at it again
        // loop clock (capture-relative)
        double u = 0.0, turn = 0.0;
        int dir = -1, markIndex = 0;
        // ensemble decoupling, drawn when the layer starts
        uint32_t rng = 1;
        int    delay = 0;                    // samples late, through the voice's delay line
        double lfoPhase = 0.0, lfoRate = 0.3, lfoDepth = 5.0;   // radians, Hz, cents
        // stereo
        float gL = 1.0f, gR = 1.0f, dL = 0.0f, dR = 0.0f;
        // 2.2: its own tone, from its target pitch
        bool   unison = false;               // on the played tone: no formant shift, no high-cut
        double bodyKeep = 1.0;
        float  toneNote = -1000.0f;          // the target pitch the curves were last read at
        double cutTarget = 16000.0, cutHz = -1.0, cutSetHz = -1.0;
        Biquad cut;
    };

    enum class State { Off, Active, Fading, Draining };   // Draining: faded out, the delay lines empty themselves

    struct Layer
    {
        State state = State::Off;
        int capture = -1;        // -1: live input
        int count = 0;
        float env = 0.0f, fadeInInc = 1.0f, fadeFrom = 1.0f;
        double fadeX = 0.0, fadeInc = 0.0;
        int maxDelay = 0, drain = 0;     // longest delay of its voices; samples left while draining
        float lvl = 1.0f, lvlTarget = 1.0f, lvlStep = 1.0f;   // 2.2: the loop's level match, a factor per sample ...
        int lvlWait = 0;                                      // ... after this many samples
        float lvlFinal = 1.0f;                                // ... and where it ends after a hold (bow lift)
        bool releaseLoop = false;       // ordinary release, not an intentional Freeze capture
        bool dryRoot = false;            // 2.2: the violin itself is the root of this chord (Frame::root)
        int frozenRootVoice = -1;        // the looped root keeps its level even when shifted voices are offset
        Voice voices[kMaxVoices];
    };

    // --- configuration
    double fs = 48000.0;
    double pMin = 10.0, pMax = 1600.0;
    double gainCoeff = 0.01, dryStep = 0.001;

    // --- tables
    std::vector<float> kernels;   // [table][phase 0..kPhases][tap]
    std::vector<float> window;    // Hann, kWindowSize + 1 points

    // --- input and marks
    std::vector<float> ring;
    uint32_t ringMask = 0;
    long long written = 0;

    bool tracking = false, gridValid = false;
    double anchor = 0.0, periodUsed = 100.0, nextRefine = 0.0;
    std::vector<Mark> history;
    long long histCount = 0;

    // --- frame state
    double framePeriod = 0.0, pendingPeriod = 0.0;
    int pendingHops = 0;
    bool sounding = false, frozen = false;
    double fastEnergy = 0.0, peakEnergy = 0.0, stopPeak = 0.0, holdEnergy = 0.0, holdFrom = 0.0;
    bool bowStopped = false, heldOff = false;
    int prevCount = 0;
    float prevSemis[kMaxVoices] = {};
    int live = -1;
    unsigned lastAttack = 0;      // Frame::attack of the previous frame
    unsigned lastRefreeze = 0;    // 2.3: Frame::refreeze of the previous frame
    double keyPeriod = 0.0;       // 2.3: the period the level curve is read at (framePeriod, the frozen tone's while frozen)
    bool prevRoot = false;        // 2.2: Frame::root of the previous frame
    bool rootLive = false;        // 2.2: the violin is the root right now (sounding, live): the root at full
    float rootFall = 0.001f;      // 2.2: the root's largest step down per sample
    bool muted = false;           // 2.3: the live voices were ended by Frame::mute
    uint32_t seedCounter = 0x9E3779B9u;

    Layer layers[kLayers];
    Capture caps[kSlots];

    // --- parameters (from process, used by setFrame too)
    double overlapMs = 0.0, releaseMs = 0.0;
    bool hallRelease = false;
    double ensemble = 0.0;
    // 2.2: the curves, sanitised once per change
    Curve formantC = curve::defaultFormant(), hiCutC = curve::defaultHiCut(), levelC = curve::defaultLevel();
    Curve formantRaw, hiCutRaw, levelRaw;
    bool curvesRead = false;

    // --- ensemble delay lines, one per voice of every layer
    std::vector<float> delayBuf;
    uint32_t delayMask = 0;
    int delaySize = 1;

    // --- output
    float gain = 0.0f, dryGain = 1.0f, shiftGain = 1.0f;
    bool firstBlock = true;
    // 2.2: input trim, limiter, clip LED
    float trim = 1.0f;
    double limEnv = 0.0, limRelease = 0.999;
    int clipHold = 0, clipHoldSamples = 13230;
    int computed = 0;
    float rootGain = 0.0f, rootRise = 0.001f;

    //==========================================================================
    void prepare (double sampleRate)
    {
        fs = (sampleRate > 1000.0 && sampleRate < 1.0e6) ? sampleRate : 48000.0;
        pMin = fs / kMaxHz;
        pMax = fs / kMinHz;
        gainCoeff = 1.0 - std::exp (-1.0 / (kGainSmoothMs * 0.001 * fs));
        dryStep = 1.0 / (kDryRampMs * 0.001 * fs);
        limRelease = std::exp (-1.0 / (kLimitReleaseMs * 0.001 * fs));
        clipHoldSamples = (int) (kClipHoldSec * fs);
        rootRise = (float) (1.0 / (kRootRiseMs * 0.001 * fs));

        buildTables();

        ring.assign (nextPow2 ((uint32_t) (kRingSec * fs)), 0.0f);
        ringMask = (uint32_t) ring.size() - 1;
        history.assign ((size_t) kHistory, Mark());

        delaySize = (int) nextPow2 ((uint32_t) std::ceil (kEnsembleMaxDelayMs * 0.001 * fs) + 4);
        delayMask = (uint32_t) delaySize - 1;
        delayBuf.assign ((size_t) kLayers * kMaxVoices * (size_t) delaySize, 0.0f);

        const uint32_t capSize = nextPow2 ((uint32_t) (kCaptureSec * fs) + 64);
        for (Capture& c : caps)
        {
            c.data.assign (capSize, 0.0f);
            c.mask = capSize - 1;
            c.pos.assign ((size_t) kHistory, 0.0);
            c.period.assign ((size_t) kHistory, 0.0f);
        }
        reset();
    }

    void buildTables()
    {
        kernels.assign ((size_t) kKernelTables * (kPhases + 1) * kTaps, 0.0f);
        const double i0Beta = besselI0 (kKaiserBeta);
        for (int t = 0; t < kKernelTables; ++t)
        {
            const double cutoff = kCutoffMargin / std::exp2 ((double) t / 3.0);
            for (int p = 0; p <= kPhases; ++p)
            {
                const double frac = (double) p / (double) kPhases;
                double h[kTaps], sum = 0.0;
                for (int j = 0; j < kTaps; ++j)
                {
                    const double d = (double) (j - kTapsBefore) - frac;   // distance from the read position
                    const double x = cutoff * d;
                    const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                    const double u = d / (double) (kTaps / 2);
                    const double kaiser = std::abs (u) >= 1.0 ? 0.0 : besselI0 (kKaiserBeta * std::sqrt (1.0 - u * u)) / i0Beta;
                    h[j] = sinc * kaiser;
                    sum += h[j];
                }
                // Unity gain at DC for every phase, so a steady level carries no phase ripple.
                float* row = kernels.data() + ((size_t) t * (kPhases + 1) + (size_t) p) * kTaps;
                for (int j = 0; j < kTaps; ++j)
                    row[j] = (float) (h[j] / sum);
            }
        }

        window.assign ((size_t) kWindowSize + 1, 0.0f);
        for (int k = 0; k <= kWindowSize; ++k)
            window[(size_t) k] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (double) k / (double) kWindowSize));
    }

    void reset() noexcept
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        written = 0;
        tracking = gridValid = false;
        anchor = 0.0;
        periodUsed = 100.0;
        nextRefine = 0.0;
        histCount = 0;
        framePeriod = pendingPeriod = keyPeriod = 0.0;
        pendingHops = 0;
        sounding = frozen = false;
        hallRelease = false;
        lastRefreeze = 0;   // 2.3
        prevCount = 0;
        live = -1;
        lastAttack = 0;
        prevRoot = rootLive = false;
        muted = false;   // 2.3
        for (Layer& l : layers)
        {
            l.state = State::Off;
            l.capture = -1;
            l.count = 0;
            l.maxDelay = l.drain = 0;
            l.lvl = l.lvlTarget = l.lvlFinal = 1.0f;
            l.lvlStep = 1.0f;
            l.lvlWait = 0;
            l.dryRoot = false;
            l.frozenRootVoice = -1;
            for (Voice& v : l.voices)
                v.grainCount = 0;
        }
        for (Capture& c : caps)
            c.users = 0;
        std::fill (delayBuf.begin(), delayBuf.end(), 0.0f);
        firstBlock = true;
        limEnv = 0.0;
        clipHold = 0;
        computed = 0;
        rootGain = 0.0f;
    }

    //==========================================================================
    // 2.2: tone per voice

    float noteOfPeriod (double period) const noexcept
    {
        return (float) (69.0 + 12.0 * std::log2 (fs / period / kReferenceA4));
    }

    /** The played tone a layer's voices are made from, as a MIDI note. */
    float sourceNote (const Layer& l) const noexcept
    {
        if (l.capture >= 0 && caps[l.capture].meanPeriod > 0.0)
            return noteOfPeriod (caps[l.capture].meanPeriod);
        return framePeriod > 0.0 ? noteOfPeriod (framePeriod) : curve::kLowNote;
    }

    /** Reads the curves at the voice's target pitch when it moved; moves the high-cut
        towards it by `smooth` (1: at once). Coefficients only change when the cut-off does. */
    void updateTone (Voice& v, float srcNote, double smooth) noexcept
    {
        if (v.unison)
        {
            v.bodyKeep = 1.0;
            return;
        }
        const float target = srcNote + v.semis;
        if (std::abs (target - v.toneNote) > kToneRetuneSemis)
        {
            v.toneNote = target;
            v.bodyKeep = (double) curve::formantAt (formantC, target);
            v.cutTarget = std::min ((double) curve::hiCutAt (hiCutC, target), 0.45 * fs);
        }
        if (v.cutHz <= 0.0 || smooth >= 1.0)
            v.cutHz = v.cutTarget;
        else if (std::abs (v.cutTarget / v.cutHz - 1.0) > 1.0e-4)
            v.cutHz *= std::pow (v.cutTarget / v.cutHz, smooth);
        if (v.cutSetHz <= 0.0 || std::abs (v.cutHz / v.cutSetHz - 1.0) > 1.0e-3)
        {
            v.cutSetHz = v.cutHz;
            v.cut.setLowpass (fs, v.cutHz, 0.70710678);   // 12 dB per octave, no peak
        }
    }

    /** The level a layer's voices settle at, reached over kLoopGainRampMs from where it is,
        in equal steps of dB. Down only after kLoopGainWaitMs: the tracking's short gaps at a
        re-bow (5..60 ms, the violin still loud) would otherwise dip the voices and bring them
        back with a jump. With `hold` below where it is (a bow lift: never louder than the
        voices just were), it first goes there within 5 ms and waits and ramps from there. */
    void setLevel (Layer& l, float target, float hold = 1.0f) noexcept
    {
        target = std::max (target, 1.0e-3f);   // -60 dB: a ratio, never zero
        l.lvlFinal = target;
        hold = std::max (hold, target);
        if (hold < l.lvl)
        {
            l.lvlTarget = hold;
            l.lvlStep = (float) std::pow ((double) hold / (double) l.lvl, 1.0 / (kLoopHoldRampMs * 0.001 * fs));
            l.lvlWait = 0;
            return;
        }
        l.lvlTarget = target;
        l.lvlStep = (float) std::pow ((double) target / (double) l.lvl, 1.0 / (kLoopGainRampMs * 0.001 * fs));
        l.lvlWait = target < l.lvl ? (int) (kLoopGainWaitMs * 0.001 * fs) : 0;
        if (! differs (l.lvlStep, 1.0f))
            l.lvl = target;
    }

    //==========================================================================
    // Marks

    const Mark& hist (long long i) const noexcept { return history[(size_t) (i % kHistory)]; }

    void pushMark (double pos, float period, float energy, bool joined) noexcept
    {
        Mark& m = history[(size_t) (histCount % kHistory)];
        m.pos = pos;
        m.period = period;
        m.energy = energy;
        m.joined = joined;
        ++histCount;
    }

    float sampleAt (long long i) const noexcept { return ring[(size_t) ((uint64_t) i & ringMask)]; }

    void startTracking() noexcept
    {
        periodUsed = framePeriod;
        const int delta = std::max (1, (int) (0.2 * periodUsed));
        // Any phase will do for the first mark; put it where the next one can be refined at once.
        anchor = (double) written - 1.5 * periodUsed - (double) delta - 2.0;
        nextRefine = (double) written;
        tracking = gridValid = true;
        fastEnergy = peakEnergy = 0.0;
        bowStopped = heldOff = false;
        pushMark (anchor, (float) periodUsed, 0.0f, false);
    }

    /** Normalised correlation of one period around `a` with one period around `b`. */
    double correlate (long long a, long long b, int half, int stride, double& energyB) const noexcept
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (int i = -half; i < half; i += stride)
        {
            const double x = sampleAt (a + i), y = sampleAt (b + i);
            ab += x * y;
            aa += x * x;
            bb += y * y;
        }
        energyB = bb * (double) stride / (double) (2 * half);
        return aa > 1.0e-20 && bb > 1.0e-20 ? ab / std::sqrt (aa * bb) : 0.0;
    }

    void refine() noexcept
    {
        // A new note: the engine's period wins over the measured one.
        const double guess = std::abs (framePeriod / periodUsed - 1.0) > 0.03 ? framePeriod : periodUsed;
        const int delta = std::max (1, (int) (0.2 * guess));
        const int half = std::max (2, (int) (0.5 * guess));
        // About 48 points per period are plenty to find the alignment; keeps low notes cheap.
        const int stride = std::max (1, (int) (guess / 48.0));

        const double candidate = anchor + guess;
        const long long ia = (long long) std::llround (anchor);
        const long long ic = (long long) std::llround (candidate);

        double best = -2.0, energy = 0.0, e = 0.0;
        int bestTau = 0;
        for (int tau = -delta; tau <= delta; tau += stride)
        {
            const double c = correlate (ia, ic + tau, half, stride, e);
            if (c > best) { best = c; bestTau = tau; energy = e; }
        }
        if (stride > 1)
        {
            const int from = std::max (-delta, bestTau - stride), to = std::min (delta, bestTau + stride);
            for (int tau = from; tau <= to; ++tau)
            {
                const double c = correlate (ia, ic + tau, half, stride, e);
                if (c > best) { best = c; bestTau = tau; energy = e; }
            }
        }

        double newAnchor = candidate;
        bool joined = false;
        if (best >= kUsableCorrelation)
        {
            // Sub-sample position from a parabola through the neighbours.
            double dummy = 0.0;
            const double cm = correlate (ia, ic + bestTau - 1, half, stride, dummy);
            const double cp = correlate (ia, ic + bestTau + 1, half, stride, dummy);
            const double denom = cm - 2.0 * best + cp;
            double frac = denom < -1.0e-12 ? 0.5 * (cm - cp) / denom : 0.0;
            frac = std::min (0.5, std::max (-0.5, frac));
            newAnchor = anchor + ((double) (ic + bestTau) + frac - (double) ia);
        }
        else
        {
            correlate (ia, ic, half, stride, energy);
        }

        const double measured = newAnchor - anchor;
        if (best >= kGoodCorrelation)
        {
            joined = std::abs (measured / periodUsed - 1.0) < kJoinPeriodJump;
            periodUsed = std::abs (measured / guess - 1.0) < 0.03 ? 0.5 * (guess + measured) : measured;
        }
        else
        {
            periodUsed = guess;
        }
        periodUsed = std::min (pMax, std::max (pMin, periodUsed));

        anchor = newAnchor;
        pushMark (anchor, (float) measured, (float) energy, joined);

        fastEnergy += (energy - fastEnergy) * std::min (1.0, guess / (kBowLevelSec * fs));
        peakEnergy = std::max (fastEnergy, peakEnergy * std::pow (10.0, -0.1 * kPeakFallDbPerSec * guess / fs));
        if (! bowStopped && peakEnergy > 1.0e-10 && fastEnergy < peakEnergy * std::pow (10.0, -0.1 * kBowStopDb))
        {
            bowStopped = true;
            stopPeak = peakEnergy;
            holdEnergy = fastEnergy;
            holdFrom = anchor;
        }
        else if (bowStopped)
        {
            // 2.2: one period back within 6 dB is enough (the smoothed level lags a re-bow by 10..20 ms)
            const double back = stopPeak * std::pow (10.0, -0.1 * kBowBackDb);
            if (fastEnergy > back || energy > back)
                bowStopped = false;
            else if (anchor - holdFrom >= kBowHoldSec * fs)
            {
                if (fastEnergy > holdEnergy * std::pow (10.0, -0.1 * kBowHoldDb))
                {
                    bowStopped = false;
                    peakEnergy = fastEnergy;   // the new, softer level is the reference now
                }
                holdEnergy = fastEnergy;
                holdFrom = anchor;
            }
        }
        nextRefine = anchor + 1.5 * periodUsed + (double) delta + 2.0;
    }

    //==========================================================================
    // Loops

    int freeSlot() const noexcept
    {
        for (int i = 0; i < kSlots; ++i)
            if (caps[i].users == 0)
                return i;
        return -1;
    }

    /** Copies the best recent stretch of the tone. `recent`: freeze, the tone as it is now. */
    int capture (bool recent) noexcept
    {
        const int slot = freeSlot();
        if (slot < 0 || histCount < 1)
            return -1;

        const long long newest = histCount - 1;
        const long long oldestKept = std::max (0LL, histCount - kHistory + 1);
        const double searchFrom = (double) written - kSearchSec * fs;
        long long start = newest;
        while (start > oldestKept && hist (start - 1).pos >= searchFrom)
            --start;

        Capture& c = caps[slot];
        const double maxSpan = (double) c.data.size() - 2.0 * pMax - 4.0 * kTaps;
        const double target = std::min (maxSpan, std::max (kLoopTargetPeriods * periodUsed, kLoopTargetSec * fs));

        long long bestFrom = newest, bestTo = newest, i0 = start;
        double bestScore = -1.0, sum = 0.0;
        for (long long i1 = start; i1 <= newest; ++i1)
        {
            const Mark& m = hist (i1);
            if (i1 == start || ! m.joined)
            {
                i0 = i1;
                sum = 0.0;
            }
            sum += (double) m.energy;
            while (i0 < i1 && m.pos - hist (i0).pos > target)
            {
                sum -= (double) hist (i0).energy;
                ++i0;
            }
            const double span = m.pos - hist (i0).pos + (double) m.period;
            const double age = ((double) written - m.pos) / fs;
            const double recency = recent ? std::exp (-age / 0.03) : 1.0 - 0.5 * age / kSearchSec;
            const double score = sum / (double) (i1 - i0 + 1) * std::min (1.0, span / target) * recency;
            if (score > bestScore)
            {
                bestScore = score;
                bestFrom = i0;
                bestTo = i1;
            }
        }

        double longest = 0.0, energy = 0.0;
        for (long long i = bestFrom; i <= bestTo; ++i)
        {
            longest = std::max (longest, (double) hist (i).period);
            energy += (double) hist (i).energy;
        }
        longest = std::min (pMax, std::max (longest, periodUsed));
        energy /= (double) (bestTo - bestFrom + 1);

        const long long from = (long long) std::floor (hist (bestFrom).pos - longest) - 2 * kTaps;
        const long long to = (long long) std::ceil (hist (bestTo).pos + longest) + 2 * kTaps;
        const long long len = std::min<long long> (to - from + 1, (long long) c.data.size());
        for (long long j = 0; j < len; ++j)
            c.data[(size_t) j] = sampleAt (from + j);
        for (long long j = len; j < (long long) c.data.size(); ++j)
            c.data[(size_t) j] = 0.0f;

        c.marks = 0;
        for (long long i = bestFrom; i <= bestTo && c.marks < kHistory; ++i)
        {
            const Mark& m = hist (i);
            c.pos[(size_t) c.marks] = m.pos - (double) from;
            const double p = m.period > (float) pMin ? (double) m.period : periodUsed;
            c.period[(size_t) c.marks] = (float) std::min (pMax, p);
            ++c.marks;
        }
        double periodSum = 0.0;
        for (int k = 0; k < c.marks; ++k)
            periodSum += (double) c.period[(size_t) k];
        c.meanPeriod = periodSum / (double) c.marks;
        c.lo = c.pos[0];
        c.hi = c.pos[(size_t) c.marks - 1];

        // Level as it is now, never louder than the loop itself: no bump when
        // the loop comes from a louder moment than the tone that just ended.
        double now = 0.0;
        int n = 0;
        for (long long i = newest; i >= std::max (oldestKept, newest - 1); --i, ++n)
            now += (double) hist (i).energy;
        now /= (double) std::max (1, n);
        c.gain = recent || energy <= 1.0e-20 ? 1.0f : (float) std::min (1.0, std::sqrt (now / energy));

        // 2.2: for a bow lift, what the voices had over the last 30 ms (the loudest mark, at least the two
        // newest) and the smoothed level that detected the lift; both between the match and the loop's level
        double lately = 0.0;
        for (long long i = newest; i >= oldestKept && (i >= newest - 1 || hist (i).pos >= (double) written - kLoopHoldSec * fs); --i)
            lately = std::max (lately, (double) hist (i).energy);
        const auto rel = [&] (double e) { return recent || energy <= 1.0e-20 ? 1.0f : (float) std::max ((double) c.gain, std::min (1.0, std::sqrt (e / energy))); };
        c.hold = rel (lately);
        c.smooth = rel (fastEnergy);
        return slot;
    }

    //==========================================================================
    // Layers

    void fadeOut (Layer& l, double ms) noexcept
    {
        if (l.state == State::Off || l.state == State::Draining)
            return;
        if (l.state == State::Fading)
        {
            // Already going: only ever faster.
            const double inc = 1.0 / (std::max (1.0, ms) * 0.001 * fs);
            l.fadeInc = std::max (l.fadeInc, inc);
            return;
        }
        l.state = State::Fading;
        l.fadeFrom = l.env;
        l.fadeX = 0.0;
        l.fadeInc = 1.0 / (std::max (1.0, ms) * 0.001 * fs);
    }

    /** Every layer that is fading out ends within `ms` from now, or sooner if it would anyway. */
    void shortenFades (double ms) noexcept
    {
        const double samples = std::max (1.0, ms) * 0.001 * fs;
        for (int i = 0; i < kLayers; ++i)
            if (i != live && layers[i].state == State::Fading)
                layers[i].fadeInc = std::max (layers[i].fadeInc, (1.0 - layers[i].fadeX) / samples);
    }

    void release (Layer& l) noexcept
    {
        if (l.capture >= 0)
            --caps[l.capture].users;
        l.capture = -1;
        l.state = State::Off;
        l.count = 0;
        l.maxDelay = l.drain = 0;
        for (Voice& v : l.voices)
            v.grainCount = 0;
    }

    void useCapture (Layer& l, int slot, bool bowLift = false) noexcept
    {
        if (l.capture >= 0)
            --caps[l.capture].users;
        l.capture = slot;
        l.releaseLoop = false;
        // 2.2: the level match is ramped in from where the voices are (it was switched at the next grain).
        // A bow lift (the drop is confirmed) holds what the voices had, not the loop's own level, which
        // made the harmony swell by 9..20 dB, and then settles at the smoothed level of the lift (if lower).
        if (bowLift && slot >= 0)
            setLevel (l, std::min (caps[slot].smooth, caps[slot].hold), caps[slot].hold);
        else
            setLevel (l, slot >= 0 ? caps[slot].gain : 1.0f);
        if (slot < 0)
            return;
        ++caps[slot].users;
        const Capture& c = caps[slot];
        for (Voice& v : l.voices)
        {
            // Start at the newest end, closest to what was playing, and walk back.
            v.u = c.hi;
            v.dir = -1;
            v.markIndex = c.marks - 1;
            v.turn = c.lo + 0.5 * (c.hi - c.lo) * random01 (v.rng);
        }
    }

    void endOrdinaryLayer (Layer& layer, double fadeMs, bool bowLift = false) noexcept
    {
        if (hallRelease)
        {
            // Do not seed the diffuse tail with a second play of the bow.
            fadeOut (layer, std::min (fadeMs, kHallSourceFadeMs));
        }
        else
        {
            useCapture (layer, capture (false), bowLift);
            layer.releaseLoop = layer.capture >= 0;
            fadeOut (layer, fadeMs);
        }
    }

    int newLayer (int count, const float* semis, double fadeInMs, bool root, int frozenRootVoice = -1) noexcept
    {
        int idx = -1, fading = 0;
        for (int i = 0; i < kLayers; ++i)
        {
            if (layers[i].state == State::Off && idx < 0)
                idx = i;
            if (layers[i].state == State::Fading || layers[i].state == State::Draining)
                ++fading;
        }
        // Keep a free layer for the next change: the quietest ringing one hurries up
        // (a draining one is the quietest: it has faded out already).
        const auto quietness = [this] (int i) { return layers[i].state == State::Draining ? 2.0 : layers[i].fadeX; };
        if (idx < 0 || fading >= kLayers - 2)
        {
            int quietest = -1;
            for (int i = 0; i < kLayers; ++i)
                if ((layers[i].state == State::Fading || layers[i].state == State::Draining)
                    && (quietest < 0 || quietness (i) > quietness (quietest)))
                    quietest = i;
            if (quietest >= 0 && idx < 0)
            {
                release (layers[quietest]);
                idx = quietest;
            }
            else if (quietest >= 0)
            {
                fadeOut (layers[quietest], 20.0);
            }
        }
        if (idx < 0)
            return -1;

        Layer& l = layers[idx];
        l.state = State::Active;
        l.capture = -1;
        l.releaseLoop = false;
        l.count = count;
        l.env = 0.0f;
        l.fadeInInc = (float) (1.0 / (std::max (1.0, fadeInMs) * 0.001 * fs));
        l.maxDelay = l.drain = 0;
        l.lvl = l.lvlTarget = l.lvlFinal = 1.0f;
        l.lvlStep = 1.0f;
        l.lvlWait = 0;
        l.dryRoot = root;
        l.frozenRootVoice = frozenRootVoice;
        const float src = sourceNote (l);
        for (int i = 0; i < kMaxVoices; ++i)
        {
            Voice& v = l.voices[i];
            v.semis = i < count ? semis[i] : 0.0f;
            v.grainCount = 0;
            v.started = false;
            v.nextStart = 0.0;
            seedCounter = seedCounter * 1664525u + 1013904223u;
            v.rng = seedCounter | 1u;

            // Ensemble decoupling: voice 1, 3, ... 8..12 ms late, voice 2, 4, ... 16..22 ms;
            // fixed for this chord, so the delay never moves under a sounding voice.
            const double* range = kEnsembleDelayMs[(i % 2 == 0) ? 0 : 1];
            const double ms = range[0] + (range[1] - range[0]) * random01 (v.rng);
            v.delay = std::min (delaySize - 1, (int) std::lround (ensemble * ms * 0.001 * fs));
            v.lfoRate = kDetuneHzLow + (kDetuneHzHigh - kDetuneHzLow) * random01 (v.rng);
            v.lfoDepth = kDetuneCentsLow + (kDetuneCentsHigh - kDetuneCentsLow) * random01 (v.rng);
            v.lfoPhase = 2.0 * kPi * random01 (v.rng);
            if (i < count)
                l.maxDelay = std::max (l.maxDelay, v.delay);

            // what an earlier chord left in this voice's delay line is not this one's
            float* line = delayLine (idx, i);
            std::fill (line, line + delaySize, 0.0f);

            v.gL = v.gR = 1.0f;   // centre; process() moves it to its place within one block
            v.dL = v.dR = 0.0f;

            // 2.2: formant and high-cut from this voice's target pitch, at once
            v.unison = std::abs (v.semis) < kUnisonSemis;
            v.toneNote = -1000.0f;
            v.cutHz = v.cutSetHz = -1.0;
            v.cut.reset();
            if (i < count)
                updateTone (v, src, 1.0);
        }
        return idx;
    }

    //==========================================================================
    void setFrame (const Frame& in) noexcept
    {
        // --- validate
        double period = (double) in.periodSamples;
        bool nowSounding = in.sounding && std::isfinite (period) && period >= pMin && period <= pMax;
        // 2.3: while frozen the analysis follows the tone played now (Frame::trackPeriod), so a new
        // take can loop it; the level curve stays at the frozen tone.
        const double heldPeriod = period;
        const bool followLive = nowSounding && in.frozen && std::isfinite (in.trackPeriod)
                                && in.trackPeriod >= pMin && in.trackPeriod <= pMax;
        if (followLive)
            period = (double) in.trackPeriod;
        int count = std::min (std::max (in.voiceCount, 0), kMaxVoices);
        float semis[kMaxVoices] = {};
        for (int i = 0; i < count; ++i)
        {
            const float s = in.semitones[i];
            semis[i] = std::isfinite (s) ? std::min (kMaxSemis, std::max (-kMaxSemis, s)) : 0.0f;
        }

        // --- octave errors: a big jump of the period must last a few hops
        bool jumpPending = false;   // 2.3
        if (nowSounding)
        {
            if (tracking && framePeriod > 0.0 && std::abs (std::log2 (period / framePeriod)) > kOctaveJumpOct)
            {
                if (pendingHops > 0 && std::abs (std::log2 (period / pendingPeriod)) < 0.05)
                    ++pendingHops;
                else
                {
                    pendingPeriod = period;
                    pendingHops = 1;
                }
                if (pendingHops >= kOctaveJumpHops)
                {
                    framePeriod = period;
                    pendingHops = 0;
                }
                else
                    jumpPending = true;
            }
            else
            {
                framePeriod = period;
                pendingHops = 0;
            }
        }

        // 2.3: while such a jump is not yet believed, the voices keep the intervals that belong to the
        // period still in use (they came with the jump and were measured from it: a wrong shift, and a
        // new layer for every stray hop)
        if (jumpPending && tracking && sounding && ! in.frozen)
        {
            count = prevCount;
            for (int i = 0; i < kMaxVoices; ++i)
                semis[i] = prevSemis[i];
        }

        if (nowSounding && ! tracking)
            startTracking();
        else if (! nowSounding)
            tracking = false;
        keyPeriod = nowSounding && in.frozen ? heldPeriod : framePeriod;   // 2.3

        bool change = count != prevCount;
        for (int i = 0; i < count && ! change; ++i)
            change = std::abs (semis[i] - prevSemis[i]) > kChordJumpSemis;

        // 2.1: a new attack while the violin sounds (a new stroke on the same note) starts the
        // voices anew, like a change of chord. `sounding` is still the previous frame's here.
        const bool attack = in.attack != lastAttack;
        lastAttack = in.attack;
        if (attack && sounding && nowSounding && ! in.frozen)
            change = true;

        // 2.2: the violin joining as the root (or leaving) is a change of chord
        const bool root = in.root;
        const bool rootChange = root != prevRoot;
        if (rootChange)
            change = true;

        const bool wasFrozen = frozen;
        frozen = in.frozen;
        sounding = nowSounding;
        // 2.3: a new take while frozen (step freezing): the tone as it is now, the old frozen chord
        // fading out on its own loop while the new one fades in (60 ms).
        const bool retake = frozen && wasFrozen && in.refreeze != lastRefreeze;
        lastRefreeze = in.refreeze;

        bool unfroze = false;
        if (frozen && ! wasFrozen && live >= 0)
        {
            // 2.2: the loop fades in over 60 ms while the live voices fade out (was a switch at the next grain)
            const int slot = capture (true);
            const int old = live;
            if (slot >= 0)
            {
                live = newLayer (count, semis, kFreezeFadeMs, root, in.frozenRootVoice);
                if (live >= 0)
                {
                    useCapture (layers[live], slot);
                    // 2.2: the outgoing chord fades out on the same loop, never on the live input:
                    // the violin may already play the next note (the frame's period is the frozen one)
                    useCapture (layers[old], slot);
                    fadeOut (layers[old], kFreezeFadeMs);
                    change = false;   // the frozen chord is the one just started
                }
                else
                {
                    live = old;
                    useCapture (layers[live], slot);
                }
            }
            else
            {
                fadeOut (layers[live], kFreezeFadeMs);
                live = -1;
            }
        }
        else if (frozen && ! wasFrozen && live < 0 && muted && nowSounding)
        {
            // 2.3: frozen while "Ganz sicher" holds the voices back: the tone of this moment, as a
            // retake (otherwise the frozen chord would stay silent for the whole hold)
            const int slot = capture (true);
            if (slot >= 0)
            {
                const int next = newLayer (count, semis, kFreezeFadeMs, root, in.frozenRootVoice);
                if (next >= 0)
                {
                    useCapture (layers[next], slot);
                    live = next;
                    muted = false;
                    change = false;   // the frozen chord is the one just started
                }
            }
        }
        else if (retake && nowSounding)
        {
            const int slot = capture (true);
            if (slot >= 0)
            {
                const int old = live;
                const int next = newLayer (count, semis, kFreezeFadeMs, root, in.frozenRootVoice);
                if (next >= 0)
                {
                    useCapture (layers[next], slot);
                    if (old >= 0)
                        fadeOut (layers[old], kFreezeFadeMs);
                    live = next;
                    change = false;   // the frozen chord is the one just started
                }
            }
        }
        else if (! frozen && wasFrozen && live >= 0)
        {
            // 2.2: released over 60 ms (or the release time), the live voices fade in as long
            fadeOut (layers[live], sounding ? kFreezeFadeMs : std::max (kFreezeFadeMs, releaseMs));
            live = -1;
            change = false;   // the new live voices start below
            unfroze = true;
        }

        // 2.1: only the chord moved under a sounding note: the same number of voices glides in
        // place (no new layer, nothing re-attacked, a voice that stays is untouched); another
        // number crossfades shortly, never over the overlap time. What still rings on ends
        // within 30 ms. An attack in the same frame wins (a crossfade as above).
        bool revoiceFade = false;
        if (in.revoice && ! attack && change && live >= 0 && ! frozen && sounding)
        {
            shortenFades (kChordCutMs);
            if (count == prevCount && ! rootChange)
                change = false;
            else
                revoiceFade = true;
        }

        if (! nowSounding)
            muted = false;   // 2.3: the next note starts as any note (5 ms), not as a voice coming back

        if (frozen)
        {
            if (live >= 0 && change)
            {
                // A new chord on the frozen tone: same loop, the old chord rings on.
                Layer& old = layers[live];
                const int slot = old.capture;
                fadeOut (old, std::max (kShortFadeMs, overlapMs));
                live = newLayer (count, semis, kShortFadeMs, root, in.frozenRootVoice);
                if (live >= 0)
                    useCapture (layers[live], slot);
            }
        }
        else if (sounding)
        {
            if (change)
            {
                // A new chord measures its own bow: the old peak no longer applies.
                peakEnergy = fastEnergy;
                bowStopped = heldOff = false;
            }
            bool resumed = false;
            if (heldOff && ! bowStopped)
            {
                heldOff = false;
                resumed = true;
            }

            if (in.mute)
            {
                // 2.3: "Ganz sicher": silent while the pitch is in doubt, within a few ms, nothing ringing on
                if (live >= 0)
                    fadeOut (layers[live], kMuteFadeMs);
                live = -1;
                shortenFades (kMuteFadeMs);
                muted = true;
            }
            else if (live < 0)
            {
                if (! heldOff)
                    live = newLayer (count, semis, unfroze ? kFreezeFadeMs : resumed || muted ? kResumeFadeMs : kStartFadeMs, root);
                muted = false;   // 2.3: after a mute the voices come back over 15 ms
            }
            else if (change)
            {
                Layer& old = layers[live];
                endOrdinaryLayer (old, revoiceFade ? kShortFadeMs : std::max (kShortFadeMs, overlapMs));
                live = newLayer (count, semis, kShortFadeMs, root);
            }
            else if (bowStopped && (releaseMs > 0.0 || hallRelease))
            {
                Layer& old = layers[live];
                endOrdinaryLayer (old, hallRelease ? std::max (kMinReleaseMs, releaseMs) : releaseMs, true);
                live = -1;
                heldOff = true;
            }
        }
        else if (live >= 0)
        {
            Layer& old = layers[live];
            endOrdinaryLayer (old, std::max (kMinReleaseMs, releaseMs));
            live = -1;
        }

        if (live >= 0 && ! change)
        {
            Layer& l = layers[live];
            l.frozenRootVoice = in.frozenRootVoice;
            for (int i = 0; i < count && i < l.count; ++i)
                l.voices[i].semis = semis[i];
        }

        prevCount = count;
        prevRoot = root;
        rootLive = root && sounding && ! frozen;
        // 2.2: once the note has ended the root (the violin) goes over the release time, like its voices
        rootFall = (float) (sounding ? dryStep : 1.0 / (std::max (kMinReleaseMs, releaseMs) * 0.001 * fs));
        for (int i = 0; i < kMaxVoices; ++i)
            prevSemis[i] = i < count ? semis[i] : 0.0f;
    }

    //==========================================================================
    // Voices

    void addGrain (Voice& v, const float* buf, uint32_t mask, double centre, double halfSrc,
                   double f, double s, double halfOut, double t, float g) noexcept
    {
        if (v.grainCount >= kMaxGrains)
            return;
        Grain& gr = v.grains[v.grainCount++];
        const double offset = t - (s - halfOut);   // 0 .. 1 sample late
        gr.buf = buf;
        gr.mask = mask;
        gr.step = f;
        gr.pos = centre - halfSrc + offset * f;
        gr.phaseInc = 1.0 / (2.0 * halfOut);
        gr.phase = offset * gr.phaseInc;
        gr.remaining = std::max (1, (int) std::ceil (2.0 * halfOut - offset));
        gr.gain = g;
        int table = 0;
        if (f > 1.0001)
            table = std::min (kKernelTables - 1, (int) std::ceil (3.0 * std::log2 (f) - 1.0e-6));
        gr.kernels = kernels.data() + (size_t) table * (kPhases + 1) * kTaps;
    }

    float* delayLine (int layer, int voice) noexcept
    {
        return delayBuf.data() + ((size_t) layer * kMaxVoices + (size_t) voice) * (size_t) delaySize;
    }

    /** Starts the next grain of a voice if it is due. Returns false when nothing is due. */
    bool launch (Layer& l, Voice& v, double t) noexcept
    {
        const bool loop = l.capture >= 0;
        if (! loop && ! gridValid)
        {
            v.nextStart = t + 32.0;
            return false;
        }

        // ensemble detune: a slow sine, its phase from the output clock
        const double cents = ensemble * v.lfoDepth * std::sin (v.lfoPhase + 2.0 * kPi * v.lfoRate * t / fs);
        double r = std::exp2 ((double) v.semis / 12.0 + cents / 1200.0);
        double f = v.unison ? 1.0 : std::pow (r, 1.0 - v.bodyKeep);
        f = std::min (4.0, std::max (0.25, f));

        Capture* c = loop ? &caps[l.capture] : nullptr;
        double period = periodUsed;
        if (loop)
        {
            int& k = v.markIndex;
            k = std::min (std::max (k, 0), c->marks - 1);
            while (k + 1 < c->marks && std::abs (c->pos[(size_t) k + 1] - v.u) < std::abs (c->pos[(size_t) k] - v.u)) ++k;
            while (k > 0 && std::abs (c->pos[(size_t) k - 1] - v.u) < std::abs (c->pos[(size_t) k] - v.u)) --k;
            period = (double) c->period[(size_t) k];
        }

        const double halfOut = period / f;
        if (! v.started || t - (v.nextS - halfOut) > 1.0)
        {
            v.nextS = t + halfOut;
            v.started = true;
        }
        const double startOut = v.nextS - halfOut;
        if (t < startOut)
        {
            v.nextStart = startOut;
            return false;
        }

        const double tonePeriod = loop ? c->meanPeriod * std::pow (period / c->meanPeriod, kLoopVibrato) : period;
        const double spacing = std::max (tonePeriod / r, 2.0);
        // Grains placed further apart than half their length leave gaps: keep the power up.
        const double overlap = 2.0 * halfOut / spacing;
        const float g = overlap < 2.0 ? (float) std::min (2.0, std::sqrt (2.0 / overlap)) : 1.0f;

        if (loop)
        {
            addGrain (v, c->data.data(), c->mask, c->pos[(size_t) v.markIndex], period, f, v.nextS, halfOut, t, g);   // level: Layer::lvl
        }
        else
        {
            // Latest grid point whose grain never reads ahead of the input.
            const double latest = v.nextS - kReadMargin - halfOut * std::abs (f - 1.0);
            const double a = anchor + std::floor ((latest - anchor) / period) * period;
            addGrain (v, ring.data(), ringMask, a, period, f, v.nextS, halfOut, t, g);
        }

        v.nextS += spacing;

        if (loop)
        {
            const double mid = 0.5 * (c->lo + c->hi);
            v.u += (double) v.dir * spacing;
            if (v.dir > 0 && v.u >= v.turn)
            {
                v.u = std::max (c->lo, v.turn - (v.u - v.turn));
                v.dir = -1;
                v.turn = c->lo + (mid - c->lo) * random01 (v.rng);
            }
            else if (v.dir < 0 && v.u <= v.turn)
            {
                v.u = std::min (c->hi, v.turn + (v.turn - v.u));
                v.dir = 1;
                v.turn = mid + (c->hi - mid) * random01 (v.rng);
            }
            v.u = std::min (c->hi, std::max (c->lo, v.u));
        }

        v.nextStart = v.nextS - period / f;
        return true;
    }

    float voiceSample (Voice& v) noexcept
    {
        float acc = 0.0f, wsum = 0.0f;
        for (int g = 0; g < v.grainCount;)
        {
            Grain& gr = v.grains[g];
            const int wi = std::min (kWindowSize, (int) (gr.phase * (double) kWindowSize));
            const float w = window[(size_t) wi];

            const double ipos = std::floor (gr.pos);
            const int phase = (int) ((gr.pos - ipos) * (double) kPhases + 0.5);
            const float* k = gr.kernels + (size_t) phase * kTaps;
            const uint32_t base = (uint32_t) ((long long) ipos - kTapsBefore);
            float s = 0.0f;
            for (int j = 0; j < kTaps; ++j)
                s += k[j] * gr.buf[(base + (uint32_t) j) & gr.mask];

            acc += w * s * gr.gain;
            wsum += w;
            gr.pos += gr.step;
            gr.phase += gr.phaseInc;
            if (--gr.remaining <= 0)
                gr = v.grains[--v.grainCount];
            else
                ++g;
        }
        // Overlapping grains are in phase: divide by the window sum (exact level
        // for upward shifts); where they do not overlap, leave the window shape.
        return acc / std::max (wsum, 1.0f);
    }

    //==========================================================================
    template<bool withSend>
    void process (const float* input, float* left, float* right, int numSamples, const Settings& s,
                  float* sendLeft, float* sendRight) noexcept
    {
        if (numSamples <= 0)
            return;

        auto clampf = [] (float x, float lo, float hi) { return std::isfinite (x) ? std::min (hi, std::max (lo, x)) : lo; };
        ensemble  = (double) clampf (s.ensemble, 0.0f, 1.0f);
        overlapMs = (double) clampf (s.overlapMs, 0.0f, 1500.0f);
        releaseMs = (double) clampf (s.releaseMs, 0.0f, 3000.0f);
        if (! hallRelease && s.harmonyHall)
            for (Layer& layer : layers)
                if (layer.releaseLoop)
                    fadeOut (layer, kHallSourceFadeMs); // switching during an ordinary release
        hallRelease = s.harmonyHall;
        const float spread = clampf (s.stereoSpread, 0.0f, 1.0f);
        const float dryTarget = s.dryKill ? 0.0f : 1.0f;
        const float shiftTarget = audioHarmonyShiftGain (s);
        // 2.2: the trim acts on what the voices are made from (and the root they bring), not on the dry violin
        const float trimTarget = (float) std::pow (10.0, (double) clampf (s.harmonyTrimDb, -24.0f, 12.0f) / 20.0);

        // 2.2: the curves are sanitised only when they change; a voice reads them at its own target pitch.
        if (! curvesRead || s.formantCurve != formantRaw || s.hiCutCurve != hiCutRaw || s.harmonyLevelCurve != levelRaw)
        {
            formantRaw = s.formantCurve;
            hiCutRaw = s.hiCutCurve;
            levelRaw = s.harmonyLevelCurve;
            formantC = curve::sanitised (formantRaw, curve::kFormantLow, curve::kFormantHigh, curve::defaultFormant());
            hiCutC = curve::sanitised (hiCutRaw, curve::kHiCutLowHz, curve::kHiCutHighHz, curve::defaultHiCut());
            levelC = curve::sanitised (levelRaw, curve::kLevelLowDb, curve::kLevelHighDb, curve::defaultLevel());
            const bool first = ! curvesRead;   // voices started before the first block took the defaults: no glide from those
            curvesRead = true;
            for (Layer& l : layers)
                for (Voice& v : l.voices)
                {
                    v.toneNote = -1000.0f;
                    if (first)
                        v.cutHz = -1.0;
                }
        }

        // The level: harmonyGainDb plus the level curve at the played tone. Before
        // the first tone the curve is read at its low end.
        const float keyNote = keyPeriod > 0.0 ? noteOfPeriod (keyPeriod) : curve::kLowNote;   // 2.3: keyPeriod
        const float gainDb = clampf (s.harmonyGainDb, -200.0f, 6.0f);
        const float gainTarget = gainDb <= -60.0f ? 0.0f
                               : (float) std::pow (10.0, (double) (gainDb + curve::levelDbAt (levelC, keyNote)) / 20.0);

        const double cutSmooth = 1.0 - std::exp (-(double) numSamples / (kHiCutSmoothMs * 0.001 * fs));
        if (firstBlock)
        {
            gain = gainTarget;
            dryGain = dryTarget;
            shiftGain = shiftTarget;
            trim = trimTarget;
            firstBlock = false;
        }

        // Stereo positions: alternating sides, the outer voices furthest out,
        // constant power with unity in the centre (like the dry violin).
        // 2.2: and every voice's own formant and high-cut, from its target pitch.
        const float inv = 1.0f / (float) numSamples;
        computed = 0;
        for (Layer& l : layers)
        {
            if (l.state == State::Off)
                continue;
            const int n = l.count;
            const int pairs = (n + 1) / 2;
            const float src = sourceNote (l);
            computed += n;
            for (int i = 0; i < n; ++i)
            {
                const float width = n == 1 ? 0.5f : (float) ((i >> 1) + 1) / (float) pairs;
                const float pan = spread * width * ((i & 1) == 0 ? -1.0f : 1.0f);
                const double theta = ((double) pan + 1.0) * 0.25 * kPi;
                const float tl = (float) (std::sqrt (2.0) * std::cos (theta));
                const float tr = (float) (std::sqrt (2.0) * std::sin (theta));
                Voice& v = l.voices[i];
                v.dL = (tl - v.gL) * inv;
                v.dR = (tr - v.gR) * inv;
                updateTone (v, src, cutSmooth);
            }
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const float raw = input[i];
            const float dry = std::isfinite (raw) ? raw : 0.0f;
            if (differs (trim, trimTarget))
            {
                trim += (trimTarget - trim) * (float) gainCoeff;
                if (std::abs (trim - trimTarget) < 1.0e-6f)
                    trim = trimTarget;
            }
            // 2.2: the ring gets the untrimmed input, the trim acts on the voices' sum and the root:
            // the marks, the bow detector and the level match never see a trim move (a bow lift)
            float x = std::min (16.0f, std::max (-16.0f, dry));
            if (std::abs (x) < 1.0e-20f)
                x = 0.0f;   // no denormals into the grains
            if (std::abs (dry * trim) >= kClipLevel)
                clipHold = clipHoldSamples;
            ring[(size_t) ((uint64_t) written & ringMask)] = x;
            ++written;
            if (tracking && (double) written >= nextRefine)
                refine();

            if (differs (shiftGain, shiftTarget))
            {
                const float next = shiftGain + (shiftTarget - shiftGain) * (float) gainCoeff;
                shiftGain = differs (next, shiftGain) ? next : shiftTarget;
            }
            const double t = (double) (written - 1);
            const uint32_t writeAt = (uint32_t) ((uint64_t) (written - 1) & delayMask);
            float busL = 0.0f, busR = 0.0f, rootAmt = 0.0f;
            for (int li = 0; li < kLayers; ++li)
            {
                Layer& l = layers[li];
                if (l.state == State::Off)
                    continue;
                if (l.state == State::Active)
                {
                    if (l.env < 1.0f)
                        l.env = std::min (1.0f, l.env + l.fadeInInc);
                }
                else if (l.state == State::Fading)
                {
                    l.fadeX += l.fadeInc;
                    if (l.fadeX >= 1.0)
                    {
                        // never the live layer: that one is Active
                        if (l.maxDelay <= 0)
                        {
                            release (l);
                            continue;
                        }
                        l.state = State::Draining;
                        l.drain = l.maxDelay + 1;
                        l.env = 0.0f;
                    }
                    else
                    {
                        l.env = l.fadeFrom * (1.0f - smoothstep (l.fadeX));
                    }
                }
                else if (--l.drain <= 0)
                {
                    release (l);   // its delay lines have played out
                    continue;
                }

                // 2.2: the loop's level match moves in a ramp
                if (l.lvlWait > 0)
                    --l.lvlWait;
                else if (differs (l.lvl, l.lvlTarget))
                {
                    l.lvl *= l.lvlStep;
                    if ((l.lvlStep > 1.0f) == (l.lvl > l.lvlTarget))
                        l.lvl = l.lvlTarget;
                }
                else if (differs (l.lvl, l.lvlFinal))
                    setLevel (l, l.lvlFinal);   // a bow lift's hold reached: now the usual wait and ramp

                const bool audible = l.state != State::Draining;
                if (audible && l.dryRoot)
                    rootAmt = std::max (rootAmt, l.env);
                const float layerGain = l.env * l.lvl;
                for (int vi = 0; vi < l.count; ++vi)
                {
                    Voice& v = l.voices[vi];
                    float y = 0.0f;
                    if (audible)
                    {
                        for (int guard = 0; guard < 4 && t >= v.nextStart; ++guard)
                            if (! launch (l, v, t))
                                break;
                        y = voiceSample (v) * layerGain;
                    }
                    if (! v.unison)
                        y = (float) v.cut.process ((double) y);

                    if (v.delay > 0)
                    {
                        float* line = delayLine (li, vi);
                        line[writeAt] = y;
                        y = line[(writeAt - (uint32_t) v.delay) & delayMask];
                    }

                    // After delay/release, before the shared wet gain and limiter. The dry or looped
                    // root keeps its original gain, as does the live root added below.
                    if (shiftGain < 1.0f && vi != l.frozenRootVoice)
                        y *= shiftGain;
                    v.gL += v.dL;
                    v.gR += v.dR;
                    busL += y * v.gL;
                    busR += y * v.gR;
                }
            }

            if (differs (gain, gainTarget))
            {
                gain += (gainTarget - gain) * (float) gainCoeff;
                if (std::abs (gain - gainTarget) < 1.0e-6f)
                    gain = gainTarget;
            }
            if (differs (dryGain, dryTarget))
                dryGain = dryTarget > dryGain ? std::min (dryTarget, dryGain + (float) dryStep)
                                              : std::max (dryTarget, dryGain - (float) dryStep);

            const float d = dryGain == 1.0f ? dry : dry * dryGain;
            if (gain == 0.0f)
            {
                left[i] = d;
                right[i] = d;
                if constexpr (withSend)
                    sendLeft[i] = sendRight[i] = 0.0f;
                continue;
            }

            // 2.2: the root is the violin itself, in the centre; only where the dry is not
            // already there (it hands over with the dry's own 10 ms ramp). It follows its chord's
            // envelope, but comes in no faster than 15 ms: the violin is already loud by then.
            // While the violin plays live it stays at full (no dip where chords crossfade, no fade at
            // a sudden piano); it never steps down: at most over 10 ms, after the note over the release.
            if (rootLive)
                rootAmt = 1.0f;
            rootGain = rootAmt > rootGain ? std::min (rootAmt, rootGain + rootRise) : std::max (rootAmt, rootGain - rootFall);
            const float rootPart = rootGain > 0.0f ? x * trim * rootGain * (1.0f - dryGain) : 0.0f;
            double wl = ((double) busL * (double) trim + (double) rootPart) * (double) gain;
            double wr = ((double) busR * (double) trim + (double) rootPart) * (double) gain;
            if (! (std::abs (wl) < 1.0e6) || ! (std::abs (wr) < 1.0e6))
                wl = wr = 0.0;   // also NaN

            // 2.2: soft limiter on the wet sum (was a hard clip at +12 dBFS): the gain
            // follows the stereo peak at once and recovers over ~80 ms; below -3 dBFS
            // nothing happens, above it the level bends smoothly towards -0.2 dBFS.
            const double peak = std::max (std::abs (wl), std::abs (wr));
            if (peak >= (double) kClipLevel)
                clipHold = clipHoldSamples;
            limEnv = std::max (peak, limEnv * limRelease);
            if (limEnv > kLimitKnee)
            {
                const double over = (limEnv - kLimitKnee) / (kLimitCeiling - kLimitKnee);
                const double g = (kLimitKnee + (kLimitCeiling - kLimitKnee) * std::tanh (over)) / limEnv;
                wl *= g;
                wr *= g;
            }

            if constexpr (withSend)
            {
                sendLeft[i] = (float) wl;
                sendRight[i] = (float) wr;
            }
            left[i] = d + (float) wl;
            right[i] = d + (float) wr;
            if (std::max (std::abs (left[i]), std::abs (right[i])) >= kClipLevel)
                clipHold = clipHoldSamples;   // 2.2: the output itself (dry + wet) clips as well
        }

        clipHold = std::max (0, clipHold - numSamples);
    }

    int latencySamples (double period) const noexcept
    {
        if (! (period > 0.0) || ! std::isfinite (period))
            return (int) kReadMargin;
        period = std::min (pMax, std::max (pMin, period));
        return (int) std::lround (kReadMargin + 0.5 * period);
    }
};

//==============================================================================
Harmonizer::Harmonizer() : impl (std::make_unique<Impl>()) {}
Harmonizer::~Harmonizer() = default;

void Harmonizer::prepare (double sampleRate)                  { impl->prepare (sampleRate); }
void Harmonizer::reset() noexcept                             { impl->reset(); }
void Harmonizer::setFrame (const Frame& f) noexcept           { impl->setFrame (f); }
int  Harmonizer::latencySamples (float p) const noexcept      { return impl->latencySamples ((double) p); }

void Harmonizer::process (const float* input, float* left, float* right, int numSamples, const Settings& s) noexcept
{
    impl->process<false> (input, left, right, numSamples, s, nullptr, nullptr);
}

void Harmonizer::processWithHarmonySend (const float* input, float* left, float* right, int numSamples,
                                         const Settings& s, float* sendLeft, float* sendRight) noexcept
{
    impl->process<true> (input, left, right, numSamples, s, sendLeft, sendRight);
}

bool Harmonizer::clipping() const noexcept      { return impl->clipHold > 0; }
int  Harmonizer::computedVoices() const noexcept { return impl->computed; }

} // namespace vm
