// Sound controls embedded in the harmonizer slot. Routing stays in Settings.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "OutputRouting.h"
#include "Types.h"

class AudioPanel final : public juce::Component
{
public:
    AudioPanel (vm::Settings&, std::function<void()> changed, std::function<void()> applyAll);
    ~AudioPanel() override;
    void sync();
    std::unique_ptr<juce::Component> makeEditor (int index);
    void meters (float pitch, bool clipped, int openNote, int position, bool compared);
    void resized() override;
    void paint (juce::Graphics&) override;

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

private:
    vm::Settings& live;
    std::function<void()> changed;
    juce::Slider controls[8];
    juce::Label labels[8], estimate;
    juce::TextButton curves[3], bypass[3], drop, apply;
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::uint32 clipAt = 0;
    int lastNote = -1, lastPosition = 0;
    float lastPitch = -1;
    bool lastCompared = false, clip = false;
    void showCurve (int index);
    void updateEstimate();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioPanel)
};
