// ViolinMIDI - tests for the main window's geometry and the harmonizer output
// (2.1, app/WindowLayout.h, app/OutputRouting.h): the fullscreen plan on the
// common screens, the 75 / 25 split, the zoom steps, the loudness window and
// the routing decisions when devices come and go.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// WindowLayout.h and OutputRouting.h are included at its top.
#pragma once

bool same (float a, float b)
{
    return std::abs (a - b) < 1.0e-4f;
}

/** The rules every fullscreen plan keeps, whatever the screen. */
void checkPlanRules (const layout::Plan& p, int w, int h, bool dock, int panelHeight, const char* where)
{
    check (p.fullscreen, "%s: the plan is a fullscreen plan", where);
    check (p.dock == dock, "%s: dock %d as asked", where, (int) p.dock);
    check (! p.paged || dock, "%s: paged without the dock", where);
    check (p.scale >= layout::kMinScale - 1.0e-6f && p.scale <= layout::kMaxScale + 1.0e-6f, "%s: scale %.3f outside the clamp", where, (double) p.scale);

    // The logical size fills the screen: at most one logical pixel is left over on each axis.
    const float usedW = (float) p.width * p.scale, usedH = (float) p.height * p.scale;
    check (usedW <= (float) w + 0.01f && usedW > (float) w - p.scale, "%s: width %d x %.3f does not fill %d", where, p.width, (double) p.scale, w);
    check (usedH <= (float) h + 0.01f && usedH > (float) h - p.scale, "%s: height %d x %.3f does not fill %d", where, p.height, (double) p.scale, h);
    check (p.offsetX >= 0.0f && p.offsetX < p.scale && p.offsetY >= 0.0f && p.offsetY < p.scale,
           "%s: offset %.2f / %.2f is not half a remainder", where, (double) p.offsetX, (double) p.offsetY);
    check (std::abs (p.offsetX * 2.0f + usedW - (float) w) < 0.02f || p.offsetX == 0.0f, "%s: the view is not centred horizontally", where);

    // the parts add up
    const int band = p.paged ? layout::kPagedColumnsBand : layout::kColumnsBand;
    check (layout::kHeaderHeight + p.displayHeight + band + layout::kStatusHeight == p.height,
           "%s: header, display %d, band %d and status do not make %d", where, p.displayHeight, band, p.height);
    check (p.mainWidth == p.width - (dock ? layout::kDockWidth + layout::kDockRule : 0), "%s: main width %d", where, p.mainWidth);

    if (dock)
    {
        // the dock lies inside the logical size, between header and status line
        const int dockX = p.mainWidth + layout::kDockRule;
        check (dockX + layout::kDockWidth == p.width, "%s: the dock (%d + 440) does not end at %d", where, dockX, p.width);
        check (p.dockHeight == p.height - layout::kHeaderHeight - layout::kStatusHeight, "%s: dock height %d", where, p.dockHeight);
        const float shown = (float) panelHeight * p.panelScale;
        check (p.panelScrolls || shown <= (float) p.dockHeight + 0.01f, "%s: the panel (%.0f) is taller than the dock (%d)", where, (double) shown, p.dockHeight);
        check (p.panelScale <= 1.0f && p.panelScale >= layout::kMinPanelScale - 1.0e-6f, "%s: panel scale %.3f", where, (double) p.panelScale);
    }
    else
    {
        check (p.dockHeight == 0 && ! p.panelScrolls && p.panelScale == 1.0f, "%s: dock values without a dock", where);
    }
}

void windowPlan()
{
    {   // the window is the window of 2.0
        const auto p = layout::windowed();
        check (! p.fullscreen && p.width == 1260 && p.height == 724 && p.scale == 1.0f, "the window is 1260 x 724 at scale 1");
        check (! p.dock && ! p.paged && p.mainWidth == 1260 && p.displayHeight == 300, "the window has no dock, no pages and a display of 300");
        check (p.offsetX == 0.0f && p.offsetY == 0.0f && p.dockHeight == 0 && p.panelScale == 1.0f && ! p.panelScrolls, "the window has no offset");
        check (layout::kHeaderHeight + layout::kDisplayHeight + layout::kColumnsBand + layout::kStatusHeight == layout::kHeight,
               "the window is header, display, columns and status line");
    }

    // The screens of the design, panel 656 (camera.md): scale, logical size, kind, display.
    struct Expected { int w, h; bool dock; float scale; int width, height; bool paged; int display; };
    const Expected screens[] = {
        { 1280,  800, false, 1.000f, 1280,  800, false, 376 },
        { 1280,  800, true,  1.000f, 1280,  800, true,  356 },
        { 1440,  900, false, 1.125f, 1280,  800, false, 376 },
        { 1440,  900, true,  1.125f, 1280,  800, true,  356 },
        { 1470,  924, true,  1.155f, 1272,  800, true,  356 },
        { 1512,  950, false, 1.188f, 1273,  800, false, 376 },
        { 1512,  950, true,  1.188f, 1273,  800, true,  356 },
        { 1728, 1085, true,  1.356f, 1274,  800, true,  356 },
        { 1920, 1080, false, 1.350f, 1422,  800, false, 376 },
        { 1920, 1080, true,  1.129f, 1701,  956, false, 532 },
        { 2560, 1440, false, 1.800f, 1422,  800, false, 376 },
        { 2560, 1440, true,  1.505f, 1701,  956, false, 532 },
        { 3440, 1440, true,  1.800f, 1911,  800, false, 376 },
        { 1024,  768, false, 0.813f, 1260,  945, false, 521 },
    };
    for (const auto& e : screens)
    {
        char where[64];
        std::snprintf (where, sizeof (where), "%dx%d%s", e.w, e.h, e.dock ? " with dock" : "");
        const auto p = layout::fullscreen (e.w, e.h, e.dock, 656);
        checkPlanRules (p, e.w, e.h, e.dock, 656, where);
        check (std::abs (p.scale - e.scale) < 0.0015f, "%s: scale %.3f, expected %.3f", where, (double) p.scale, (double) e.scale);
        check (p.width == e.width && p.height == e.height, "%s: logical %d x %d, expected %d x %d", where, p.width, p.height, e.width, e.height);
        check (p.paged == e.paged, "%s: paged %d, expected %d", where, (int) p.paged, (int) e.paged);
        check (p.displayHeight == e.display, "%s: display %d, expected %d", where, p.displayHeight, e.display);
        if (e.dock)
            check (p.panelScale == 1.0f && ! p.panelScrolls, "%s: the panel of 656 is shown at 1.0 (%.3f)", where, (double) p.panelScale);
    }

    // 1440 x 900 with dock: the dock 840 .. 1280 x 44 .. 760 (the design's coordinates)
    {
        const auto p = layout::fullscreen (1440, 900, true, 656);
        check (p.mainWidth == 839 && p.dockHeight == 716, "1440x900 dock: main %d, dock height %d (839, 716)", p.mainWidth, p.dockHeight);
        const int columnWidth = (p.mainWidth - 48 - 2 * 28) / 3;
        check (columnWidth == 245, "1440x900 dock: paged columns %d wide (245)", columnWidth);
    }

    // Every 16:10 and 16:9 screen from 1280 to 3840 in 40-point steps, with and without dock,
    // and for both panel heights (656 after camera.md, 748 of 2.0).
    for (const int panel : { 656, 748 })
        for (const bool dock : { false, true })
            for (const int den : { 10, 9 })
            {
                layout::Plan last;
                bool haveLast = false;
                for (int w = 1280; w <= 3840; w += 40)
                {
                    const int h = w * den / 16;
                    char where[80];
                    std::snprintf (where, sizeof (where), "%dx%d%s panel %d", w, h, dock ? " dock" : "", panel);
                    const auto p = layout::fullscreen (w, h, dock, panel);
                    checkPlanRules (p, w, h, dock, panel, where);

                    if (w >= 1280 && h >= 800)
                        check (p.scale >= 1.0f - 1.0e-4f, "%s: scale %.3f below 1", where, (double) p.scale);
                    check (p.displayHeight >= 300, "%s: display %d below the window's 300", where, p.displayHeight);
                    check (p.mainWidth >= (p.paged ? layout::kPagedMainMin : layout::kWidth),
                           "%s: main %d too narrow for %s", where, p.mainWidth, p.paged ? "three columns" : "six columns");
                    check (! p.panelScrolls, "%s: the panel scrolls", where);
                    if (dock && panel == 656)
                        check (p.panelScale == 1.0f, "%s: panel 656 at %.3f", where, (double) p.panelScale);
                    if (dock && panel == 748 && den == 10)
                        check (p.panelScale >= 0.95f, "%s: panel 748 at %.3f", where, (double) p.panelScale);

                    // a bigger screen never makes things smaller while the layout stays of one kind
                    if (haveLast && last.paged == p.paged)
                        check (p.scale >= last.scale - 1.0e-5f, "%s: scale %.3f smaller than %.3f on the smaller screen",
                               where, (double) p.scale, (double) last.scale);
                    last = p;
                    haveLast = true;
                }
            }

    // the kind of layout
    for (const auto& [w, h] : { std::pair<int, int> { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } })
        check (! layout::fullscreen (w, h, true, 656).paged, "16:9 %dx%d with dock is wide", w, h);
    for (const auto& [w, h] : { std::pair<int, int> { 1440, 900 }, { 1680, 1050 }, { 1728, 1117 } })
        check (layout::fullscreen (w, h, true, 656).paged, "16:10 %dx%d with dock is paged", w, h);
    for (int w = 800; w <= 4000; w += 20)
        for (const int den : { 9, 10, 12 })
            check (! layout::fullscreen (w, w * den / 16, false, 656).paged, "%dx%d without dock is paged", w, w * den / 16);

    {   // across the switch the scale may drop on purpose: all six columns win once everything is >= 1.1x
        const auto paged = layout::fullscreen (1860, 1046, true, 656), wide = layout::fullscreen (1920, 1080, true, 656);
        check (paged.paged && std::abs (paged.scale - 1.3075f) < 0.002f, "1860x1046 dock: paged at 1.31 (%d, %.3f)", (int) paged.paged, (double) paged.scale);
        check (! wide.paged && wide.scale >= layout::kMinGrowth, "1920x1080 dock: wide at >= 1.1 (%.3f)", (double) wide.scale);
    }

    {   // a dock lower than the panel scales it down, below 0.85 it scrolls
        const auto low = layout::fullscreen (1260, 450, true, 656);
        check (low.panelScrolls && same (low.panelScale, layout::kMinPanelScale), "a 450-point screen: the docked panel scrolls at 0.85 (%.3f)", (double) low.panelScale);
        const auto mid = layout::fullscreen (1260, 500, true, 656);
        check (! mid.panelScrolls && mid.panelScale < 1.0f && mid.panelScale >= layout::kMinPanelScale,
               "a 500-point screen: the docked panel is scaled (%.3f), not scrolled", (double) mid.panelScale);
        checkPlanRules (low, 1260, 450, true, 656, "1260x450 dock");
        checkPlanRules (mid, 1260, 500, true, 656, "1260x500 dock");
    }

    {   // nonsense sizes give a usable plan, never negative parts
        const auto p = layout::fullscreen (0, 0, true, 656);
        check (p.fullscreen && p.width > 0 && p.height > 0 && p.displayHeight >= 0 && p.dockHeight >= 0 && p.mainWidth >= 0,
               "a zero screen gives no negative sizes");
        const auto huge = layout::fullscreen (7680, 4320, false, 656);
        check (same (huge.scale, layout::kMaxScale) && huge.width == 3072 && huge.height == 1728, "8K: clamped to 2.5 (%.3f, %d x %d)", (double) huge.scale, huge.width, huge.height);
    }
}

void graphSplit()
{
    // the numbers of the design
    const struct { int display, graph, pitch, level; } expected[] = {
        { 300, 244, 183, 61 }, { 356, 300, 225, 75 }, { 376, 320, 240, 80 }, { 532, 476, 357, 119 } };
    for (const auto& e : expected)
    {
        const auto s = layout::graphSplit (e.display);
        check (s.graph == e.graph && s.pitch == e.pitch && s.level == e.level, "display %d: %d = %d + %d, expected %d = %d + %d",
               e.display, s.graph, s.pitch, s.level, e.graph, e.pitch, e.level);
    }

    layout::GraphSplit last;
    for (int h = 300; h <= 900; ++h)
    {
        const auto s = layout::graphSplit (h);
        check (s.graph == h - layout::kGraphTop - layout::kGraphBottom - layout::kTimeRowHeight - layout::kLevelGap, "display %d: graph %d", h, s.graph);
        check (s.pitch + s.level == s.graph, "display %d: pitch %d + level %d != graph %d", h, s.pitch, s.level, s.graph);
        const double share = (double) s.pitch / (double) (s.pitch + s.level);
        check (std::abs (share - 0.75) <= 0.005, "display %d: pitch share %.4f", h, share);
        check (s.level >= 56, "display %d: level lane %d below 56", h, s.level);
        check (s.pitch == (int) std::lround (0.75 * (double) s.graph), "display %d: pitch %d is not round (0.75 x %d)", h, s.pitch, s.graph);
        check (s.pitch >= last.pitch && s.level >= last.level, "display %d: a part got smaller", h);
        last = s;
    }

    // too small for graphs: nothing negative
    for (const int h : { -10, 0, 30, 56, 57 })
    {
        const auto s = layout::graphSplit (h);
        check (s.graph >= 0 && s.pitch >= 0 && s.level >= 0 && s.pitch + s.level == s.graph, "display %d: negative parts", h);
    }
}

void zoomSteps()
{
    static_assert (layout::kZoomSteps == 5 && layout::kStandardZoom == 2, "five steps, the middle one standard");

    const auto& standardTime = layout::kTimeSteps[layout::kStandardZoom];
    const auto& standardHeight = layout::kHeightSteps[layout::kStandardZoom];
    check (standardTime.seconds == 6.0f && standardTime.tickSeconds == 1.0f, "the standard time step is 6 s with marks every second");
    check (standardHeight.semitones == 14.0f && standardHeight.levelSpanDb == 72.0f, "the standard height step is 14 semitones and 72 dB (2.0's view)");
    check (layout::kTimeSteps[0].seconds == 1.5f && layout::kTimeSteps[layout::kZoomSteps - 1].seconds == 24.0f, "time from 1.5 to 24 s");
    check (layout::kHeightSteps[0].semitones == 5.0f && layout::kHeightSteps[layout::kZoomSteps - 1].semitones == 36.0f, "height from 5 to 36 semitones");

    for (int i = 0; i < layout::kZoomSteps; ++i)
    {
        const auto& t = layout::kTimeSteps[i];
        const auto& y = layout::kHeightSteps[i];
        const float marks = t.seconds / t.tickSeconds;
        check (std::abs (marks - std::round (marks)) < 1.0e-4f && marks >= 2.0f && marks <= 12.0f, "step %d: %.2f time marks", i, (double) marks);
        check (y.levelSpanDb <= 72.0f && y.levelSpanDb >= 24.0f, "step %d: loudness span %.0f", i, (double) y.levelSpanDb);
        check ((y.levelSpanDb < 72.0f) == (i < 2), "step %d: only the two closest steps zoom the loudness", i);
        if (i > 0)
        {
            check (t.seconds > layout::kTimeSteps[i - 1].seconds, "time step %d does not rise", i);
            check (y.semitones > layout::kHeightSteps[i - 1].semitones, "height step %d does not rise", i);
            check (y.levelSpanDb >= layout::kHeightSteps[i - 1].levelSpanDb, "loudness span %d falls", i);
        }
    }

    // LiveDisplay keeps 24 s * 30 frames + 1 (its static_assert in Widgets.cpp checks the same)
    constexpr int kFramesPerSecond = 30, kFrames = 24 * kFramesPerSecond + 1;
    check ((float) kFrames > layout::kTimeSteps[layout::kZoomSteps - 1].seconds * (float) kFramesPerSecond, "the history holds the longest step");
}

void loudnessWindow()
{
    // the standard view is unchanged, wherever the thresholds are
    for (const auto& [in, out] : { std::pair<float, float> { -45.0f, -51.0f }, { -20.0f, -80.0f }, { -70.0f, -70.0f }, { -30.0f, -25.0f } })
        for (const float span : { 72.0f, 80.0f })
        {
            const auto w = layout::levelWindow (span, in, out);
            check (same (w.bottom, -72.0f) && same (w.top, 0.0f), "span %.0f, In %.1f / Out %.1f: %.1f .. %.1f, not -72 .. 0",
                   (double) span, (double) in, (double) out, (double) w.bottom, (double) w.top);
        }

    // the design's example
    {
        const auto a = layout::levelWindow (24.0f, -45.0f, -51.0f), b = layout::levelWindow (36.0f, -45.0f, -51.0f);
        check (same (a.bottom, -56.0f) && same (a.top, -32.0f), "In -45 / Out -51, step 0: %.0f .. %.0f (-56 .. -32)", (double) a.bottom, (double) a.top);
        check (same (b.bottom, -60.0f) && same (b.top, -24.0f), "In -45 / Out -51, step 1: %.0f .. %.0f (-60 .. -24)", (double) b.bottom, (double) b.top);
    }

    // the whole slider range: In -70 .. -20, Out -80 .. In, in 0.5-dB steps
    int bad = 0;
    for (const float span : { 24.0f, 36.0f })
        for (float in = -70.0f; in <= -20.0f + 1.0e-3f; in += 0.5f)
            for (float out = -80.0f; out <= in + 1.0e-3f; out += 0.5f)
            {
                const auto w = layout::levelWindow (span, in, out);
                const float width = w.top - w.bottom;
                const bool ok = w.bottom <= out - 3.0f + 1.0e-3f && w.top >= in + 3.0f - 1.0e-3f
                             && w.top <= 0.0f && w.bottom >= -96.0f
                             && width >= span - 1.0e-3f && width <= std::max (span, in - out + 12.0f) + 1.0e-3f
                             && same (w.bottom, std::round (w.bottom));
                // the same window when the two thresholds come the other way round (Out above In)
                const auto swapped = layout::levelWindow (span, out, in);
                if ((! ok || ! same (swapped.bottom, w.bottom) || ! same (swapped.top, w.top)) && bad++ < 6)
                    check (false, "span %.0f, In %.1f / Out %.1f: %.1f .. %.1f", (double) span, (double) in, (double) out, (double) w.bottom, (double) w.top);

                // the marks of this window are far enough apart in every lane height that occurs
                for (int lane = 56; lane <= 120; ++lane)
                {
                    const int step = layout::levelMarkStep (width, lane);
                    if ((float) step * (float) lane / width < 16.0f && bad++ < 6)
                        check (false, "span %.0f, lane %d: marks every %d dB are only %.1f px apart", (double) width, lane, step,
                               (double) ((float) step * (float) lane / width));
                }
            }
    check (bad == 0, "%d loudness windows broke a rule", bad);

    // marks: the smallest step that has room; the standard window lane keeps 0 / -24 / -48
    check (layout::levelMarkStep (72.0f, 61) == 24, "the window's standard lane: marks every 24 dB (%d)", layout::levelMarkStep (72.0f, 61));
    check (layout::levelMarkStep (24.0f, 61) == 12, "a 24-dB window in the window: every 12 dB (%d)", layout::levelMarkStep (24.0f, 61));
    check (layout::levelMarkStep (72.0f, 119) == 12, "the 16:9 fullscreen lane: every 12 dB (%d)", layout::levelMarkStep (72.0f, 119));
    check (layout::levelMarkStep (24.0f, 119) == 6, "a 24-dB window in a tall lane: every 6 dB (%d)", layout::levelMarkStep (24.0f, 119));
    for (int lane = 20; lane <= 400; lane += 7)
        for (const float span : { 24.0f, 36.0f, 48.0f, 72.0f })
        {
            const int step = layout::levelMarkStep (span, lane);
            check (step == 6 || step == 12 || step == 24, "lane %d span %.0f: step %d", lane, (double) span, step);
            if (step > 6)
                check ((float) (step / 2) * (float) lane / span < 16.0f, "lane %d span %.0f: %d dB is not the smallest step with room", lane, (double) span, step);
        }
    check (layout::levelMarkStep (0.0f, 61) == 24 && layout::levelMarkStep (72.0f, 0) == 24, "no lane: the widest step");
}

routing::Present presentWith (std::vector<std::string> inputs, std::vector<std::string> outputs, int channels,
                              const std::string& defaultOutput = "MacBook Pro-Lautsprecher")
{
    routing::Present p;
    p.inputs = std::move (inputs);
    p.outputs = std::move (outputs);
    p.defaultOutput = defaultOutput;
    p.wantedOutputChannels = channels;
    return p;
}

/** Applies a decision to what is open and asks again: a second pass must find nothing to do. */
void checkSettles (const routing::Wish& wish, const routing::InUse& before, const routing::Present& present, const char* what)
{
    const auto d = routing::reconcile (wish, before, present);
    if (d.action == routing::Decision::Action::none)
        return;
    routing::InUse after;
    after.input = d.input;
    after.output = d.output;
    after.outputChannels = d.outputChannels;
    const auto again = routing::reconcile (wish, after, present);
    check (again.action == routing::Decision::Action::none, "%s: the setup it opens is not stable (second action %d)", what, (int) again.action);
}

void outputRouting()
{
    using Action = routing::Decision::Action;

    // pairs and their names
    const int counts[] = { 0, 1, 1, 2, 2, 3, 3, 4, 4, 5 };
    for (int n = 0; n <= 9; ++n)
        check (routing::pairCount (n) == counts[n], "%d channels: %d pairs, expected %d", n, routing::pairCount (n), counts[n]);
    check (routing::pairCount (-2) == 0, "negative channel counts have no pairs");
    check (routing::pairLabel (0, 2) == "Out 1/2", "pair 0 of 2: %s", routing::pairLabel (0, 2).c_str());
    check (routing::pairLabel (3, 8) == "Out 7/8", "pair 3 of 8: %s", routing::pairLabel (3, 8).c_str());
    check (routing::pairLabel (2, 5) == "Out 5 (mono)", "pair 2 of 5: %s", routing::pairLabel (2, 5).c_str());
    check (routing::pairLabel (0, 1) == "Out 1 (mono)", "pair 0 of 1: %s", routing::pairLabel (0, 1).c_str());
    check (routing::pairLabel (1, 5) == "Out 3/4", "pair 1 of 5: %s", routing::pairLabel (1, 5).c_str());
    check (routing::pairLabel (1, 0) == "Out 3/4", "a stored pair of an unknown device: %s", routing::pairLabel (1, 0).c_str());

    check (routing::clampPair (5, 4) == 1 && routing::clampPair (-1, 4) == 0 && routing::clampPair (3, 0) == 0
           && routing::clampPair (2, 5) == 2 && routing::clampPair (2, 6) == 2 && routing::clampPair (3, 6) == 2, "clampPair");

    const auto channels = [] (int pair, int n, int first, int count)
    {
        const auto c = routing::channelsFor (pair, n);
        check (c.first == first && c.count == count, "pair %d of %d channels: first %d count %d, expected %d / %d", pair, n, c.first, c.count, first, count);
    };
    channels (0, 2, 0, 2);
    channels (1, 4, 2, 2);
    channels (2, 5, 4, 1);    // the odd last channel: mono
    channels (0, 1, 0, 1);
    channels (0, 0, 0, 0);    // no channels: nothing to enable
    channels (7, 4, 2, 2);    // a stored pair beyond the device: its last pair
    channels (-3, 8, 0, 2);

    check (! routing::clocksDiffer ("Scarlett 2i2", "Scarlett 2i2"), "the same device: one clock");
    check (routing::clocksDiffer ("Scarlett 2i2", "BlackHole 2ch"), "different devices: two clocks");
    check (! routing::clocksDiffer ("", "BlackHole 2ch") && ! routing::clocksDiffer ("Scarlett 2i2", ""), "no clock hint without both devices");

    const std::vector<std::string> outs = { "MacBook Pro-Lautsprecher", "BlackHole 2ch", "Scarlett 2i2" };
    check (routing::keepSavedOutput ("", outs), "no saved output: nothing to remove");
    check (routing::keepSavedOutput ("BlackHole 2ch", outs), "a saved output that is there stays");
    check (! routing::keepSavedOutput ("Babyface Pro", outs), "a saved output that is missing is removed");
    check (! routing::keepSavedOutput ("blackhole 2ch", outs), "device names are compared exactly");
    check (! routing::keepSavedOutput ("BlackHole 2ch", {}), "no outputs at all: the saved one is missing");
    check (routing::blackHole ("BlackHole 2ch") && routing::blackHole ("blackhole 16ch")
           && routing::blackHole ("Interface + BLACK HOLE 64ch"), "BlackHole drivers and named aggregate devices");
    check (! routing::blackHole ("Scarlett 2i2") && ! routing::blackHole ("Blackbird") && ! routing::blackHole (""),
           "other devices leave direct monitoring available");

    // BlackHole is the clock. Input preference order and stale buffers must not change its rate.
    for (double rate : { 44100.0, 48000.0 })
    {
        const auto t = routing::blackHoleTiming (rate, 512, { 96000, 48000, 44100 }, { 32, 64, 128, 512 }, { 128, 512, 64 });
        check (t.usable() && t.rate == rate && t.buffer == 64, "BlackHole %.0f Hz: shared 64 samples", rate);
        const auto chosen = routing::blackHoleTiming (rate, 128, { rate }, { 64, 128 }, { 64, 128 });
        check (chosen.rate == rate && chosen.buffer == 128, "BlackHole %.0f Hz: keep explicit 128 samples", rate);
    }
    check (routing::blackHoleTiming (48000, 64, { 48000 }, { 128, 256 }, { 64, 128 }).buffer == 128,
           "if only 128 samples are common, use them");
    check (routing::blackHoleTiming (48000, 0, { 48000 }, { 512, 256 }, { 512, 256, 64 }).buffer == 256,
           "if neither live size is available, take the smallest supported common buffer");
    check (! routing::blackHoleTiming (44100, 128, { 48000 }, { 128 }, { 128 }).usable()
           && ! routing::blackHoleTiming (0, 128, { 44100, 48000 }, { 128 }, { 128 }).usable(),
           "missing or incompatible sample rate: never silently substitute a new clock");
    check (! routing::blackHoleTiming (48000, 128, { 48000 }, { 128 }, { 64 }).usable(),
           "the two devices need a shared buffer size");

    // --- reconcile: the eight cases of the design
    const std::string mic = "MacBook Pro-Mikrofon", speakers = "MacBook Pro-Lautsprecher", scarlett = "Scarlett 2i2",
                      blackhole = "BlackHole 2ch";

    routing::Wish wish;
    wish.input = scarlett;
    wish.output = blackhole;
    wish.pair = 0;
    wish.harmonizerOn = true;

    {   // 1. JUCE fell back to the default input (and the speakers) after BlackHole vanished
        routing::InUse use { mic, speakers, { 0, 2 } };
        const auto present = presentWith ({ mic, scarlett }, { speakers, scarlett }, 0);
        const auto d = routing::reconcile (wish, use, present);
        check (d.action == Action::restoreInput && d.input == scarlett && d.output.empty() && d.outputChannels.count == 0,
               "fallback: the violin's input comes back without an output (action %d, out '%s')", (int) d.action, d.output.c_str());
        checkSettles (wish, use, present, "fallback");
    }
    {   // 2. BlackHole came back
        routing::InUse use { scarlett, "", {} };
        const auto present = presentWith ({ mic, scarlett }, { speakers, blackhole, scarlett }, 2);
        const auto d = routing::reconcile (wish, use, present);
        check (d.action == Action::openOutput && d.input == scarlett && d.output == blackhole && d.outputChannels.first == 0
               && d.outputChannels.count == 2, "the output is back: opened on its pair (action %d)", (int) d.action);
        checkSettles (wish, use, present, "back");
    }
    {   // 3. BlackHole vanished, JUCE still has it set
        routing::InUse use { scarlett, blackhole, { 0, 2 } };
        const auto present = presentWith ({ mic, scarlett }, { speakers, scarlett }, 0);
        const auto d = routing::reconcile (wish, use, present);
        check (d.action == Action::dropOutput && d.input == scarlett && d.output.empty(), "the output vanished: dropped, the input stays (action %d)", (int) d.action);
        checkSettles (wish, use, present, "vanished");
    }
    {   // 4. a new pair on the same device
        auto w = wish;
        w.output = scarlett;
        w.pair = 1;
        routing::InUse use { scarlett, scarlett, { 0, 2 } };
        const auto present = presentWith ({ mic, scarlett }, { speakers, scarlett }, 4);
        const auto d = routing::reconcile (w, use, present);
        check (d.action == Action::openOutput && d.output == scarlett && d.outputChannels.first == 2 && d.outputChannels.count == 2,
               "a new pair: Out 3/4 opened (action %d, first %d)", (int) d.action, d.outputChannels.first);
        checkSettles (w, use, present, "pair");
    }
    {   // 5. Automatisch, harmonizer on, no output yet: the macOS default on the pair
        auto w = wish;
        w.output.clear();
        routing::InUse use { scarlett, "", {} };
        const auto present = presentWith ({ mic, scarlett }, { speakers, scarlett }, 2);
        const auto d = routing::reconcile (w, use, present);
        check (d.action == Action::openDefault && d.input == scarlett && d.output == speakers && d.outputChannels.count == 2,
               "Automatisch: the default output (action %d, '%s')", (int) d.action, d.output.c_str());
        checkSettles (w, use, present, "Automatisch");

        // ... on its second pair, when the pair says so
        w.pair = 1;
        const auto d2 = routing::reconcile (w, routing::InUse { scarlett, speakers, { 0, 2 } }, presentWith ({ scarlett }, { speakers }, 4));
        check (d2.action == Action::openDefault && d2.outputChannels.first == 2, "Automatisch on Out 3/4 (action %d)", (int) d2.action);
    }
    {   // 6. Automatisch, harmonizer off: nothing is opened (2.0)
        auto w = wish;
        w.output.clear();
        w.harmonizerOn = false;
        const auto d = routing::reconcile (w, routing::InUse { scarlett, "", {} }, presentWith ({ scarlett }, { speakers, scarlett }, 2));
        check (d.action == Action::none, "Automatisch, harmonizer off: nothing (action %d)", (int) d.action);
        // ... and an output 2.0 opened earlier is left open
        const auto kept = routing::reconcile (w, routing::InUse { scarlett, speakers, { 0, 2 } }, presentWith ({ scarlett }, { speakers }, 2));
        check (kept.action == Action::none, "Automatisch, harmonizer off: the open output stays (action %d)", (int) kept.action);
    }
    {   // 7. the wanted input is missing: nothing to restore
        routing::InUse use { mic, blackhole, { 0, 2 } };
        const auto d = routing::reconcile (wish, use, presentWith ({ mic }, { speakers, blackhole }, 2));
        check (d.action == Action::none, "the input is missing: nothing (action %d)", (int) d.action);
    }
    {   // 8. all as wanted
        routing::InUse use { scarlett, blackhole, { 0, 2 } };
        const auto d = routing::reconcile (wish, use, presentWith ({ mic, scarlett }, { speakers, blackhole, scarlett }, 2));
        check (d.action == Action::none, "as wanted: nothing (action %d)", (int) d.action);
    }

    // --- more edges
    {
        auto w = wish;
        w.output.clear();
        const auto present = presentWith ({ scarlett }, { speakers, blackhole }, 2, blackhole);
        routing::InUse use { scarlett, speakers, { 0, 2 } };
        const auto d = routing::reconcile (w, use, present);
        check (d.action == Action::openDefault && d.output == blackhole, "Automatisch tracks a change to BlackHole");
        checkSettles (w, use, present, "automatic BlackHole");

        w.harmonizerOn = false;
        use.output = blackhole;
        const auto left = presentWith ({ scarlett }, { speakers, blackhole }, 2, speakers);
        check (routing::reconcile (w, use, left).action == Action::dropOutput,
               "leaving BlackHole while off releases the monitor lock without starting speakers");
        checkSettles (w, use, left, "leaving BlackHole");
    }
    {   // JUCE kept the violin's input but put the voices on the speakers in place of a missing device
        routing::InUse use { scarlett, speakers, { 0, 2 } };
        const auto present = presentWith ({ scarlett }, { speakers }, 0);
        const auto d = routing::reconcile (wish, use, present);
        check (d.action == Action::dropOutput && d.input == scarlett, "no stand-in output for a missing device (action %d)", (int) d.action);
        checkSettles (wish, use, present, "stand-in");
    }
    {   // the interface came back with input and output: both in one step
        auto w = wish;
        w.output = scarlett;
        routing::InUse use { mic, "", {} };
        const auto present = presentWith ({ mic, scarlett }, { speakers, scarlett }, 2);
        const auto d = routing::reconcile (w, use, present);
        check (d.action == Action::restoreInput && d.input == scarlett && d.output == scarlett && d.outputChannels.count == 2,
               "the interface is back: input and output together (action %d, out '%s')", (int) d.action, d.output.c_str());
        checkSettles (w, use, present, "interface back");
    }
    {   // a mono last channel
        auto w = wish;
        w.output = scarlett;
        w.pair = 2;
        const auto d = routing::reconcile (w, routing::InUse { scarlett, "", {} }, presentWith ({ scarlett }, { scarlett }, 5));
        check (d.action == Action::openOutput && d.outputChannels.first == 4 && d.outputChannels.count == 1, "Out 5 (mono) (action %d, count %d)",
               (int) d.action, d.outputChannels.count);
    }
    {   // the device's channel count is not known: what is open stays, nothing is dropped
        routing::InUse use { scarlett, blackhole, { 0, 2 } };
        const auto d = routing::reconcile (wish, use, presentWith ({ scarlett }, { blackhole }, 0));
        check (d.action == Action::none, "unknown channel count: the open output stays (action %d)", (int) d.action);
        const auto closed = routing::reconcile (wish, routing::InUse { scarlett, "", {} }, presentWith ({ scarlett }, { blackhole }, 0));
        check (closed.action == Action::none, "unknown channel count: nothing opened with no channels (action %d)", (int) closed.action);
    }
    {   // the input comes back while the chosen output's channels are not known: the input alone, never an output without channels
        routing::InUse use { mic, "", {} };
        const auto d = routing::reconcile (wish, use, presentWith ({ mic, scarlett }, { blackhole }, 0));
        check (d.action == Action::restoreInput && d.input == scarlett && d.output.empty() && d.outputChannels.count == 0,
               "unknown channel count: the input comes back alone (out '%s', count %d)", d.output.c_str(), d.outputChannels.count);
    }
    {   // Automatisch with the harmonizer off: when the input comes back, the output 2.0 opened stays with it
        auto w = wish;
        w.output.clear();
        w.harmonizerOn = false;
        routing::InUse use { mic, speakers, { 0, 2 } };
        const auto present = presentWith ({ mic, scarlett }, { speakers }, 2);
        const auto d = routing::reconcile (w, use, present);
        check (d.action == Action::restoreInput && d.input == scarlett && d.output == speakers && d.outputChannels.count == 2,
               "Automatisch, off: the input comes back with the open output (out '%s')", d.output.c_str());
        checkSettles (w, use, present, "Automatisch off, input back");
    }
    {   // no input was ever chosen: never "restored"
        auto w = wish;
        w.input.clear();
        const auto d = routing::reconcile (w, routing::InUse { mic, blackhole, { 0, 2 } }, presentWith ({ mic }, { blackhole }, 2));
        check (d.action == Action::none, "no chosen input: nothing to restore (action %d)", (int) d.action);
    }
    {   // Automatisch while the default output itself is missing: nothing
        auto w = wish;
        w.output.clear();
        const auto d = routing::reconcile (w, routing::InUse { scarlett, "", {} }, presentWith ({ scarlett }, { scarlett }, 2, "Gone"));
        check (d.action == Action::none, "no default output: nothing (action %d)", (int) d.action);
    }
}
