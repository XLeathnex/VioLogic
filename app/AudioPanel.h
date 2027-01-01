// The audio harmonizer (the harmony voices made from the violin's own sound),
// the content of its own window "Audio-Harmonizer".
//
// At the top, under the heading, the routing band (2.1): the output device, the
// channel pair and "Nur Harmoniestimmen (Wet)" (the former Dry-Kill, now part of
// the wiring), with a hint when input and output are different devices. Below:
// on the left the two curves over the played pitch - how much of the body
// resonance the voices keep (formant correction) and where their low-pass sits
// (high-cut on the wet signal only); on the right drop voicing, the ensemble
// controls, the level of the voices and "Auf alle Presets anwenden ...". A line
// under the heading says where the voices go; the main switch sits at the top
// right. While the harmonizer is off everything below the routing band is dimmed.
//
// 2.2: a third curve, the level of the voices per string ("Pegel je Saite", part of
// the instrument profile); the curves show the strings of the profile (4 to 7). At
// the top of the right column the harmonizer's own input trim with its clip lamp
// and the level of the voices (the output).
//
// 2.3: "Tonhöhen-Glättung" (Settings::harmonyPitchSmoothing) under the vibrato coupling.
//
// 2.4: a band at the bottom for the position-adaptive piezo EQ: "Piezo Harshness Tame"
// (Settings::piezoTame), "Low-String Presence" (Settings::lowPresenceDb) and the live
// estimate of the string and position the note is played on.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Curve.h"
#include "OutputRouting.h"
#include "CurveEditor.h"
#include "Widgets.h"
#include "Types.h"

#include <array>
#include <functional>

class AudioPanel final : public juce::Component
{
public:
    enum class Page { sound, filter, hall };
    void showPage (Page);
    void setArtifactReduction (float reduction);

    struct Values
    {
        vm::Settings effects;
        void applyEffects (vm::Settings&) const;

        bool      on = false;
        vm::Curve formant = vm::curve::defaultFormant();   // share of the body kept, 0 .. 1, over the played pitch
        vm::Curve hiCut = vm::curve::defaultHiCut();       // cut-off of the voices' low-pass in Hz, over the played pitch
        bool      dropVoicing = true;
        float     ensemble = 1.0f;          // 0 .. 1, shown as 0 .. 100 %
        float     vibratoCoupling = 1.0f;   // 0 .. 1
        float     stereoSpread = 0.35f;     // 0 .. 1
        float     harmonyGainDb = 0.0f;     // -60 .. +6; -60 is shown as minus infinity
        bool      dryKill = false;
        // 2.2
        float     harmonyTrimDb = 0.0f;     // -24 .. +12, the harmonizer's input
        vm::Curve level = vm::curve::defaultLevel();   // dB per played pitch on top of harmonyGainDb, -24 .. +12
        int       lowestNote = 55;          // the profile's lowest note: which strings the curves show (not changed here)
        float     pitchSmoothing = 0.0f;    // 2.3: Tonhöhen-Glättung 0 .. 1 (Settings::harmonyPitchSmoothing), shown as %
        float     piezoTame = 0.65f;        // 2.4: Piezo Harshness Tame 0 .. 1, shown as %
        float     lowPresenceDb = 2.0f;     // 2.4: Low-String Presence 0 .. +6 dB
    };

    static constexpr int kWidth = 760, kHeight = 772;   // 2.3: 58 px more for the pitch smoothing; 2.4: 72 px for the piezo EQ

    AudioPanel (const Values&, const juce::String& outputInfo);

    std::function<void (const Values&)> onChange;   // after every change by the user

    const Values& values() const noexcept   { return current; }

    /** One line under the heading, e.g. "Vorschau ohne Audio.", or a problem text (amber). Once
        setOutput() was called, the line says where the voices go (from the Output and the wet switch). */
    void setOutputInfo (const juce::String& text, bool isProblem);

    /** Shows values that changed elsewhere (a preset, a foot switch) without calling
        onChange. A curve that is the same is left alone, so a drag goes on undisturbed. */
    void setValues (const Values&);

    /** The pitch being played (fractional MIDI note) for the live line in both
        curves; negative while nothing is played. Repaints only when it moves. */
    void setPlayhead (float midiNote);

    /** 2.2: the harmonizer's input clipped since the last call (AudioHost::Meters::harmonyClip). The
        lamp stays red for a moment. Cheap at the display rate. */
    void setClip (bool clipped);

    /** 2.4: the string and position the engine estimates for the note (open note -1: none; position 1,
        3 or 5; `compared`: with the calibrated fingerprints, else from pitch and the last notes).
        Repaints only when it changes. */
    void setStringEstimate (int openNote, int position, bool compared);

    //==========================================================================
    // 2.1: the harmonizer output, chosen in this window

    /** What the routing band shows. */
    struct Output
    {
        routing::Matrix matrix;
        int available = 0;
        juce::String notice;
        juce::StringArray devices;           ///< output devices of the driver
        juce::String chosen;                 ///< "" = Automatisch
        juce::String systemDefault;          ///< for the "Automatisch (...)" item
        bool chosenMissing = false;          ///< the chosen device is not connected
        juce::StringArray pairs, pairDetails;   ///< labels ("Out 1/2") and channel names of the open device; empty = unknown
        int  pair = 0;
        juce::String inputDevice, outputDevice; ///< for the clock hint
        bool clocksDiffer = false;
        bool wetRequired = false;           ///< BlackHole keeps the direct path muted
    };

    /** After every device change (no onOutputChange). */
    void setOutput (const Output&);

    /** The user chose a device ("" = Automatisch) or a pair. */
    std::function<void (const juce::String& device, int pair)> onOutputChange;
    /** "Auf alle Presets anwenden ...": MainComponent asks and copies the curves and the level. */
    std::function<void()> onApplyToAllPresets;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Two-segment switch Aus | An, drawn as a status switch. */
    struct Switch
    {
        Switch (int radioGroup, const juce::String& tip);
        void set (bool on);
        bool isOn() const   { return onButton.getToggleState(); }

        juce::TextButton offButton { "Aus" }, onButton { "An" };
        ButtonRow row;
    };

    enum Kind { percent, decibel };

    /** Name line (value on the right), slider below. */
    struct Block
    {
        juce::String label;
        Kind kind = percent;
        juce::Slider slider;
    };

    /** The two lines under the routing band: the clock hint when input and output are different
        devices (its tooltip has the whole text and the detail), or what to do about a chosen
        device that is not connected; empty otherwise, with the room kept. */
    class ClockHint final : public juce::Component,
                            public juce::SettableTooltipClient
    {
    public:
        ClockHint();
        void show (const juce::String& inputDevice, const juce::String& outputDevice, bool differ, const juce::String& notice);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void update();
        juce::String input, output, notice, shown;
        bool on = false;
    };

    void setupBlock (Block&, const juce::String& label, Kind, double low, double high, double step,
                     double defaultValue, const juce::String& tip);
    juce::String valueText (const Block&) const;
    void showEnabledState();
    void setupEffects();
    void updateEffectAvailability();
    void refreshEffects();
    void drawEffects (juce::Graphics&);
    void changed();
    void showOutput();                                   // the two boxes and the hint from `output`
    void outputChosen();                                 // a box changed by the user
    juce::String routingInfo (bool& isProblem) const;    // the info line from `output` and the wet switch

    Values current;
    juce::String outputInfo;
    bool outputIsProblem = false;
    Output output;
    bool haveOutput = false;      // setOutput() was called: the info line describes the routing

    Page page = Page::sound;
    juce::TextButton tabs[3], hallPresets[4], effectTargets[4];
    ButtonRow tabRow;
    Switch hallSwitch, grainSwitch, octaveSwitch, gateSwitch, rumbleSwitch;
    juce::ComboBox grainModes;
    std::array<juce::Slider, 15> effects;
    int reductionPercent = 0;

    Switch onSwitch, dropSwitch, dryKillSwitch;
    juce::ComboBox deviceBox, pairBox;
    ClockHint clockHint;
    juce::TextButton applyAllButton;
    CurveEditor formantEditor, hiCutEditor, levelEditor;   // 2.2: the level per string
    std::array<Block, 6> blocks;   // 2.2: trim, level (the output), ensemble, vibrato coupling, stereo spread; 2.3: pitch smoothing
    std::array<Block, 2> eqBlocks; // 2.4: piezo harshness tame, low-string presence
    /** 2.4: carries the tooltip of the string / position line (painted by the panel). */
    struct TipArea final : public juce::Component, public juce::SettableTooltipClient {};
    TipArea estimateTip;
    int estimateOpen = -1, estimatePosition = 0;   // 2.4: what the status line shows
    bool estimateCompared = false;
    juce::String estimateText() const;

    /** 2.2: the clip lamp of the trim. */
    class ClipLamp final : public juce::Component,
                           public juce::SettableTooltipClient
    {
    public:
        void set (bool clipped);
        void paint (juce::Graphics&) override;

    private:
        juce::uint32 litUntil = 0;
        bool lit = false;
    };
    ClipLamp clipLamp;

    // The panel lives in a window of its own, so it brings its own tooltips.
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPanel)
};
