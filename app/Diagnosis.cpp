#include "Language.h"
#include "Diagnosis.h"
#include "DiagnosisPage.h"

#include "Brand.h"
#include "CalibrationReport.h"
#include "DiagExport.h"
#include "Theme.h"

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    juce::String minutes (double seconds)
    {
        const int s = juce::jmax (0, (int) std::floor (seconds));
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }

    const char* kSwitchTip = "Nimmt laufend die letzten 10 Minuten auf: das Geigensignal, den Klang des Audio-Harmonizers und "
                             "die Erkennung (Tonh\xc3\xb6he, Pegel, Noten, MIDI, Einstellungen) auf einer gemeinsamen Zeitachse. "
                             "Belegt etwa 188 MB Arbeitsspeicher (bei 48 kHz). Aus: kein Speicher, keine Rechenzeit.";
    const char* kSaveTip = "Speichert die letzten (bis zu) 10 Minuten in einen neuen Ordner \xe2\x80\x9eVioLogic Diagnose \xe2\x80\xa6\xe2\x80\x9c: "
                           "Audio, Erkennungsdaten, MIDI und Einstellungen zum Weitergeben f\xc3\xbcr die Fehleranalyse. "
                           "Die Aufnahme l\xc3\xa4uft dabei weiter.";
}

DiagnosisRecorder::DiagnosisRecorder() = default;

DiagnosisRecorder::~DiagnosisRecorder()
{
    cancelPendingUpdate();
    alive.reset();   // a result still on its way to the message thread is dropped
    if (exporter.joinable())
        exporter.join();
    retire();
}

void DiagnosisRecorder::setEnabled (bool on)
{
    if (on == enabled)
        return;
    enabled = on;
    if (on)
    {
        // the settings in force get a version now, the audio thread stamps it from its next block
        lastVersion = log.note (lastSettings, 0);
        if (onVersion != nullptr)
            onVersion (lastVersion);
        allocate();
    }
    else
    {
        retire();
    }
    if (onSwitched != nullptr)
        onSwitched (on);
}

uint32_t DiagnosisRecorder::noteSettings (const vm::Settings& s) noexcept
{
    lastSettings = s;
    if (! enabled)
        return lastVersion;
    try
    {
        const int64_t position = owner != nullptr ? owner->recorded() : 0;
        lastVersion = log.note (s, position);
        if (owner != nullptr && rate > 0.0)   // what no snapshot can reach any more
            log.prune (position - (int64_t) std::ceil ((vm::diag::kWindowSec + vm::diag::kGuardSec) * rate));
    }
    catch (...)
    {
    }
    return lastVersion;
}

void DiagnosisRecorder::deviceStarting (double sampleRate, int hop, int buffer, const juce::String& input,
                                        const juce::String& output)
{
    const bool same = owner != nullptr && std::abs (sampleRate - rate) < 0.5 && hop == hopSamples;
    rate = sampleRate;
    hopSamples = hop;
    bufferSize = buffer;
    inputName = input;
    outputName = output;
    if (! enabled)
        return;
    if (same)
    {
        pendingStart.store (buffer);   // the same recording goes on; the start is marked
        return;
    }
    // Another rate: not one more sample into the old rings. No callback runs now; the new rings
    // are allocated on the message thread.
    live.store (nullptr);
    triggerAsyncUpdate();
}

void DiagnosisRecorder::handleAsyncUpdate()
{
    if (enabled && live.load() == nullptr)
        allocate();
}

void DiagnosisRecorder::allocate()
{
    retire();
    if (! enabled || rate <= 0.0 || hopSamples <= 0)
        return;   // the device has not started yet: deviceStarting() comes back here

    vm::diag::Recorder::Layout layout;
    layout.sampleRate = rate;
    layout.hopSamples = hopSamples;
    try
    {
        auto recorder = std::make_shared<vm::diag::Recorder>();
        recorder->allocate (layout);   // zero-filled here, not page by page on the audio thread
        owner = std::move (recorder);
        allocationFailed = false;
    }
    catch (const std::bad_alloc&)
    {
        allocationFailed = true;
        return;
    }
    log.restart();
    pendingStart.store (bufferSize);
    live.store (owner.get());
}

void DiagnosisRecorder::retire()
{
    live.store (nullptr);
    while (inside.load())   // the audio thread finishes its block with the old one
        std::this_thread::yield();
    owner.reset();          // freed now, or by an export still writing its copy
}

vm::diag::Recorder* DiagnosisRecorder::enter() noexcept
{
    inside.store (true);   // sequentially consistent with retire(): it sees this, or we see its null
    vm::diag::Recorder* const recorder = live.load();
    if (recorder == nullptr)
        inside.store (false);
    return recorder;
}

double DiagnosisRecorder::recordedSeconds() const
{
    if (owner == nullptr || rate <= 0.0)
        return 0.0;
    return juce::jmin (vm::diag::kWindowSec, (double) owner->recorded() / rate);
}

size_t DiagnosisRecorder::memoryBytes() const
{
    return owner != nullptr ? owner->bytes() : 0;
}

juce::String DiagnosisRecorder::statusText() const
{
    if (saving.load())
        return text ("Speichert \xe2\x80\xa6 ") + juce::String (juce::roundToInt (progress.load() * 100.0f)) + " %";
    if (! enabled)
        return text ("Aus \xe2\x80\x93 belegt keinen Arbeitsspeicher.");
    if (allocationFailed)
        return text ("Nicht genug Arbeitsspeicher f\xc3\xbcr die Aufnahme.");
    if (owner == nullptr)
        return text ("Wartet auf das Audio-Interface.");
    return text ("Nimmt auf: ") + minutes (recordedSeconds()) + text (" von 10:00 \xc2\xb7 ")
         + juce::String (juce::roundToInt ((double) memoryBytes() / 1.0e6)) + text (" MB Arbeitsspeicher");
}

//==============================================================================
void DiagnosisRecorder::save (juce::Component* near)
{
    if (saving.load())
        return;
    if (! isRecording() || recordedSeconds() <= 0.0)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle (text ("Diagnose speichern"))
                                          .withMessage (enabled ? text ("Es ist noch nichts aufgenommen.")
                                                                : text ("Die Diagnose-Aufnahme ist aus. Schalte sie unter Einstellungen "
                                                                        "\xe2\x86\x92 Diagnose ein: Sie nimmt dann laufend die letzten "
                                                                        "10 Minuten auf."))
                                          .withButton ("OK", 0)
                                          .withAssociatedComponent (near),
                                      nullptr);
        return;
    }

    const juce::File start = lastParent.isDirectory() ? lastParent
                                                      : juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    chooser = std::make_unique<juce::FileChooser> (text ("Ordner f\xc3\xbcr die Diagnose w\xc3\xa4hlen"), start, juce::String(), true);
    std::weak_ptr<bool> token = alive;
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this, token] (const juce::FileChooser& fc)
                          {
                              if (token.expired())
                                  return;
                              const juce::File parent = fc.getResult();
                              if (parent != juce::File() && parent.isDirectory())
                                  startExport (parent);
                          });
}

void DiagnosisRecorder::startExport (const juce::File& parent)
{
    if (saving.load() || owner == nullptr)
        return;
    if (exporter.joinable())
        exporter.join();
    lastParent = parent;

    vm::diag::ExportInfo info;
    info.appVersion = JUCE_APPLICATION_VERSION_STRING;
    info.created = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S").toStdString();
    info.inputDevice = inputName.toStdString();
    info.outputDevice = outputName.toStdString();
    info.bufferSize = bufferSize;
    info.midiPort = midiPort.toStdString();
    const std::string parentPath = parent.getFullPathName().toStdString();
    const std::string name = ("VioLogic Diagnose " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S")).toStdString();

    saving.store (true);
    progress.store (0.0f);
    std::shared_ptr<vm::diag::Recorder> recorder = owner;   // kept alive by this job if the switch goes off
    std::weak_ptr<bool> token = alive;
    // 2.3: the export's own settings history, taken here on the message thread, where a new recording
    // (switched off and on, a device restart) starts the shared one anew (SettingsLog::restart)
    auto settingsCopy = std::make_shared<vm::diag::SettingsLog>();
    settingsCopy->assign (log);

    // Off the audio thread and the message thread: the copy takes a few hundredths of a second
    // while the recording goes on (DiagRing.h), writing takes a second or two.
    exporter = std::thread ([this, recorder, settingsCopy, info, parentPath, name, token]
    {
        std::string error, folder;
        double seconds = 0.0;
        bool ok = false;
        {
            const vm::diag::Snapshot snapshot = recorder->snapshot();
            settingsCopy->appendNewer (log);   // what was handed over until the snapshot
            seconds = snapshot.seconds();
            if (snapshot.length() > 0)
            {
                folder = vm::calib::detail::uniqueFolder (parentPath, name);
                ok = vm::diag::writeFolder (folder, snapshot, *settingsCopy, info, error, &progress);
            }
            else
            {
                error = "nothing recorded";
            }
        }   // the copy is freed here

        juce::MessageManager::callAsync ([this, token, ok, folder, error, seconds]
        {
            if (token.expired())
                return;
            saving.store (false);
            juce::MessageBoxOptions box = juce::MessageBoxOptions()
                                              .withIconType (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon)
                                              .withTitle (ok ? text ("Diagnose gespeichert") : text ("Diagnose nicht gespeichert"));
            if (ok)
            {
                juce::AlertWindow::showAsync (box.withMessage (text ("Die letzten ") + minutes (seconds) + text (" Minuten liegen in\n")
                                                               + juce::String::fromUTF8 (folder.c_str()))
                                                 .withButton (text ("Im Finder zeigen"), 1)
                                                 .withButton ("OK", 0),
                                              [folder] (int result)
                                              {
                                                  if (result == 1)
                                                      juce::File (juce::String::fromUTF8 (folder.c_str())).revealToUser();
                                              });
            }
            else
            {
                juce::AlertWindow::showAsync (box.withMessage (text ("Der Ordner konnte nicht geschrieben werden (")
                                                               + juce::String::fromUTF8 (error.c_str()) + ").")
                                                 .withButton ("OK", 0),
                                              nullptr);
            }
        });
    });
}

//==============================================================================
DiagnosisPage::DiagnosisPage (DiagnosisRecorder& r) : recorder (r)
{
    title.setText (text ("Diagnose-Aufnahme (10 min)"), juce::dontSendNotification);
    title.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    title.setTooltip (text (kSwitchTip));
    addAndMakeVisible (title);

    for (auto* b : { &offButton, &onButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (23);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (text (kSwitchTip));
        b->onClick = [this]
        {
            recorder.setEnabled (onButton.getToggleState());
            refresh();
        };
        switchRow.add (*b);
    }
    offButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    onButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    setSwitchStyle (switchRow, SwitchStyle::status);
    addAndMakeVisible (switchRow);

    status.setColour (juce::Label::textColourId, brand::colour::secondary);
    status.setFont (juce::Font (juce::FontOptions (13.0f)));
    status.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (status);

    explanation.setText (text ("VioLogic nimmt im Hintergrund laufend die letzten 10 Minuten auf: das Signal der Geige, den Klang "
                               "des Audio-Harmonizers und die Erkennung (Tonh\xc3\xb6he, Pegel, Noten, gesendetes MIDI und "
                               "Einstellungen), alles auf derselben Zeitachse.\n\n"
                               "Ist dir ein Fehler aufgefallen, dr\xc3\xbc" "cke \xe2\x80\x9e" "Diagnose speichern \xe2\x80\xa6\xe2\x80\x9c "
                               "(auch unten im Hauptfenster). Der Ordner enth\xc3\xa4lt Audio (WAV), Erkennungsdaten und MIDI (CSV, MID) "
                               "und die Einstellungen und l\xc3\xa4sst sich zur Fehleranalyse weitergeben.\n\n"
                               "Aus: Es wird nichts aufgenommen und kein Arbeitsspeicher belegt."),
                         juce::dontSendNotification);
    explanation.setFont (juce::Font (juce::FontOptions (13.0f)));
    explanation.setJustificationType (juce::Justification::topLeft);
    explanation.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (explanation);

    saveButton.setButtonText (text ("Diagnose speichern \xe2\x80\xa6"));
    saveButton.setTooltip (text (kSaveTip));
    saveButton.setWantsKeyboardFocus (false);
    saveButton.onClick = [this] { recorder.save (this); };
    addAndMakeVisible (saveButton);

    refresh();
    startTimerHz (2);
}

void DiagnosisPage::timerCallback()
{
    refresh();
}

void DiagnosisPage::refresh()
{
    const bool on = recorder.isEnabled();
    if (onButton.getToggleState() != on)
    {
        onButton.setToggleState (on, juce::dontSendNotification);
        offButton.setToggleState (! on, juce::dontSendNotification);
    }
    else if (! on && ! offButton.getToggleState())
    {
        offButton.setToggleState (true, juce::dontSendNotification);
    }
    const auto line = recorder.statusText();
    if (status.getText() != line)
        status.setText (line, juce::dontSendNotification);
    saveButton.setEnabled (on && ! recorder.isSaving());
}

void DiagnosisPage::resized()
{
    auto area = getLocalBounds().reduced (16, 0);
    area.removeFromTop (16);
    auto row = area.removeFromTop (28);
    switchRow.setBounds (row.removeFromRight (110));
    row.removeFromRight (12);
    title.setBounds (row);
    area.removeFromTop (6);
    status.setBounds (area.removeFromTop (22));
    area.removeFromTop (10);
    auto bottom = area.removeFromBottom (28 + 16).withTrimmedBottom (16);
    saveButton.setBounds (bottom.removeFromLeft (200));
    area.removeFromBottom (8);
    explanation.setBounds (area.withHeight (juce::jmin (area.getHeight(), 200)));
}
