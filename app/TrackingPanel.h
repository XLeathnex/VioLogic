// The tracking filters of the pitch detection, for a CallOutBox: attack guard,
// octave-jump lock, jump guard for stray neighbour strings, and the bridge
// (hold time) over short detection gaps. Replaces OctavePanel. 2.3: the open-string
// bleed suppression ("Leersaiten-D\xc3\xa4mpfung") at the bottom; 2.4: with its strength, decay window and
// re-trigger sensitivity.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Widgets.h"

#include <functional>

class TrackingPanel final : public juce::Component
{
public:
    struct Values
    {
        bool  attackOn = true;   float attackMs = 50.0f;     // 0 .. 60
        bool  sustainOn = true;  float sustainMs = 11.0f;    // 0 .. 100
        bool  jumpOn = false;    int   jumpInterval = 7;      // 5 .. 24 semitones
        float jumpWindowMs = 80.0f;                           // 10 .. 200
        float jumpLockMs = 50.0f;                             // 20 .. 150
        float bridgeMs = 30.0f;                               // 0 .. 200
        float freezeGraceMs = 100.0f;                         // Step tolerance, 0 .. 300
        bool  bleedOn = false;                                // 2.3: open-string bleed suppression
        float bleedStrength = 0.75f;                          // 2.4: 0 .. 1
        float bleedWindowMs = 900.0f;                         // 2.4: 100 .. 2500
        int   bleedRetrigger = 1;                             // 2.4: 0 Niedrig, 1 Mittel, 2 Hoch
    };

    explicit TrackingPanel (const Values&);

    std::function<void (const Values&)> onChange;   // after every change by the user

    /** 2.2: Double-String is on: the jump guard is off and its controls are locked; `why` is their
        tooltip. The value stays as it is (the profile's) and counts again when unlocked. */
    void setJumpLocked (bool locked, const juce::String& why);

    const Values& values() const noexcept   { return current; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Two-segment switch Aus | An. */
    struct Switch
    {
        Switch (int radioGroup, const juce::String& tip);
        void set (bool on);
        bool isOn() const   { return onButton.getToggleState(); }

        juce::TextButton offButton { "Aus" }, onButton { "An" };
        ButtonRow row;
    };

    void setupSlider (juce::Slider&, double low, double high, double step, double defaultValue, const juce::String& tip);
    void changed();

    Values current;
    bool jumpLocked = false;   // 2.2
    juce::StringArray unlockedTips;   // the jump guard's tooltips while it is not locked
    Switch attackSwitch, sustainSwitch, jumpSwitch, bleedSwitch;   // 2.3: bleedSwitch
    juce::Slider attackSlider, sustainSlider, intervalSlider, windowSlider, lockSlider, bridgeSlider, graceSlider;
    juce::Slider strengthSlider, decaySlider;                        // 2.4
    juce::TextButton retriggerButtons[3];                            // 2.4: Niedrig | Mittel | Hoch
    ButtonRow retriggerRow;

    // A CallOutBox is a window of its own, so it brings its own tooltips.
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackingPanel)
};
