// VioLogic (formerly Archet, first ViolinMIDI) - plays virtual instruments from the pitch of a violin.
//
// The app listens to an audio input, follows the pitch of the violin and
// sends it as MIDI through a virtual MIDI port.

#include "Language.h"
#include "AboutPanel.h"
#include "Brand.h"
#include "LayoutCheck.h"
#include "MainComponent.h"
#include "SelfTest.h"
#include "Theme.h"
#include "Updater.h"
#include "WindowRoot.h"

#include <cstdio>
#include <cstdlib>   // std::_Exit

namespace
{
    void say (const juce::String& text)
    {
        std::printf ("%s\n", text.toRawUTF8());
        std::fflush (stdout);
    }

    /** The word that follows an option on the command line, or empty. */
    juce::String valueAfter (const juce::StringArray& arguments, const char* option)
    {
        const int index = arguments.indexOf (option);
        return index >= 0 && index + 1 < arguments.size() ? arguments[index + 1] : juce::String();
    }

    /** The app this command runs from is the installed one. Written only when state.json says
        otherwise, so a command that ends up changing nothing leaves the file as it was. */
    void noteInstalledApp()
    {
        auto state = updater::readState();
        const auto path = updater::runningBundle().getFullPathName();
        if (state.installedPath != path || state.installedVersion != updater::runningVersion())
        {
            state.installedPath = path;
            state.installedVersion = updater::runningVersion();
            updater::writeState (state);
        }
    }

    /** Commands for looking after downloaded versions without the window.
        The build's update test uses them, and they help when something is stuck.
        Returns the exit code, or -1 if the command line asks for none of them. */
    int runMaintenanceCommand (const juce::StringArray& arguments)
    {
        if (arguments.contains ("--render-icon"))
        {
            // "--render-icon file.png [size]": writes the app icon (assets/AppIcon.png comes from here)
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (valueAfter (arguments, "--render-icon"));
            const int index = arguments.indexOf ("--render-icon");
            const int size = index + 2 < arguments.size() ? juce::jlimit (16, 2048, arguments[index + 2].getIntValue()) : 1024;
            const bool ok = brand::renderIconPng (file, size);
            say (ok ? "icon written: " + file.getFullPathName() : juce::String ("could not write the icon"));
            return ok ? 0 : 1;
        }

        if (arguments.contains ("--list-versions"))
        {
            juce::Array<updater::Release> releases;
            const auto result = updater::fetchReleases (releases);
            if (result.failed())
            {
                say (result.getErrorMessage());
                return 1;
            }
            say ("running: " + updater::runningVersion());
            for (const auto& release : releases)
                say (release.version + "  " + release.date + "  " + juce::String (release.size) + " bytes  "
                     + (release.sha256.isNotEmpty() ? "sha256 " + release.sha256.substring (0, 16) : juce::String ("no checksum")));
            return 0;
        }

        if (arguments.contains ("--fetch-version"))
        {
            // "--fetch-version 1.2.0 --to file.zip" (or "latest"): the download the update button does
            const auto wanted = valueAfter (arguments, "--fetch-version");
            const auto target = juce::File::getCurrentWorkingDirectory().getChildFile (valueAfter (arguments, "--to"));

            juce::Array<updater::Release> releases;
            auto result = updater::fetchReleases (releases);
            if (result.wasOk() && releases.isEmpty())
                result = juce::Result::fail ("no published versions");

            if (result.wasOk())
            {
                updater::Release chosen;
                for (const auto& release : releases)
                    if (release.version == wanted || (wanted == "latest" && chosen.version.isEmpty()))
                        chosen = release;

                result = chosen.version.isEmpty() ? juce::Result::fail ("version " + wanted + " is not published")
                                                  : updater::download (chosen, target, nullptr);
                if (result.wasOk())
                    say ("fetched " + chosen.version + "  " + juce::String (target.getSize()) + " bytes  "
                         + (chosen.sha256.isNotEmpty() ? "checksum verified" : "no checksum published"));
            }

            if (result.failed())
                say (result.getErrorMessage());
            return result.wasOk() ? 0 : 1;
        }

        if (arguments.contains ("--install-zip"))
        {
            juce::String installed;
            const auto zip = juce::File::getCurrentWorkingDirectory().getChildFile (valueAfter (arguments, "--install-zip"));
            auto result = updater::installZip (zip, {}, installed);
            if (result.wasOk() && arguments.contains ("--select"))
            {
                noteInstalledApp();   // the app this command runs from is the installed one
                result = updater::select (installed);
            }
            say (result.wasOk() ? "installed " + installed : result.getErrorMessage());
            return result.wasOk() ? 0 : 1;
        }

        if (arguments.contains ("--switch-to-zip"))
        {
            // "--switch-to-zip <zip> [--cancel-at <percent>]": the update button's job from a local
            // file (update test). A cancel leaves state.json as it was, byte for byte.
            const auto zip = juce::File::getCurrentWorkingDirectory().getChildFile (valueAfter (arguments, "--switch-to-zip"));
            const double cancelAt = valueAfter (arguments, "--cancel-at").getDoubleValue() / 100.0;
            noteInstalledApp();

            updater::Release release;
            release.downloadUrl = juce::URL (zip).toString (false);
            release.size = zip.getSize();
            const auto result = updater::prepareSwitch (release, [cancelAt] (double fraction)
            {
                return cancelAt <= 0.0 || fraction < cancelAt;   // fraction is -1 while unpacking
            });
            say (result.wasOk() ? "selected " + updater::readState().selected : result.getErrorMessage());
            return result.wasOk() ? 0 : 1;
        }

        if (arguments.contains ("--select-version"))
        {
            const auto version = valueAfter (arguments, "--select-version");
            const auto result = updater::select (version == "none" ? juce::String() : version);
            say (result.wasOk() ? "selected " + version : result.getErrorMessage());
            return result.wasOk() ? 0 : 1;
        }

        return -1;
    }

   #if JUCE_MAC
    /** The menu macOS shows under the app's name. JUCE builds it itself (Services, Hide,
        Quit) and takes extra items for its top only together with a menu bar model, so
        this model has no menus of its own: it only brings "Ueber VioLogic". JUCE runs the
        item's action asynchronously and keeps its own copy of the menu. */
    class AppMenu final : public juce::MenuBarModel
    {
    public:
        explicit AppMenu (std::function<void()> showAbout)
        {
            juce::PopupMenu extra;
            extra.addItem (lang::tr (juce::String::fromUTF8 ("\xc3\x9c" "ber VioLogic")), std::move (showAbout));
            juce::MenuBarModel::setMacMainMenu (this, &extra);
        }

        ~AppMenu() override
        {
            juce::MenuBarModel::setMacMainMenu (nullptr);
        }

        juce::StringArray getMenuBarNames() override                        { return {}; }
        juce::PopupMenu getMenuForIndex (int, const juce::String&) override { return {}; }
        void menuItemSelected (int, int) override                           {}
    };
   #endif

    /** German texts for the standard audio settings and the app menu. JUCE builds the
        menu titles as TRANS ("Hide") + " " + name and translates the whole title again,
        so the full titles are listed. */
    void installTranslations()
    {
        const char* text =
            "language: German\n"
            "countries: de at ch\n"
            "\"Audio device type:\" = \"Treiber:\"\n"
            "\"Input:\" = \"Eingang:\"\n"
            "\"Output:\" = \"Ausgang:\"\n"
            "\"Device:\" = \"Ger\xc3\xa4t:\"\n"
            "\"Sample rate:\" = \"Abtastrate:\"\n"
            "\"Audio buffer size:\" = \"Puffergr\xc3\xb6\xc3\x9f" "e:\"\n"
            "\"Active input channels:\" = \"Aktive Eing\xc3\xa4nge:\"\n"
            "\"(no audio input channels found)\" = \"(keine Eing\xc3\xa4nge gefunden)\"\n"
            "\"Active output channels:\" = \"Aktive Ausg\xc3\xa4nge:\"\n"
            "\"(no audio output channels found)\" = \"(keine Ausg\xc3\xa4nge gefunden)\"\n"
            "\"Resets the audio interface - sometimes needed after changing a device's properties in its custom control panel\" = "
                "\"Setzt das Audio-Interface zur\xc3\xbc" "ck. Manchmal n\xc3\xb6tig, nachdem in seinen eigenen Einstellungen etwas ge\xc3\xa4ndert wurde.\"\n"
            "\"Control Panel\" = \"Treiber-Einstellungen\"\n"
            "\"Opens the device's own control panel\" = \"\xc3\x96" "ffnet die Einstellungen des Ger\xc3\xa4ts\"\n"
            "\"Reset Device\" = \"Ger\xc3\xa4t zur\xc3\xbc" "cksetzen\"\n"
            "\"Show advanced settings...\" = \"Erweiterte Einstellungen \xe2\x80\xa6\"\n"
            "\"Error when trying to open audio device!\" = \"Das Audio-Ger\xc3\xa4t lie\xc3\x9f sich nicht \xc3\xb6" "ffnen.\"\n"
            "\"none\" = \"keiner\"\n"
            "\"Test\" = \"Test\"\n"
            "\"Plays a test tone\" = \"Spielt einen Testton\"\n"
            "\"Services\" = \"Dienste\"\n"
            "\"Hide VioLogic\" = \"VioLogic ausblenden\"\n"
            "\"Hide Others\" = \"Andere ausblenden\"\n"
            "\"Show All\" = \"Alle einblenden\"\n"
            "\"Quit VioLogic\" = \"VioLogic beenden\"\n";

        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (juce::String::fromUTF8 (text), false));
    }
}

class ViolinMidiApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return brand::kName; }
    const juce::String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override             { return false; } // two would fight over the MIDI port

    void initialise (const juce::String&) override
    {
        // One copy at a time, across versions. JUCE's own lock is named after the
        // app ("juceAppLock_VioLogic"), and 1.2 to 1.5 hold "juceAppLock_Archet":
        // without this, 1.5 and 2.0 would run side by side (both on the violin input,
        // both sending on the "VioLogic" port), and opening the installed app while
        // another version runs would undo a version switch. Never rename this lock.
        if (! versionsLock.enter (0))
        {
            quitWith (0);
            return;
        }

        const auto arguments = getCommandLineParameterArray();
        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        installTranslations();
        lang::onChange ([]
        {
            if (lang::english())
                juce::LocalisedStrings::setCurrentMappings (nullptr);
            else
                installTranslations();
        });

        // "--layout-check" (2.1): lays out the main window in every configuration that matters and
        // reports what lies outside its parent, overlaps or does not fit (also part of --selftest).
        if (arguments.contains ("--layout-check"))
        {
            const auto problems = layoutcheck::run();
            for (const auto& p : problems)
                say (p.configuration + ": " + p.problem);
            say (problems.isEmpty() ? juce::String ("LAYOUT CHECK OK") : "LAYOUT CHECK: " + juce::String (problems.size()) + " problem(s)");
            quitWith (problems.isEmpty() ? 0 : 1);
            return;
        }

        if (arguments.contains ("--selftest"))
        {
            selfTest = std::make_unique<SelfTest> ([this] (int code) { quitWith (code); });
            selfTest->start();
            return;
        }

        if (const int code = runMaintenanceCommand (arguments); code >= 0)
        {
            quitWith (code);
            return;
        }

        // If another version has been chosen, it is started in our place.
        const auto startup = updater::onStartup (arguments);
        if (startup.quitNow)
        {
            quitWith (0);
            return;
        }

        // "--test-abort-start" (update test): a crash right after a downloaded copy came up.
        if (arguments.contains ("--test-abort-start") && updater::runningDownloadedCopy())
            std::_Exit (3);

        // "--write-version-to <file>": report which version came up, then leave. A good start
        // promotes a downloaded copy into "Programme" (2.1); here at once, there is no window.
        if (arguments.contains ("--write-version-to"))
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (valueAfter (arguments, "--write-version-to"));
            updater::startedSuccessfully();
            const auto promoted = updater::promoteIfDue();
            const char* outcome = "notDue";
            switch (promoted.outcome)
            {
                case updpolicy::Promotion::due:              outcome = promoted.done ? "due" : "failed"; break;
                case updpolicy::Promotion::notDue:           outcome = "notDue"; break;
                case updpolicy::Promotion::notWritable:      outcome = "notWritable"; break;
                case updpolicy::Promotion::installedRunning: outcome = "installedRunning"; break;
            }
            const bool written = file.replaceWithText (updater::runningVersion() + "\n" + updater::runningBundle().getFullPathName() + "\n"
                                                           + "promotion: " + outcome + "\n",
                                                       false, false, "\n");
            quitWith (written ? 0 : 1);
            return;
        }

        // "--no-audio" shows the window without opening an input, "--show-settings"
        // opens the settings window, "--demo" plays a melody into the displays
        // (all three for looking at the layout).
        MainComponent::Options options;
        options.openAudio = ! arguments.contains ("--no-audio");
        options.demo = arguments.contains ("--demo");
        options.showSettingsAtStart = arguments.contains ("--show-settings") || arguments.contains ("--show-mapping")
                                      || arguments.contains ("--show-diagnosis") || arguments.contains ("--show-midi-monitor");
        options.settingsPage = arguments.contains ("--show-midi-monitor") ? 5
                             : arguments.contains ("--show-mapping") ? 1
                             : arguments.contains ("--show-diagnosis") ? 3 : 0;
        options.showVoicingAtStart = arguments.contains ("--show-voicing");
        // (2.1) "--show-calibration", "-step", "-result": the wizard's intro, a step, a canned result
        options.showPanelAtStart = arguments.contains ("--show-tracking") ? 1
                                 : arguments.contains ("--show-audio") ? 2
                                 : arguments.contains ("--show-camera") ? 3
                                 : arguments.contains ("--show-calibration-step") ? 5
                                 : arguments.contains ("--show-calibration-result") ? 6
                                 : arguments.contains ("--show-calibration") ? 4 : 0;
        options.showMenuAtStart = arguments.contains ("--show-scales") ? 1 : (arguments.contains ("--show-voicings") ? 2 : 0);
        options.notice = startup.notice;
        // 2.1, for looking at the layout: "--dock" docks the camera control in fullscreen, "--page 2"
        // shows the second half of paged columns, "--camera-tab n" opens the camera window on that tab.
        options.dock = arguments.contains ("--dock");
        options.page = arguments.contains ("--page") ? juce::jlimit (0, 5, valueAfter (arguments, "--page").getIntValue() - 1) : (options.demo ? 5 : 0);
        if (arguments.contains ("--camera-tab"))
            options.cameraTab = valueAfter (arguments, "--camera-tab").getIntValue();
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), options);

        // "--fullscreen-size WxH": fullscreen as on a screen of that size (pretended, also off the Mac)
        if (arguments.contains ("--fullscreen-size"))
        {
            const auto size = juce::StringArray::fromTokens (valueAfter (arguments, "--fullscreen-size"), "x", {});
            const int w = size[0].getIntValue(), h = size[1].getIntValue();
            if (w >= 640 && h >= 480)
                mainWindow->showForcedFullscreen (w, h);
        }
       #if JUCE_MAC
        auto installMenu = [this]
        {
            appMenu.reset();
            appMenu = std::make_unique<AppMenu> ([this] { AboutPanel::show (getApplicationVersion(), mainWindow.get()); });
        };
        installMenu();
        lang::onChange ([installMenu]
        {
            if (lang::english())
                juce::LocalisedStrings::setCurrentMappings (nullptr);
            else
                installTranslations();
            installMenu();
        });
       #endif

        // "--show-about" opens "Ueber VioLogic" at start (for looking at the layout, also off the Mac).
        if (arguments.contains ("--show-about"))
            juce::Timer::callAfterDelay (700, [this] { AboutPanel::show (getApplicationVersion(), mainWindow.get()); });

        // With audio, the window reports a good start once audio and MIDI are open
        // (MainComponent::initialiseAudio); without, the window is all there is.
        if (! options.openAudio)
            updater::startedSuccessfully();
    }

    void shutdown() override
    {
        // Quitting during the start animation is neither a good start nor a failed one (2.1:
        // no promotion) - and only this version's own start counts: when quitting to switch to
        // another version, the pending start is that one's and must stay until it reports.
        if (mainWindow != nullptr && updater::readState().pending == updater::runningVersion())
            updater::startEndedEarly();

       #if JUCE_MAC
        appMenu = nullptr;
       #endif
        lang::onChange ({});
        AboutPanel::close();   // before the windows and the look go
        mainWindow = nullptr;
        selfTest = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        juce::LocalisedStrings::setCurrentMappings (nullptr);
    }

    void systemRequestedQuit() override                     { quit(); }
    void anotherInstanceStarted (const juce::String&) override {}

private:
    juce::InterProcessLock versionsLock { "juceAppLock_Archet" };   // see initialise()

    /** Ends the app from a fresh message, which also works from inside initialise(). */
    void quitWith (int code)
    {
        juce::MessageManager::callAsync ([this, code]
        {
            setApplicationReturnValue (code);
            quit();
        });
    }

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, const MainComponent::Options& options)
            : DocumentWindow (name, brand::colour::window,
                              juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
        {
            setUsingNativeTitleBar (true);
            root = new WindowRoot (options);   // the MainComponent, scaled in fullscreen (2.1)
            setContentOwned (root, true);
            setResizable (false, false);   // fullscreen is the window covering the screen (MainComponent::setFullscreen)

            juce::Point<int> topLeft;
            if (root->main().savedWindowPosition (topLeft))
                setTopLeftPosition (topLeft);
            else
                centreWithSize (getWidth(), getHeight());
            windowedPosition = getPosition();

            setVisible (true);
        }

        ~MainWindow() override
        {
            // The content is still alive here; it saves the position with the other settings
            // (the window's own, not the fullscreen one).
            root->main().rememberWindowPosition (isFullScreen() || root->isFullScreenNow() ? windowedPosition : getPosition());
        }

        /** --fullscreen-size: the content that size, laid out as fullscreen. */
        void showForcedFullscreen (int width, int height)
        {
            setContentComponentSize (width, height);
            root->setForcedFullscreen (true);
        }

        void moved() override
        {
            DocumentWindow::moved();
            if (! isFullScreen() && root != nullptr && ! root->isFullScreenNow())
                windowedPosition = getPosition();
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        WindowRoot* root = nullptr;           // owned as the content
        juce::Point<int> windowedPosition;    // the window's position outside fullscreen

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    Theme theme;   // declared first, so it outlives the windows that use it
    std::unique_ptr<MainWindow> mainWindow;
   #if JUCE_MAC
    std::unique_ptr<AppMenu> appMenu;   // "Ueber VioLogic" in the app menu
   #endif
    std::unique_ptr<SelfTest> selfTest;
};

START_JUCE_APPLICATION (ViolinMidiApplication)
