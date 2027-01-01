#include "Language.h"
#include "Updater.h"

#include <juce_cryptography/juce_cryptography.h>

#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <fcntl.h>
 #include <signal.h>
 #include <spawn.h>
 #include <sys/stat.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

#if JUCE_MAC
 #include <crt_externs.h>
 #include <libproc.h>
#endif

namespace updater
{

namespace
{
    constexpr const char* kRepository = "XLeathnex/VioLogic";
    constexpr const char* kAssetName  = "ViolinMIDI-macOS.zip";
    constexpr const char* kManifestName = "versions.json";
    constexpr const char* kBundleId   = "app.violinmidi.ViolinMIDI";
    constexpr const char* kBundleName = "ViolinMIDI.app";

    // Beside the installed app while it is replaced (hidden; removed at the next promotion).
    constexpr const char* kIncomingPrefix = ".VioLogic-incoming-";
    constexpr const char* kOldPrefix      = ".VioLogic-old-";

    // The first version whose installed app has the safe fallback (spec 1.1).
    constexpr const char* kFirstSafeVersion = "2.1.0";

    // Downloaded versions are app bundles started with the system's own tools,
    // which only exist on the Mac. Everything still compiles everywhere.
    bool supported() noexcept
    {
       #if JUCE_MAC
        return true;
       #else
        return false;
       #endif
    }

    int processId()
    {
       #if JUCE_WINDOWS
        return (int) _getpid();
       #else
        return (int) getpid();
       #endif
    }

    juce::String text (const char* utf8)          { return lang::tr (juce::String::fromUTF8 (utf8)); }
    juce::String text (const std::string& utf8)   { return juce::String::fromUTF8 (utf8.c_str(), (int) utf8.size()); }

    juce::File infoPlist (const juce::File& bundle)    { return bundle.getChildFile ("Contents/Info.plist"); }
    juce::File executableIn (const juce::File& bundle) { return bundle.getChildFile ("Contents/MacOS/ViolinMIDI"); }
    juce::File stateFile()                              { return versionsFolder().getChildFile ("state.json"); }
    juce::File historyFile()                            { return versionsFolder().getChildFile ("started.json"); }
    juce::int64 nowSeconds()                            { return juce::Time::currentTimeMillis() / 1000; }

    /** A path from a state file; anything that is not absolute is no file at all. */
    juce::File fileAt (const juce::String& path)
    {
        return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    }

    /** Reads one string value from an Info.plist. */
    juce::String plistValue (const juce::File& plist, const juce::String& key)
    {
        if (auto xml = juce::parseXML (plist))
            if (auto* dict = xml->getChildByName ("dict"))
                for (auto* e = dict->getFirstChildElement(); e != nullptr; e = e->getNextElement())
                    if (e->hasTagName ("key") && e->getAllSubText().trim() == key)
                        if (auto* value = e->getNextElement())
                            return value->getAllSubText().trim();
        return {};
    }

    juce::String versionOf (const juce::File& bundle)   { return plistValue (infoPlist (bundle), "CFBundleShortVersionString"); }

   #if ! JUCE_WINDOWS
    char** environment()
    {
       #if JUCE_MAC
        return *_NSGetEnviron();   // an app has no direct access to `environ` on the Mac
       #else
        return environ;
       #endif
    }
   #endif

    juce::String shellQuote (const juce::String& s)
    {
        return "'" + s.replace ("'", "'\\''") + "'";
    }

    /** Runs a system tool and waits for it, at most two minutes. True if it exits with 0 (a tool
        that is killed by a signal is a failure). `shouldStop` is asked while it runs; a true
        answer ends the tool at once. */
    bool runTool (const juce::String& tool, const juce::StringArray& parameters,
                  const std::function<bool()>& shouldStop = nullptr)
    {
       #if JUCE_WINDOWS
        juce::StringArray arguments;
        arguments.add (tool);
        arguments.addArray (parameters);
        juce::ChildProcess process;
        if (! process.start (arguments, 0))
            return false;
        while (! process.waitForProcessToFinish (100))
            if (shouldStop != nullptr && shouldStop())
            {
                process.kill();
                return false;
            }
        return process.getExitCode() == 0;
       #else
        std::vector<std::string> arguments { tool.toStdString() };
        for (const auto& p : parameters)
            arguments.push_back (p.toStdString());
        std::vector<char*> argv;
        for (auto& a : arguments)
            argv.push_back (a.data());
        argv.push_back (nullptr);

        // Nothing is read from the tool, so it writes into nothing and can never block on a pipe.
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init (&actions);
        posix_spawn_file_actions_addopen (&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen (&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen (&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
        pid_t child = 0;
        const int spawned = posix_spawn (&child, arguments[0].c_str(), &actions, nullptr, argv.data(), environment());
        posix_spawn_file_actions_destroy (&actions);
        if (spawned != 0)
            return false;

        const double deadline = juce::Time::getMillisecondCounterHiRes() + 120000.0;
        for (;;)
        {
            int status = 0;
            const pid_t done = waitpid (child, &status, WNOHANG);
            if (done == child)
                return WIFEXITED (status) && WEXITSTATUS (status) == 0;
            if (done < 0 && errno != EINTR)
                return false;

            if ((shouldStop != nullptr && shouldStop()) || juce::Time::getMillisecondCounterHiRes() > deadline)
            {
                kill (child, SIGKILL);
                waitpid (child, &status, 0);
                return false;
            }
            juce::Thread::sleep (20);
        }
       #endif
    }

    /** Starts an app bundle once this process has ended. Two copies running
        at the same moment would fight over the MIDI port and the single-instance lock. */
    bool launchAfterExit (const juce::File& bundle, const juce::StringArray& commandLine)
    {
        if (! supported() || bundle == juce::File())
            return false;

        juce::String command;
        command << "(while kill -0 " << processId() << " 2>/dev/null; do /bin/sleep 0.2; done; "
                << "/usr/bin/open -n " << shellQuote (bundle.getFullPathName());

        if (! commandLine.isEmpty())
        {
            command << " --args";
            for (const auto& argument : commandLine)
                command << " " << shellQuote (argument);
        }

        command << ") >/dev/null 2>&1 &";
        return std::system (command.toRawUTF8()) == 0;
    }

    //==========================================================================
    // state.json and started.json. Both are written by reading the file first and replacing only
    // the keys this version knows, so the keys of later versions survive a visit.

    juce::var readObject (const juce::File& file)
    {
        auto value = juce::JSON::parse (file);
        return value.isObject() ? value : juce::var (new juce::DynamicObject());
    }

    bool writeObject (const juce::File& file, const juce::var& object)
    {
        file.getParentDirectory().createDirectory();
        return file.replaceWithText (juce::JSON::toString (object));
    }

    std::string stringOf (const juce::var& object, const char* key)  { return object.getProperty (key, {}).toString().toStdString(); }
    long long numberOf (const juce::var& object, const char* key)    { return (juce::int64) object.getProperty (key, 0); }

    std::string validVersionOrEmpty (const std::string& v)
    {
        return isValidVersion (text (v)) ? v : std::string();
    }

    updpolicy::State readFullState()
    {
        const auto o = readObject (stateFile());
        updpolicy::State s;
        s.selected              = validVersionOrEmpty (stringOf (o, "selected"));
        s.chosenWithInstalled   = stringOf (o, "chosenWithInstalled");
        s.installedPath         = stringOf (o, "installedPath");
        s.installedVersion      = stringOf (o, "installedVersion");
        s.pending               = validVersionOrEmpty (stringOf (o, "pending"));
        s.pendingSince          = numberOf (o, "pendingSince");
        s.chosenWithInstalledId = stringOf (o, "chosenWithInstalledId");
        s.installedId           = stringOf (o, "installedId");
        s.launchedVersion       = validVersionOrEmpty (stringOf (o, "launchedVersion"));
        s.launchedAt            = numberOf (o, "launchedAt");
        s.failedStarts          = juce::jlimit (0, updpolicy::kStrikes, (int) numberOf (o, "failedStarts"));
        s.notice                = stringOf (o, "notice");
        return s;
    }

    bool writeFullState (const updpolicy::State& s)
    {
        auto o = readObject (stateFile());
        auto* d = o.getDynamicObject();
        d->setProperty ("selected", text (s.selected));
        d->setProperty ("chosenWithInstalled", text (s.chosenWithInstalled));
        d->setProperty ("installedPath", text (s.installedPath));
        d->setProperty ("installedVersion", text (s.installedVersion));
        d->setProperty ("pending", text (s.pending));
        d->setProperty ("pendingSince", (juce::int64) s.pendingSince);
        d->setProperty ("chosenWithInstalledId", text (s.chosenWithInstalledId));
        d->setProperty ("installedId", text (s.installedId));
        d->setProperty ("launchedVersion", text (s.launchedVersion));
        d->setProperty ("launchedAt", (juce::int64) s.launchedAt);
        d->setProperty ("failedStarts", s.failedStarts);
        d->setProperty ("notice", text (s.notice));
        return writeObject (stateFile(), o);
    }

    bool sameState (const updpolicy::State& a, const updpolicy::State& b)
    {
        return a.selected == b.selected && a.chosenWithInstalled == b.chosenWithInstalled && a.installedPath == b.installedPath
            && a.installedVersion == b.installedVersion && a.pending == b.pending && a.pendingSince == b.pendingSince
            && a.chosenWithInstalledId == b.chosenWithInstalledId && a.installedId == b.installedId
            && a.launchedVersion == b.launchedVersion && a.launchedAt == b.launchedAt && a.failedStarts == b.failedStarts
            && a.notice == b.notice;
    }

    std::map<std::string, long long> timesIn (const juce::var& object)
    {
        std::map<std::string, long long> times;
        if (const auto* d = object.getDynamicObject())
            for (const auto& p : d->getProperties())
                if (isValidVersion (p.name.toString()) && (p.value.isInt() || p.value.isInt64() || p.value.isDouble()))
                    times[p.name.toString().toStdString()] = (juce::int64) p.value;
        return times;
    }

    juce::var timesVar (const std::map<std::string, long long>& times)
    {
        auto* d = new juce::DynamicObject();
        for (const auto& [version, at] : times)
            d->setProperty (text (version), (juce::int64) at);
        return juce::var (d);
    }

    updpolicy::History readHistory()
    {
        const auto o = readObject (historyFile());
        updpolicy::History h;
        h.good = timesIn (o.getProperty ("good", {}));
        h.failed = timesIn (o.getProperty ("failed", {}));
        return h;
    }

    bool writeHistory (const updpolicy::History& h)
    {
        auto o = readObject (historyFile());
        auto* d = o.getDynamicObject();
        d->setProperty ("format", 1);
        d->setProperty ("good", timesVar (h.good));
        d->setProperty ("failed", timesVar (h.failed));
        return writeObject (historyFile(), o);
    }

    /** started.json remembers per key which version's notice was shown: true the first time for `version`. */
    bool firstNoticeFor (const char* key, const juce::String& version)
    {
        auto o = readObject (historyFile());
        if (o.getProperty (key, {}).toString() == version)
            return false;
        o.getDynamicObject()->setProperty (key, version);
        writeObject (historyFile(), o);
        return true;
    }

    //==========================================================================
    /** Leftovers of an update that was cut short (quit, crash). The single-instance lock is held,
        so no other VioLogic can be writing them right now. */
    void removeVersionLeftovers()
    {
        const auto folder = versionsFolder();
        for (const auto& f : folder.findChildFiles (juce::File::findDirectories, false, "incoming-*"))
            f.deleteRecursively();
        for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, "download-*.zip"))
            f.deleteFile();
    }

    /** Leftovers of a promotion beside the installed app, unless something runs from them. */
    void removeProgramsLeftovers (const juce::File& parent)
    {
        for (const char* prefix : { kIncomingPrefix, kOldPrefix })
            for (const auto& f : parent.findChildFiles (juce::File::findDirectories, false, juce::String (prefix) + "*.app"))
                if (! processRunsFrom (f) && ! f.deleteRecursively())
                    f.moveToTrash();
    }

    bool ownedByThisUser (const juce::File& f)
    {
       #if JUCE_WINDOWS
        juce::ignoreUnused (f);
        return true;
       #else
        struct stat info {};
        return ::stat (f.getFullPathName().toRawUTF8(), &info) == 0 && info.st_uid == getuid();
       #endif
    }

    /** Puts `incoming` in the place of `installed`: atomically where the file system can (APFS),
        else with two renames that are undone if the second fails. Returns where the old app is
        now, or no file if nothing was changed. */
    juce::File swapIntoPlace (const juce::File& incoming, const juce::File& installed, const juce::File& spare)
    {
        const auto from = incoming.getFullPathName(), to = installed.getFullPathName(), aside = spare.getFullPathName();

       #if JUCE_MAC
        if (renamex_np (from.toRawUTF8(), to.toRawUTF8(), RENAME_SWAP) == 0)
            return incoming;   // the swap leaves the old app at the incoming path
        if (errno != ENOTSUP && errno != EINVAL)
            return {};         // refused (permissions, app protection): nothing changed
       #endif

        if (std::rename (to.toRawUTF8(), aside.toRawUTF8()) != 0)
            return {};
        if (std::rename (from.toRawUTF8(), to.toRawUTF8()) != 0)
        {
            std::rename (aside.toRawUTF8(), to.toRawUTF8());
            return {};
        }
        return spare;
    }

    /** The steps of promoteIfDue once it is due: copy, verify, swap, record, tidy up. Empty on
        success, else why not. `running` is set when a process from the installed app turned up. */
    juce::String replaceInstalledApp (const juce::File& installed, const juce::String& me,
                                      const std::function<bool()>& shouldStop, bool& running)
    {
        const auto parent = installed.getParentDirectory();
        removeProgramsLeftovers (parent);

        const auto tag = juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
        const auto incoming = parent.getChildFile (kIncomingPrefix + tag + ".app");
        const auto spare = parent.getChildFile (kOldPrefix + tag + ".app");

        if (! runTool ("/usr/bin/ditto", { runningBundle().getFullPathName(), incoming.getFullPathName() }, shouldStop))
        {
            incoming.deleteRecursively();
            return text ("die Kopie lie\xc3\x9f sich nicht anlegen");
        }

        const bool verified = versionOf (incoming) == me
                           && plistValue (infoPlist (incoming), "CFBundleIdentifier") == kBundleId
                           && executableIn (incoming).existsAsFile()
                           && runTool ("/usr/bin/codesign", { "--verify", "--deep", "--strict", incoming.getFullPathName() }, shouldStop);
        if (! verified)
        {
            incoming.deleteRecursively();
            return text ("die Kopie ist unvollst\xc3\xa4ndig");
        }

        // The copy took a moment: look again.
        if (processRunsFrom (installed))
        {
            incoming.deleteRecursively();
            running = true;
            return text ("sie l\xc3\xa4uft gerade");
        }

        const auto old = swapIntoPlace (incoming, installed, spare);
        if (old == juce::File())
        {
            incoming.deleteRecursively();
            return text ("macOS l\xc3\xa4sst das Ersetzen nicht zu");
        }

        // A crash right here is harmless: the next start sees chosenWithInstalled != the new
        // installed version and simply runs it.
        auto s = readFullState();
        s.installedVersion = me.toStdString();
        s.installedId = bundleIdentity (installed).toStdString();
        s.selected.clear();          // the installed app is this version now: it runs itself
        s.pending.clear();
        s.pendingSince = 0;
        s.failedStarts = 0;
        s.chosenWithInstalled = s.installedVersion;
        s.chosenWithInstalledId = s.installedId;
        writeFullState (s);

        if (! processRunsFrom (old) && ! old.deleteRecursively())
            old.moveToTrash();   // or it is removed as a leftover next time

        // So that the Dock and the Finder show the new version (the result does not matter).
        runTool ("/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister",
                 { "-f", installed.getFullPathName() }, shouldStop);
        return {};
    }

    /** installZip with a way to stop while unpacking and checking. */
    juce::Result unpackVersion (const juce::File& zip, const juce::String& expectedVersion, juce::String& installedVersion,
                                const std::function<bool()>& shouldStop)
    {
        if (! supported())
            return juce::Result::fail (text ("Versionen lassen sich nur auf dem Mac wechseln."));

        const auto folder = versionsFolder();
        folder.createDirectory();

        // Unpack next to the final place, so the last step is a plain rename.
        const auto incoming = folder.getChildFile ("incoming-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        struct Cleanup
        {
            juce::File folderToRemove;
            ~Cleanup() { folderToRemove.deleteRecursively(); }
        } cleanup { incoming };

        if (! incoming.createDirectory())
            return juce::Result::fail ("Der Ordner " + folder.getFullPathName() + text (" ist nicht beschreibbar."));

        if (! runTool ("/usr/bin/ditto", { "-x", "-k", zip.getFullPathName(), incoming.getFullPathName() }, shouldStop))
            return juce::Result::fail (shouldStop != nullptr && shouldStop() ? text ("Abgebrochen.")
                                                                             : text ("Das Archiv lie\xc3\x9f sich nicht entpacken."));

        const auto bundle = incoming.getChildFile (kBundleName);
        if (! executableIn (bundle).existsAsFile())
            return juce::Result::fail (text ("Das Archiv enth\xc3\xa4lt keine VioLogic-App."));

        if (plistValue (infoPlist (bundle), "CFBundleIdentifier") != kBundleId)
            return juce::Result::fail (text ("Das Archiv enth\xc3\xa4lt eine andere App."));

        const auto version = versionOf (bundle);
        if (! isValidVersion (version) || (expectedVersion.isNotEmpty() && version != expectedVersion))
            return juce::Result::fail (text ("Das Archiv enth\xc3\xa4lt nicht die erwartete Version."));

        // The copy that is running must stay as it is.
        if (version == runningVersion() && runningDownloadedCopy())
        {
            installedVersion = version;
            return juce::Result::ok();
        }

        runTool ("/usr/bin/xattr", { "-dr", "com.apple.quarantine", bundle.getFullPathName() });

        if (! runTool ("/usr/bin/codesign", { "--verify", "--deep", "--strict", bundle.getFullPathName() }, shouldStop))
            return juce::Result::fail (shouldStop != nullptr && shouldStop()
                                           ? text ("Abgebrochen.")
                                           : text ("Die geladene App ist besch\xc3\xa4" "digt (Signatur ung\xc3\xbcltig)."));

        const auto destination = folder.getChildFile (version);
        if (destination.exists() && ! destination.deleteRecursively())
            return juce::Result::fail ("Die vorhandene Kopie von Version " + version + text (" lie\xc3\x9f sich nicht ersetzen."));

        if (! incoming.moveFileTo (destination))
            return juce::Result::fail ("Version " + version + text (" lie\xc3\x9f sich nicht ablegen."));

        installedVersion = version;
        return juce::Result::ok();
    }
}

//==============================================================================
bool isValidVersion (const juce::String& version)
{
    // Version names become folder names, so nothing but digits and dots gets through.
    return version.isNotEmpty()
        && version.length() <= 24
        && version.containsOnly ("0123456789.")
        && juce::CharacterFunctions::isDigit (version[0])
        && ! version.contains ("..")
        && ! version.endsWithChar ('.');
}

int compareVersions (const juce::String& a, const juce::String& b)
{
    return updpolicy::compareVersions (a.toStdString(), b.toStdString());
}

juce::File runningBundle()
{
    return juce::File::getSpecialLocation (juce::File::currentApplicationFile);
}

juce::String runningVersion()
{
    // On the Mac the bundle says which version it is; elsewhere there is no bundle.
    const auto fromBundle = versionOf (runningBundle());
    if (isValidVersion (fromBundle))
        return fromBundle;

    return JUCE_APPLICATION_VERSION_STRING;
}

juce::File versionsFolder()
{
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Application Support/ViolinMIDI/Versions");
   #else
    return base.getChildFile ("ViolinMIDI/Versions");
   #endif
}

juce::File bundleFor (const juce::String& version)
{
    return versionsFolder().getChildFile (version).getChildFile (kBundleName);
}

bool isDownloaded (const juce::String& version)
{
    return isValidVersion (version) && executableIn (bundleFor (version)).existsAsFile();
}

bool runningDownloadedCopy()
{
    return runningBundle().isAChildOf (versionsFolder());
}

//==============================================================================
State readState()
{
    const auto full = readFullState();
    State s;
    s.selected            = text (full.selected);
    s.chosenWithInstalled = text (full.chosenWithInstalled);
    s.installedPath       = text (full.installedPath);
    s.installedVersion    = text (full.installedVersion);
    s.pending             = text (full.pending);
    s.pendingSince        = full.pendingSince;
    return s;
}

bool writeState (const State& s)
{
    // Only 2.0's six keys; the others (2.1's and later ones) stay as they are in the file.
    auto o = readObject (stateFile());
    auto* d = o.getDynamicObject();
    d->setProperty ("selected", s.selected);
    d->setProperty ("chosenWithInstalled", s.chosenWithInstalled);
    d->setProperty ("installedPath", s.installedPath);
    d->setProperty ("installedVersion", s.installedVersion);
    d->setProperty ("pending", s.pending);
    d->setProperty ("pendingSince", s.pendingSince);
    return writeObject (stateFile(), o);
}

//==============================================================================
Startup onStartup (const juce::StringArray& commandLine)
{
    Startup result;

    if (! supported())
        return result;   // nothing to hand over to

    removeVersionLeftovers();

    const auto before = readFullState();
    updpolicy::Facts facts;
    facts.state = before;
    facts.history = readHistory();
    facts.me = runningVersion().toStdString();
    facts.myIdentity = bundleIdentity (runningBundle()).toStdString();
    facts.now = nowSeconds();

    if (runningDownloadedCopy())
    {
        // A copy from the versions folder: handed over, or started from the Dock or the Finder.
        const auto installed = fileAt (text (before.installedPath));
        facts.installedExists = installed != juce::File() && executableIn (installed).existsAsFile();
        facts.installedIdentityOnDisk = bundleIdentity (installed).toStdString();
        facts.installedVersionOnDisk = versionOf (installed).toStdString();

        auto d = updpolicy::onDownloadedStart (facts);
        if (d.action == updpolicy::Decision::Action::handOver)
        {
            if (launchAfterExit (installed, commandLine))
            {
                result.quitNow = true;
                return result;
            }

            facts.installedExists = false;   // it cannot be started: better this copy than nothing
            d = updpolicy::onDownloadedStart (facts);
        }

        if (! sameState (d.state, before))
            writeFullState (d.state);
        result.notice = text (d.notice);
        return result;
    }

    // The app the user started. Note where it lives, then see whether another version is meant to run.
    facts.state.installedPath = runningBundle().getFullPathName().toStdString();
    if (! before.selected.empty())
        facts.downloaded[before.selected] = isDownloaded (text (before.selected));
    for (const auto& entry : facts.history.good)
        facts.downloaded[entry.first] = isDownloaded (text (entry.first));
    if (! before.selected.empty() && before.pending == before.selected)
        facts.selectedRunning = processRunsFrom (bundleFor (text (before.selected)));

    auto d = updpolicy::onInstalledStart (facts);

    if (d.action == updpolicy::Decision::Action::quitNow)
    {
        result.quitNow = true;   // that version is being started right now
        return result;
    }

    if (! sameState (d.state, before) && ! writeFullState (d.state) && d.action == updpolicy::Decision::Action::handOver)
        return result;   // can not keep track of the hand-over, so stay with this app

    if (d.history.good != facts.history.good || d.history.failed != facts.history.failed)
        writeHistory (d.history);

    if (d.action == updpolicy::Decision::Action::runSelf)
    {
        result.notice = text (d.notice);
        return result;
    }

    if (launchAfterExit (bundleFor (text (d.target)), commandLine))
    {
        result.quitNow = true;
        return result;
    }

    // It could not even be launched: stay with this app, and keep the notice for here.
    result.notice = text (d.state.notice);
    d.state.selected.clear();
    d.state.pending.clear();
    d.state.pendingSince = 0;
    d.state.notice.clear();
    writeFullState (d.state);
    return result;
}

void startedSuccessfully()
{
    if (! supported())
        return;

    auto history = readHistory();
    history.good[runningVersion().toStdString()] = nowSeconds();
    writeHistory (history);

    auto s = readFullState();
    if (! s.pending.empty() || s.failedStarts != 0)
    {
        s.pending.clear();
        s.pendingSince = 0;
        s.failedStarts = 0;
        writeFullState (s);
    }
}

void startEndedEarly()
{
    if (! supported())
        return;

    // Only this version's own pending start: when quitting to switch, the pending start is the other one's.
    auto s = readFullState();
    if (s.pending.empty() || text (s.pending) != runningVersion())
        return;

    s.pending.clear();
    s.pendingSince = 0;
    s.failedStarts = 0;
    writeFullState (s);
}

juce::String bundleIdentity (const juce::File& bundle)
{
    const auto executable = executableIn (bundle);
    if (bundle == juce::File() || ! executable.existsAsFile())
        return {};

    return bundle.getFullPathName() + "|" + versionOf (bundle) + "|" + plistValue (infoPlist (bundle), "CFBundleVersion")
         + "|" + juce::String (executable.getLastModificationTime().toMilliseconds()) + "|" + juce::String (executable.getSize());
}

bool processRunsFrom (const juce::File& bundle)
{
   #if JUCE_MAC
    char root[PATH_MAX];
    if (bundle == juce::File() || ::realpath (bundle.getFullPathName().toRawUTF8(), root) == nullptr)
        return false;
    const auto inside = juce::String::fromUTF8 (root) + "/";

    const int count = proc_listallpids (nullptr, 0);
    if (count <= 0)
        return false;
    std::vector<pid_t> pids (static_cast<size_t> (count) + 64);
    const int found = proc_listallpids (pids.data(), static_cast<int> (pids.size() * sizeof (pid_t)));
    const pid_t self = getpid();

    for (int i = 0; i < found && i < static_cast<int> (pids.size()); ++i)
    {
        const pid_t pid = pids[static_cast<size_t> (i)];
        char path[PROC_PIDPATHINFO_MAXSIZE];
        if (pid <= 0 || pid == self || proc_pidpath (pid, path, static_cast<uint32_t> (sizeof (path))) <= 0)
            continue;   // another user's process, or already gone

        char real[PATH_MAX];
        if (juce::String::fromUTF8 (::realpath (path, real) != nullptr ? real : path).startsWith (inside))
            return true;
    }
    return false;
   #else
    juce::ignoreUnused (bundle);
    return false;
   #endif
}

PromotionResult promoteIfDue (const std::function<bool()>& shouldStop)
{
    PromotionResult result;
    if (! supported() || ! runningDownloadedCopy())
        return result;

    const auto me = runningVersion();
    const auto state = readFullState();
    const auto history = readHistory();
    const auto installed = fileAt (text (state.installedPath));

    const auto at = [] (const std::map<std::string, long long>& times, const std::string& v)
    {
        const auto it = times.find (v);
        return it == times.end() ? 0LL : it->second;
    };

    updpolicy::PromotionFacts p;
    p.me = me.toStdString();
    p.installedVersionOnDisk = versionOf (installed).toStdString();
    p.runningDownloadedCopy = true;
    p.startedWell = at (history.good, p.me) > 0 && at (history.good, p.me) > at (history.failed, p.me);
    p.installedExists = installed != juce::File() && executableIn (installed).existsAsFile();
    p.installedInsideVersions = installed.isAChildOf (versionsFolder()) || installed == runningBundle();
    p.translocated = installed.getFullPathName().contains ("/AppTranslocation/");

    // The cheap facts first; the folder and the process list only when it would be due.
    p.writable = true;
    if (updpolicy::promotion (p) == updpolicy::Promotion::notDue)
        return result;

    p.writable = installed.getParentDirectory().hasWriteAccess() && installed.hasWriteAccess() && ownedByThisUser (installed);
    p.installedRunning = processRunsFrom (installed);
    result.outcome = updpolicy::promotion (p);

    if (result.outcome == updpolicy::Promotion::notWritable)
    {
        // Only an installed app without the safe fallback is a risk worth a word, and only once per version.
        const auto installedVersion = text (p.installedVersionOnDisk);
        if (compareVersions (installedVersion, kFirstSafeVersion) < 0 && firstNoticeFor ("promotionNotice", me))
            result.message = text ("Der Programme-Ordner ist nicht beschreibbar: Version ") + me
                           + text (" bleibt eine geladene Kopie. Bei einem Absturz w\xc3\xa4hrend des Starts liefe wieder Version ")
                           + installedVersion + text (". Abhilfe: einmal die Terminal-Zeile aus der Anleitung ausf\xc3\xbchren.");
        return result;
    }

    if (result.outcome != updpolicy::Promotion::due)
        return result;

    bool running = false;
    const auto failure = replaceInstalledApp (installed, me, shouldStop, running);
    if (running)
    {
        result.outcome = updpolicy::Promotion::installedRunning;   // tried again at the next start
        return result;
    }

    if (failure.isEmpty())
    {
        result.done = true;
        result.message = "Version " + me + text (" liegt jetzt im Programme-Ordner und startet ab sofort direkt.");
    }
    else if ((shouldStop == nullptr || ! shouldStop()) && firstNoticeFor ("promotionFailed", me))
    {
        result.message = "Version " + me + text (" konnte nicht in den Programme-Ordner \xc3\xbc" "bernommen werden (") + failure + ").";
    }
    return result;
}

juce::Result select (const juce::String& version)
{
    if (version.isNotEmpty() && ! isDownloaded (version))
        return juce::Result::fail ("Version " + version + " ist nicht geladen.");

    auto s = readFullState();
    const bool downloadedCopy = runningDownloadedCopy();
    const auto installed = downloadedCopy ? text (s.installedVersion) : runningVersion();
    const auto installedBundle = downloadedCopy ? fileAt (text (s.installedPath)) : runningBundle();

    // The choice belongs to this installed app: its version and its identity (2.1).
    s.selected = version == installed ? std::string() : version.toStdString();
    s.chosenWithInstalled = installed.toStdString();
    s.chosenWithInstalledId = bundleIdentity (installedBundle).toStdString();
    s.failedStarts = 0;
    s.pending.clear();
    s.pendingSince = 0;

    return writeFullState (s) ? juce::Result::ok()
                              : juce::Result::fail ("Die Auswahl konnte nicht gespeichert werden.");
}

juce::Result relaunchInto (const juce::String& version, const juce::StringArray& commandLine)
{
    auto s = readFullState();
    const bool downloadedCopy = runningDownloadedCopy();
    const auto installed = downloadedCopy ? text (s.installedVersion) : runningVersion();
    juce::File target;

    if (version.isEmpty() || version == installed)
    {
        target = downloadedCopy ? fileAt (text (s.installedPath)) : runningBundle();
    }
    else
    {
        target = bundleFor (version);
        s.pending = version.toStdString();
        s.pendingSince = nowSeconds();
        writeFullState (s);
    }

    if (target == juce::File() || ! target.exists())
        return juce::Result::fail (text ("Die App wurde nicht gefunden: ") + target.getFullPathName());

    return launchAfterExit (target, commandLine)
               ? juce::Result::ok()
               : juce::Result::fail (text ("Der Neustart lie\xc3\x9f sich nicht ausl\xc3\xb6sen."));
}
//==============================================================================
namespace
{
    /** Reads a web address into a string. Returns the HTTP status, or 0 without a connection. */
    int readUrl (const juce::String& address, const juce::String& headers, juce::String& body)
    {
        int status = 0;
        auto stream = juce::URL (address).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                 .withConnectionTimeoutMs (10000)
                                                                 .withStatusCode (&status)
                                                                 .withNumRedirectsToFollow (8)
                                                                 .withExtraHeaders (headers));
        if (stream == nullptr)
            return 0;

        body = stream->readEntireStreamAsString();
        return status;
    }

    /** Turns the list of releases (as the project page publishes it) into ours. */
    bool parseReleases (const juce::String& body, juce::Array<Release>& releases)
    {
        releases.clear();

        juce::var json;
        if (juce::JSON::parse (body, json).failed() || ! json.isArray())
            return false;

        for (const auto& item : *json.getArray())
        {
            if ((bool) item.getProperty ("draft", false) || (bool) item.getProperty ("prerelease", false))
                continue;

            Release release;
            release.version = item.getProperty ("tag_name", {}).toString().trimCharactersAtStart ("v");
            if (! isValidVersion (release.version))
                continue;

            release.date = item.getProperty ("published_at", {}).toString().substring (0, 10);
            release.notes = item.getProperty ("body", {}).toString().trim();

            if (const auto* assets = item.getProperty ("assets", {}).getArray())
            {
                for (const auto& asset : *assets)
                {
                    if (asset.getProperty ("name", {}).toString() != kAssetName)
                        continue;
                    release.downloadUrl = asset.getProperty ("browser_download_url", {}).toString();
                    release.size = (juce::int64) asset.getProperty ("size", 0);
                    const auto digest = asset.getProperty ("digest", {}).toString();
                    if (digest.startsWith ("sha256:"))
                        release.sha256 = digest.fromFirstOccurrenceOf (":", false, false).toLowerCase();
                }
            }

            if (release.downloadUrl.startsWith ("https://"))
                releases.add (release);
        }

        std::sort (releases.begin(), releases.end(),
                   [] (const Release& a, const Release& b) { return compareVersions (a.version, b.version) > 0; });
        return true;
    }
}

juce::Result fetchReleases (juce::Array<Release>& releases)
{
    releases.clear();
    const juce::String repository (kRepository);
    juce::String body;

    // First choice: the list that is published as a plain file with every
    // release. It is an ordinary download with no limit on how often it is read.
    int status = readUrl ("https://github.com/" + repository + "/releases/latest/download/" + kManifestName,
                          "User-Agent: ViolinMIDI", body);
    if (status == 200 && parseReleases (body, releases) && ! releases.isEmpty())
        return juce::Result::ok();

    // Otherwise ask the project page's query interface. It answers only a
    // limited number of requests per hour from one network address.
    status = readUrl ("https://api.github.com/repos/" + repository + "/releases?per_page=100",
                      "Accept: application/vnd.github+json\r\nUser-Agent: ViolinMIDI", body);
    if (status == 0)
        return juce::Result::fail ("Keine Verbindung zum Update-Server.");
    if (status == 403 || status == 429)
        return juce::Result::fail (text ("Der Update-Server nimmt gerade keine Anfragen an. Bitte sp\xc3\xa4ter noch einmal versuchen."));
    if (status != 200)
        return juce::Result::fail ("Der Update-Server antwortet mit Fehler " + juce::String (status) + ".");
    if (! parseReleases (body, releases))
        return juce::Result::fail ("Die Versionsliste war nicht lesbar.");

    return juce::Result::ok();
}

juce::Result download (const Release& release, const juce::File& destination,
                       const std::function<bool (double)>& progress)
{
    std::unique_ptr<juce::InputStream> stream;

    if (release.downloadUrl.startsWith ("file://"))
    {
        // Only the update test uses these (--switch-to-zip): parseReleases admits https alone.
        stream = juce::URL (release.downloadUrl).getLocalFile().createInputStream();
    }
    else
    {
        int status = 0;
        stream = juce::URL (release.downloadUrl).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                        .withConnectionTimeoutMs (15000)
                                                                        .withStatusCode (&status)
                                                                        .withNumRedirectsToFollow (8)
                                                                        .withExtraHeaders ("User-Agent: ViolinMIDI"));
        if (status != 200)
            stream.reset();
    }

    if (stream == nullptr)
        return juce::Result::fail ("Version " + release.version + text (" lie\xc3\x9f sich nicht laden."));

    destination.getParentDirectory().createDirectory();
    destination.deleteFile();
    juce::int64 total = 0;

    {
        juce::FileOutputStream out (destination);
        if (! out.openedOk())
            return juce::Result::fail ("Die Datei konnte nicht geschrieben werden.");

        juce::HeapBlock<char> buffer (65536);
        while (! stream->isExhausted())
        {
            const int count = stream->read (buffer.getData(), 65536);
            if (count < 0)
                return juce::Result::fail (text ("Die Verbindung ist beim Laden abgebrochen."));
            if (count == 0)
                break;
            if (! out.write (buffer.getData(), (size_t) count))
                return juce::Result::fail ("Die Datei konnte nicht geschrieben werden.");

            total += count;
            if (progress != nullptr && ! progress (release.size > 0 ? (double) total / (double) release.size : 0.0))
                return juce::Result::fail ("Abgebrochen.");
        }
        out.flush();
    }

    if (release.size > 0 && total != release.size)
        return juce::Result::fail (text ("Die geladene Datei ist unvollst\xc3\xa4ndig."));

    if (release.sha256.isNotEmpty() && juce::SHA256 (destination).toHexString().toLowerCase() != release.sha256)
        return juce::Result::fail (text ("Die geladene Datei ist besch\xc3\xa4" "digt (Pr\xc3\xbc" "fsumme stimmt nicht)."));

    return juce::Result::ok();
}

juce::Result installZip (const juce::File& zip, const juce::String& expectedVersion, juce::String& installedVersion)
{
    return unpackVersion (zip, expectedVersion, installedVersion, nullptr);
}

juce::Result prepareSwitch (const Release& release, const std::function<bool (double)>& progress)
{
    // `progress` gets 0..1 while loading, then -1 while unpacking and checking; false stops.
    const auto folder = versionsFolder();
    const auto present = folder.isDirectory() ? folder.findChildFiles (juce::File::findDirectories, false) : juce::Array<juce::File>();
    const auto zip = folder.getChildFile ("download-" + (isValidVersion (release.version) ? release.version : juce::String ("switch")) + ".zip");

    struct RemoveZip
    {
        juce::File file;
        ~RemoveZip() { file.deleteFile(); }
    } removeZip { zip };

    auto result = download (release, zip, progress);
    if (result.failed())
        return result;

    const std::function<bool()> stopping = [&progress] { return progress != nullptr && ! progress (-1.0); };
    juce::String installed;
    result = unpackVersion (zip, release.version, installed, stopping);
    if (result.failed())
        return result;

    // A version folder that was there before (a copy that runs, or an older download) stays.
    const auto fresh = folder.getChildFile (installed);
    const auto removeFresh = [&present, &fresh]
    {
        if (! present.contains (fresh))
            fresh.deleteRecursively();
    };

    // Last chance to stop: only the selection below makes the switch.
    if (stopping())
    {
        removeFresh();
        return juce::Result::fail ("Abgebrochen.");
    }

    result = select (installed);
    if (result.failed())
        removeFresh();
    return result;
}

} // namespace updater
