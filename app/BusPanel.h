#pragma once
#include "AudioPanel.h"
#include "OutputRouting.h"

// Device wiring is held by AppSettings, never by a sound or instrument preset.
class BusPanel final : public juce::Component, private juce::Timer
{
public:
    using Read = std::function<AudioPanel::Output()>;
    using Write = std::function<void (const juce::String&, int, const routing::Matrix&)>;
    BusPanel (Read read, Write write);
    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
private:
    void refresh (AudioPanel::Output);
    Read get;
    Write apply;
    AudioPanel::Output current;
    juce::ComboBox device, pair[4], side[8], legacy;
    juce::ToggleButton useBuses { "Vier Stereo-Busse" };
    juce::Rectangle<int> table;

    juce::String warning;
};
