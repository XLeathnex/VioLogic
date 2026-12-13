// ViolinMIDI core - calibration: helpers shared by the Calibration*.cpp files
// (statistics, the worker pool, engine runs, the detailed evaluation, the
// harmonizer part and the finding texts). Internal: only those files and the
// report include it.
#pragma once

#include "Calibration.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vm
{
namespace calib
{
struct ExportInfo;

namespace detail
{

//==============================================================================
// Statistics. Empty input gives `fallback`.

float percentile (std::vector<float> values, float p, float fallback = -1.0f);   ///< p 0..100, linear between ranks
float median (std::vector<float> values, float fallback = -1.0f);
float roundHalf (float v) noexcept;                                               ///< to 0.5
float ceilTo (float v, float step) noexcept;
float clampF (float v, float lo, float hi) noexcept;
bool  near (float a, float b, float tolerance = 1.0e-4f) noexcept;
/** 10 log10 of the mean of 10^(x/10): the power average of levels in dB. */
float powerAverageDb (const std::vector<float>& db, const std::vector<float>* weights = nullptr);

//==============================================================================
/** Runs job(0 .. count - 1) on up to `threads` threads; every index exactly once. Results go into
    slots chosen by the index, so the outcome does not depend on the thread count. */
void parallelFor (int count, int threads, const std::function<void (int)>& job);

//==============================================================================
// Engine runs over one take

/** A main-channel note as it sounds, in seconds within the take file: the MIDI note with its
    pitch bend, so a slur the engine plays by bending is a new piece where the sounding pitch
    reaches the next semitone. `noteOn`: the piece starts with a note-on (not a bend). */
struct Span { int note = 0; double on = 0, off = 0; bool noteOn = true; };

/** The settings of every probe, candidate and render: neutralised, enabled, MIDI on channel 1,
    no MPE, the given lowest note. */
Settings probeBase (const Settings& before, int lowestNote) noexcept;

/** Seconds of preroll at the start of a take. */
double prerollSec (const Take&) noexcept;

struct DetectionRun
{
    std::vector<Span> spans;                 ///< notes that started after the preroll
    std::vector<Engine::TraceRow> trace;     ///< every hop, preroll included
    bool cancelled = false;
};

/** The take through an Engine with these settings (detection only, triad off), in blocks of 256. */
DetectionRun runDetection (const Take&, const Settings&, const std::atomic<bool>* cancel);

/** One error the evaluation found, for the findings' evidence. */
struct Event { double time = 0; int note = 0, expected = 0; };

/** A short wrong note shortly after a note began (the jump guard's target). */
struct Blip { double on = 0, duration = 0, sinceNoteStart = 0; int interval = 0; };

/** evaluate() with the parts the searches need. */
struct EvalDetail
{
    Metrics m;
    int octaveOnset = 0, octaveInside = 0;    ///< octave errors within 120 ms of a reference's start / later
    int pitchDropouts = 0, outDropouts = 0;   ///< a note ended early with the level above / below Out
    int interruptions = 0;                    ///< ... because another note took over (also in m.dropouts)
    int restrikes = 0;                        ///< 2.2: a new stroke of the same note: no dropout
    int spuriousCount = 0;
    std::vector<float> spuriousPeakDb;        ///< 2.2: the loudest hop of each ghost note (at the candidate's gain)
    std::vector<Blip> blips;
    std::vector<float> latencyMs, hangMs;
    std::vector<float> retriggerDips;         ///< level dips (dB) of the missed re-bows
    std::vector<Event> octaveEvents;
    double latencySumMs = 0; int latencyCount = 0;
    bool cancelled = false;
};

EvalDetail evaluateDetail (const Take&, const std::vector<RefNote>&, const Settings& candidate,
                           const std::atomic<bool>* cancel);

/** The score of 4.2: 4 octave + 3 wrong + 3 dropouts + 2 missed + 2 spurious + retriggers + blips. */
int score (const Metrics&) noexcept;
void add (Metrics& sum, const Metrics& m) noexcept;    ///< counts add up; times are kept from the first
/** Metrics of several evaluations together, with the latency and hang statistics over all of them. */
Metrics combine (const std::vector<const EvalDetail*>&);

/** measurePass() with a cancel flag. */
std::vector<MeasureRow> measure (const Take&, const Settings& before, const std::atomic<bool>* cancel);

//==============================================================================
// The harmonizer part (CalibrationSound.cpp)

struct SoundInputs
{
    const Inputs* in = nullptr;
    const std::vector<std::vector<RefNote>>* refs = nullptr;   ///< per take
    const std::vector<bool>* usable = nullptr;                 ///< per take: may be measured
    Settings afterDetection;   ///< `before` with the detection values after
    int threads = 1;
    const std::atomic<bool>* cancel = nullptr;
    std::function<void (float)> progress;                      ///< 0..1 of this part
};

/** Fills soundBefore/After, soundMeasured, soundVoices, soundVoicing, zones, the per-string
    wetMinusDryDb, the sound changes and findings (and the Profimodus extras). */
void analyseSound (const SoundInputs&, Result&);

//==============================================================================
// 2.4: the string data (CalibrationTone.cpp)

struct ToneInputs
{
    const Inputs* in = nullptr;
    const std::vector<std::vector<MeasureRow>>* rows = nullptr;   ///< per take (pass A; empty where not measured)
    const std::vector<bool>* usable = nullptr;                    ///< per take: pass A measured it
    float noiseDb0 = -120.0f;
    int threads = 1;
    const std::atomic<bool>* cancel = nullptr;
};

/** Per string: the open string's exact pitch (step 1, else 2) and its decay after the bow leaves it
    (time to fall 40 dB, from the slope; steps 1 and 2), and the tone fingerprints of the 1st position
    (step 5, else 4, 6, 1) and the 3rd position (2.4's step, on E step 7). Fills Result::strings and
    detectionAfter.stringCal / stringTone where measured (what is not measured keeps the value before),
    and a Profimodus finding. */
void analyseTone (const ToneInputs&, Result&);

/** One decay of a level envelope (dB per hop at times t), from the sustained level `sustainDb` at
    or before index `from` up to index `to`: T40 in ms, or -1. `extrapolated`: the level did not fall
    40 dB within the span. For the tests. */
float decayT40Ms (const std::vector<double>& t, const std::vector<float>& levelDb, size_t from, size_t to,
                  float sustainDb, float floorDb, bool& extrapolated);

/** Voices of the measured voicing at note 69 in the key of `s` (unison excluded, at least 1). */
int voicesAt69 (const Settings& s) noexcept;

/** "Auf alle Presets anwenden" from the wizard (5.3): the calibrated level `g`, measured with
    `measuredVoices`, for a preset with `presetVoices`, so that the voices together sound as loud:
    g + 10 log10 (measured / preset), clamped to -24 .. +6. */
inline float levelForVoices (float g, int measuredVoices, int presetVoices) noexcept
{
    const float v = g + 10.0f * std::log10 ((float) std::max (measuredVoices, 1) / (float) std::max (presetVoices, 1));
    return std::min (std::max (v, -24.0f), 6.0f);
}

//==============================================================================
// Formatting (CalibrationText.cpp): German numbers with a decimal comma and a real minus sign.

std::string number (double v, int decimals);
std::string signedNumber (double v, int decimals);   ///< with + or the minus sign
std::string percent (double share);                  ///< 0.05 -> "5 %"
std::string format (const char* fmt, ...);            ///< printf into a std::string (C locale for '.')

/** Finding texts and the change labels (German), see CalibrationText.cpp. */
std::string changeLabel (const std::string& key);
std::string zoneName (int anchor);                    ///< "G tief", "E 3. Lage"

/** "nicht gemessen (Schritt n übersprungen)". */
std::string notMeasured (int step);

//==============================================================================
/** The order of the takes while the wizard runs (CalibrationProtocol.cpp): which take records
    now, when "Weiter" lights up, skipping, repeating and re-recording a take that is done.
    Plain data, so the app's session only follows it. */
class TakeFlow
{
public:
    enum class State { open, current, done, skipped };

    void reset (const std::vector<TakeId>& protocol);
    /** The quiet take becomes current. */
    void start();
    /** The current take reached its goal: done, then the next open take of the steps reached so far. */
    void finishCurrent();
    /** The current take is left out ("Saite überspringen"), then as finishCurrent. */
    void skipCurrent();
    /** "Diese Saite neu aufnehmen": a done or skipped take of a step reached so far records again;
        a take that was recording returns to open. False if not allowed. */
    bool redo (int index);
    /** "Weiter": every take of the current step is done or skipped and none records. */
    bool canGoOn() const noexcept;
    /** Into the next step (its first take becomes current). False at the end of the protocol (the
        caller starts the analysis) or if canGoOn() is false. */
    bool next();
    /** The last step is through. */
    bool complete() const noexcept;

    int current() const noexcept          { return cur; }          ///< -1: none records (waiting for "Weiter")
    /** 2.4: the steps count in playing order (stepOrder): 0 the quiet take .. stages() - 1. */
    int step() const noexcept             { return reached; }
    State state (int index) const noexcept;
    int size() const noexcept             { return (int) takes.size(); }
    int stepOf (int index) const noexcept;                         ///< 2.4: the take's step in playing order
    int stages() const noexcept           { return (int) order.size(); }   ///< 2.4: with the quiet take
    Step stepAt (int stage) const noexcept;                        ///< 2.4: the Step of a number on the page

private:
    void advance();

    std::vector<TakeId> takes;
    std::vector<State> states;
    std::vector<Step> order;   // 2.4
    std::vector<int> stageOf;  // 2.4: per take
    int cur = -1, reached = 0;
};

//==============================================================================
/** report.json of these inputs and this result as text (CalibrationReport.cpp; the tool's --json). */
std::string reportJsonText (const Inputs&, const Result&, const ExportInfo&, const char* decision);

} // namespace detail
} // namespace calib
} // namespace vm
