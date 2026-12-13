// 2.4: the intonation display ("Intonationsanzeige"), a calm stage view of how in tune the note is.
//
// A needle over a cent scale (-50 .. +50): green and steady inside +-5 cents, amber outside with an
// arrow and "zu hoch" / "zu tief"; the deviation in cents beside it, the reference and the target's
// frequency under it. The band behind the needle is the vibrato's width: the needle itself shows the
// vibrato-free mean (vm::Intonation, measured by the engine at every analysis hop). The host shows
// the target's name large above it (LiveDisplay, PerformanceView).
//
// The display can be switched off: then the component paints nothing and lets the host's own
// tuning line through, and a click on it offers to switch it on again. A click on the display
// offers the reference ("Bezug") and switching it off. It repaints only itself, and only when what
// it shows changes.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Intonation.h"

#include <functional>

class IntonationMeter final : public juce::Component,
                              public juce::SettableTooltipClient
{
public:
    IntonationMeter();

    /** One display frame: the packed reading (LiveFrame::tune, 0 = none), the Kammerton and the
        master switch. */
    void show (uint64_t packedReading, float a4Hz, bool detectionOn);

    /** Switched on (the display) or off (transparent, the host's own line shows). */
    void setShown (bool shown);
    bool isShown() const noexcept   { return shownOn; }

    void setReference (vm::Intonation::Reference);
    vm::Intonation::Reference reference() const noexcept   { return ref; }

    /** From the click menu; the window stores the choices (AppSettings). */
    std::function<void (vm::Intonation::Reference)> onReference;
    std::function<void (bool shown)> onShown;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    /** "zu hoch", "zu tief", "sauber"; empty for none. */
    static juce::String stateText (vm::Intonation::State);
    /** "Temperiert", "Rein (Grundton C)", "Rein: außerhalb der Tonart": what the cents count from. */
    static juce::String referenceText (vm::Intonation::Reference, const vm::Intonation::Reading&);

    /** The smallest size the layout check accepts (the main window's band). */
    static constexpr int kMinWidth = 160, kMinHeight = 50;

private:
    /** What is painted, rounded to what can be seen: a change of it repaints. */
    struct Look
    {
        bool on = false, enabled = true, active = false, settled = false, inScale = false;
        int note = -1, keyRoot = -1, centiCents = 0, vibrato = 0, hzTenths = 0;
        vm::Intonation::State state = vm::Intonation::State::None;
        vm::Intonation::Reference reference = vm::Intonation::Reference::Tempered;
        bool operator== (const Look& o) const noexcept;
    };

    void update();
    void showMenu();

    vm::Intonation::Reading reading;
    int shownNote = -1;   // the target of the last frame shown
    vm::Intonation::State state = vm::Intonation::State::None;   // with the hysteresis of classify()
    vm::Intonation::Reference ref = vm::Intonation::Reference::Tempered;
    float a4 = 440.0f;
    bool enabled = true, shownOn = true;
    Look look;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IntonationMeter)
};
