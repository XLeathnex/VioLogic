#pragma once
#include "EffectRack.h"
#include <juce_gui_basics/juce_gui_basics.h>
class FxPresets;
class AudioPanel;

class RackPanel final : public juce::Component
{
public:
    RackPanel (vm::Settings&, const juce::File&, std::function<void()>, std::function<void()>);
    ~RackPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void sync (bool pure);
    void meters (float pitch, bool clipped, int openNote, int position, bool compared);
    void select (int);
private:
    struct Grip : juce::TextButton
    {
        void paintButton (juce::Graphics&, bool, bool) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        int index = 0;
    };
    struct Power : juce::TextButton { void paintButton (juce::Graphics&, bool, bool) override; };
    struct Row
    {
        Grip grip;
        Power power;
        juce::TextButton name, route[4];
        juce::Slider mix;
        juce::Rectangle<int> bounds;
    };
    struct Knob : juce::Slider { void paint (juce::Graphics&) override; };
    Row rows[5];
    std::unique_ptr<FxPresets> presets, grainPresets, hallPresets;
    std::unique_ptr<AudioPanel> sound;
    vm::Settings& e;
    std::function<void()> changed;
    juce::TextButton ab[2], octaves;
    juce::ComboBox effect, mode;
    juce::Slider hallMix;
    juce::Label mixLabel;
    juce::Label names[7];
    int binding[7] {};
    Knob knobs[7];
    juce::Rectangle<int> panel, bottom;
    int active = 0, target = -1, split = 0, params = 0;
    bool flat = true;
    void move (int, int);
    void menu (int);
    void changeParameter (int);
    void configure();
};
