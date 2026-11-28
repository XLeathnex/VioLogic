// The geometry of the main window (see WindowLayout.h).
#include "WindowLayout.h"

#include <algorithm>
#include <cmath>

namespace layout
{

namespace
{
    // A logical size that should come out whole (1701 points at the scale w / 1701) must not
    // lose a pixel to the float division.
    int logicalSize (int screen, float scale) noexcept
    {
        return (int) std::floor ((float) screen / scale + 1.0e-3f);
    }
}

Plan windowed() noexcept
{
    return {};   // the defaults are the window of 2.0
}

Plan fullscreen (int width, int height, bool dock, int panelHeight) noexcept
{
    Plan p;
    p.fullscreen = true;
    p.dock = dock;

    const int w = std::max (1, width), h = std::max (1, height);
    const float byHeight = (float) h / (float) kRefHeight;
    float s = std::min ((float) w / (float) kWidth, byHeight);

    if (dock)
    {
        // All six columns beside the dock, unless that leaves everything smaller than 1.1x
        // while three columns at a time would be bigger.
        const float wide = std::min ((float) w / (float) (kWidth + kDockWidth + kDockRule), byHeight);
        const float paged = std::min ((float) w / (float) (kPagedMainMin + kDockWidth + kDockRule), byHeight);
        p.paged = wide < kMinGrowth && paged > wide;
        s = p.paged ? paged : wide;
    }

    s = std::clamp (s, kMinScale, kMaxScale);
    p.scale = s;
    p.width = logicalSize (w, s);
    p.height = logicalSize (h, s);
    p.offsetX = std::max (0.0f, ((float) w - (float) p.width * s) * 0.5f);
    p.offsetY = std::max (0.0f, ((float) h - (float) p.height * s) * 0.5f);

    p.mainWidth = std::max (0, p.width - (dock ? kDockWidth + kDockRule : 0));
    p.displayHeight = std::max (0, p.height - kHeaderHeight - kStatusHeight - (p.paged ? kPagedColumnsBand : kColumnsBand));

    if (dock)
    {
        p.dockHeight = std::max (0, p.height - kHeaderHeight - kStatusHeight);
        p.panelScale = panelHeight > 0 ? std::min (1.0f, (float) p.dockHeight / (float) panelHeight) : 1.0f;
        if (p.panelScale < kMinPanelScale)
        {
            p.panelScale = kMinPanelScale;
            p.panelScrolls = true;
        }
    }
    return p;
}

GraphSplit graphSplit (int displayHeight) noexcept
{
    GraphSplit split;
    split.graph = std::max (0, displayHeight - kGraphTop - kGraphBottom - kTimeRowHeight - kLevelGap);
    split.pitch = (3 * split.graph + 2) / 4;   // round (0.75 * graph)
    split.level = split.graph - split.pitch;
    return split;
}

LevelWindow levelWindow (float spanDb, float gateInDb, float gateOutDb) noexcept
{
    // The standard step shows the whole range, as 2.0 did.
    if (! (spanDb < 72.0f))
        return { -72.0f, 0.0f };

    // Narrower: both threshold lines inside, a little room below the lower one and more above
    // the upper one, where the bow's level is.
    const float high = std::max (gateInDb, gateOutDb), low = std::min (gateInDb, gateOutDb);
    const float gap = high - low;
    const float span = std::min (96.0f, std::max (spanDb, gap + 12.0f));
    const float bottom = std::clamp (std::round (low - 0.3f * (span - gap)), -96.0f, -span);
    return { bottom, bottom + span };
}

int levelMarkStep (float spanDb, int laneHeightPx) noexcept
{
    if (spanDb > 0.0f && laneHeightPx > 0)
        for (const int step : { 6, 12, 24 })
            if ((float) step * (float) laneHeightPx / spanDb >= 16.0f)
                return step;
    return 24;
}

} // namespace layout
