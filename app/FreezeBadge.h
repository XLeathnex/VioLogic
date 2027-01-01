// The "CHORD FREEZE" pill over the live display (2.1): visible while the
// harmony is frozen, whatever froze it (button, MIDI, nod, the scroll flick),
// and flashing for a moment when a flick switched it.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class FreezeBadge final : public juce::Component,
                          public juce::SettableTooltipClient,
                          private juce::Timer
{
public:
    static constexpr int kWidth = 156, kHeight = 26;

    explicit FreezeBadge (bool forSolo = false);
    void updateLanguage();

    /** Shown or not; `flash`: a flick switched it (the border flashes for 400 ms). */
    void setOn (bool on, bool flash);
    bool isOn() const noexcept   { return on; }

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    const bool solo;
    bool on = false;
    bool flashing = false;   // 400 ms after a flick switched it on
};

// The lane switches and Hold / Step selectors below the live note.
class FreezeMatrix final : public juce::Component
{
public:
    FreezeMatrix();
    void paint (juce::Graphics&) override;
    void resized() override;
    void update (const bool (&states)[4], bool soloBlocked, bool soloStep, bool chordStep);

    juce::TextButton lanes[4];    // Audio solo, audio chords, MIDI solo, MIDI chords
    juce::TextButton modes[2][2]; // column, then Hold / Step

private:
    juce::Rectangle<int> cell (int column, int row) const noexcept;
};
