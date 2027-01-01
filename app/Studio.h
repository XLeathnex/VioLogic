#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
class MainComponent;
class RackPanel;
class TrackingPanel;

class Studio final : public juce::Component
{
public:
    Studio (MainComponent&, const juce::File& folder);
    ~Studio() override;
    void show (int tab);
    void sync();
    void meters (float, float, bool, float);
    void soundMeters (float pitch, bool clipped, int openNote, int position, bool compared, float reduction);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    struct Tab : juce::TextButton
    {
        void paintButton (juce::Graphics&, bool, bool) override;
        int index = 0;
        bool pure = true;
    };
    MainComponent& app;
    Tab tabs[6];
    juce::TextButton source, monitor, roots[12], mute[10], diagnose, channels, channelMode[2][2];
    juce::Slider tolerance[2], offset[2], gain[10], pan[10];
    std::unique_ptr<TrackingPanel> filters;
    std::unique_ptr<RackPanel> rack;
    using Rect = juce::Rectangle<int>;
    Rect body, chart;
    std::vector<std::pair<Rect, juce::String>> labels;
    void place (juce::Component&, Rect);
    void item (int group, int idx, Rect area);
    float peak = -100, rms = -100, level = -100;
    bool tracking = false;
    int tab = 0, tick = 0;
};
