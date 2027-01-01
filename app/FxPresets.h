// Named effect chains have their own files and never replace the instrument.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace vm { struct Settings; }

class FxPresets final : public juce::Component
{
public:
    enum class Kind { chain, hall, grains };
    FxPresets (const juce::File& appFolder, vm::Settings& liveSettings, std::function<void()> changed,
               Kind kind = Kind::chain);
    void showSlot (int index);
    void sync();
    void resized() override;
    static bool selfTest (const juce::File& temporaryFolder);

private:
    struct Entry
    {
        juce::File file;
        juce::String label;
        std::vector<double> values;
    };

    Kind kind;
    int slot = -1;
    juce::File folder;
    vm::Settings& live;
    std::function<void()> onChange;
    juce::TextButton choose, save, more;
    int factoryIndex = -1;
    Entry selected;

    std::vector<Entry> list() const;
    bool modified() const;
    bool correctSlot() const;
    std::vector<double> capture() const;
    void applySingle (vm::Settings&) const;
    bool store (juce::String label, const juce::File& file, bool renameOnly);
    bool removeSelected();
    void load (Entry);
    void loadFactory (int index);
    void menu();
    void actions();
    void requestName (bool renameOnly);
    void confirm (bool deleting);
    void problem (const juce::String& message);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxPresets)
};
