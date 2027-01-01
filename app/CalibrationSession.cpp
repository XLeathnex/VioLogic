// One run of the automatic calibration (see CalibrationSession.h).
#include "Language.h"
#include "CalibrationSession.h"

#include "CalibrationExample.h"
#include "SettingsFields.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace calib = vm::calib;

namespace
{
    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    constexpr double kPrerollSec = 0.2;          // warm-up copied in front of every take
    constexpr double kMaxRate = 384000.0;        // the preroll ring holds 200 ms at this rate
    constexpr size_t kScratchFrames = 1u << 16;  // larger than any device block
    constexpr size_t kHopScratch = 1024;
    constexpr float  kRingOutQuietSec = 0.4f;    // a finished take records on until the violin is quiet ...
    constexpr float  kRingOutMaxSec = 2.5f;      // ... for at most this long
    constexpr float  kRingOutLongSec = 4.5f;     // 2.4: step 1 (open strings held): the free decay after the bow (decay time)
    constexpr double kExampleGapMs = 400.0;      // 2.2: after the example, before the take records

    /** Every session arms the capture with a number of its own; stamps of another are thrown away. */
    std::atomic<uint32_t> sessionCounter { 0 };

    int analysisThreads()
    {
        return juce::jlimit (1, 6, (int) std::thread::hardware_concurrency() - 1);
    }

    /** Where the Profimodus folder goes when the Desktop cannot be written. */
    juce::File diagnosisFallback()
    {
        const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        return base.getChildFile ("Application Support/ViolinMIDI/Diagnose");
       #else
        return base.getChildFile ("ViolinMIDI/Diagnose");
       #endif
    }

    CalibrationSession::TakeState toTakeState (calib::detail::TakeFlow::State s) noexcept
    {
        switch (s)
        {
            case calib::detail::TakeFlow::State::open:    return CalibrationSession::TakeState::open;
            case calib::detail::TakeFlow::State::current: return CalibrationSession::TakeState::current;
            case calib::detail::TakeFlow::State::done:    return CalibrationSession::TakeState::done;
            case calib::detail::TakeFlow::State::skipped: return CalibrationSession::TakeState::skipped;
        }
        return CalibrationSession::TakeState::open;
    }
}

//==============================================================================
/** Cuts the captured input into takes, every 10 ms (calibration.md 2.4). */
class CalibrationSession::CaptureThread final : public juce::Thread
{
public:
    explicit CaptureThread (CalibrationSession& s) : juce::Thread ("VioLogic Einmessen"), session (s) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            session.captureTick();
            wait (10);
        }
    }

private:
    CalibrationSession& session;
};

//==============================================================================
CalibrationSession::CalibrationSession (CalibrationHost& h) : host (h)
{
    strings = calib::Instrument::fromLowestNote (host.savedEngine().lowestNote);
    chosenMode = host.calibrationMode() == 1 ? Mode::professional : Mode::normal;
    takes = calib::protocol (strings, chosenMode == Mode::professional);
}

CalibrationSession::~CalibrationSession()
{
    onChange = nullptr;
    onClose = nullptr;
    if (! finished)
        shutdown (! saved);
}

//==============================================================================
// intro

void CalibrationSession::setMode (Mode m)
{
    if (current != State::intro || m == chosenMode)
        return;
    chosenMode = m;
    takes = calib::protocol (strings, chosenMode == Mode::professional);   // 2.2: Profimodus adds the double stops
    if (onChange)
        onChange();
}

void CalibrationSession::setStrings (int count)
{
    if (current != State::intro)
        return;
    strings = calib::Instrument::withStrings (count);
    takes = calib::protocol (strings, chosenMode == Mode::professional);
    stringsChosen = true;
    if (onChange)
        onChange();
}

bool CalibrationSession::stringsFromFactoryValue() const noexcept
{
    return ! stringsChosen && strings.strings == calib::kMaxStrings
        && host.savedEngine().lowestNote == vm::Settings().lowestNote;
}

juce::String CalibrationSession::startProblem() const
{
    if (demo)
        return {};
    if (! lastMeters.running)
        return U ("Das Audio-Interface l\xc3\xa4uft nicht \xe2\x80\x93 unter \xe2\x80\x9e" "Einstellungen \xe2\x80\xa6\xe2\x80\x9c ein Ger\xc3\xa4t w\xc3\xa4hlen.");
    if (! lastMeters.hasInput)
        return U ("Kein Audio-Eingang aktiv \xe2\x80\x93 unter \xe2\x80\x9e" "Einstellungen \xe2\x80\xa6\xe2\x80\x9c einen Eingang einschalten.");
    return {};
}

void CalibrationSession::start()
{
    if (current != State::intro || started || demo || startProblem().isNotEmpty())
        return;

    started = true;
    before = host.savedEngine();
    deadZoneBefore = host.savedDeadZone();
    cameraAtStart = host.cameraDelivering();
    lastCalibrationBefore = host.lastCalibration();
    host.setCalibrationMode ((int) chosenMode);
    host.setCalibrating (true);
    calibrating = true;

    takes = calib::protocol (strings, chosenMode == Mode::professional);
    recorded.assign (takes.size(), calib::Take());
    for (size_t i = 0; i < takes.size(); ++i)
        recorded[i].id = takes[i];
    flow.reset (takes);
    flow.start();

    // The rings: what an earlier session left is dropped (no producer runs while disarmed), and
    // this session's stamps carry a number of their own.
    audioHost = &host.audio();
    rings = &audioHost->capture();
    rings->stamps.discard (rings->stamps.available());
    rings->audio.discard (rings->audio.available());
    rings->hops.discard (rings->hops.available());

    professionalCapture = chosenMode == Mode::professional;
    scratch.assign (kScratchFrames, 0.0f);
    history.assign ((size_t) (kPrerollSec * kMaxRate), 0.0f);
    historyPos = historyFill = 0;
    hopScratch.assign (kHopScratch, vm::Engine::TraceRow());
    knownDevice = audioHost->deviceGeneration();
    expectedNext = -1;
    isRecording = false;
    activeSerial = 0;
    captureNoise = -120.0f;
    liveRate.store (lastMeters.running ? lastMeters.sampleRate : 0.0);
    {
        const std::lock_guard<std::mutex> g (lock);
        request = Request();
        finishedTakes.clear();
        noiseFloor = -120.0f;
        deviceRestarted = gaps = false;
    }

    generation = ++sessionCounter;
    if (generation == 0)
        generation = ++sessionCounter;
    audioHost->armCapture (generation);
    captureThread = std::make_unique<CaptureThread> (*this);
    captureThread->startThread();

    requestTake (flow.current());
    followFlow();
    ticker.tick = [this] { poll(); };
    ticker.startTimerHz (30);

    if (onChange)
        onChange();
}

//==============================================================================
// steps

int CalibrationSession::currentTake() const noexcept
{
    return started || demo ? flow.current() : -1;
}

CalibrationSession::TakeState CalibrationSession::takeState (int index) const noexcept
{
    return toTakeState (flow.state (index));
}

vm::calib::Progress CalibrationSession::progress() const
{
    if (demo)
        return demoProgress;

    const int t = flow.current();
    {
        const std::lock_guard<std::mutex> g (lock);
        if (t >= 0 && progressSerial == requestSerial && request.take == t)
            return shownProgress;
    }
    calib::Progress empty;
    if (t >= 0)
        empty.needed = calib::goalFor (takes[(size_t) t], strings).notes;
    return empty;
}

juce::String CalibrationSession::hint() const
{
    const int t = currentTake();
    if (t < 0 || t >= (int) takes.size())
        return {};

    bool restarted = false, gap = false;
    {
        const std::lock_guard<std::mutex> g (lock);
        restarted = deviceRestarted;
        gap = gaps;
    }
    if (restarted)
        return U ("Audioger\xc3\xa4t wurde neu gestartet \xe2\x80\x93 bitte diese Saite wiederholen.");
    if (gap)
        return U ("Die Aufnahme hat L\xc3\xbc" "cken \xe2\x80\x93 bitte \xe2\x80\x9eWiederholen\xe2\x80\x9c.");
    if (! demo && ! lastMeters.running)
        return U ("Das Audio-Interface liefert kein Signal.");
    const auto text = juce::String::fromUTF8 (calib::hintText (progress(), takes[(size_t) t], strings).c_str());
    if (text.isEmpty() && exampleMuted && examplesOn)   // 2.2
        return U ("Kein Audio-Ausgang \xe2\x80\x93 H\xc3\xb6rbeispiel nicht h\xc3\xb6rbar.");
    return text;
}

bool CalibrationSession::canGoOn() const noexcept
{
    const bool steps = current == State::silence || current == State::take || current == State::stepDone;
    return steps && flow.canGoOn();
}

void CalibrationSession::next()
{
    if (demo || ! canGoOn())
        return;

    if (flow.complete())
        startAnalysis();
    else if (flow.next())
    {
        requestWithExample (flow.current());   // 2.2: a new step starts with its example
        followFlow();
    }

    if (onChange)
        onChange();
}

void CalibrationSession::repeatCurrent()
{
    const int t = flow.current();
    if (demo || ! started || t < 0)
        return;
    cancelExample();
    requestTake (t);   // a new serial: the capture thread starts this take again
    if (onChange)
        onChange();
}

void CalibrationSession::skipCurrent()
{
    const int t = flow.current();
    if (demo || ! started || t <= 0)   // the quiet take cannot be left out
        return;

    cancelExample();
    calib::Take left;
    left.id = takes[(size_t) t];
    left.skipped = true;
    const double rate = liveRate.load();
    left.sampleRate = rate > 1000.0 ? rate : 48000.0;
    recorded[(size_t) t] = std::move (left);
    dropCamera (t);

    flow.skipCurrent();
    requestTake (flow.current());
    followFlow();
    if (onChange)
        onChange();
}

void CalibrationSession::redo (int takeIndex)
{
    const bool steps = current == State::silence || current == State::take || current == State::stepDone;
    if (demo || ! steps || ! flow.redo (takeIndex))
        return;
    cancelExample();
    requestTake (takeIndex);
    followFlow();
    if (onChange)
        onChange();
}

int CalibrationSession::shownStep() const noexcept
{
    const int t = flow.current();
    return t >= 0 ? flow.stepOf (t) : flow.step();
}

void CalibrationSession::followFlow()
{
    const int t = flow.current();
    current = t == 0 ? State::silence : (t > 0 ? State::take : State::stepDone);
}

void CalibrationSession::requestTake (int index)
{
    requestSerial = ++serialCounter;
    {
        const std::lock_guard<std::mutex> g (lock);
        request.take = index;
        request.serial = requestSerial;
        deviceRestarted = gaps = false;
    }
    if (index >= 0)
        dropCamera (index);   // a take recorded again keeps only its new camera frames
}

//==============================================================================
// 2.2: the sound examples

void CalibrationSession::setExamples (bool on)
{
    if (on == examplesOn)
        return;
    examplesOn = on;
    if (! on && examplePending >= 0)
    {
        const int t = examplePending;
        cancelExample();
        if (t == flow.current())
            requestTake (t);
    }
    if (onChange)
        onChange();
}

int CalibrationSession::stepCount() const noexcept
{
    return juce::jmax (calib::kSteps, calib::stepCount (takes));   // 2.4: the steps in playing order (8, Profimodus 9)
}

bool CalibrationSession::hasExample() const
{
    const int t = flow.current();
    return started && ! demo && t > 0 && t < (int) takes.size() && calib::exampleLength (takes[(size_t) t], strings, 48000.0) > 0
        && audioHost != nullptr && audioHost->hasOutput();   // 2.2: no output, nothing to hear
}

void CalibrationSession::replayExample()
{
    const int t = flow.current();
    if (demo || ! started || t <= 0)
        return;
    const bool was = examplesOn;
    examplesOn = true;   // asked for: plays even with the switch off
    requestWithExample (t);
    examplesOn = was;
    if (onChange)
        onChange();
}

void CalibrationSession::requestWithExample (int index)
{
    cancelExample();
    const double rate = liveRate.load() > 1000.0 ? liveRate.load() : lastMeters.sampleRate;
    // 2.2: without an open output the example would play into nothing: the take records at once
    exampleMuted = examplesOn && index > 0 && audioHost != nullptr && ! audioHost->hasOutput();
    if (examplesOn && index > 0 && index < (int) takes.size() && audioHost != nullptr && lastMeters.running && rate > 1000.0
        && ! exampleMuted)
    {
        const int length = calib::exampleLength (takes[(size_t) index], strings, rate);
        if (length > 0)
        {
            if ((int) exampleBuffer.size() < length)
                exampleBuffer.resize ((size_t) length);
            const int n = calib::renderExample (takes[(size_t) index], strings, rate, exampleBuffer.data(), (int) exampleBuffer.size());
            if (n > 0)
            {
                audioHost->playOneShot (exampleBuffer.data(), n);
                examplePending = index;
                exampleUntil = juce::Time::getMillisecondCounterHiRes() + 1000.0 * (double) n / rate + kExampleGapMs;
                requestTake (-1);   // nothing records while it plays: the take must not hear the example
                return;
            }
        }
    }
    requestTake (index);
}

void CalibrationSession::cancelExample()
{
    if (examplePending >= 0 && audioHost != nullptr)
        audioHost->stopOneShot();
    examplePending = -1;
}

void CalibrationSession::dropCamera (int takeIndex)
{
    camera.erase (std::remove_if (camera.begin(), camera.end(),
                                  [takeIndex] (const calib::CameraSample& c) { return c.take == takeIndex; }),
                  camera.end());
}

void CalibrationSession::collectTakes()
{
    std::vector<Finished> list;
    {
        const std::lock_guard<std::mutex> g (lock);
        list.swap (finishedTakes);
    }

    for (auto& f : list)
    {
        // a take is only kept if it is still the one asked for ("Wiederholen" meanwhile: dropped)
        if (f.index < 0 || f.serial != requestSerial || f.index != flow.current())
            continue;
        recorded[(size_t) f.index] = std::move (f.take);
        flow.finishCurrent();
        // 2.2: within a step no example again, except for the variants of steps 7 and 8 (another style each)
        const int nextTake = flow.current();
        const bool variant = nextTake > 0 && takes[(size_t) nextTake].variant > 0
                          && (takes[(size_t) nextTake].step == calib::Step::eHigh || takes[(size_t) nextTake].step == calib::Step::doubleStop);
        if (variant)
            requestWithExample (nextTake);
        else
            requestTake (nextTake);
    }
    followFlow();
}

//==============================================================================
// the capture thread

void CalibrationSession::captureTick()
{
    AudioHost::Capture& c = *rings;

    // what the message thread wants recorded
    Request want;
    {
        const std::lock_guard<std::mutex> g (lock);
        want = request;
    }
    if (want.serial != activeSerial)
    {
        activeSerial = want.serial;
        isRecording = false;
        if (want.take >= 0 && want.take < (int) takes.size())
            beginTake (want.take, want.serial, false);
    }

    // a restarted device, or a new rate: the take starts again
    const uint32_t device = audioHost->deviceGeneration();
    const double rate = liveRate.load();
    if (device != knownDevice)
    {
        knownDevice = device;
        expectedNext = -1;
        historyFill = 0;
        if (isRecording)
            beginTake (recIndex, recSerial, true);
    }
    else if (isRecording && rate > 1000.0 && std::abs (rate - recording.sampleRate) > 0.5)
    {
        historyFill = 0;
        beginTake (recIndex, recSerial, true);
    }

    // the blocks: a stamp, then exactly its samples (they were pushed first)
    calib::BlockStamp stamp;
    while (c.stamps.pop (&stamp, 1) == 1)
    {
        const bool own = stamp.generation == generation;
        size_t left = (size_t) std::max (stamp.frames, 0);
        bool first = true;
        while (left > 0)
        {
            const size_t n = c.audio.pop (scratch.data(), std::min (left, scratch.size()));
            if (n == 0)
                break;
            if (own)
                handleBlock (stamp, scratch.data(), n, first);
            first = false;
            left -= n;
        }
    }

    // the engine's telemetry, kept in Profimodus
    for (;;)
    {
        const size_t n = c.hops.pop (hopScratch.data(), hopScratch.size());
        if (n > 0 && isRecording && professionalCapture)
            recording.liveHops.insert (recording.liveHops.end(), hopScratch.begin(), hopScratch.begin() + (std::ptrdiff_t) n);
        if (n < hopScratch.size())
            break;
    }

    if (! isRecording)
        return;

    const calib::Progress p = counter.progress();
    const calib::Goal goal = calib::goalFor (recording.id, strings);
    const bool lost = recording.lostSamples > 0 || c.lostSamples.load() != lostAtStart;

    if (p.done && doneAt < 0.0)
        doneAt = (double) p.seconds;

    bool end = false;
    if (recording.id.step == calib::Step::silence)
        end = p.done;
    else if (doneAt >= 0.0)
        end = p.quietSec >= kRingOutQuietSec
           || (double) p.seconds - doneAt >= (double) (recording.id.step == calib::Step::openLong ? kRingOutLongSec : kRingOutMaxSec);
    if (lost)
        end = false;   // a take with gaps waits for "Wiederholen" or "Saite ueberspringen"
    if (p.seconds >= goal.maxTakeSec)
        end = true;    // what is there is kept; the analysis judges it

    {
        const std::lock_guard<std::mutex> g (lock);
        shownProgress = p;
        progressSerial = recSerial;
        gaps = lost;
    }

    if (end)
        finishTake();
}

void CalibrationSession::handleBlock (const calib::BlockStamp& stamp, const float* samples, size_t count, bool firstOfBlock)
{
    if (firstOfBlock)
    {
        if (isRecording && expectedNext >= 0 && stamp.firstSample != expectedNext)
            recording.lostSamples += std::llabs (stamp.firstSample - expectedNext);
        expectedNext = stamp.firstSample + stamp.frames;
        if (isRecording && professionalCapture)
            recording.blocks.push_back (stamp);
    }

    if (isRecording)
    {
        // the reserve holds the longest take; what goes beyond it is not kept
        const size_t room = recording.audio.capacity() - recording.audio.size();
        recording.audio.insert (recording.audio.end(), samples, samples + std::min (count, room));
        counter.push (samples, (int) count);
    }

    // the last 200 ms for the next take's preroll
    const size_t size = history.size();
    for (size_t i = 0; i < count; ++i)
    {
        history[historyPos] = samples[i];
        historyPos = (historyPos + 1) % size;
    }
    historyFill = std::min (size, historyFill + count);
}

void CalibrationSession::beginTake (int index, int serial, bool afterRestart)
{
    const double rate = liveRate.load();
    const double fs = rate > 1000.0 ? rate : 48000.0;
    const bool hadAudio = isRecording && recording.audio.size() > (size_t) recording.preroll;

    recording = calib::Take();
    recording.id = takes[(size_t) index];
    recording.sampleRate = fs;
    const calib::Goal goal = calib::goalFor (recording.id, strings);

    const size_t pre = afterRestart ? 0 : std::min (historyFill, (size_t) (kPrerollSec * fs));
    recording.audio.reserve (pre + (size_t) (((double) goal.maxTakeSec + 1.0) * fs));
    const size_t size = history.size();
    for (size_t i = 0; i < pre; ++i)
        recording.audio.push_back (history[(historyPos + size - pre + i) % size]);
    recording.preroll = (int) pre;
    recording.firstSample = std::max (expectedNext, 0LL);

    counter.begin (recording.id, strings, fs, captureNoise);
    doneAt = -1.0;
    isRecording = true;
    recIndex = index;
    recSerial = serial;
    lostAtStart = rings->lostSamples.load();

    const std::lock_guard<std::mutex> g (lock);
    shownProgress = calib::Progress();
    shownProgress.needed = goal.notes;
    progressSerial = serial;
    gaps = false;
    if (afterRestart && hadAudio)
        deviceRestarted = true;
}

void CalibrationSession::finishTake()
{
    isRecording = false;
    recording.audio.shrink_to_fit();

    if (recording.id.step == calib::Step::silence)
    {
        captureNoise = noiseFloorOf (recording);
        const std::lock_guard<std::mutex> g (lock);
        noiseFloor = captureNoise;
    }

    Finished f;
    f.index = recIndex;
    f.serial = recSerial;
    f.take = std::move (recording);
    recording = calib::Take();

    const std::lock_guard<std::mutex> g (lock);
    finishedTakes.push_back (std::move (f));
    deviceRestarted = false;
}

float CalibrationSession::noiseFloorOf (const calib::Take& t) const
{
    // as the analysis measures N0 (calibration.md 4.3.2): P95 of the quiet take after 0.3 s
    const auto rows = calib::measurePass (t, before);
    const double from = calib::detail::prerollSec (t) + 0.3;
    std::vector<float> levels;
    for (const auto& r : rows)
        if (r.t >= from)
            levels.push_back (r.levelDb0);
    return calib::detail::percentile (levels, 95.0f, -120.0f);
}

void CalibrationSession::stopCapture()
{
    if (audioHost != nullptr)
        audioHost->disarmCapture();
    if (captureThread != nullptr)
    {
        captureThread->stopThread (4000);
        captureThread.reset();
    }
    isRecording = false;
    recording = calib::Take();
}

//==============================================================================
// analysis

void CalibrationSession::startAnalysis()
{
    cancelExample();
    requestTake (-1);
    stopCapture();

    inputs = std::make_unique<calib::Inputs>();
    inputs->instrument = strings;
    inputs->before = before;
    inputs->deadZoneBefore = deadZoneBefore;
    inputs->professional = chosenMode == Mode::professional;
    inputs->measureSound = true;
    bool cameraSeen = false;
    for (const auto& c : camera)
        cameraSeen = cameraSeen || c.valid;
    inputs->cameraRan = cameraAtStart || cameraSeen;
    inputs->camera = std::move (camera);
    camera.clear();
    inputs->takes = std::move (recorded);
    recorded.clear();
    for (size_t i = 0; i < inputs->takes.size() && i < takes.size(); ++i)
    {
        auto& t = inputs->takes[i];
        t.id = takes[i];
        if (t.audio.empty())
            t.skipped = true;   // never finished: the analysis leaves it out
    }

    control.cancel.store (false);
    control.progress.store (0.0f);
    control.phase.store (0);
    analysisDone.store (false);
    const int threads = analysisThreads();
    analysisThread = std::thread ([this, threads]
    {
        auto r = std::make_unique<calib::Result> (calib::Analyzer::run (*inputs, control, threads));
        analysed = std::move (r);
        analysisDone.store (true, std::memory_order_release);
    });
    current = State::analysing;
}

float CalibrationSession::analysisProgress() const noexcept
{
    return demo ? 0.42f : control.progress.load();
}

int CalibrationSession::analysisPhase() const noexcept
{
    return control.phase.load();
}

void CalibrationSession::analysisEnded()
{
    if (analysisThread.joinable())
        analysisThread.join();
    finalResult = std::move (analysed);
    if (finalResult == nullptr)
        finalResult = std::make_unique<calib::Result>();
    current = State::result;

    if (finalResult->ok)
    {
        // The result page starts on "Nachher": the new values sound at once (never on disk).
        afterShown = true;
        showValues (true);
        if (chosenMode == Mode::professional)
            startExport();
    }
}

void CalibrationSession::poll()
{
    bool changed = false;
    switch (current)
    {
        case State::silence:
        case State::take:
        case State::stepDone:
            // 2.2: the example has ended: the take records now
            if (examplePending >= 0 && juce::Time::getMillisecondCounterHiRes() >= exampleUntil)
            {
                const int t = examplePending;
                examplePending = -1;
                if (audioHost != nullptr)
                    audioHost->stopOneShot();
                if (t == flow.current())
                    requestTake (t);
            }
            collectTakes();
            changed = true;   // the progress moves
            break;

        case State::analysing:
            if (analysisDone.load (std::memory_order_acquire))
                analysisEnded();
            changed = true;
            break;

        case State::result:
        case State::saved:
            if (exportStarted && exportDone.load (std::memory_order_acquire))
            {
                if (exportThread.joinable())
                {
                    exportThread.join();
                    changed = true;
                }
                if (decisionWanted != decisionWritten)
                    writeDecision (decisionWanted);
            }
            else if (exportStarted)
                changed = true;   // "Bericht wird geschrieben ..."
            break;

        case State::intro:
        case State::closed:
            break;
    }

    if (changed && onChange)
        onChange();
}

//==============================================================================
// the Profimodus folder

calib::ExportInfo CalibrationSession::exportInfo() const
{
    calib::ExportInfo e;
    e.createdAt = juce::Time::getCurrentTime().toISO8601 (true).toStdString();
    e.appVersion = JUCE_APPLICATION_VERSION_STRING;
    e.os = juce::SystemStats::getOperatingSystemName().toStdString();
   #if JUCE_ARM
    e.cpu = "arm64";
   #else
    e.cpu = "x86_64";
   #endif
    e.device = host.audioDescription().toStdString();   // the whole line: device, input, rate, buffer, output
    e.profile = host.profileName().toStdString();
    e.presetSlot = host.presetSlot();
    e.presetName = host.presetLabel().toStdString();
    e.presetHarmony = before.triad;
    e.bufferSize = lastMeters.blockSize;
    e.settingsBeforeJson = juce::JSON::toString (fields::toVar (before)).toStdString();
    if (finalResult != nullptr)
    {
        vm::Settings after = before;
        finalResult->detectionAfter.applyTo (after);
        finalResult->soundAfter.applyTo (after);
        e.settingsAfterJson = juce::JSON::toString (fields::toVar (after)).toStdString();
    }
    return e;
}

void CalibrationSession::startExport()
{
    if (exportStarted || inputs == nullptr || finalResult == nullptr)
        return;

    info = exportInfo();
    const std::string name = ("VioLogic Einmessen " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M")).toStdString();
    const std::string desktop = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getFullPathName().toStdString();
    const std::string fallback = diagnosisFallback().getFullPathName().toStdString();

    exportStarted = true;
    exportDone.store (false);
    exportProgress.store (0.0f);

    // A background job: the result page is up meanwhile and never waits for it (the Desktop
    // permission prompt may hold the first write, critique 3.1).
    exportThread = std::thread ([this, name, desktop, fallback]
    {
        std::string error;
        std::string path = calib::detail::uniqueFolder (desktop, name);
        bool ok = calib::writeDiagnosis (path, *inputs, *finalResult, info, error, &exportProgress);
        bool usedFallback = false;
        if (! ok)
        {
            calib::detail::removeFolder (path);
            usedFallback = true;
            std::string second;
            path = calib::detail::uniqueFolder (fallback, name);
            ok = calib::writeDiagnosis (path, *inputs, *finalResult, info, second, &exportProgress);
            if (! ok)
            {
                calib::detail::removeFolder (path);
                error += "; " + second;
            }
        }
        exportPath = ok ? path : std::string();
        exportError = ok ? std::string() : error;
        exportFallback = ok && usedFallback;
        exportDone.store (true, std::memory_order_release);
    });
}

void CalibrationSession::writeDecision (const std::string& decision)
{
    if (! exportDone.load (std::memory_order_acquire) || exportPath.empty() || decision == decisionWritten
        || inputs == nullptr || finalResult == nullptr)
        return;
    if (exportThread.joinable())
        exportThread.join();
    if (calib::writeReportJson (exportPath, *inputs, *finalResult, info, decision.c_str()))
        decisionWritten = decision;
}

juce::String CalibrationSession::reportFolder() const
{
    if (exportStarted && exportDone.load (std::memory_order_acquire))
        return juce::String::fromUTF8 (exportPath.c_str());
    return {};
}

void CalibrationSession::setKeepReport (bool on)
{
    keep = on;
    if (onChange)
        onChange();
}

bool CalibrationSession::keepReport() const noexcept
{
    return keep;
}

//==============================================================================
// result

const vm::calib::Result* CalibrationSession::result() const noexcept
{
    return finalResult.get();
}

void CalibrationSession::showValues (bool after)
{
    if (demo || finalResult == nullptr)
        return;
    const calib::Result& r = *finalResult;
    host.showDraft (after ? r.detectionAfter : r.detectionBefore, after ? r.soundAfter : r.soundBefore);
    draftShown = true;
}

void CalibrationSession::showSide (bool after)
{
    if (finalResult == nullptr || ! finalResult->ok)
        return;
    afterShown = after;
    showValues (after);
    if (onChange)
        onChange();
}

bool CalibrationSession::showingAfter() const noexcept
{
    return afterShown;
}

juce::String CalibrationSession::lastCalibrationJson (bool allPresets) const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("date", juce::Time::getCurrentTime().toISO8601 (true));
    o->setProperty ("version", JUCE_APPLICATION_VERSION_STRING);
    o->setProperty ("mode", chosenMode == Mode::professional ? "pro" : "normal");
    o->setProperty ("profile", host.profileName());
    o->setProperty ("presetSlot", host.presetSlot());
    o->setProperty ("allPresets", allPresets || appliedToAll);
    o->setProperty ("report", reportFolder());
    return juce::JSON::toString (juce::var (o), true);
}

bool CalibrationSession::save (bool allPresets)
{
    const calib::Result* r = finalResult.get();
    if (r == nullptr || ! r->ok)
        return false;

    if (demo)
    {
        saved = true;
        appliedToAll = appliedToAll || allPresets;
        afterShown = true;
        current = State::saved;
        if (onChange)
            onChange();
        return true;
    }

    if (saved)
    {
        // After saving, "Auf alle Presets anwenden" is a plain button: at once, undone by "Zuruecksetzen".
        if (! allPresets || appliedToAll)
            return false;
        PresetUndo more;
        const bool ok = host.applySoundToAllPresets (r->soundAfter, r->soundVoices, more);
        undo.entries.insert (undo.entries.end(), more.entries.begin(), more.entries.end());
        appliedToAll = ok;
        saveProblem = ok ? juce::String() : U ("Nicht alle Presets lie\xc3\x9f" "en sich schreiben.");
        if (ok)
            host.setLastCalibration (lastCalibrationJson (true));
        if (onChange)
            onChange();
        return ok;
    }

    // critique 2.7: the live state shows Nachher and becomes the saved one first, so every save
    // below writes the new values
    if (! draftShown || ! afterShown)
        showValues (true);
    afterShown = true;
    host.commitDraft();
    draftShown = false;

    bool ok = true;
    if (allPresets)
    {
        appliedToAll = host.applySoundToAllPresets (r->soundAfter, r->soundVoices, undo);
        ok = appliedToAll;
    }
    // 2.2: detection first, then the sound, as showDraft applies them: the last one sets the level
    // per string (both carry the measured curve; the Geigen-Preset keeps it)
    ok = host.saveDetection (r->detectionAfter) && ok;
    ok = host.saveSound (r->soundAfter) && ok;
    host.setLastCalibration (lastCalibrationJson (allPresets));

    saved = true;
    current = State::saved;
    saveProblem = ok ? juce::String()
                     : U ("Nicht alles lie\xc3\x9f sich speichern \xe2\x80\x93 die neuen Werte gelten, bis VioLogic beendet wird.");
    decisionWanted = "saved";
    writeDecision (decisionWanted);
    if (onChange)
        onChange();
    return ok;
}

bool CalibrationSession::revert()
{
    const calib::Result* r = finalResult.get();
    if (r == nullptr || ! r->ok)
        return false;

    if (! saved)
    {
        showSide (false);
        return true;
    }

    if (demo)
    {
        saved = appliedToAll = afterShown = false;
        current = State::result;
        if (onChange)
            onChange();
        return true;
    }

    // after saving: the values from before, written again; the presets back
    if (draftShown)
    {
        host.endDraft();   // a "Vorher" draft: the saved state first, so nothing below writes a draft
        draftShown = false;
    }
    bool ok = host.saveDetection (r->detectionBefore);
    ok = host.saveSound (r->soundBefore) && ok;
    if (! undo.empty())
    {
        ok = host.undoPresets (undo) && ok;
        undo = PresetUndo();
    }
    host.setLastCalibration (lastCalibrationBefore);

    saved = appliedToAll = afterShown = false;
    current = State::result;
    saveProblem = ok ? juce::String() : U ("Nicht alles lie\xc3\x9f sich zur\xc3\xbc" "cksetzen.");
    decisionWanted = "reverted";
    writeDecision (decisionWanted);
    if (onChange)
        onChange();
    return ok;
}

bool CalibrationSession::isSaved() const noexcept
{
    return saved;
}

//==============================================================================
// closing

void CalibrationSession::abort()
{
    if (finished)
        return;
    if (saved)
    {
        close();
        return;
    }
    shutdown (true);
    current = State::closed;
    closeLater();
}

void CalibrationSession::close()
{
    if (finished)
        return;
    if (! saved)
    {
        abort();
        return;
    }
    shutdown (false);   // "Fertig"
    current = State::closed;
    closeLater();
}

void CalibrationSession::shutdown (bool discard)
{
    finished = true;
    ticker.stopTimer();
    ticker.tick = nullptr;
    cancelExample();
    stopCapture();
    if (analysisThread.joinable())
    {
        control.cancel.store (true);
        analysisThread.join();
    }
    if (exportThread.joinable())
        exportThread.join();   // may wait for the Desktop permission prompt; the folder must be complete

    if (draftShown && ! demo)
    {
        host.endDraft();
        draftShown = false;
    }
    if (calibrating)
    {
        host.setCalibrating (false);
        calibrating = false;
    }

    // the Profimodus folder: "Abbrechen" moves it to the Trash unless it is to be kept (critique 2.13)
    if (exportStarted && exportDone.load() && ! exportPath.empty() && ! demo)
    {
        if (discard && ! keep)
        {
            const juce::File folder (juce::String::fromUTF8 (exportPath.c_str()));
            if (! folder.moveToTrash())
                folder.deleteRecursively();
        }
        else
            writeDecision (discard ? (decisionWanted == "reverted" ? std::string ("reverted") : std::string ("cancelled"))
                                   : decisionWanted);
    }

    inputs.reset();
    analysed.reset();
    recorded.clear();
    camera.clear();
}

void CalibrationSession::closeLater()
{
    // after the click that closed it has returned: the owner may delete the window and the session
    std::weak_ptr<int> token = alive;
    juce::MessageManager::callAsync ([this, token]
    {
        if (token.expired() || onClose == nullptr)
            return;
        const auto callback = onClose;   // the owner may delete this session inside it
        callback();
    });
}

//==============================================================================
// from the main window

void CalibrationSession::liveMeters (const AudioHost::Meters& m)
{
    if (demo)
        return;
    const bool couldStart = startProblem().isEmpty();
    lastMeters = m;
    liveRate.store (m.running ? m.sampleRate : 0.0);
    if (current == State::intro && couldStart != startProblem().isEmpty() && onChange)
        onChange();   // "Start" follows the device
}

void CalibrationSession::cameraSample (double timeSec, bool valid, float dx, float dy, bool flick)
{
    if (valid)
        lastCameraSeen = juce::Time::getMillisecondCounterHiRes();
    if (demo || ! (current == State::take || current == State::silence))
        return;
    const int t = flow.current();
    if (t < 0)
        return;

    calib::CameraSample c;
    c.timeSec = timeSec;
    c.take = t;
    c.valid = valid;
    c.dx = dx;
    c.dy = dy;
    c.flick = flick;
    camera.push_back (c);
}

//==============================================================================
// layout checks

void CalibrationSession::showDemo (Demo d)
{
    if (started)
        return;

    demo = true;
    before = host.savedEngine();
    deadZoneBefore = host.savedDeadZone();
    cameraAtStart = host.cameraDelivering();

    switch (d)
    {
        case Demo::intro:
            current = State::intro;
            break;

        case Demo::step:
        {
            // step 2, the lowest string done, the next one records
            takes = calib::protocol (strings);
            flow.reset (takes);
            flow.start();
            flow.finishCurrent();
            flow.next();
            while (flow.current() >= 0)
                flow.finishCurrent();
            flow.next();
            flow.finishCurrent();
            current = State::take;

            const auto& id = takes[(size_t) flow.current()];
            const int open = strings.open[id.string];
            demoProgress = calib::Progress();
            demoProgress.needed = calib::goalFor (id, strings).notes;
            demoProgress.notes = 3;
            demoProgress.fraction = (float) demoProgress.notes / (float) std::max (demoProgress.needed, 1);
            demoProgress.seconds = 7.4f;
            demoProgress.levelDb0 = -26.0f;
            demoProgress.heardPitch = (float) open - 0.04f;
            {
                const std::lock_guard<std::mutex> g (lock);
                noiseFloor = -78.0f;
            }
            lastMeters = AudioHost::Meters();
            lastMeters.running = lastMeters.hasInput = true;
            lastMeters.sampleRate = 48000.0;
            lastMeters.blockSize = 128;
            lastMeters.levelDb = demoProgress.levelDb0 + before.inputGainDb;
            cameraAtStart = true;
            lastCameraSeen = juce::Time::getMillisecondCounterHiRes();
            break;
        }

        case Demo::result:
            cannedResult();
            current = State::result;
            afterShown = true;
            if (chosenMode == Mode::professional)
            {
                exportStarted = true;
                exportPath = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                                 .getChildFile ("VioLogic Einmessen 2026-11-28 20-31").getFullPathName().toStdString();
                exportDone.store (true);
            }
            break;
    }

    if (onChange)
        onChange();
}

void CalibrationSession::cannedResult()
{
    // A result as the analysis writes it, for the layout check of the result page.
    calib::Result r;
    r.ok = true;
    r.noiseFloorDb0 = -78.0f;
    r.detectionBefore = calib::DetectionValues::of (before, deadZoneBefore);
    calib::DetectionValues a = r.detectionBefore;
    a.inputGainDb = before.inputGainDb + 6.5f;
    a.gateDb = -52.0f;
    a.gateOffDb = -58.0f;
    a.octaveAttackGuard = true;
    a.octaveAttackMs = 60.0f;
    a.octaveSustainGuard = true;
    a.octaveSustainMs = 15.0f;
    a.jumpGuard = true;
    a.bridgeMs = 45.0f;
    a.lowestNote = strings.lowest();
    a.deadZone = 0.09f;
    r.detectionAfter = a.clamped();
    r.deadZoneMeasured = true;

    r.soundBefore = calib::SoundValues::of (before);
    r.soundAfter = r.soundBefore;
    r.soundAfter.harmonyGainDb = -3.5f;
    r.soundMeasured = true;
    r.soundVoices = 2;

    const auto add = [&r] (const std::string& key, const char* unit, double was, double now, double wanted,
                           calib::Limit limit, bool measured, const char* reason)
    {
        calib::Change c;
        c.key = key;
        c.label = calib::detail::changeLabel (key);
        c.unit = unit;
        c.before = was;
        c.after = now;
        c.wanted = wanted;
        c.limit = limit;
        c.measured = measured;
        c.changed = std::abs (now - was) > 1.0e-4;
        c.reason = reason;
        r.changes.push_back (c);
    };
    const auto& b = r.detectionBefore;
    const auto& n = r.detectionAfter;
    add ("gainDb", "dB", b.inputGainDb, n.inputGainDb, n.inputGainDb, calib::Limit::none, true,
         "Forte auf der lautesten Saite \xe2\x88\x92" "18,5 dB \xe2\x86\x92 Ziel \xe2\x88\x92" "12 dB");
    add ("gateDb", "dB", b.gateDb, n.gateDb, n.gateDb, calib::Limit::none, true, "Rauschen \xe2\x88\x92" "64,0 dB, leises Spiel \xe2\x88\x92" "40,5 dB");
    add ("gateOffDb", "dB", b.gateOffDb, n.gateOffDb, n.gateOffDb, calib::Limit::none, true, "Nachh\xc3\xa4ngen 90 %: 64 ms");
    add ("lowestNote", "", b.lowestNote, n.lowestNote, n.lowestNote, calib::Limit::none, true, "tiefste gespielte Saite");
    add ("octaveAttackGuard", "", 1, 1, 1, calib::Limit::none, true, "");
    add ("octaveAttackMs", "ms", b.octaveAttackMs, n.octaveAttackMs, n.octaveAttackMs, calib::Limit::none, true,
         "Oktavquietschen bis 48 ms nach dem Anstrich");
    add ("octaveSustainGuard", "", 1, 1, 1, calib::Limit::none, true, "");
    add ("octaveSustainMs", "ms", b.octaveSustainMs, n.octaveSustainMs, n.octaveSustainMs, calib::Limit::none, true,
         "2 Oktavspr\xc3\xbcnge im Lauf (Schritt 6)");
    add ("jumpGuard", "", b.jumpGuard ? 1 : 0, n.jumpGuard ? 1 : 0, 1, calib::Limit::none, true, "kurze Fehlt\xc3\xb6ne nach dem Tonanfang");
    add ("jumpIntervalSemis", "", b.jumpIntervalSemis, n.jumpIntervalSemis, n.jumpIntervalSemis, calib::Limit::none, true, "");
    add ("jumpWindowMs", "ms", b.jumpWindowMs, n.jumpWindowMs, n.jumpWindowMs, calib::Limit::none, true, "");
    add ("jumpLockMs", "ms", b.jumpLockMs, n.jumpLockMs, n.jumpLockMs, calib::Limit::none, true, "");
    add ("bridgeMs", "ms", b.bridgeMs, n.bridgeMs, n.bridgeMs, calib::Limit::none, true, "Kratzl\xc3\xbc" "cken bis 38 ms");
    add ("padDeadZone", "%", b.deadZone * 100.0, n.deadZone * 100.0, n.deadZone * 100.0, calib::Limit::none, true,
         "Bewegung beim Spielen bis 7,4 % (95 %)");

    static const int anchors[] = { 55, 62, 69, 76, 84 };
    for (int anchor : anchors)
    {
        const float x = (float) anchor;
        const double k0 = (double) vm::curve::value (r.soundBefore.formant, x) * 100.0;
        const double c0 = (double) vm::curve::value (r.soundBefore.hiCut, x, true);
        const double k1 = anchor == 55 ? k0 + 7.0 : (anchor == 62 ? k0 + 4.0 : k0);
        const double c1 = anchor == 84 ? 2000.0 : (anchor == 55 ? c0 * 0.8 : c0);
        const bool atLimit = anchor == 84;
        const std::string a2 = std::to_string (anchor);
        add ("formantCurve@" + a2, "%", k0, k1, k1, calib::Limit::none, true,
             anchor == 55 ? "schrill 4,1 / d\xc3\xbcnn 0,8 / matschig 0,2 dB" : "passt");
        add ("hiCutCurve@" + a2, "Hz", c0, c1, atLimit ? 1600.0 : c1, atLimit ? calib::Limit::low : calib::Limit::none, true,
             atLimit ? "die Stimmen bleiben im oberen Register etwas schrill" : (anchor == 55 ? "schrill 4,1 dB" : "passt"));
    }
    add ("harmonyGainDb", "dB", r.soundBefore.harmonyGainDb, r.soundAfter.harmonyGainDb, r.soundAfter.harmonyGainDb,
         calib::Limit::none, true, "Stimmen 3 dB unter der Geige");

    r.before.notes = r.after.notes = 212;
    r.before.octaveErrors = 9;      r.after.octaveErrors = 1;
    r.before.dropouts = 6;          r.after.dropouts = 0;
    r.before.wrongNotes = 4;        r.after.wrongNotes = 1;
    r.before.missed = 3;            r.after.missed = 1;
    r.before.spurious = 5;          r.after.spurious = 0;
    r.before.missedRetriggers = 2;  r.after.missedRetriggers = 2;
    r.before.latencyMedianMs = 21.0f; r.after.latencyMedianMs = 19.0f;
    r.before.hangP90Ms = 140.0f;      r.after.hangP90Ms = 64.0f;

    const auto finding = [&r] (const char* id, const char* area, calib::Verdict v, int severity, const char* text, const char* dev)
    {
        calib::Finding f;
        f.id = id;
        f.area = area;
        f.verdict = v;
        f.severity = severity;
        f.text = text;
        f.dev = dev;
        f.evidenceJson = "{}";
        r.findings.push_back (f);
    };
    finding ("octave-attack-remaining", "detection", calib::Verdict::program, 3,
             "Oktavfehler am Tonanfang trotz Anstreich-Schutz 60 ms (C-Saite, 3 von 8 Strichen).",
             "NoteTracker doubt-based attack guard does not catch these onsets.");
    finding ("hicut-limit", "sound", calib::Verdict::parameter, 2,
             "Die Stimmen bleiben im oberen Register (E 3. Lage) auch beim tiefsten High-Cut etwas schrill.",
             "zone 84: cut-off at its lower limit 2000 Hz, shrill index still +2.6 dB");
    finding ("balance", "setup", calib::Verdict::setup, 2,
             "Die G-Saite klingt 7 dB leiser als die E-Saite \xe2\x80\x93 Tonabnehmer pr\xc3\xbc" "fen.",
             "loud level per string spreads 7.1 dB");
    finding ("retrigger", "detection", calib::Verdict::ok, 1,
             "2 Bogenwechsel auf demselben Ton ohne neuen Anschlag (Schritt 6).",
             "missed re-bows: level dips 4-6 dB stay above Out");

    finalResult = std::make_unique<calib::Result> (std::move (r));
}
