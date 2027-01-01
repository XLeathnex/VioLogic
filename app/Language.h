// Display strings live here. Device identifiers, profile names, filenames,
// command IDs, persisted settings and the audio callback stay independent.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lang
{
void english (bool useEnglish);
bool english() noexcept;
juce::String tr (const juce::String& source);
void translateTree (juce::Component& root);
void keepText (juce::Component& control);
void keepItems (juce::ComboBox& control, int firstUserId, int lastUserId);
void onChange (std::function<void()> callback);
}
