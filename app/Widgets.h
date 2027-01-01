// The live display (note, tuning, pitch and loudness over time) and the input meter.
// Each repaints only itself and only while something changes.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "AudioHost.h"
#include "WindowLayout.h"

#include <array>
#include <functional>
#include <vector>

/** One display frame, taken from the audio thread's meters. */
struct LiveFrame
{
    float pitch = 0.0f;        ///< detected, fractional MIDI note
    float outputPitch = 0.0f;  ///< what the instrument is asked to play
    float levelDb = -120.0f;
    int   note = -1;           ///< sounding MIDI note, -1 if none
    bool  heard = false;       ///< a clear pitch above the gate
    bool  active = false;      ///< a note is being sent
    bool  held = false;        ///< ...kept by the pentatonic sustain
    bool  enabled = true;      ///< master switch
    int   triadCount = 0;      ///< notes on the harmony channel
    int   triad[vm::scale::kMaxVoices] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    int   frozenNote = -1;     ///< the note kept by the solo freeze or -1
    bool  harmonyFrozen = false;

    // 2.1
    float levelMinDb = -120.0f, levelMaxDb = -120.0f;   ///< lowest / highest level since the previous frame
    char  chord[24] = {};      ///< chord symbol (UTF-8, chord::symbol), empty = none

    // 2.2: the timeline (a piano roll) and the chord the sounding notes form
    int   note2 = -1;          ///< the second note sent (double-string beta), -1 if none
    float pitch2 = 0.0f;       ///< its detected pitch
    int   audioVoiceCount = 0; ///< voices the audio harmonizer plays
    float audioVoice[vm::scale::kMaxVoices] = {};   ///< their pitches, fractional MIDI notes
    bool  jumpBlocked = false; ///< the jump guard held a leap back ("Sprung")
    bool  glissHeld = false;   ///< the glissando lock kept the harmony ("Gliss")
    int   keyTonic = 0;        ///< the key context, for naming the chord

    // 2.3: the timeline's layers (white: pitch, the detected value with its vibrato)
    bool  midiOut = false;     ///< orange: MIDI is sent
    bool  audioOut = false;    ///< green: the audio harmonizer plays
    vm::Silent silentWhy = vm::Silent::none;   ///< red: nothing sent although the level is above In
    bool  mainOut = false;     ///< 2.3: the main note(s) go out as MIDI ("MIDI-Hauptstimme"): orange bars

    // 2.4: the intonation display (IntonationView.h)
    uint64_t tune = 0;         ///< vm::Intonation::pack() of the engine's reading, 0 = none
    bool  tuneShown = false;   ///< it is shown: the big note is its target while it measures
    // 2.4: Auto-Scale, the key the harmony uses (root -1: not in use)
    int   autoRoot = -1, autoMode = 0;
    float autoConfidence = 0.0f;
    bool  autoLocked = false;
    // 2.4: the string and position the piezo EQ follows (Engine::Meter::tone*), while the audio harmonizer runs
    int   toneOpen = -1;       ///< open note of the estimated string, -1 = none
    int   tonePosition = 0;    ///< 1, 3 or 5 (higher)
    float toneIndex = 0.5f;    ///< string-brightness index 0 .. 1
    bool  toneSpectral = false;///< decided with the calibrated fingerprints
};

/** 2.3: the display's history, a ring of the newest frames. Age 0 is the newest; an age older than
    what is stored reads as an empty frame. Independent of the display, so a recorder can keep one
    of its own or read the display's (LiveDisplay::history()). */
class FrameHistory
{
public:
    explicit FrameHistory (int capacity);

    void push (const LiveFrame&);
    void clear() noexcept;

    const LiveFrame& at (int age) const noexcept;
    int size() const noexcept       { return count; }               ///< frames stored
    int capacity() const noexcept   { return (int) ring.size(); }

private:
    std::vector<LiveFrame> ring;
    int head = 0, count = 0;
};

juce::String noteName (int midiNote);

/** 2.3: the colour of the played note in the big displays: orange while MIDI goes out, emerald while
    only the audio harmonizer plays, grey while the note is only heard. */
juce::Colour playedNoteColour (const LiveFrame&);

/** 2.2: the notes that sound now, lowest first, each once: the main note(s), the notes of the
    harmony channel and the audio harmonizer's voices (rounded). */
std::vector<int> soundingNotes (const LiveFrame&);

/** 2.2: the chord these notes form, as a symbol ("Dm7", "G/B"); empty if they form none. */
juce::String chordName (const std::vector<int>& notes, int keyTonic);

/** 2.2: "D4 · F4 · A4" */
juce::String noteList (const std::vector<int>& notes);

//==============================================================================
/** Buttons side by side as one segmented control. Each segment is as wide as
    its text needs, the rest is shared evenly. */
class ButtonRow final : public juce::Component,
                        private juce::Button::Listener
{
public:
    ~ButtonRow() override;

    void add (juce::Button& b);
    void resized() override;
    /** The track, the plate under the chosen segment and the hairlines between the others. */
    void paint (juce::Graphics&) override;

private:
    void buttonClicked (juce::Button*) override {}
    void buttonStateChanged (juce::Button*) override   { repaint(); }

    std::vector<juce::Component::SafePointer<juce::Button>> items;
};

//==============================================================================
/** The dominant element of the main window. Left: the note, a tuning scale and
    what goes out. Right: the pitch history over the note grid (75 % of the graph
    height) and, in the same time grid below it, the loudness with the In and Out
    thresholds (25 %). A small zoom strip in the top left corner of the pitch graph
    zooms time (X) and pitch/level (Y) separately. */
class LiveDisplay final : public juce::Component,
                          public juce::SettableTooltipClient,
                          private juce::ScrollBar::Listener
{
public:
    LiveDisplay();

    /** One frame from the meters, 30 times a second. The thresholds are the
        engine's In and Out levels in dB; they move the lines in the loudness curve. */
    void push (const LiveFrame&, float a4Hz, float gateDb, float gateOffDb);

    /** 2.3: the frames the graph shows, newest first (at most kHistoryFrames, 10 minutes). Frames
        with the master switch off are not stored: then the graph stands still (frozen) and can be
        scrolled with the two scroll bars, the mouse wheel or by dragging; zoom goes on working. */
    const FrameHistory& history() const noexcept   { return frames; }
    bool isFrozen() const noexcept                 { return frozen; }

    /** A free area at the top left of the pitch graph, under the zoom strip, in
        this component's coordinates, for a translucent overlay (the camera HUD).
        It lies over the older history and never covers "now" or the zoom strip. */
    juce::Rectangle<int> overlayArea() const;

    /** 2.4: the band under the note where the tuning scale and the measured values are painted, in
        this component's coordinates: the intonation display (IntonationMeter) lies over it. */
    juce::Rectangle<int> tuningArea() const;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Explains the part under the mouse: the note, the pitch graph or the loudness curve. */
    juce::String getTooltip() override;

    // 2.3: while frozen, the wheel and a drag move through the history (otherwise the parent gets the wheel)
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** 2.1: the zoom of both axes, steps into layout::kTimeSteps / kHeightSteps (from the settings,
        without onZoom). */
    void setZoom (int timeStep, int heightStep);
    /** 2.1: after a click in the zoom strip, to remember it. */
    std::function<void (int timeStep, int heightStep)> onZoom;

    static constexpr int kFramesPerSecond = 30;
    static constexpr int kFrames = 24 * kFramesPerSecond + 1; // the longest zoom step, 24 s
    static constexpr int kHistoryFrames = 10 * 60 * kFramesPerSecond;   // 2.3: 10 minutes (about 3 MB)
    static constexpr int kNoteWidth = 250;                     // the left part, with the note

private:
    /** Where everything goes; derived from the size alone. */
    struct Layout
    {
        juce::Rectangle<float> note;      // the left part, inside its padding
        juce::Rectangle<float> pitch;     // the pitch history
        juce::Rectangle<float> level;     // the loudness curve, same width and time grid
        juce::Rectangle<float> labels;    // the column left of both, for note names and dB marks
        juce::Rectangle<float> timeRow;   // the time marks under both
    };

    /** The painted, non-clickable middle segment of a zoom group ("Zeit", "Hoehe"); it carries the
        axis's tooltip. */
    class AxisLabel final : public juce::Component,
                            public juce::SettableTooltipClient
    {
    public:
        explicit AxisLabel (const juce::String& text);
        void paint (juce::Graphics&) override;

    private:
        juce::String label;
    };

    Layout layout() const;
    /** The frame `age` frames left of the right edge of the view (2.3: scrolled back while frozen). */
    const LiveFrame& frameAt (int age) const   { return frames.at (viewAge + age); }
    int spanFrames() const;
    float spanSemitones() const;
    layout::LevelWindow levelWindow() const;          // the loudness lane's dB window at the current zoom
    void applyZoom (int timeStep, int heightStep);    // limits, tooltips, enabled states, repaint
    void zoomClicked (int timeStep, int heightStep);  // a click in the strip: apply and report

    // 2.3: the frozen graph
    void setFrozen (bool);
public:
    /** 2.3: frames were not pushed for a while (the window minimised): the next one follows a jump in time. */
    void markGap();
private:
    void scrollTo (int age, float pitchCentre);       // limits, scroll bars, repaint
    int maxViewAge() const;
    void updateScrollBars();
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

    void paintNote (juce::Graphics&, juce::Rectangle<float>);
    void paintTimeGrid (juce::Graphics&, const Layout&);
    void paintBands (juce::Graphics&, const Layout&);       // 2.3: the output layers behind both graphs
    void paintSilentReasons (juce::Graphics&, const Layout&);   // 2.3: the red band's reasons, over the grid
    int silentFrameAt (const Layout&, juce::Point<float>) const;
    int hoverReasonAge = -1;
    void paintPitch (juce::Graphics&, const Layout&);
    void paintVoices (juce::Graphics&, const Layout&, bool onMainRows);   // 2.3: in two passes, see paintPitch
    void paintMainNotes (juce::Graphics&, const Layout&);   // 2.2: bars with the note's name (2.3: orange while sent)
    void paintGhosts (juce::Graphics&, const Layout&);      // 2.2: what the jump guard or the glissando lock held back
    void paintChord (juce::Graphics&, juce::Rectangle<float> free, const LiveFrame&);   // 2.2: right of the note
    void paintLevel (juce::Graphics&, const Layout&);
    void paintWatermark (juce::Graphics&, juce::Rectangle<float>);

    FrameHistory frames { kHistoryFrames };   // 2.3: 10 minutes instead of 24 s
    LiveFrame current;             // 2.3: the latest frame, also while frozen (the note on the left)
    int idleFrames = kFrames + 1;  // frames in a row with nothing to show, at most kFrames + 1

    // 2.3: frozen while the master switch is off
    bool frozen = false;
    int viewAge = 0;               // age of the frame at the right edge of the view
    float liveCentre = 67.0f;      // the live view's centre, back when the graph runs again
    long long pushed = 0;          // frames stored so far
    std::vector<long long> breaks; // the first frame after each stop (a jump in time)
    int dragAge = 0;
    float dragCentre = 0.0f;
    bool dragging = false;
    juce::ScrollBar timeScroll { false }, pitchScroll { true };
    int outsideFrames = 0;     // frames in a row the pitch was near or past the edge of the view
    float centre = 67.0f;      // note in the middle of the history, follows the playing
    float shownCents = 0.0f;
    float a4 = 440.0f;
    float gateIn = -45.0f, gateOut = -51.0f;
    int zoomX = layout::kStandardZoom;   // index into layout::kTimeSteps
    int zoomY = layout::kStandardZoom;   // index into layout::kHeightSteps

    // [- | Zeit | +]  [- | Hoehe | +]  [Standard]
    juce::TextButton timeOutButton, timeInButton, heightOutButton, heightInButton, zoomResetButton;
    AxisLabel timeLabel, heightLabel;

    // The emblem behind the grid, drawn once per size and screen scale.
    juce::Image watermark;
    juce::Rectangle<float> watermarkArea;
    float watermarkScale = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveDisplay)
};

//==============================================================================
/** 2.1: a button that paints an icon (four corner arrows: into fullscreen, or out of it), on the
    plate of a TextButton. */
class IconButton final : public juce::Button
{
public:
    enum class Icon { enterFullscreen, exitFullscreen, performance /* 2.2: a gauge */ };

    explicit IconButton (const juce::String& name = {});
    void setIcon (Icon);
    Icon icon() const noexcept   { return shown; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Icon shown = Icon::enterFullscreen;
};

//==============================================================================
class LevelMeter final : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    void update (float levelDb, float gateDb, float gateOffDb, bool clipped);
    void paint (juce::Graphics&) override;

private:
    float shown = -120.0f, gate = -45.0f, gateOff = -51.0f;
    bool clip = false;
};
