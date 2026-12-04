// An editor for a value that follows the played pitch (vm::Curve, "key
// tracking") over the strings of the violin: since 2.2 from just below the
// lowest string of the instrument profile (4 to 7 strings, down to B-flat 1)
// to E6.
//
// It draws the curve exactly as the audio thread computes it (curve::value),
// the string zones with their note names, a node per point and, while a tone
// is played, a crimson line at its pitch. The mouse sets, moves and deletes
// points; notes snap to semitones so a point lands exactly on a string. Every
// open string has an anchor: a ring where it has no point yet, which becomes
// that string's point when it is dragged (up and down only). The curve it
// hands out is always curve::sanitised, so whatever the editor does, the
// harmonizer gets a valid curve.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Curve.h"

#include <functional>
#include <vector>

class CurveEditor final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    /** `yLow` .. `yHigh`: the value range. `logarithmic`: the value axis and the
        interpolation are logarithmic (frequencies). `formatValue` turns a value
        into its text with unit ("20 %", "3,5 kHz"), for the readouts and the axis. */
    CurveEditor (const juce::String& title, float yLow, float yHigh, bool logarithmic,
                 std::function<juce::String (float)> formatValue);

    /** Shows a curve (sanitised). Does not call onChange. */
    void setCurve (const vm::Curve&);
    const vm::Curve& getCurve() const noexcept   { return curve; }

    /** Shows a small "Standard" button in the header that restores this curve;
        the context menu offers the same. It is also what an invalid curve
        falls back to, and what the editor shows until setCurve is called. */
    void setDefaultCurve (const vm::Curve&, const juce::String& buttonTooltip);

    /** The pitch being played now (fractional MIDI note), negative for none.
        Draws a crimson line and a dot where the curve is read. Cheap to call
        at the display rate: it repaints only when the pitch moves. */
    void setPlayhead (float midiNote);

    /** 2.2: the instrument whose strings the editor shows (the profile's lowest note gives 4 .. 7
        strings). The axis starts two semitones below the lowest string. Points outside stay in the
        curve, they are only not shown. */
    void setInstrument (int lowestNote);
    int stringCount() const noexcept   { return strings; }

    /** 2.2: the values of the grid lines (and their labels); empty: quarters, or octaves for frequencies. */
    void setValueTicks (std::vector<float>);

    /** After every change by the user, also while a point is dragged. */
    std::function<void (const vm::Curve&)> onChange;

    /** How the mouse works, in German, for a tooltip that says what the curve does first. */
    static juce::String mouseHelp();

    /** The tooltip, except while the curve is being edited: from the first press
        until the mouse leaves, the long text would only cover the graph. */
    juce::String getTooltip() override;

    /** The header line (title, live value, "Standard") above the graph. */
    static constexpr int kHeaderHeight = 26;
    static constexpr int kMinHeight = 140;   // 2.2: three editors in the harmonizer window

    void paint (juce::Graphics&) override;
    void resized() override;
    void enablementChanged() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> graphArea() const;
    juce::Rectangle<float> plotArea() const;

    float xForNote (float note) const;
    float yForValue (float value) const;
    float noteAtX (float x) const;
    float valueAtY (float y) const;
    juce::Point<float> nodePosition (int index) const;

    /** curve::sanitised, and never fewer than two points (see the .cpp). */
    vm::Curve sanitise (const vm::Curve&) const;

    /** The node under `pos` (nearest within the hit radius), or -1. */
    int nodeAt (juce::Point<float> pos) const;

    // 2.2: the shown range, the open strings and their anchors
    bool shown (float note) const noexcept   { return note >= viewLow - 1.0e-3f && note <= viewHigh + 1.0e-3f; }
    /** The open string (its note) whose anchor ring is under `pos`, or -1; only strings without a point. */
    int anchorAt (juce::Point<float> pos) const;
    bool hasPointOn (int note) const noexcept;
    juce::Point<float> anchorPosition (int note) const;

    /** A click on free space: a new point there, or, on a note that has one,
        that point moved there. The index of the point to drag on, or -1. */
    int addPoint (juce::Point<float> pos);
    void movePoint (int index, juce::Point<float> pos);
    void removePoint (int index);
    void restoreDefault();
    void showMenu (int node);

    /** Sanitises the curve, repaints and tells onChange. */
    void changed();
    void updateHover (juce::Point<float> pos);

    juce::String readout (float note, float value) const;

    void paintGrid (juce::Graphics&, juce::Rectangle<float> graph, juce::Rectangle<float> plot) const;
    void paintCurve (juce::Graphics&, juce::Rectangle<float> plot) const;
    void paintTag (juce::Graphics&, juce::Rectangle<float> graph, juce::Point<float> at, const juce::String&) const;

    juce::String titleText;
    float low, high;
    bool logScale;
    std::function<juce::String (float)> format;

    vm::Curve curve, fallback, standard;
    bool hasStandard = false;
    bool curveGiven = false;   // setCurve was called
    juce::TextButton standardButton { "Standard" };

    float playhead = -1.0f;

    // 2.2
    float viewLow = vm::curve::kLowNote, viewHigh = vm::curve::kHighNote;
    int   strings = 4;
    int   openNotes[7] = { 55, 62, 69, 76, 0, 0, 0 };
    std::vector<float> valueTicks;
    float lockedNote = -1.0f;   // a point made from an anchor keeps its string while it is dragged

    int hoverNode = -1, dragNode = -1;
    bool hoverInside = false;
    bool pressedOnNode = false;   // the first click of a (double) click hit a point
    bool editing = false;         // pressed since the mouse came in: no tooltip
    juce::Point<float> hoverPos, dragOffset;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};
