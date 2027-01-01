#include "Language.h"
#include "UpdateManager.h"

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    /** Version of the app the user starts, whichever copy is running right now. */
    juce::String installedVersion()
    {
        return updater::runningDownloadedCopy() ? updater::readState().installedVersion
                                                : updater::runningVersion();
    }

    /** The file Updater.cpp keeps the selection in (for putting it back as it was). */
    juce::File stateFile()
    {
        return updater::versionsFolder().getChildFile ("state.json");
    }
}

UpdateManager::UpdateManager() : juce::Thread ("ViolinMIDI updates")
{
}

UpdateManager::~UpdateManager()
{
    // Quitting is the same as "Abbrechen": the download stops, nothing is selected, a
    // promotion that is copying stops (its hidden half copy is removed next time).
    cancelRequested = true;
    stopThread (5000);
}

//==============================================================================
void UpdateManager::check()
{
    if (busy)
        return;

    stopThread (2000); // the previous run has reported back; make sure it has fully ended
    busy = true;
    job = Job::check;
    percent = -1;
    message.clear();
    sendChangeMessage();
    startThread();
}

void UpdateManager::startUp (bool checkForVersions)
{
    if (busy)
        return;

    // Not cleared: a notice (setNotice) stays while this runs.
    stopThread (2000);
    busy = true;
    job = Job::startUp;
    jobCheckAfterStartUp = checkForVersions;
    percent = -1;
    promoting = false;
    sendChangeMessage();
    startThread();
}

void UpdateManager::cancel()
{
    if (! busy || job != Job::switchVersion || cancelRequested)
        return;

    cancelRequested = true;
    signalThreadShouldExit();
    sendChangeMessage();
}

bool UpdateManager::isDownloading() const noexcept
{
    return busy && job == Job::switchVersion && jobNeedsDownload;
}

void UpdateManager::switchTo (const juce::String& version)
{
    if (busy)
        return;

    // Going back to the app in the Programs folder needs no download.
    const bool toInstalled = version.isEmpty() || version == installedVersion();
    jobVersion = toInstalled ? juce::String() : version;
    jobNeedsDownload = ! toInstalled && ! updater::isDownloaded (version);
    jobRelease = {};

    if (jobNeedsDownload)
    {
        for (const auto& release : list)
            if (release.version == version)
                jobRelease = release;

        if (jobRelease.downloadUrl.isEmpty())
        {
            message = "Version " + version + text (" ist nicht verf\xc3\xbc" "gbar.");
            sendChangeMessage();
            return;
        }
    }

    stopThread (2000);
    stateExistedBefore = stateFile().existsAsFile();
    stateBefore = stateExistedBefore ? stateFile().loadFileAsString() : juce::String();
    cancelRequested = false;
    busy = true;
    job = Job::switchVersion;
    percent = -1;
    message.clear();
    sendChangeMessage();
    startThread();
}

juce::String UpdateManager::availableUpdate() const
{
    if (list.isEmpty())
        return {};

    const auto& newest = list.getReference (0).version;
    return updater::compareVersions (newest, updater::runningVersion()) > 0 ? newest : juce::String();
}

juce::String UpdateManager::statusText() const
{
    if (! busy)
        return message;

    if (job == Job::startUp)
    {
        if (promoting)
            return text ("\xc3\x9c" "bernehme Version ") + updater::runningVersion() + text (" in den Programme-Ordner \xe2\x80\xa6");
        return jobCheckAfterStartUp ? text ("Suche nach neuen Versionen \xe2\x80\xa6") : message;
    }

    if (job == Job::check)
        return text ("Suche nach neuen Versionen \xe2\x80\xa6");

    if (cancelRequested)
        return text ("Wird abgebrochen \xe2\x80\xa6");

    const int p = percent.load();
    if (jobVersion.isEmpty())
        return text ("Wechsle zur installierten Version \xe2\x80\xa6");
    if (p >= 0)
        return "Lade Version " + jobVersion + text (" \xe2\x80\xa6 ") + juce::String (p) + " %";
    return "Bereite Version " + jobVersion + text (" vor \xe2\x80\xa6");
}

void UpdateManager::setNotice (const juce::String& notice)
{
    message = notice;
    sendChangeMessage();
}

//==============================================================================
void UpdateManager::run()
{
    const juce::WeakReference<UpdateManager> weak (this);

    if (job == Job::check)
    {
        juce::Array<updater::Release> found;
        const auto result = updater::fetchReleases (found);

        juce::MessageManager::callAsync ([weak, found, result]
        {
            if (auto* self = weak.get())
                self->finishCheck (found, result);
        });
        return;
    }

    if (job == Job::startUp)
    {
        // promoteIfDue asks shouldStop only while it copies and checks: that is the moment to say so.
        const auto promoted = updater::promoteIfDue ([this]
        {
            promoting = true;
            return threadShouldExit();
        });
        promoting = false;

        juce::Array<updater::Release> found;
        auto result = juce::Result::ok();
        const bool checkRan = jobCheckAfterStartUp && ! threadShouldExit();
        if (checkRan)
            result = updater::fetchReleases (found);

        juce::MessageManager::callAsync ([weak, promoted, checkRan, found, result]
        {
            if (auto* self = weak.get())
                self->finishStartUp (promoted, checkRan, found, result);
        });
        return;
    }

    // A switch: everything but the restart happens here; the selection is its last step.
    auto result = juce::Result::ok();
    const auto version = jobVersion;
    const bool selects = jobNeedsDownload;

    if (jobNeedsDownload)
    {
        result = updater::prepareSwitch (jobRelease, [this] (double fraction)
        {
            percent = fraction >= 0.0 ? juce::jlimit (0, 100, juce::roundToInt (fraction * 100.0)) : -1;
            return ! threadShouldExit();
        });
        percent = -1;
    }

    juce::MessageManager::callAsync ([weak, version, result, selects]
    {
        if (auto* self = weak.get())
            self->finishSwitch (version, result, selects);
    });
}

void UpdateManager::finishCheck (const juce::Array<updater::Release>& found, const juce::Result& result)
{
    busy = false;
    checked = true;

    if (result.wasOk())
        list = found;
    else
        message = result.getErrorMessage();

    sendChangeMessage();
}

void UpdateManager::finishStartUp (const updater::PromotionResult& promoted, bool checkRan,
                                   const juce::Array<updater::Release>& found, const juce::Result& result)
{
    busy = false;

    // A notice that is shown (a version that failed to start) stays first.
    if (promoted.message.isNotEmpty())
        message = message.isEmpty() ? promoted.message : message + " " + promoted.message;

    if (checkRan)
    {
        checked = true;
        if (result.wasOk())
            list = found;
        else if (message.isEmpty())
            message = result.getErrorMessage();
    }

    sendChangeMessage();
}

void UpdateManager::finishSwitch (const juce::String& version, const juce::Result& result, bool alreadySelected)
{
    busy = false;

    // "Abbrechen" wins up to the restart, also if the selection was made just before it arrived.
    if (cancelRequested)
    {
        cancelRequested = false;
        if (alreadySelected && result.wasOk())
            restoreSelection();
        message = text ("Update abgebrochen. Es l\xc3\xa4uft weiter Version ") + updater::runningVersion() + ".";
        sendChangeMessage();
        return;
    }

    auto outcome = result;
    if (outcome.wasOk() && ! alreadySelected)
        outcome = updater::select (version);

    if (outcome.wasOk())
    {
        outcome = updater::relaunchInto (version, {});
        if (outcome.failed())
            restoreSelection();   // the selection must not point at a version that never got started
    }

    if (outcome.failed())
    {
        message = outcome.getErrorMessage();
        sendChangeMessage();
        return;
    }

    message = version.isEmpty() ? text ("Starte die installierte Version \xe2\x80\xa6")
                                : "Starte Version " + version + text (" \xe2\x80\xa6");
    sendChangeMessage();

    if (onRestart != nullptr)
        onRestart();
}

/** Puts state.json back as it was before the switch began, with no start pending. */
void UpdateManager::restoreSelection()
{
    const auto file = stateFile();
    if (stateExistedBefore)
        file.replaceWithText (stateBefore);
    else
        file.deleteFile();

    auto state = updater::readState();
    if (state.pending.isNotEmpty())
    {
        state.pending.clear();
        state.pendingSince = 0;
        updater::writeState (state);
    }
}
