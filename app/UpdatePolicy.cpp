// Start-up, fallback and promotion rules of the updater (see UpdatePolicy.h).
#include "UpdatePolicy.h"

#include <algorithm>
#include <vector>

namespace updpolicy
{

namespace
{
    constexpr long long kMaxPart = 1000000000;   // version parts saturate here (no overflow on odd input)

    /** "2.10.1" -> {2, 10, 1}. Each part is its leading digits (as 2.0's getIntValue read them). */
    std::vector<long long> parts (const std::string& v)
    {
        std::vector<long long> out;
        if (v.empty())
            return out;

        long long n = 0;
        bool digits = true;   // still in the leading digits of this part
        for (const char c : v)
        {
            if (c == '.')
            {
                out.push_back (n);
                n = 0;
                digits = true;
            }
            else if (digits && c >= '0' && c <= '9')
            {
                n = std::min (kMaxPart, n * 10 + (c - '0'));
            }
            else
            {
                digits = false;
            }
        }
        out.push_back (n);
        return out;
    }

    bool isDownloaded (const Facts& f, const std::string& v)
    {
        const auto it = f.downloaded.find (v);
        return it != f.downloaded.end() && it->second;
    }

    long long goodAt (const History& h, const std::string& v)
    {
        const auto it = h.good.find (v);
        return it == h.good.end() ? 0 : it->second;
    }

    /** It failed to start since it last started well (or failed and never started well). */
    bool failedSinceGood (const History& h, const std::string& v)
    {
        const auto it = h.failed.find (v);
        return it != h.failed.end() && it->second >= goodAt (h, v);
    }

    /** Where a failed start of `failing` falls back to: the version that most recently started
        well and has not failed since, among the installed app (empty result) and the downloaded
        copies. Ties go to the newer version. With no such version, the installed app. */
    std::string fallbackFor (const Facts& f, const History& h, const std::string& failing)
    {
        std::string best;   // the installed app
        long long bestAt = failedSinceGood (h, f.me) ? -1 : goodAt (h, f.me);

        for (const auto& [version, at] : h.good)
        {
            if (version == failing || version == f.me || ! isDownloaded (f, version) || failedSinceGood (h, version))
                continue;

            if (at > bestAt || (at == bestAt && compareVersions (version, best.empty() ? f.me : best) > 0))
            {
                best = version;
                bestAt = at;
            }
        }
        return best;
    }

    std::string fellBack (const std::string& from, const std::string& to)
    {
        return "Version " + from + " lie\xc3\x9f sich nicht starten. Es l\xc3\xa4uft wieder Version " + to + ".";
    }
}

int compareVersions (const std::string& a, const std::string& b)
{
    const auto x = parts (a), y = parts (b);
    for (size_t i = 0; i < std::max (x.size(), y.size()); ++i)
    {
        const long long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q)
            return p < q ? -1 : 1;
    }
    return 0;
}

Decision onInstalledStart (const Facts& f)
{
    Decision d;
    d.state = f.state;
    d.history = f.history;

    // Quitting changes nothing: the copy that is on its way finds the state as it was.
    const auto quitNow = [&f]
    {
        Decision q;
        q.action = Decision::Action::quitNow;
        q.state = f.state;
        q.history = f.history;
        return q;
    };

    auto& s = d.state;
    s.installedVersion = f.me;
    s.installedId = f.myIdentity;
    std::string notice = s.notice;   // left for the copy that starts next, which may be us
    s.notice.clear();

    const auto dropSelection = [&s]
    {
        s.selected.clear();
        s.failedStarts = 0;
    };

    // The choice holds only under the app it was made with (2.0 compared the version only).
    if (! s.selected.empty() && (s.chosenWithInstalled != f.me
                                 || (! s.chosenWithInstalledId.empty() && s.chosenWithInstalledId != f.myIdentity)))
        dropSelection();
    if (! s.selected.empty() && (s.selected == f.me || ! isDownloaded (f, s.selected)))
        dropSelection();

    if (! s.selected.empty() && s.pending == s.selected)
    {
        // A start of the selected copy has not reported back.
        if (f.selectedRunning)
            return quitNow();   // it is starting right now and takes the lock in a moment

        const long long elapsed = f.now - s.pendingSince;
        const bool clockWentBack = elapsed <= -kLaunchGraceSeconds;   // the hand-over lies in the "future"
        const bool cameUp = (s.launchedVersion == s.selected && s.launchedAt >= s.pendingSince) || clockWentBack;

        if (! cameUp && elapsed < kLaunchGraceSeconds)
            return quitNow();   // still on its way (macOS checks a new app before it opens it)

        if (cameUp && s.failedStarts + 1 < kStrikes)
        {
            ++s.failedStarts;   // one unclean end is not a failed start: once more
        }
        else
        {
            // A second unclean end in a row, or it never came up: back to the last version that worked.
            const auto failing = s.selected;
            d.history.failed[failing] = f.now;
            const auto target = fallbackFor (f, d.history, failing);
            notice = fellBack (failing, target.empty() ? f.me : target);
            s.failedStarts = 0;
            s.selected = target;
            s.chosenWithInstalled = f.me;
            s.chosenWithInstalledId = f.myIdentity;
        }
    }

    if (s.selected.empty())
    {
        s.pending.clear();
        s.pendingSince = 0;
        d.action = Decision::Action::runSelf;
        d.notice = notice;
        return d;
    }

    s.pending = s.selected;
    s.pendingSince = f.now;
    s.notice = notice;   // the copy that starts shows it
    d.action = Decision::Action::handOver;
    d.target = s.selected;
    return d;
}

Decision onDownloadedStart (const Facts& f)
{
    Decision d;
    d.state = f.state;
    d.history = f.history;
    auto& s = d.state;

    // Handed over: by the installed app (any version) or by a switch. A clock that went back a
    // little since then still counts.
    const long long elapsed = f.now - s.pendingSince;
    const bool handedOver = s.pending == f.me && elapsed > -kLaunchGraceSeconds && elapsed < kHandOverSeconds;

    // Started directly (Dock, Finder, recent items), and still the valid choice under the installed app.
    const bool chosen = s.selected == f.me
                     && s.chosenWithInstalled == f.installedVersionOnDisk
                     && (s.chosenWithInstalledId.empty() || s.chosenWithInstalledId == f.installedIdentityOnDisk);

    if (handedOver || chosen || ! f.installedExists)
    {
        if (! handedOver)
        {
            s.pending = f.me;   // so that a crash of this start is noticed as well
            s.pendingSince = f.now;
        }
        s.launchedVersion = f.me;
        s.launchedAt = f.now;
        d.notice = s.notice;
        s.notice.clear();
        d.action = Decision::Action::runSelf;
        return d;
    }

    // Not the valid choice: the installed app decides (it never hands over to a version that
    // is not selected, so this cannot loop).
    d.action = Decision::Action::handOver;
    d.target.clear();
    return d;
}

Promotion promotion (const PromotionFacts& p)
{
    if (! p.runningDownloadedCopy || ! p.startedWell || ! p.installedExists || p.installedInsideVersions || p.translocated
        || p.installedVersionOnDisk.empty() || compareVersions (p.me, p.installedVersionOnDisk) <= 0)
        return Promotion::notDue;
    if (! p.writable)
        return Promotion::notWritable;
    if (p.installedRunning)
        return Promotion::installedRunning;
    return Promotion::due;
}

} // namespace updpolicy
