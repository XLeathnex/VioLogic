#pragma once
#include "EffectRack.h"
#include <juce_gui_basics/juce_gui_basics.h>
class FxPresets;

class RackPanel final : public juce::Component
{
public:
    RackPanel (vm::Settings&, const juce::File&, std::function<void()>, std::function<void(int)>);
    ~RackPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void sync (bool pure);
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
    std::unique_ptr<FxPresets> presets;
    vm::Settings& e;
    std::function<void()> changed;
    std::function<void(int)> more;
    juce::TextButton ab[2], details, artifact, reset;
    juce::ComboBox effect;
    juce::Label names[7];
    juce::Slider strings[7];
    Knob knobs[7];
    juce::Rectangle<int> panel, bottom;
    int active = 0, target = -1, split = 0, params = 0;
    bool flat = true;
    void select (int);
    void move (int, int);
    void menu (int);
    void changeParameter (int);
    void configure();
};
