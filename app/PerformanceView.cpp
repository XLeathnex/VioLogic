#include "Language.h"
#include "PerformanceView.h"

#include "Brand.h"
#include "Theme.h"

#include <cmath>

#include <sys/resource.h>

#if JUCE_MAC
 #include <mach/mach.h>
 #include <mach/mach_host.h>
#endif

using namespace brand;

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    constexpr int kMargin = 24, kTitleHeight = 26, kGap = 20;
    constexpr int kSwitchHeight = 60, kSwitchGap = 10;
    constexpr int kRowHeight = 21, kFigureRows = 8;   // 2.2: 8 (Kamera, Oberfläche)
    constexpr int kFootnoteHeight = 18;
    constexpr int kSwitchBlock = kTitleHeight + 2 * kSwitchHeight + kSwitchGap;
    constexpr int kFigureBlock = kTitleHeight + kFigureRows * kRowHeight + kFootnoteHeight;

    /** 3.4 -> "3,4 %", 42.0 -> "42 %"; below 0: unknown. */
    juce::String percent (float value)
    {
        if (value < 0.0f)
            return text ("\xe2\x80\x93");
        const auto digits = value < 9.95f ? juce::String (value, 1) : juce::String (juce::roundToInt (value));
        return digits.replaceCharacter ('.', ',') + " %";
    }

    juce::String milliseconds (float ms, bool about)
    {
        if (ms < 0.0f)
            return text ("\xe2\x80\x93");
        const auto digits = ms < 9.95f ? juce::String (ms, 1).replaceCharacter ('.', ',') : juce::String (juce::roundToInt (ms));
        return (about ? text ("\xe2\x89\x88 ") : juce::String()) + digits + " ms";
    }

    /** 2.2: "12-26 ms" where the voices differ (ensemble decoupling), else as milliseconds(). */
    juce::String millisecondsRange (float low, float high)
    {
        if (low < 0.0f || high - low < 0.5f)
            return milliseconds (low, true);
        const auto digits = [] (float ms) { return ms < 9.95f ? juce::String (ms, 1).replaceCharacter ('.', ',') : juce::String (juce::roundToInt (ms)); };
        return digits (low) + text ("\xe2\x80\x93") + digits (high) + " ms";
    }

    /** The largest size from `largest` down to `smallest` at which `s` fits `width`, else 0. */
    float fittedSize (const juce::String& s, float width, float largest, float smallest, bool bold)
    {
        for (float size = largest; size >= smallest; size -= 2.0f)
            if (juce::GlyphArrangement::getStringWidth (font (size, bold), s) <= width)
                return size;
        return 0.0f;
    }

    void paintTitle (juce::Graphics& g, const juce::String& title, juce::Rectangle<int> area)
    {
        g.setFont (font (13.0f, true));
        g.setColour (colour::text);
        g.drawText (title, area.withHeight (kTitleHeight - 8), juce::Justification::centredLeft, true);
    }

    /** One line of figures: the name at the left, the value at the right, and under the value
        column optionally a thin bar (0..100 %). */
    void paintRow (juce::Graphics& g, juce::Rectangle<int> row, const juce::String& name, const juce::String& value,
                   bool indented, float barPercent = -1.0f, bool warn = false)
    {
        g.setFont (font (13.0f));
        g.setColour (indented ? colour::secondary : colour::text.withAlpha (0.9f));
        g.drawText (name, row.withTrimmedLeft (indented ? 14 : 0), juce::Justification::centredLeft, true);

        auto valueArea = row.removeFromRight (84);
        g.setColour (warn ? colour::crimson : colour::silver);
        g.drawText (value, valueArea, juce::Justification::centredRight, false);

        if (barPercent >= 0.0f)
        {
            const auto track = row.removeFromRight (130).reduced (8, 0).withSizeKeepingCentre (114, 4).toFloat();
            g.setColour (colour::control);
            g.fillRoundedRectangle (track, 2.0f);
            const float filled = track.getWidth() * juce::jlimit (0.0f, 1.0f, barPercent / 100.0f);
            g.setColour (warn ? colour::crimson : colour::silver.withAlpha (0.8f));
            g.fillRoundedRectangle (track.withWidth (juce::jmax (filled, 2.0f)), 2.0f);
        }
    }
}

//==============================================================================
/** A big switch: emerald plate while on, crimson while off (as the main window's module
    switches), the name large and the state under it; a command on a neutral plate. */
class PerformanceView::BigSwitch final : public juce::Button
{
public:
    explicit BigSwitch (const Switch& s) : juce::Button (s.name), info (s)
    {
        setTooltip (s.tooltip);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        onClick = [this] { if (info.click && ! hold.press) info.click(); };
    }

    void refresh()
    {
        setToggleState (info.isOn != nullptr && info.isOn(), juce::dontSendNotification);
        setEnabled (info.isEnabled == nullptr || info.isEnabled());
        if (hold.stateText)   // 2.3: the text may change without the state
            repaint();
    }

    // 2.3: press and release for a switch with a hold (the click is not used then)
    Hold hold;

    void mouseDown (const juce::MouseEvent& e) override
    {
        juce::Button::mouseDown (e);
        if (hold.press && isEnabled())
            hold.press();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::Button::mouseUp (e);
        if (hold.release)
            hold.release();
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool command = info.isOn == nullptr;
        const bool on = getToggleState();

        auto fill = command ? colour::control : (on ? colour::emeraldDim : colour::crimsonDim);
        if (! isEnabled())
            fill = fill.withMultipliedAlpha (0.5f);
        else if (down)
            fill = fill.darker (0.15f);
        else if (highlighted)
            fill = fill.brighter (0.08f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, kControlRadius);

        const float alpha = isEnabled() ? 1.0f : 0.5f;
        const auto name = getName();
        const float size = juce::jmax (13.0f, fittedSize (name, r.getWidth() - 20.0f, 18.0f, 13.0f, true));
        g.setColour (colour::text.withMultipliedAlpha (alpha));
        g.setFont (font (size, true));
        if (command)
        {
            g.drawText (name, r.reduced (10.0f, 0.0f), juce::Justification::centred, true);
            return;
        }
        g.drawText (name, r.reduced (10.0f, 0.0f).withTrimmedBottom (r.getHeight() * 0.44f), juce::Justification::centredBottom, true);
        g.setFont (font (13.0f));
        g.setColour (colour::text.withMultipliedAlpha (0.75f * alpha));
        g.drawText (hold.stateText ? hold.stateText() : lang::tr (on ? "an" : "aus"), r.reduced (10.0f, 0.0f).withTrimmedTop (r.getHeight() * 0.6f).withTrimmedBottom (4.0f),
                    juce::Justification::centredTop, false);
    }

private:
    Switch info;
};

//==============================================================================
/** The process's CPU time (getrusage) and the whole machine's busy time (host_statistics on a
    Mac, /proc/stat on Linux), both as differences between two calls. */
struct PerformanceView::SystemLoad
{
    double lastProcess = -1.0, lastWall = 0.0;
    double lastBusy = -1.0, lastTotal = 0.0;
    const int cores = juce::jmax (1, juce::SystemStats::getNumCpus());

    static double processSeconds()
    {
        rusage usage {};
        if (getrusage (RUSAGE_SELF, &usage) != 0)
            return -1.0;
        return (double) usage.ru_utime.tv_sec + (double) usage.ru_utime.tv_usec * 1.0e-6
             + (double) usage.ru_stime.tv_sec + (double) usage.ru_stime.tv_usec * 1.0e-6;
    }

    /** Busy and total time of all cores together, in the system's ticks; false if unknown. */
    static bool machineTicks (double& busy, double& total)
    {
       #if JUCE_MAC
        static const mach_port_t host = mach_host_self();
        host_cpu_load_info_data_t info {};
        mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
        if (host_statistics (host, HOST_CPU_LOAD_INFO, (host_info_t) &info, &count) != KERN_SUCCESS)
            return false;
        busy = (double) info.cpu_ticks[CPU_STATE_USER] + (double) info.cpu_ticks[CPU_STATE_SYSTEM] + (double) info.cpu_ticks[CPU_STATE_NICE];
        total = busy + (double) info.cpu_ticks[CPU_STATE_IDLE];
        return true;
       #elif JUCE_LINUX
        const auto line = juce::File ("/proc/stat").loadFileAsString().upToFirstOccurrenceOf ("\n", false, false);
        auto fields = juce::StringArray::fromTokens (line, " ", {});
        fields.removeEmptyStrings();
        if (fields.size() < 5 || fields[0] != "cpu")
            return false;
        // user nice system idle iowait irq softirq steal
        double v[8] = {};
        for (int i = 0; i < 8 && i + 1 < fields.size(); ++i)
            v[i] = fields[i + 1].getDoubleValue();
        busy = v[0] + v[1] + v[2] + v[5] + v[6] + v[7];
        total = busy + v[3] + v[4];
        return true;
       #else
        juce::ignoreUnused (busy, total);
        return false;
       #endif
    }

    /** Percent of one core: this process, and all other processes together. Unknown: -1. */
    void sample (float& own, float& others)
    {
        const double wall = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double process = processSeconds();
        double busy = 0.0, total = 0.0;
        const bool machine = machineTicks (busy, total);

        if (lastProcess >= 0.0 && process >= 0.0 && wall - lastWall > 0.05)
        {
            const float now = (float) ((process - lastProcess) / (wall - lastWall) * 100.0);
            own = own < 0.0f ? now : own + (now - own) * 0.35f;   // calm, but follows within a second
        }
        if (machine && lastBusy >= 0.0 && total - lastTotal > 0.0 && own >= 0.0f)
        {
            const float all = (float) ((busy - lastBusy) / (total - lastTotal) * 100.0 * cores);
            const float now = juce::jmax (0.0f, all - own);
            others = others < 0.0f ? now : others + (now - others) * 0.35f;
        }

        lastWall = wall;
        lastProcess = process;
        if (machine)
        {
            lastBusy = busy;
            lastTotal = total;
        }
    }
};

//==============================================================================
PerformanceView::DspLatency PerformanceView::dspLatency (const vm::Settings& s, float note, double sampleRate)
{
    // As Engine::prepare / configure and NoteTracker do it: the analysis runs at 44.1/48 kHz in hops
    // of about 1.3 ms; a pitch needs its lag plus the comparison window (Ansprache), then a few hops
    // of confirmation. The harmonizer reads half a period plus a small margin behind the input.
    const double fsIn = sampleRate > 1000.0 ? sampleRate : 48000.0;
    const double fs = fsIn / (double) juce::jmax (1, (int) std::lround (fsIn / 48000.0));
    const double hopSec = (double) juce::jmax (16, (int) std::lround (fs / 750.0)) / fs;
    const double hz = (double) s.a4Hz * std::pow (2.0, ((double) juce::jlimit (28.0f, 108.0f, note) - 69.0) / 12.0);
    const double lag = 1.0 / hz;

    double periods = 1.0, minWindow = 0.003, onsetPeriods = 1.0;
    int confirm = 3;
    switch (s.response)
    {
        case vm::Response::Fast:   periods = 0.80; minWindow = 0.0025; onsetPeriods = 0.0; confirm = 2; break;
        case vm::Response::Normal: break;
        case vm::Response::Safe:   periods = 1.25; minWindow = 0.004;  onsetPeriods = 2.0; confirm = 5; break;
        // 2.3: "Ganz sicher" (NoteTracker C1): Safe's window, 8 clear hops and 3 periods
        case vm::Response::Certain: periods = 1.25; minWindow = 0.004; onsetPeriods = 3.0; confirm = 8; break;
    }
    const double window = juce::jmax (minWindow, periods * lag);
    const int hops = juce::jmax (confirm, (int) std::ceil (onsetPeriods * lag / hopSec));

    DspLatency d;
    d.detectionMs = (float) ((lag + window + ((double) hops + 0.5) * hopSec) * 1000.0);
    d.harmonizerMs = (float) ((5.0 + 0.5 * fsIn * lag) / fsIn * 1000.0);
    // 2.2: the ensemble decoupling delays every voice by 8..22 ms more at 1 (Harmonizer, kEnsembleDelayMs)
    const float ensemble = juce::jlimit (0.0f, 1.0f, s.ensemble);
    d.harmonizerMaxMs = d.harmonizerMs + ensemble * 22.0f;
    d.harmonizerMs += ensemble * 8.0f;
    return d;
}

//==============================================================================
PerformanceView::PerformanceView() : system (std::make_unique<SystemLoad>())
{
    setOpaque (true);
    closeButton.setButtonText ("Zur Hauptansicht");
    closeButton.setTooltip (text ("Schlie\xc3\x9f" "t die Performance-Ansicht (auch mit ESC, der Taste P oder dem Knopf oben rechts neben dem Vollbild-Knopf)."));
    closeButton.setWantsKeyboardFocus (false);
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    addAndMakeVisible (tuneMeter);   // 2.4
}

PerformanceView::~PerformanceView() = default;

void PerformanceView::setSwitches (std::vector<Switch> list)
{
    switches.clear();
    for (const auto& s : list)
    {
        switches.push_back (std::make_unique<BigSwitch> (s));
        addAndMakeVisible (*switches.back());
    }
    refreshSwitches();
    resized();
}

void PerformanceView::setHold (const juce::String& name, Hold hold)
{
    for (auto& s : switches)
        if (s->getName() == name)
            s->hold = hold;
}

void PerformanceView::refreshSwitches()
{
    for (auto& s : switches)
        s->refresh();
}

void PerformanceView::update (const LiveFrame& f, const vm::Settings& e, const ExternalChord& chord)
{
    frame = f;
    engine = e;
    external = chord;

    const bool live = f.active || f.heard;
    if (live)
    {
        const float pitch = f.heard ? f.pitch : f.outputPitch;
        shownCents += ((pitch - std::round (pitch)) * 100.0f - shownCents) * 0.45f;
    }
    refreshSwitches();
    tuneMeter.show (f.enabled ? f.tune : 0, e.a4Hz, f.enabled);   // 2.4
    if (isVisible())
    {
        const auto a = areas();
        repaint (a.note.getUnion (a.played).getUnion (a.external));
    }
}

void PerformanceView::setIntonation (bool shown, vm::Intonation::Reference reference)
{
    tuneMeter.setReference (reference);
    tuneMeter.setShown (shown);   // (its own click menu may have switched it already)
    if (tuneMeter.getBounds() != areas().tune)
    {
        resized();
        repaint();
    }
}

void PerformanceView::measure (const AudioHost::Load& load, const Driver& d, bool cameraOn, double cameraSec)
{
    driver = d;
    camera = cameraOn;
    system->sample (ownCpu, othersCpu);

    const double wall = juce::Time::getMillisecondCounterHiRes() * 0.001;
    // 2.2: the camera's queue, in percent of one core over the time since the last look
    if (hasLoad && wall > lastLoadWall && cameraSec >= lastCameraSec)
    {
        const float now = (float) ((cameraSec - lastCameraSec) / (wall - lastLoadWall) * 100.0);
        cameraCpu = cameraCpu < 0.0f ? now : cameraCpu + (now - cameraCpu) * 0.35f;
    }
    lastCameraSec = cameraSec;
    const double audio = load.audioSec - lastLoad.audioSec;
    if (hasLoad && d.running && audio > 0.0 && load.callbackSec >= lastLoad.callbackSec)
    {
        // percent of the audio's own time = percent of one core on the audio thread
        const auto share = [audio] (double seconds) { return (float) juce::jmax (0.0, seconds / audio * 100.0); };
        const float harmonizer = share (load.harmonizerSec - lastLoad.harmonizerSec);
        const float tracking = juce::jmax (0.0f, share (load.engineSec - lastLoad.engineSec) - harmonizer);
        const float callback = share (load.callbackSec - lastLoad.callbackSec);
        const auto calm = [] (float& shown, float now) { shown = shown < 0.0f ? now : shown + (now - shown) * 0.35f; };
        calm (trackingCpu, tracking);
        calm (harmonizerCpu, harmonizer);
        if (ownCpu >= 0.0f)
            calm (restCpu, juce::jmax (0.0f, ownCpu - callback - juce::jmax (0.0f, cameraCpu)));   // 2.2: without the camera
        peakLoad = load.peak * 100.0f;
    }
    else if (! d.running)
    {
        trackingCpu = harmonizerCpu = restCpu = peakLoad = -1.0f;
    }
    dropouts = load.dropouts;
    lastLoad = load;
    lastLoadWall = wall;
    hasLoad = true;

    if (isVisible())
    {
        const auto a = areas();
        repaint (a.cpu.getUnion (a.latency));
    }
}

//==============================================================================
PerformanceView::Areas PerformanceView::areas() const
{
    Areas a;
    auto r = getLocalBounds().reduced (kMargin, 16);
    auto bottom = r.removeFromBottom (kFigureBlock);
    r.removeFromBottom (kGap);
    a.switches = r.removeFromBottom (kSwitchBlock);
    r.removeFromBottom (kGap);

    // the three live displays: the note a little narrower than the two chords
    const int w = r.getWidth();
    a.note = r.removeFromLeft (juce::roundToInt ((float) w * 0.30f));
    a.external = r.removeFromRight (juce::roundToInt ((float) w * 0.30f));
    a.played = r.reduced (kGap, 0);
    a.note.removeFromRight (kGap);
    a.external.removeFromLeft (kGap);
    {
        // 2.4: the intonation display in the lower part of the note's area (off: over the detail line)
        auto body = a.note.withTrimmedTop (kTitleHeight);
        a.tune = tuneMeter.isShown() ? body.removeFromBottom (juce::jlimit (IntonationMeter::kMinHeight, 110, body.getHeight() * 45 / 100))
                                     : body.removeFromBottom (24);
    }

    a.cpu = bottom.removeFromLeft (bottom.getWidth() / 2 - kGap);
    bottom.removeFromLeft (2 * kGap);
    a.latency = bottom;
    return a;
}

void PerformanceView::resized()
{
    const auto a = areas();
    closeButton.setBounds (a.external.getRight() - 150, a.external.getY() - 3, 150, 24);
    tuneMeter.setBounds (a.tune);   // 2.4

    auto grid = a.switches.withTrimmedTop (kTitleHeight);
    const int columns = kSwitchColumns;
    const int width = (grid.getWidth() - (columns - 1) * kSwitchGap) / columns;
    for (size_t i = 0; i < switches.size(); ++i)
    {
        // the last one (the command) at the far right of the second row, a gap before it
        const bool last = i + 1 == switches.size() && switches.size() < (size_t) (2 * columns);
        const int index = last ? 2 * columns - 1 : (int) i;
        const int column = index % columns, row = index / columns;
        switches[i]->setBounds (grid.getX() + column * (width + kSwitchGap), grid.getY() + row * (kSwitchHeight + kSwitchGap),
                                column == columns - 1 ? grid.getRight() - (grid.getX() + column * (width + kSwitchGap)) : width,
                                kSwitchHeight);
    }
}

void PerformanceView::paint (juce::Graphics& g)
{
    g.fillAll (colour::display);
    const auto a = areas();

    paintNote (g, a.note);
    paintPlayed (g, a.played);
    paintExternal (g, a.external);

    // hairlines between the three live displays and above the switches and the figures
    g.setColour (colour::hairline);
    g.fillRect (a.note.getRight() + kGap, a.note.getY(), 1, a.note.getHeight());
    g.fillRect (a.external.getX() - kGap - 1, a.note.getY(), 1, a.note.getHeight());
    g.fillRect (a.switches.getX(), a.switches.getY() - kGap / 2, a.switches.getWidth(), 1);
    g.fillRect (a.cpu.getX(), a.cpu.getY() - kGap / 2, a.switches.getWidth(), 1);

    paintTitle (g, "Schalter", a.switches);
    paintCpu (g, a.cpu);
    paintLatency (g, a.latency);
}

void PerformanceView::paintNote (juce::Graphics& g, juce::Rectangle<int> area)
{
    paintTitle (g, frame.note2 >= 0 ? text ("T\xc3\xb6ne") : text ("Ton"), area);
    auto r = area.withTrimmedTop (kTitleHeight).toFloat();
    const auto& f = frame;
    int shown = f.active ? f.note : (f.heard ? juce::roundToInt (f.pitch) : -1);
    // 2.4: with the intonation display, the target its cents refer to, and the display under it
    const bool tuneShown = tuneMeter.isShown();
    if (const auto tune = vm::Intonation::unpack (f.tune); tuneShown && f.enabled && tune.active)
        shown = tune.note;
    if (tuneShown)
        r.removeFromBottom ((float) tuneMeter.getHeight() + 8.0f);

    // the note(s): 2.3: orange while MIDI goes out, emerald while only the audio harmonizer plays,
    // grey while only heard; the second one (double-string) beside it
    const auto detail = tuneShown ? juce::Rectangle<float>() : r.removeFromBottom (24.0f);
    juce::String big;
    juce::Colour colourNow = colour::tertiary;
    if (! f.enabled)
        big = "Aus";
    else if (shown < 0)
        big = text ("\xe2\x80\x93");
    else
    {
        big = noteName (shown);
        if (f.active && f.note2 >= 0)
            big << " " << noteName (f.note2);
        colourNow = playedNoteColour (f);   // 2.3
    }
    const float size = juce::jmax (24.0f, fittedSize (big, r.getWidth(), juce::jmin (120.0f, r.getHeight() * 0.8f), 24.0f, false));
    g.setColour (colourNow);
    g.setFont (font (size).withExtraKerningFactor (-0.02f));
    g.drawText (big, r, juce::Justification::centredLeft, false);

    g.setFont (font (16.0f));
    if (tuneShown)
        return;   // 2.4: the intonation display shows the cents and the frequency
    if (f.enabled && (f.active || f.heard))
    {
        const int c = juce::roundToInt (juce::jlimit (-50.0f, 50.0f, shownCents));
        const float pitch = f.heard ? f.pitch : f.outputPitch;
        const float hz = engine.a4Hz * std::pow (2.0f, (pitch - 69.0f) / 12.0f);
        g.setColour (colour::silver);
        g.drawText ((c > 0 ? juce::String ("+") : (c < 0 ? text ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (c)) + " ct   "
                        + juce::String (hz, 1).replaceCharacter ('.', ',') + " Hz" + (f.active ? juce::String() : text ("   nicht gesendet")),
                    detail, juce::Justification::centredLeft, true);
    }
    else
    {
        g.setColour (colour::tertiary);
        g.drawText (f.enabled ? text ("Kein Ton") : text ("Erkennung aus: es wird nichts gesendet"), detail, juce::Justification::centredLeft, true);
    }
}

void PerformanceView::paintPlayed (juce::Graphics& g, juce::Rectangle<int> area)
{
    paintTitle (g, "Gespielter Akkord", area);
    auto r = area.withTrimmedTop (kTitleHeight).toFloat();
    const auto notes = soundingNotes (frame);
    const auto name = chordName (notes, frame.keyTonic);
    const bool harmony = frame.enabled && (frame.triadCount > 0 || frame.audioVoiceCount > 0);

    const auto detail = r.removeFromBottom (30.0f);
    const auto big = name.isNotEmpty() ? name : (notes.size() == 1 ? noteName (notes.front()) : text ("\xe2\x80\x93"));
    const float size = juce::jmax (24.0f, fittedSize (big, r.getWidth(), juce::jmin (name.isNotEmpty() || notes.size() == 1 ? 104.0f : 48.0f,
                                                                              r.getHeight() * 0.75f), 24.0f, true));
    g.setColour (name.isNotEmpty() ? colour::text : colour::tertiary);
    g.setFont (font (size, true));
    g.drawText (big, r, juce::Justification::centredLeft, false);

    // the single notes, lowest first; what plays them
    juce::String line = noteList (notes);
    if (! harmony)
        line = notes.empty() ? text ("Keine Harmonie") : line + text ("   (Harmonie aus)");
    const float lineSize = juce::jmax (13.0f, fittedSize (line, detail.getWidth(), 22.0f, 13.0f, false));
    g.setColour (harmony ? colour::silver : colour::tertiary);
    g.setFont (font (lineSize));
    g.drawText (line, detail, juce::Justification::centredLeft, true);
}

void PerformanceView::paintExternal (juce::Graphics& g, juce::Rectangle<int> area)
{
    paintTitle (g, "Externer Akkord", area);
    auto r = area.withTrimmedTop (kTitleHeight).toFloat();
    const auto detail = r.removeFromBottom (30.0f);

    const bool shown = external.used && external.symbol.isNotEmpty();
    const auto big = shown ? external.symbol : text ("\xe2\x80\x93");
    const float size = juce::jmax (24.0f, fittedSize (big, r.getWidth(), juce::jmin (shown ? 96.0f : 48.0f, r.getHeight() * 0.7f), 24.0f, true));
    g.setColour (shown ? colour::text : colour::tertiary);
    g.setFont (font (size, true));
    g.drawText (big, r, juce::Justification::centredLeft, false);

    g.setFont (font (16.0f));
    g.setColour (external.problem ? colour::problem : (external.used ? colour::silver : colour::tertiary));
    const auto source = external.autoScale.isNotEmpty() ? text ("Harmonie-Quelle: Auto-Scale \xc2\xb7 ") + external.autoScale   // 2.4
                                                        : text ("Harmonie-Quelle: Feste Tonart");
    g.drawText (external.used ? external.state : source, detail, juce::Justification::centredLeft, true);
}

void PerformanceView::paintCpu (juce::Graphics& g, juce::Rectangle<int> area)
{
    paintTitle (g, "CPU", area);
    auto r = area.withTrimmedTop (kTitleHeight);
    const auto row = [&r] { return r.removeFromTop (kRowHeight); };
    const bool audioOn = engine.audioHarmony && engine.enabled;

    paintRow (g, row(), "VioLogic gesamt", percent (ownCpu), false, ownCpu, false);
    paintRow (g, row(), text ("Tonh\xc3\xb6henerkennung"), percent (trackingCpu), true);
    paintRow (g, row(), "Audio-Harmonizer", audioOn ? percent (harmonizerCpu) : juce::String ("aus"), true);
    paintRow (g, row(), "Kamera", camera ? percent (cameraCpu) : juce::String ("aus"), true);   // 2.2: on its own
    paintRow (g, row(), text ("Oberfl\xc3\xa4" "che"), percent (restCpu), true);
    paintRow (g, row(), "Andere Programme (Summe)", percent (othersCpu), false, othersCpu / (float) system->cores, false);
    paintRow (g, row(), "Audio-Puffer, Spitze", percent (peakLoad), false, peakLoad, peakLoad >= 80.0f);
    juce::String lost = juce::String (dropouts);
    if (driver.xruns >= 0)
        lost << text ("  \xc2\xb7  Treiber: ") << juce::String (driver.xruns);
    paintRow (g, row(), "Aussetzer", lost, false, -1.0f, dropouts > 0 || driver.xruns > 0);

    g.setFont (font (11.5f));
    g.setColour (colour::tertiary);
    g.drawText (text ("100 % = ein Prozessorkern, wie in der Aktivit\xc3\xa4tsanzeige (") + juce::String (system->cores) + " Kerne)",
                r.removeFromTop (kFootnoteHeight), juce::Justification::bottomLeft, true);
}

void PerformanceView::paintLatency (juce::Graphics& g, juce::Rectangle<int> area)
{
    paintTitle (g, "Latenz", area);
    auto r = area.withTrimmedTop (kTitleHeight);
    const auto row = [&r] { return r.removeFromTop (kRowHeight); };

    const bool known = driver.running && driver.sampleRate > 0.0;
    const auto ms = [this, known] (int samples) { return known && samples >= 0 ? (float) (samples / driver.sampleRate * 1000.0) : -1.0f; };
    const float in = ms (driver.inputLatency), out = ms (driver.outputLatency);
    const bool heard = frame.heard && frame.pitch > 0.0f;
    const auto dsp = dspLatency (engine, heard ? frame.pitch : 69.0f, known ? driver.sampleRate : 48000.0);
    const bool audioOn = engine.audioHarmony && engine.enabled;

    paintRow (g, row(), "Treiber Eingang", milliseconds (in, false), false);
    paintRow (g, row(), "Treiber Ausgang", milliseconds (out, false), false);
    paintRow (g, row(), heard ? "VioLogic Erkennung (MIDI), " + noteName (juce::roundToInt (frame.pitch)) : text ("VioLogic Erkennung (MIDI), bei A4"),
              milliseconds (dsp.detectionMs, true), true);
    paintRow (g, row(), "VioLogic Audio-Harmonizer", audioOn ? millisecondsRange (dsp.harmonizerMs, dsp.harmonizerMaxMs) : juce::String ("aus"), true);
    paintRow (g, row(), "Gesamt MIDI (Eingang + Erkennung)", milliseconds (in >= 0.0f ? in + dsp.detectionMs : -1.0f, true), false);
    const bool both = in >= 0.0f && out >= 0.0f;   // 2.2: ranges with the ensemble decoupling
    paintRow (g, row(), "Gesamt Audio (Ein- + Ausgang + Harmonizer)",
              audioOn ? (both ? millisecondsRange (in + out + dsp.harmonizerMs, in + out + dsp.harmonizerMaxMs) : milliseconds (-1.0f, true))
                      : juce::String ("aus"), false);
    // 2.2: a new note's voices start once the detection has its pitch
    paintRow (g, row(), text ("Einsatz neuer T\xc3\xb6ne (Audio)"),
              audioOn ? (both ? millisecondsRange (in + dsp.detectionMs + dsp.harmonizerMs + out, in + dsp.detectionMs + dsp.harmonizerMaxMs + out)
                              : milliseconds (-1.0f, true))
                      : juce::String ("aus"), false);

    g.setFont (font (11.5f));
    g.setColour (colour::tertiary);
    g.drawText (text ("Treiber: wie das Audioger\xc3\xa4t sie meldet, mit Puffer. Erkennung: gesch\xc3\xa4tzt f\xc3\xbcr den gespielten Ton."),
                r.removeFromTop (kFootnoteHeight), juce::Justification::bottomLeft, true);
}
