// The callout of "Auto-Scale" (2.4, the "..." next to "Harmonie-Quelle" while
// Auto-Scale is chosen): the confidence threshold, the analysis window, "Lock
// Scale" and the key found right now. Like ChordPanel it changes nothing itself:
// every change goes out through onChange, live data comes in through setLive.
//
// Also the names of a key as the window shows them (autoscale::keyName, the
// value next to "Harmonie-Quelle", the performance view).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Widgets.h"

#include <functional>

namespace autoscale
{
    /** "D-Dur", "fis"-style minor in lower case ("f♯-Moll"), "D-Dorisch", "a-Moll harmonisch" ... */
    juce::String keyName (int root, int mode);
    /** The short form for narrow places: "D-Dur", "f♯-Moll", "D dor.", "G mix.", "a harm.", "a mel." */
    juce::String shortName (int root, int mode);
    /** The texts for the value next to "Harmonie-Quelle", longest first: the caller takes the first
        that fits ("D-Dur · 82 %", "D-Dur 82 %", "D-Dur"; locked "D-Dur · Lock", "D-Dur Lock"). */
    juce::StringArray valueTexts (int root, int mode, float confidence, bool locked);
    /** "D-Dur · 82 %" or "D-Dur · Lock" (the performance view, the callout). */
    juce::String stateText (int root, int mode, float confidence, bool locked);
}

class AutoScalePanel final : public juce::Component
{
public:
    static constexpr int kWidth = 380, kHeight = 330;

    /** The settings it shows and changes (Settings::autoScaleConfidence, autoScaleNotes, autoScaleLock). */
    struct Values
    {
        float confidence = 0.6f;   ///< 0.3 .. 0.95
        int   notes = 12;          ///< 8 .. 16
        bool  lock = false;
        int   startRoot = 0, startMode = 0;   ///< the start key (Tonart / Skala)
    };

    /** What the engine finds right now (AudioHost::Meters, 30 times a second). */
    struct Live
    {
        int   root = -1, mode = 0;  ///< -1: not running (detection off)
        float confidence = 0.0f;
        bool  locked = false;
    };

    explicit AutoScalePanel (const Values&);

    /** Values that changed elsewhere (a preset, a foot switch, a click on the key), without onChange. */
    void setValues (const Values&);
    /** Repaints only what changed. */
    void setLive (const Live&);

    std::function<void (const Values&)> onChange;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showValues();
    void changed();

    Values current;
    Live live;

    juce::Slider confidenceSlider, notesSlider;
    juce::TextButton lockOff { "Aus" }, lockOn { "An" };
    ButtonRow lockRow;

    // A CallOutBox is a window of its own, so it brings its own tooltips.
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoScalePanel)
};
