// Inline signal flow on the Filter tab. All mutations run on the message thread.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Types.h"
#include <functional>

class TrackingPanel final : public juce::Component
{
public:
    TrackingPanel (vm::Settings&, std::function<void()> changed);
    void sync();
    void meters (float pitch, float reduction, juce::AudioIODevice*);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    enum Switch { hum, high, low, rumble, scratch, attack, octave, jump, bleed, switchCount };
    enum Value { notchHz, quality, highHz, lowHz, strength, threshold, onset, sustain, interval,
                 window, block, bridge, depth, decay, valueCount };
    vm::Settings& s;
    std::function<void()> onChange;
    juce::TextButton buttons[switchCount];
    juce::Slider sliders[valueCount];
    juce::ComboBox retrigger;
    juce::Label latency, amount;
    int activity = 0;
    float lastPitch = -1;
    double rate = 48000.0;
    int in = -1, out = -1;
    void showLatency();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackingPanel)
};
