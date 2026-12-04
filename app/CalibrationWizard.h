// The window of the automatic calibration (2.1, "Einmessen", 760 x 560): the
// intro (mode, strings), one page per step with the strings, the instruction,
// the level and the progress of the take, the analysis, and the result with
// before and after, live A/B, "Zuruecksetzen", "Speichern" and "Abbrechen".
//
// It only shows the session and passes the clicks on; the session decides.
// Its own window, so it brings its own tooltips.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "CalibrationSession.h"
#include "Widgets.h"

#include <memory>
#include <vector>

class CalibrationWizard final : public juce::Component
{
public:
    static constexpr int kWidth = 760, kHeight = 560;

    explicit CalibrationWizard (CalibrationSession&);
    ~CalibrationWizard() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    /** Enter = "Weiter" on a step page. */
    bool keyPressed (const juce::KeyPress&) override;

private:
    class TakeList;      // the strings of the step, left on a step page
    class ResultTable;   // before and after, in the result page's viewport

    enum class Page { intro, step, analysis, result };

    void refresh();
    Page page() const noexcept;
    void setupButton (juce::TextButton&, const juce::String& text, const juce::String& tip, bool primary);
    void setupSegments (juce::TextButton* buttons, int count, ButtonRow&, int radioGroup,
                        const juce::StringArray& names, const juce::String& tip);
    void rebuildTable();
    void paintHeader (juce::Graphics&, Page);
    void paintStrip (juce::Graphics&, Page);
    void paintIntro (juce::Graphics&);
    void paintStep (juce::Graphics&);
    void paintAnalysis (juce::Graphics&);
    void paintResult (juce::Graphics&);
    void paintOverChildren (juce::Graphics&) override;
    void visibilityChanged() override;

    CalibrationSession& session;

    juce::TextButton cancelButton, startButton, skipButton, repeatButton, nextButton;
    juce::TextButton allPresetsButton, resetButton, saveButton, revealButton, keepButton;
    juce::TextButton examplesButton, exampleButton;   // 2.2: the intro's switch, "Beispiel anhoeren"
    juce::TextButton modeButtons[2], stringButtons[4], sideButtons[2];
    ButtonRow modeRow, stringsRow, sideRow;
    LevelMeter meter;
    std::unique_ptr<TakeList> takeList;
    std::unique_ptr<ResultTable> table;
    juce::Viewport viewport;

    Page shownPage = Page::intro;
    juce::String tableKey;                  // what the table was built from
    bool allPresetsLatched = false;         // the latch before saving
    double analysisSince = 0.0;             // ms counter when the analysis page came up
    float etaSeconds = -1.0f;

    // The wizard has a window of its own, so it brings its own tooltips.
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CalibrationWizard)
};
