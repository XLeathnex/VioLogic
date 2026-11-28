// ViolinMIDI - tests for the bow hand on the camera side (2.1, app/CameraBow.h):
// announced windows around the reversals of synthetic strokes at 15 and 30
// frames per second, no window without bowing, threshold, debounce, direction,
// and the one-word cue for the audio thread.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// CameraBow.h is included at its top.
#pragma once

//==============================================================================
/** Bow strokes as in the design's simulation: strokes of about `stroke` seconds (+-15 %), each
    a trapezoid of speed with cosine ramps, lengths of min (1.6, 0.25 + 0.7 T) shoulder widths
    (+-20 %). Even strokes are down-bows. */
struct BowStrokes
{
    std::vector<double> starts, lengths, base;
    double end = 0.0, mid = 0.0;

    BowStrokes (double stroke, unsigned seed, double lengthScale = 1.0)
    {
        std::mt19937 rng (seed);
        std::uniform_real_distribution<double> u (0.0, 1.0);
        const double typical = std::min (1.6, 0.25 + 0.7 * stroke) * lengthScale;
        double t = 0.3;
        const int strokes = (int) (40.0 / std::max (1.0, stroke));
        for (int k = 0; k < strokes; ++k)
        {
            starts.push_back (t);
            t += stroke * (0.85 + 0.3 * u (rng));
            lengths.push_back (typical * (0.8 + 0.4 * u (rng)));
        }
        end = t;
        base.assign (starts.size(), 0.0);
        for (size_t k = 1; k < starts.size(); ++k)
            base[k] = base[k - 1] + ((k - 1) % 2 == 0 ? lengths[k - 1] : -lengths[k - 1]);
        mid = 0.5 * typical;
    }

    /** Along the stroke axis, shoulder widths; down-bow positive, centred. */
    double at (double t) const
    {
        if (t < starts[0])
            return -mid;
        const int k = (int) (std::upper_bound (starts.begin(), starts.end(), t) - starts.begin()) - 1;
        const double length = (k + 1 < (int) starts.size() ? starts[(size_t) k + 1] : end) - starts[(size_t) k];
        const double ramp = std::min (0.35 * length, 0.15), d = lengths[(size_t) k], speed = d / (length - ramp);
        const double x = std::min (t - starts[(size_t) k], length);
        double disp = 0.0;
        if (x < ramp)
            disp = speed * (x / 2.0 - ramp / (2.0 * 3.14159265358979) * std::sin (3.14159265358979 * x / ramp));
        else if (x > length - ramp)
        {
            const double y = length - x;
            disp = d - speed * (y / 2.0 - ramp / (2.0 * 3.14159265358979) * std::sin (3.14159265358979 * y / ramp));
        }
        else
            disp = speed * (ramp / 2.0) + speed * (x - ramp);
        return base[(size_t) k] + (k % 2 == 0 ? disp : -disp) - mid;
    }

    std::vector<double> reversals() const { return std::vector<double> (starts.begin() + 1, starts.end()); }
};

struct BowStats
{
    int hits = 0, total = 0;          // reversals with the window open 30 ms after them
    double falseShare = 0.0;          // share of the time announced more than 150 ms away from any reversal
    int changes = 0, reversals = 0;   // confirmed by the tracker, and how many there were
    int downBows = 0, upBows = 0;     // the direction reported in the middle of even (down) strokes: right / wrong
    int maxWindowsOpenAtOnce = 0;
};

/** Runs the tracker over the strokes at `fps` with `latency` from capture to the result, and
    replays what the audio thread would see. `body` sets up anything else at time t. */
inline BowStats bowRun (const BowStrokes& strokes, double fps, double latency, unsigned seed, cam::BowTracker::Settings s = {},
                        double width = 0.2, bool rightHand = false, bool noise = true,
                        const std::function<void (double, CamBody&)>& body = nullptr)
{
    cam::BowTracker tracker;
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> u (0.0, 1.0);
    s.violinRightHand = rightHand;

    struct Published { double ready; cam::BowTracker::Window w; };
    std::vector<Published> pubs;
    BowStats r;
    for (double t = u (rng) / fps; t < strokes.end; t += 1.0 / fps)
    {
        CamBody b;
        b.width = width;
        b.rightHand = rightHand;
        b.bowAlong = strokes.at (t);
        if (body) body (t, b);
        cam::Pose p = camPose (t, b, noise ? &rng : nullptr);
        p.readySec = t + latency + (u (rng) - 0.5) * 0.02;
        const cam::BowTracker::Window w = tracker.update (p, s);
        pubs.push_back ({ p.readySec, w });

        // the reported direction in the middle of a stroke (not near a turn)
        const int k = (int) (std::upper_bound (strokes.starts.begin(), strokes.starts.end(), t) - strokes.starts.begin()) - 1;
        if (k >= 2 && k + 1 < (int) strokes.starts.size())
        {
            const double a = strokes.starts[(size_t) k], z = strokes.starts[(size_t) k + 1];
            if (t > a + 0.4 * (z - a) && t < a + 0.6 * (z - a) && tracker.report().tracked)
            {
                const int want = k % 2 == 0 ? 1 : -1;
                r.downBows += tracker.report().direction == want ? 1 : 0;
                r.upBows += tracker.report().direction == -want ? 1 : 0;
            }
        }
    }
    r.changes = tracker.report().changes;

    std::sort (pubs.begin(), pubs.end(), [] (const Published& a, const Published& b) { return a.ready < b.ready; });
    const std::vector<double> revs = strokes.reversals();
    r.reversals = (int) revs.size();

    size_t next = 0;
    cam::BowTracker::Window now;
    const auto inForce = [&] (double t)
    {
        while (next < pubs.size() && pubs[next].ready <= t)
            now = pubs[next++].w;
        return now;
    };

    // the audio thread asks 30 ms after each reversal, after the second one
    size_t ask = 2;
    double announced = 0.0, total = 0.0;
    const double dt = 0.002;
    for (double t = 0.0; t < strokes.end - 0.2; t += dt)
    {
        const cam::BowTracker::Window w = inForce (t);
        const bool armed = cam::cueContains (cam::packCue (w), t);
        while (ask < revs.size() && t >= revs[ask] + 0.03)
        {
            ++r.total;
            r.hits += armed ? 1 : 0;
            ++ask;
        }
        if (t < 1.5)
            continue;
        double nearest = 1.0e9;
        for (double rev : revs)
            nearest = std::min (nearest, std::abs (t - rev));
        if (armed && nearest > 0.15)
            announced += dt;
        total += dt;
    }
    r.falseShare = total > 0.0 ? announced / total : 0.0;
    return r;
}

//==============================================================================
void cameraBowHand()
{
    check (! cam::BowTracker::Window().open(), "an empty window is closed");

    // --- the cue word for the audio thread
    {
        cam::BowTracker::Window w;
        w.from = 100.0;
        w.until = 100.3;
        const uint64_t word = cam::packCue (w);
        check (word != 0 && cam::cueContains (word, 100.0) && cam::cueContains (word, 100.15) && cam::cueContains (word, 100.3),
               "the window contains its own times");
        check (! cam::cueContains (word, 99.99) && ! cam::cueContains (word, 100.31) && ! cam::cueContains (word, 200.0),
               "the window does not contain times outside it");
        check (cam::packCue (cam::BowTracker::Window()) == 0 && ! cam::cueContains (0, 0.0), "no window: the word 0, which contains nothing");
        cam::BowTracker::Window wide = w;
        wide.until = wide.from + 6.0;
        check (cam::packCue (wide) == 0, "a window of 6 s is no window");
        cam::BowTracker::Window back = w;
        back.until = back.from - 1.0;
        check (cam::packCue (back) == 0, "a window that ends before it begins is none");

        const double wrap = 4294967296.0 / 1000.0;   // 2^32 ms
        cam::BowTracker::Window around;
        around.from = wrap - 0.05;
        around.until = wrap + 0.05;
        const uint64_t a = cam::packCue (around);
        check (a != 0 && cam::cueContains (a, wrap + 0.01) && cam::cueContains (a, wrap - 0.04) && ! cam::cueContains (a, wrap + 0.06)
                   && ! cam::cueContains (a, wrap - 0.06),
               "a window around the 2^32 ms wrap");
        check (! cam::cueContains (word, std::numeric_limits<double>::quiet_NaN()), "NaN is never inside");
        static_assert (std::atomic<uint64_t>::is_always_lock_free, "the cue word is one lock-free atomic");
    }

    // --- the frame age (camera queue): host now minus the presentation time, with a fallback
    {
        check (std::abs (cam::frameAge (10.0, 9.92) - 0.08) < 1e-9, "age 80 ms");
        check (cam::frameAge (10.0, 10.0) == 0.0, "age 0");
        check (cam::frameAge (10.0, 10.2) == cam::kFallbackAgeSec, "a frame from the future: fallback");
        check (cam::frameAge (10.0, 9.0) == cam::kFallbackAgeSec, "older than 0.5 s (another clock): fallback");
        check (cam::frameAge (10.0, std::numeric_limits<double>::quiet_NaN()) == cam::kFallbackAgeSec, "no time: fallback");
        check (cam::kFallbackAgeSec == 0.05, "the fallback is 50 ms");
    }

    // --- announced in time: the window is open 30 ms after a reversal
    {
        struct Case { double stroke, fps; double need; };
        const Case cases[] = { { 0.7, 30.0, 0.90 }, { 1.2, 30.0, 0.90 }, { 0.45, 30.0, 0.85 }, { 1.2, 15.0, 0.85 } };
        for (const Case& c : cases)
        {
            int hits = 0, total = 0, changes = 0, reversals = 0;
            double falseShare = 0.0;
            for (unsigned seed = 1; seed <= 8; ++seed)
            {
                const BowStats r = bowRun (BowStrokes (c.stroke, seed), c.fps, 0.09, seed + 100);
                hits += r.hits;
                total += r.total;
                changes += r.changes;
                reversals += r.reversals;
                falseShare += r.falseShare / 8.0;
            }
            const double share = total > 0 ? (double) hits / total : 0.0;
            info ("strokes of %.2f s at %.0f fps, 90 ms latency: %.0f %% announced in time, %.0f %% of the time announced away from a turn, %d of %d turns seen",
                  c.stroke, c.fps, 100.0 * share, 100.0 * falseShare, changes, reversals);
            check (share >= c.need, "strokes of %.2f s at %.0f fps: %.0f %% of the reversals announced in time (need %.0f %%)",
                   c.stroke, c.fps, 100.0 * share, 100.0 * c.need);
            check (changes >= reversals * 9 / 10 && changes <= reversals + 8, "strokes of %.2f s at %.0f fps: %d changes seen for %d reversals",
                   c.stroke, c.fps, changes, reversals);
        }

        double falseShare = 0.0;
        for (unsigned seed = 1; seed <= 8; ++seed)
            falseShare += bowRun (BowStrokes (2.5, seed), 30.0, 0.09, seed + 200).falseShare / 8.0;
        info ("strokes of 2.5 s: %.0f %% of the time announced more than 150 ms away from a turn", 100.0 * falseShare);
        check (falseShare <= 0.35, "long strokes (2.5 s): announced away from a turn %.0f %% of the time (allowed 35 %%)", 100.0 * falseShare);
    }

    // --- a stroke too short for the end zone (half the typical length) is still announced at times:
    // the hand slowing down towards its turn
    {
        int hits = 0, total = 0;
        for (double fps : { 15.0, 30.0 })
            for (unsigned seed = 1; seed <= 8; ++seed)
            {
                BowStrokes strokes (1.0, seed);
                for (size_t k = 3; k < strokes.lengths.size(); k += 4)
                    strokes.lengths[k] *= 0.5;
                for (size_t k = 1; k < strokes.starts.size(); ++k)
                    strokes.base[k] = strokes.base[k - 1] + ((k - 1) % 2 == 0 ? strokes.lengths[k - 1] : -strokes.lengths[k - 1]);

                cam::BowTracker tracker;
                std::mt19937 rng (seed + 50);
                std::uniform_real_distribution<double> u (0.0, 1.0);
                std::vector<std::pair<double, cam::BowTracker::Window>> pubs;
                for (double t = u (rng) / fps; t < strokes.end; t += 1.0 / fps)
                {
                    CamBody b;
                    b.bowAlong = strokes.at (t);
                    cam::Pose p = camPose (t, b, &rng);
                    p.readySec = t + 0.09 + (u (rng) - 0.5) * 0.02;
                    pubs.emplace_back (p.readySec, tracker.update (p, {}));
                }
                std::sort (pubs.begin(), pubs.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
                for (size_t k = 3; k + 1 < strokes.starts.size(); k += 4)   // the turn at the end of each short stroke
                {
                    const double asked = strokes.starts[k + 1] + 0.03;
                    cam::BowTracker::Window w;
                    for (const auto& [ready, window] : pubs)
                    {
                        if (ready > asked) break;
                        w = window;
                    }
                    ++total;
                    hits += cam::cueContains (cam::packCue (w), asked) ? 1 : 0;
                }
            }
        info ("strokes of half the typical length: %d of %d turns announced in time (by the slowing down)", hits, total);
        check (hits * 10 >= total, "strokes of half the typical length: only %d of %d turns announced (the prediction should catch some)", hits, total);
    }

    // --- no bowing, no window
    {
        cam::BowTracker tracker;
        std::mt19937 rng (3);
        int windows = 0;
        for (int i = 0; i < 30 * 600; ++i)
        {
            const double t = i / 30.0;
            cam::Pose p = camPose (t, CamBody(), &rng);
            p.readySec = t + 0.09;
            windows += tracker.update (p, {}).open() ? 1 : 0;
        }
        check (windows == 0 && tracker.report().changes == 0 && ! tracker.report().tracked,
               "the bow hand still for 10 min with noise: %d windows, %d changes", windows, tracker.report().changes);

        const auto quiet = [] (const std::function<void (double, CamBody&)>& move, const char* what)
        {
            cam::BowTracker tracker;
            std::mt19937 rng (4);
            int windows = 0;
            for (int i = 0; i < 30 * 60; ++i)
            {
                const double t = i / 30.0;
                CamBody b;
                move (t, b);
                cam::Pose p = camPose (t, b, &rng);
                p.readySec = t + 0.09;
                windows += tracker.update (p, {}).open() ? 1 : 0;
            }
            check (windows == 0 && tracker.report().changes == 0, "%s: %d windows, %d changes", what, windows, tracker.report().changes);
        };
        quiet ([] (double t, CamBody& b) { b.handSide = 0.5 * std::sin (2.0 * 3.14159265358979 * 0.7 * t); b.handUp = 0.3 + 0.4 * std::sin (2.0 * 3.14159265358979 * 0.5 * t); },
               "only the violin hand moving (pad)");
        quiet ([] (double t, CamBody& b) { b.cx = 0.5 + 0.08 * std::sin (2.0 * 3.14159265358979 * t / 1.2); b.cy = 0.55 + 0.03 * std::sin (2.0 * 3.14159265358979 * t / 2.0); },
               "the body swaying");
        quiet ([] (double t, CamBody& b) { const double k = camBump (std::fmod (t, 3.0), 1.0, 0.8); b.cy = 0.55 + 0.1 * k; b.width = 0.2 * (1.0 + 0.3 * k); },
               "the body bending towards the camera");
    }

    // --- threshold and debounce
    {
        cam::BowTracker::Settings s;   // threshold 0.25
        int changes = 0;
        for (unsigned seed = 1; seed <= 4; ++seed)
        {
            BowStrokes small (0.6, seed);
            for (double& l : small.lengths) l = 0.15;   // strokes of 0.15 sw
            small.base.assign (small.starts.size(), 0.0);
            for (size_t k = 1; k < small.starts.size(); ++k)
                small.base[k] = small.base[k - 1] + ((k - 1) % 2 == 0 ? 0.15 : -0.15);
            small.mid = 0.075;
            changes += bowRun (small, 30.0, 0.09, seed, s).changes;
        }
        check (changes == 0, "strokes of 0.15 sw with the threshold at 0.25: %d changes", changes);

        // quick strokes of 0.15 s: a debounce of 180 ms lets at most every other one count, 100 ms all of them
        BowStrokes quick (0.15, 7, 2.0);
        cam::BowTracker::Settings fast = s, slow = s;
        fast.debounceMs = 100.0f;
        slow.debounceMs = 180.0f;
        const BowStats a = bowRun (quick, 30.0, 0.09, 8, fast, 0.2, false, false);
        const BowStats b = bowRun (quick, 30.0, 0.09, 8, slow, 0.2, false, false);
        check (a.changes >= a.reversals * 8 / 10 && b.changes <= a.changes * 7 / 10,
               "debounce: 100 ms counts %d of %d quick turns, 180 ms only %d", a.changes, a.reversals, b.changes);
    }

    // --- direction, both violin hands, twice as far
    {
        const BowStats left = bowRun (BowStrokes (1.0, 5), 30.0, 0.09, 9);
        check (left.downBows > 0 && left.upBows == 0, "violin left: down-bows reported +1 (%d right, %d wrong)", left.downBows, left.upBows);
        const BowStats right = bowRun (BowStrokes (1.0, 5), 30.0, 0.09, 9, {}, 0.2, true);
        check (right.downBows > 0 && right.upBows == 0, "violin right (mirrored): down-bows reported +1 (%d right, %d wrong)", right.downBows, right.upBows);

        const BowStats near = bowRun (BowStrokes (1.0, 6), 30.0, 0.09, 10, {}, 0.2, false, false);
        const BowStats far = bowRun (BowStrokes (1.0, 6), 30.0, 0.09, 10, {}, 0.1, false, false);
        check (std::abs (near.changes - far.changes) <= 1 && near.changes >= near.reversals - 1,
               "twice as far: %d changes, near %d, reversals %d", far.changes, near.changes, near.reversals);

        // the stroke axis starts nearly across the line to the violin (so which way is "away" is unclear at
        // first) and turns until it points away from it: down-bows must end up reported as +1
        cam::BowTracker turned;
        BowStrokes strokes1 (1.0, 7);
        int right1 = 0, wrong1 = 0;
        for (double t = 0.0; t < strokes1.end; t += 1.0 / 30.0)
        {
            CamBody b;
            b.bowAlong = strokes1.at (t);
            b.bowTurn = 100.0 * std::max (0.0, 1.0 - t / 8.0);
            turned.update (camPose (t, b), {});
            const int k = (int) (std::upper_bound (strokes1.starts.begin(), strokes1.starts.end(), t) - strokes1.starts.begin()) - 1;
            if (t > 10.0 && k >= 0 && k + 1 < (int) strokes1.starts.size() && turned.report().tracked)
            {
                const double a = strokes1.starts[(size_t) k], z = strokes1.starts[(size_t) k + 1];
                if (t > a + 0.4 * (z - a) && t < a + 0.6 * (z - a))
                {
                    const int want = k % 2 == 0 ? 1 : -1;
                    right1 += turned.report().direction == want ? 1 : 0;
                    wrong1 += turned.report().direction == -want ? 1 : 0;
                }
            }
        }
        check (right1 > 0 && wrong1 == 0, "the axis turned towards the violin line: down-bows reported +1 afterwards (%d right, %d wrong)", right1, wrong1);

        cam::BowTracker tracker;   // the report: the hand's position and a unit axis
        CamBody b;
        BowStrokes strokes (1.0, 11);
        for (int i = 0; i < 90; ++i)
        {
            b.bowAlong = strokes.at (i / 30.0);
            cam::Pose p = camPose (i / 30.0, b);
            tracker.update (p, {});
            if (i == 89)
                check (tracker.report().tracked && std::abs (tracker.report().x - p.rightWrist.x) < 1e-6f
                           && std::abs (std::hypot (tracker.report().axisX, tracker.report().axisY) - 1.0f) < 1e-4f
                           && tracker.report().axisX < 0.0f && tracker.report().axisY > 0.0f,
                       "report: the bow wrist, and a unit axis pointing away from the violin (%.2f, %.2f)",
                       (double) tracker.report().axisX, (double) tracker.report().axisY);
        }
    }

    // --- the hand lost for 0.4 s in the end zone of a stroke (the turn happens meanwhile): the window closes,
    // its return makes no change, and the next real turn is seen again
    {
        cam::BowTracker tracker;
        BowStrokes strokes (1.2, 12);
        const double lostFrom = strokes.starts[7] - 0.3, lostUntil = lostFrom + 0.4;
        bool openBefore = false, openAfter = false;
        int changesAtLoss = -1, changesSoonAfter = -1;
        double firstChangeAfter = -1.0;
        for (double t = 0.0; t < strokes.starts[9]; t += 1.0 / 30.0)
        {
            CamBody b;
            b.bowAlong = strokes.at (t);
            cam::Pose p = camPose (t, b);
            p.readySec = t + 0.09;
            const bool lost = t >= lostFrom && t < lostUntil;
            if (lost) p.rightWrist.confidence = 0.0f;
            if (lost && changesAtLoss < 0) changesAtLoss = tracker.report().changes;
            const cam::BowTracker::Window w = tracker.update (p, {});
            if (! lost && t < lostFrom) openBefore = w.open();
            if (lost && t > lostFrom + 0.3) openAfter = openAfter || w.open();
            if (t >= lostUntil + 0.3 && changesSoonAfter < 0) changesSoonAfter = tracker.report().changes;
            if (t >= lostUntil && tracker.report().changed && firstChangeAfter < 0.0) firstChangeAfter = t;
        }
        check (openBefore, "before the loss the end zone is announced");
        check (! openAfter, "the hand lost for 0.4 s: the window is closed");
        check (changesSoonAfter == changesAtLoss, "the turn while the hand was lost is not counted on its return (%d -> %d)", changesAtLoss, changesSoonAfter);
        check (firstChangeAfter > strokes.starts[8] - 0.05 && firstChangeAfter < strokes.starts[8] + 0.4,
               "the next real turn is seen again (%.2f, turn at %.2f)", firstChangeAfter, strokes.starts[8]);
    }

    // --- reset() forgets everything
    {
        cam::BowTracker tracker;
        BowStrokes strokes (0.7, 13);
        for (double t = 0.0; t < 8.0; t += 1.0 / 30.0)
        {
            CamBody b;
            b.bowAlong = strokes.at (t);
            tracker.update (camPose (t, b), {});
        }
        check (tracker.report().changes > 5, "bowing for 8 s: changes counted (%d)", tracker.report().changes);
        tracker.reset();
        check (tracker.report().changes == 0 && ! tracker.report().tracked, "reset(): no changes, not tracked");
    }
}
