// 2.3: the "Diagnose" page of the settings window (Diagnosis.cpp).
#pragma once

#include "Diagnosis.h"
#include "Widgets.h"

/** The "Diagnose" page of the settings window: the switch, what it holds, and the save button. */
class DiagnosisPage final : public juce::Component,
                            private juce::Timer
{
public:
    explicit DiagnosisPage (DiagnosisRecorder&);

    void resized() override;

private:
    void timerCallback() override;
    void refresh();

    DiagnosisRecorder& recorder;
    juce::Label title, status, explanation;
    juce::TextButton offButton { "Aus" }, onButton { "An" }, saveButton;
    ButtonRow switchRow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DiagnosisPage)
};
