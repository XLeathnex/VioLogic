// ViolinMIDI - tests for the updater's start-up rules (2.1, app/UpdatePolicy.h):
// the selection holds only under the app it was made with, a pending start,
// one unclean end is not a failed start, the fallback goes to the version that
// worked last, a downloaded copy started directly, promotion, and versions.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// UpdatePolicy.h is included at its top.
#pragma once

namespace updatetest
{
    using Action = updpolicy::Decision::Action;

    const char* kInstalledId = "/Applications/VioLogic.app|2.1.0|1|100|5";

    /** The installed 2.1.0 starts at t = 1000 with nothing on disk. */
    updpolicy::Facts installedFacts()
    {
        updpolicy::Facts f;
        f.me = "2.1.0";
        f.myIdentity = kInstalledId;
        f.now = 1000;
        f.state.installedPath = "/Applications/VioLogic.app";
        return f;
    }

    /** ... with 2.2.0 downloaded and validly selected under it. */
    updpolicy::Facts selectedFacts()
    {
        auto f = installedFacts();
        f.state.selected = "2.2.0";
        f.state.chosenWithInstalled = "2.1.0";
        f.state.chosenWithInstalledId = kInstalledId;
        f.downloaded["2.2.0"] = true;
        return f;
    }

    /** A downloaded 2.2.0 starts at t = 1000; the installed app is 2.1.0. */
    updpolicy::Facts downloadedFacts()
    {
        updpolicy::Facts f;
        f.me = "2.2.0";
        f.myIdentity = "/Users/x/Library/Application Support/ViolinMIDI/Versions/2.2.0/ViolinMIDI.app|2.2.0|1|7|5";
        f.now = 1000;
        f.installedVersionOnDisk = "2.1.0";
        f.installedIdentityOnDisk = kInstalledId;
        f.installedExists = true;
        return f;
    }

    bool sameState (const updpolicy::State& a, const updpolicy::State& b)
    {
        return a.selected == b.selected && a.chosenWithInstalled == b.chosenWithInstalled && a.installedPath == b.installedPath
            && a.installedVersion == b.installedVersion && a.pending == b.pending && a.pendingSince == b.pendingSince
            && a.chosenWithInstalledId == b.chosenWithInstalledId && a.installedId == b.installedId
            && a.launchedVersion == b.launchedVersion && a.notice == b.notice && a.launchedAt == b.launchedAt
            && a.failedStarts == b.failedStarts;
    }

    bool mentions (const std::string& text, const std::string& what) { return text.find (what) != std::string::npos; }

    //==========================================================================
    /** The disk, the installed app and the clock, driven the way Updater.cpp drives the policy:
        a start of the installed app follows hand-overs until a version reports (or nothing does). */
    struct World
    {
        std::string installed = "2.1.0", installedId = "inst-a";
        std::set<std::string> downloaded, broken;   // broken: never comes up
        std::map<std::string, int> crashes;         // comes up, then dies before reporting, this many times
        updpolicy::State state;
        updpolicy::History history;
        long long now = 100000;
        std::string lastNotice;

        std::map<std::string, bool> downloadedMap() const
        {
            std::map<std::string, bool> m;
            for (const auto& v : downloaded)
                m[v] = true;
            if (! state.selected.empty() && m.count (state.selected) == 0)
                m[state.selected] = false;
            return m;
        }

        /** updater::select under the installed app. */
        void select (const std::string& v)
        {
            state.selected = v == installed ? std::string() : v;
            state.chosenWithInstalled = installed;
            state.chosenWithInstalledId = installedId;
            state.failedStarts = 0;
            state.pending.clear();
            state.pendingSince = 0;
        }

        void startedSuccessfully (const std::string& v)
        {
            history.good[v] = now;
            state.pending.clear();
            state.pendingSince = 0;
            state.failedStarts = 0;
        }

        /** A click on the installed app. Returns the version that came up, or "" if none did. */
        std::string start()
        {
            now += 25;   // the update test waits about this long between starts
            updpolicy::Facts f;
            f.state = state;
            f.history = history;
            f.me = installed;
            f.myIdentity = installedId;
            f.now = now;
            f.downloaded = downloadedMap();
            const auto d = updpolicy::onInstalledStart (f);
            state = d.state;
            history = d.history;

            if (d.action == Action::quitNow)
                return {};
            if (d.action == Action::runSelf)
            {
                lastNotice = d.notice;
                startedSuccessfully (installed);
                return installed;
            }

            const auto target = d.target;
            if (target.empty() || downloaded.count (target) == 0 || broken.count (target) != 0)
                return {};

            now += 1;
            updpolicy::Facts g;
            g.state = state;
            g.history = history;
            g.me = target;
            g.now = now;
            g.installedVersionOnDisk = installed;
            g.installedIdentityOnDisk = installedId;
            g.installedExists = true;
            const auto e = updpolicy::onDownloadedStart (g);
            state = e.state;
            history = e.history;
            if (e.action != Action::runSelf)
                return {};   // would hand back: must not happen after a hand-over

            if (crashes[target] > 0)
            {
                --crashes[target];
                return {};
            }

            lastNotice = e.notice;
            startedSuccessfully (target);
            return target;
        }
    };
}

//==============================================================================
void updatePolicySelection()
{
    using namespace updatetest;

    check (updpolicy::kStrikes == 2, "a start fails only at the second unclean end in a row");
    check (updpolicy::kLaunchGraceSeconds == 20 && updpolicy::kHandOverSeconds == 60, "20 s grace, 60 s hand-over window");

    // Nothing selected: the installed app runs and records itself.
    {
        auto f = installedFacts();
        f.state.pending = "2.0.0";   // a stale pending without a selection
        f.state.pendingSince = 900;
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.notice.empty(), "none -> runSelf");
        check (d.state.installedVersion == "2.1.0" && d.state.installedId == kInstalledId && d.state.installedPath == f.state.installedPath,
               "the installed app records its version and identity");
        check (d.state.pending.empty() && d.state.pendingSince == 0, "a stale pending is cleared");
    }

    // A valid selection: hand over, pending = selected, pendingSince = now.
    {
        const auto f = selectedFacts();
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::handOver && d.target == "2.2.0", "a valid selection -> handOver to it");
        check (d.state.pending == "2.2.0" && d.state.pendingSince == 1000 && d.state.notice.empty() && d.state.failedStarts == 0,
               "the hand-over is recorded as pending, now");
        check (d.history.failed.empty() && d.history.good.empty(), "a hand-over writes no history");
    }

    // The selection holds only under the app it was made with.
    {
        auto f = selectedFacts();
        f.state.chosenWithInstalled = "2.0.0";   // a newer app was installed by hand (terminal line, Finder)
        f.state.failedStarts = 1;
        auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.state.selected.empty() && d.state.failedStarts == 0 && d.state.pending.empty(),
               "the installed version changed -> the selection is dropped");

        f = selectedFacts();
        f.state.chosenWithInstalledId = "/Applications/VioLogic.app|2.1.0|1|99|5";   // same version, other build or a touch
        d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.state.selected.empty(), "same version, other identity -> dropped");

        f = selectedFacts();
        f.state.chosenWithInstalledId.clear();   // 2.0 wrote the state last: only the version decides
        d = updpolicy::onInstalledStart (f);
        check (d.action == Action::handOver && d.target == "2.2.0", "identity missing (2.0 wrote the state) -> kept");

        f = selectedFacts();
        f.state.chosenWithInstalled.clear();
        check (updpolicy::onInstalledStart (f).action == Action::runSelf, "no installed version recorded with the choice -> dropped");

        f = selectedFacts();
        f.downloaded["2.2.0"] = false;
        d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.state.selected.empty(), "the selected copy is not downloaded -> dropped");

        f = selectedFacts();
        f.downloaded.clear();
        check (updpolicy::onInstalledStart (f).action == Action::runSelf, "no download facts at all -> dropped");

        f = selectedFacts();
        f.state.selected = "2.1.0";
        f.downloaded["2.1.0"] = true;
        check (updpolicy::onInstalledStart (f).action == Action::runSelf, "the installed version itself selected -> dropped");
    }

    // A notice left in the state: shown by the app that runs, or passed on with the hand-over.
    {
        auto f = installedFacts();
        f.state.notice = "Hinweis";
        auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.notice == "Hinweis" && d.state.notice.empty(), "a carried notice is shown and taken");

        f = selectedFacts();
        f.state.notice = "Hinweis";
        d = updpolicy::onInstalledStart (f);
        check (d.action == Action::handOver && d.notice.empty() && d.state.notice == "Hinweis", "a carried notice goes on to the copy");
    }

    // A pending start of another version than the selected one is no pending start of it.
    {
        auto f = selectedFacts();
        f.state.pending = "2.0.5";
        f.state.pendingSince = 995;
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::handOver && d.state.pending == "2.2.0" && d.state.pendingSince == 1000,
               "pending for another version: a normal hand-over");
    }
}

void updatePolicyPending()
{
    using namespace updatetest;

    auto base = selectedFacts();
    base.state.pending = "2.2.0";
    base.state.pendingSince = 990;
    base.state.notice = "Nachricht an die Kopie";

    // The selected copy runs: quit, and change nothing (its notice stays for it).
    {
        auto f = base;
        f.selectedRunning = true;
        f.state.launchedVersion = "2.2.0";
        f.state.launchedAt = 991;
        f.state.failedStarts = 1;
        f.state.pendingSince = 900;   // even when long ago
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::quitNow, "the selected copy running -> quitNow");
        check (sameState (d.state, f.state) && d.history.failed.empty(), "quitNow writes nothing");
    }

    // Not come up yet: within 20 s quit, without changing anything.
    for (const long long since : { 990LL, 981LL, 1000LL, 1005LL })
    {
        auto f = base;
        f.state.pendingSince = since;
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::quitNow && sameState (d.state, f.state),
               "not come up, %lld s after the hand-over -> quitNow, nothing written", f.now - since);
    }

    // From 20 s on, a copy that never came up has failed: back to the installed app.
    for (const long long since : { 980LL, 970LL, 0LL })
    {
        auto f = base;
        f.state.pendingSince = since;
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::runSelf && d.state.selected.empty() && d.state.pending.empty() && d.state.pendingSince == 0,
               "not come up after %lld s -> fallback to the installed app", f.now - since);
        check (d.history.failed.count ("2.2.0") == 1 && d.history.failed.at ("2.2.0") == 1000, "the failed start is recorded at now");
        check (mentions (d.notice, "2.2.0") && mentions (d.notice, "2.1.0") && mentions (d.notice, "starten"),
               "the notice names both versions (\"%s\")", d.notice.c_str());
        check (d.state.chosenWithInstalled == "2.1.0" && d.state.chosenWithInstalledId == kInstalledId && d.state.failedStarts == 0,
               "the fallback is recorded under this app");
    }

    // A launch recorded before this hand-over is not "came up".
    {
        auto f = base;
        f.state.launchedVersion = "2.2.0";
        f.state.launchedAt = 985;   // the start before
        check (updpolicy::onInstalledStart (f).action == Action::quitNow, "an older launch does not count for this hand-over");
        f.state.launchedVersion = "2.0.0";
        f.state.launchedAt = 995;
        check (updpolicy::onInstalledStart (f).action == Action::quitNow, "another version's launch does not count");
    }

    // The clock was set back after the hand-over: never stuck, never a failed start at once.
    {
        auto f = base;
        f.state.pendingSince = f.now + 3600;
        const auto d = updpolicy::onInstalledStart (f);
        check (d.action == Action::handOver && d.target == "2.2.0" && d.state.failedStarts == 1 && d.history.failed.empty()
                   && d.state.pendingSince == f.now,
               "pending an hour in the future (clock set back) -> one more try, no failed start");
    }
}

void updatePolicyStrikes()
{
    using namespace updatetest;

    auto f = selectedFacts();
    f.state.pending = "2.2.0";
    f.state.pendingSince = 970;
    f.state.launchedVersion = "2.2.0";
    f.state.launchedAt = 971;   // it came up, then ended without reporting

    // One unclean end is not a failed start: hand over once more, quietly.
    auto d = updpolicy::onInstalledStart (f);
    check (d.action == Action::handOver && d.target == "2.2.0" && d.state.failedStarts == 1 && d.notice.empty() && d.state.notice.empty(),
           "came up and died once -> handOver again, failedStarts 1, no notice");
    check (d.history.failed.empty() && d.state.selected == "2.2.0" && d.state.pending == "2.2.0" && d.state.pendingSince == 1000,
           "no failed start recorded, the selection stays");

    // That holds also when the crash came right away (no grace needed for a copy that came up).
    {
        auto quick = f;
        quick.state.pendingSince = 998;
        quick.state.launchedAt = 999;
        const auto q = updpolicy::onInstalledStart (quick);
        check (q.action == Action::handOver && q.state.failedStarts == 1, "came up and died 2 s ago -> retried at once");
    }

    // The second unclean end in a row: a failed start.
    f.state.failedStarts = 1;
    d = updpolicy::onInstalledStart (f);
    check (d.action == Action::runSelf && d.state.failedStarts == 0 && d.state.selected.empty(), "twice -> fallback, failedStarts 0");
    check (d.history.failed.count ("2.2.0") == 1 && ! d.notice.empty(), "twice -> recorded as failed, with a notice");

    // Through the world: crash, retry, crash again -> fallback; a good start in between resets the count.
    {
        World w;
        w.downloaded = { "2.2.0" };
        w.select ("2.2.0");
        w.crashes["2.2.0"] = 1;
        check (w.start().empty() && w.state.failedStarts == 0, "world: the first start crashes");
        check (w.start() == "2.2.0" && w.state.failedStarts == 0, "world: one crash during a start is not a failed start");
        w.crashes["2.2.0"] = 2;
        check (w.start().empty() && w.start().empty(), "world: two crashes in a row");
        check (w.start() == "2.1.0" && w.state.selected.empty() && mentions (w.lastNotice, "2.2.0"),
               "world: two crashes in a row -> back to the version that worked before, with the notice");
        check (w.start() == "2.1.0", "world: the fallback is kept");
    }

    // A dropped selection resets the strikes.
    {
        auto g = f;
        g.state.chosenWithInstalled = "2.0.0";
        const auto e = updpolicy::onInstalledStart (g);
        check (e.action == Action::runSelf && e.state.failedStarts == 0 && e.history.failed.empty(),
               "a dropped selection resets the strikes and fails nothing");
    }
}

void updatePolicyLastGood()
{
    using namespace updatetest;

    // Installed 2.0 (good at 800), downloaded 2.1 (good at 900), failing 2.2.
    updpolicy::Facts q;
    q.me = "2.0.0";
    q.myIdentity = "old";
    q.now = 1000;
    q.state.selected = "2.2.0";
    q.state.chosenWithInstalled = "2.0.0";
    q.state.chosenWithInstalledId = "old";
    q.state.pending = "2.2.0";
    q.state.pendingSince = 970;
    q.downloaded["2.2.0"] = true;
    q.downloaded["2.1.0"] = true;
    q.history.good["2.1.0"] = 900;
    q.history.good["2.0.0"] = 800;

    auto d = updpolicy::onInstalledStart (q);
    check (d.action == Action::handOver && d.target == "2.1.0" && d.state.selected == "2.1.0",
           "the fallback goes to 2.1, which worked last, not to the older installed 2.0");
    check (d.state.chosenWithInstalled == "2.0.0" && d.state.chosenWithInstalledId == "old" && d.state.pending == "2.1.0",
           "the fallback selection is valid under the installed app");
    check (mentions (d.state.notice, "2.1.0") && mentions (d.state.notice, "2.2.0") && d.notice.empty(),
           "the notice names 2.1 and goes to the copy that starts");

    // ... unless 2.1 failed since it last worked.
    auto r = q;
    r.history.failed["2.1.0"] = 950;
    d = updpolicy::onInstalledStart (r);
    check (d.action == Action::runSelf && d.state.selected.empty() && mentions (d.notice, "2.0.0"), "2.1 failed since -> the installed app");

    // ... or 2.1 is no longer downloaded.
    r = q;
    r.downloaded["2.1.0"] = false;
    check (updpolicy::onInstalledStart (r).action == Action::runSelf, "2.1 deleted -> the installed app");

    // The installed app worked more recently: it wins.
    r = q;
    r.history.good["2.0.0"] = 950;
    check (updpolicy::onInstalledStart (r).action == Action::runSelf, "the installed app worked last -> the installed app");

    // A tie goes to the newer version.
    r = q;
    r.history.good["2.0.0"] = 900;
    d = updpolicy::onInstalledStart (r);
    check (d.action == Action::handOver && d.target == "2.1.0", "a tie with the installed app -> the newer 2.1");
    r.downloaded["2.0.5"] = true;
    r.history.good["2.0.5"] = 900;
    d = updpolicy::onInstalledStart (r);
    check (d.action == Action::handOver && d.target == "2.1.0", "a tie between copies -> the newest");

    // The failing version never comes back, however recent its last good start.
    r = q;
    r.history.good["2.2.0"] = 990;
    d = updpolicy::onInstalledStart (r);
    check (d.action == Action::handOver && d.target == "2.1.0", "the failing version is never the fallback");

    // The installed app that never started well (new history) loses to a copy that did.
    r = q;
    r.history.good.erase ("2.0.0");
    d = updpolicy::onInstalledStart (r);
    check (d.action == Action::handOver && d.target == "2.1.0", "no good start of the installed app recorded -> 2.1");

    // Nothing worked: the installed app all the same.
    r = q;
    r.history.good.clear();
    check (updpolicy::onInstalledStart (r).action == Action::runSelf, "nothing recorded -> the installed app");

    // A version with a failed start and no good one is not a candidate.
    r = q;
    r.history.good.erase ("2.1.0");
    r.history.failed["2.1.0"] = 10;
    check (updpolicy::onInstalledStart (r).action == Action::runSelf, "a version that only ever failed is not a candidate");

    // The whole story of the update test's last cases, through the world.
    {
        World w;
        w.installed = "9.0.5";
        w.installedId = "inst-905";
        w.downloaded = { "0.9.0", "9.1.0", "9.3.0", "9.4.0" };
        w.select ("0.9.0");
        check (w.start() == "0.9.0", "world: 0.9.0 selected");
        w.select ("9.1.0");
        check (w.start() == "9.1.0", "world: 9.1.0 selected");
        w.select ("9.4.0");
        w.broken.insert ("9.4.0");
        check (w.start().empty(), "world: 9.4.0 does not come up");
        check (w.start() == "9.1.0" && w.state.selected == "9.1.0",
               "world: back to the one that worked last (9.1.0), not to the older installed 9.0.5");
        check (w.start() == "9.1.0", "world: and it stays");
        check (mentions (w.lastNotice, "9.4.0") || w.lastNotice.empty(), "world: the copy showed the notice once");
    }

    // Never stuck, never a surprise: random worlds.
    std::mt19937 rng (2101);
    const std::vector<std::string> versions = { "0.9.0", "2.0.0", "2.2.0", "2.3.0", "3.0.0" };
    for (int run = 0; run < 300; ++run)
    {
        World w;
        for (const auto& v : versions)
            if (rng() % 2 == 0)
                w.downloaded.insert (v);

        int sinceUp = 0;
        bool stuck = false, surprise = false;
        for (int step = 0; step < 40; ++step)
        {
            const auto event = rng() % 8;
            const auto& v = versions[rng() % versions.size()];
            if (event == 0 && w.downloaded.count (v) != 0)          w.select (v);
            else if (event == 1)                                    w.broken.insert (v);
            else if (event == 2)                                    w.crashes[v] = static_cast<int> (rng() % 3);
            else if (event == 3)                                    w.broken.erase (v);
            else if (event == 4)                                    { w.installedId += "+"; }   // touched / reinstalled
            else
            {
                const auto selectedBefore = w.state.selected;
                const auto up = w.start();
                if (up.empty())
                {
                    stuck = stuck || ++sinceUp > 4;
                }
                else
                {
                    sinceUp = 0;
                    // A version runs only if it is the installed app, the selection, or the fallback the policy chose.
                    surprise = surprise || ! (up == w.installed || up == selectedBefore || up == w.state.selected);
                }
            }
        }
        check (! stuck, "random world %d: more than four starts in a row brought nothing up", run);
        check (! surprise, "random world %d: a version ran that was neither installed nor selected", run);
    }
}

void updatePolicyDirectStart()
{
    using namespace updatetest;

    // Handed over (by the installed app or a switch): runs, records that it came up, takes the notice.
    {
        auto f = downloadedFacts();
        f.state.pending = "2.2.0";
        f.state.pendingSince = 998;
        f.state.notice = "Version 2.3.0 lief nicht.";
        const auto d = updpolicy::onDownloadedStart (f);
        check (d.action == Action::runSelf && d.state.launchedVersion == "2.2.0" && d.state.launchedAt == 1000,
               "handed over -> runs, launched recorded");
        check (d.notice == "Version 2.3.0 lief nicht." && d.state.notice.empty(), "the copy shows the notice once");
        check (d.state.pending == "2.2.0" && d.state.pendingSince == 998, "the pending start stays until it reports");
    }

    // The hand-over window: 59 s yes, 60 s no; a clock set back a little still counts.
    {
        auto f = downloadedFacts();
        f.state.pending = "2.2.0";
        f.state.pendingSince = 941;
        check (updpolicy::onDownloadedStart (f).action == Action::runSelf, "59 s after the hand-over: handed over");
        f.state.pendingSince = 940;
        check (updpolicy::onDownloadedStart (f).action == Action::handOver, "60 s after it, not chosen: a direct start");
        f.state.pendingSince = 1005;
        check (updpolicy::onDownloadedStart (f).action == Action::runSelf, "5 s in the future (clock): handed over");
    }

    // From the Dock or Finder, not the chosen one: the installed app decides, nothing is written.
    {
        const auto f = downloadedFacts();
        const auto d = updpolicy::onDownloadedStart (f);
        check (d.action == Action::handOver && d.target.empty() && sameState (d.state, f.state),
               "a direct start that is not chosen -> handOver to the installed app, state unchanged");

        auto g = f;
        g.state.selected = "2.3.0";
        g.state.chosenWithInstalled = "2.1.0";
        g.state.pending = "2.3.0";
        g.state.pendingSince = 999;
        check (updpolicy::onDownloadedStart (g).action == Action::handOver, "another version is selected and pending -> handOver");
    }

    // Chosen and valid: runs, and watches its own start.
    {
        auto f = downloadedFacts();
        f.state.selected = "2.2.0";
        f.state.chosenWithInstalled = "2.1.0";
        f.state.chosenWithInstalledId = kInstalledId;
        auto d = updpolicy::onDownloadedStart (f);
        check (d.action == Action::runSelf && d.state.pending == "2.2.0" && d.state.pendingSince == 1000
                   && d.state.launchedVersion == "2.2.0" && d.state.launchedAt == 1000,
               "chosen and valid -> runs with pending and launched set (a crash is noticed)");

        f.state.chosenWithInstalledId.clear();
        check (updpolicy::onDownloadedStart (f).action == Action::runSelf, "chosen, identity missing (2.0) -> runs");

        f.state.chosenWithInstalledId = "other";
        check (updpolicy::onDownloadedStart (f).action == Action::handOver, "chosen under another identity -> handOver");

        f.state.chosenWithInstalledId = kInstalledId;
        f.installedVersionOnDisk = "2.1.5";   // a newer app was installed by hand
        check (updpolicy::onDownloadedStart (f).action == Action::handOver, "chosen under another installed version -> handOver");

        f.installedExists = false;
        d = updpolicy::onDownloadedStart (f);
        check (d.action == Action::runSelf && d.state.launchedVersion == "2.2.0", "the installed app is missing -> runs");
    }

    // A crash of a direct start is caught by the installed app at its next start.
    {
        auto f = downloadedFacts();
        f.state.selected = "2.2.0";
        f.state.chosenWithInstalled = "2.1.0";
        f.state.chosenWithInstalledId = kInstalledId;
        const auto d = updpolicy::onDownloadedStart (f);

        auto g = selectedFacts();
        g.state = d.state;
        g.now = 1100;
        const auto e = updpolicy::onInstalledStart (g);
        check (e.action == Action::handOver && e.state.failedStarts == 1, "a crashed direct start counts as one unclean end");
    }

    // Hand-over loop guard: whatever the installed app picks, the copy it hands over to runs.
    {
        auto f = selectedFacts();
        const auto d = updpolicy::onInstalledStart (f);
        auto g = downloadedFacts();
        g.state = d.state;
        g.now = f.now + 3;
        check (updpolicy::onDownloadedStart (g).action == Action::runSelf, "a copy the installed app handed over to never hands back");
    }
}

void updatePolicyPromotion()
{
    using namespace updatetest;
    using updpolicy::Promotion;

    updpolicy::PromotionFacts p;
    p.me = "2.2.0";
    p.installedVersionOnDisk = "2.1.0";
    p.runningDownloadedCopy = p.startedWell = p.installedExists = p.writable = true;
    check (updpolicy::promotion (p) == Promotion::due, "a newer downloaded copy that started well -> due");

    auto q = p;
    q.me = "2.1.1";
    check (updpolicy::promotion (q) == Promotion::due, "newer by a patch -> due");

    for (const char* installed : { "2.2.0", "2.2", "2.10.0", "3.0.0", "2.2.1" })
    {
        q = p;
        q.installedVersionOnDisk = installed;
        check (updpolicy::promotion (q) == Promotion::notDue, "installed %s, running 2.2.0 -> notDue (never older or equal)", installed);
    }

    q = p; q.startedWell = false;              check (updpolicy::promotion (q) == Promotion::notDue, "not started well -> notDue");
    q = p; q.runningDownloadedCopy = false;    check (updpolicy::promotion (q) == Promotion::notDue, "the installed app itself -> notDue");
    q = p; q.installedExists = false;          check (updpolicy::promotion (q) == Promotion::notDue, "installed app missing -> notDue");
    q = p; q.installedInsideVersions = true;   check (updpolicy::promotion (q) == Promotion::notDue, "installed inside Versions -> notDue");
    q = p; q.translocated = true;              check (updpolicy::promotion (q) == Promotion::notDue, "translocated -> notDue");
    q = p; q.installedVersionOnDisk.clear();   check (updpolicy::promotion (q) == Promotion::notDue, "no readable version -> notDue");
    q = p; q.writable = false;                 check (updpolicy::promotion (q) == Promotion::notWritable, "read-only -> notWritable");
    q = p; q.installedRunning = true;          check (updpolicy::promotion (q) == Promotion::installedRunning, "running -> installedRunning");
    q = p; q.writable = false; q.installedRunning = true;
    check (updpolicy::promotion (q) == Promotion::notWritable, "read-only and running -> notWritable (nothing to retry)");
    q = p; q.startedWell = false; q.writable = false;
    check (updpolicy::promotion (q) == Promotion::notDue, "not started well and read-only -> notDue (no notice)");
}

void updatePolicyVersions()
{
    using updpolicy::compareVersions;

    check (compareVersions ("2.10.0", "2.9.0") > 0 && compareVersions ("2.9.0", "2.10.0") < 0, "2.10.0 > 2.9.0");
    check (compareVersions ("2.1", "2.1.0") == 0 && compareVersions ("2.1.0", "2.1") == 0, "2.1 == 2.1.0");
    check (compareVersions ("2.1.0", "2.1.0") == 0, "equal");
    check (compareVersions ("1.5", "2.0.0") < 0 && compareVersions ("0.9.0", "2.1.0") < 0 && compareVersions ("9.0.5", "9.1.0") < 0,
           "older versions");
    check (compareVersions ("10.0", "9.9.9") > 0 && compareVersions ("2.1.1", "2.1") > 0, "newer versions");
    check (compareVersions ("", "0.0.1") < 0 && compareVersions ("", "0") == 0, "an empty version is the oldest");
    check (compareVersions ("1.99999999999999999999", "1.5") > 0 && compareVersions ("1.99999999999999999999", "1.99999999999999999998") == 0,
           "huge parts saturate instead of overflowing");
    check (compareVersions ("2.1b", "2.1") == 0 && compareVersions ("2.1b", "2.2") < 0, "a part is its leading digits (as in 2.0)");

    // A total order on a list of versions: antisymmetric and transitive.
    const std::vector<std::string> list = { "0.9.0", "1.1", "1.5.0", "2.0.0", "2.0.10", "2.0.9", "2.1", "2.1.0", "2.10.0", "9.0.5", "10.0" };
    bool ordered = true;
    for (const auto& a : list)
        for (const auto& b : list)
        {
            ordered = ordered && compareVersions (a, b) == -compareVersions (b, a);
            for (const auto& c : list)
                if (compareVersions (a, b) <= 0 && compareVersions (b, c) <= 0)
                    ordered = ordered && compareVersions (a, c) <= 0;
        }
    check (ordered, "compareVersions is a total order");
}
