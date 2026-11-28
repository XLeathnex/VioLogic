// The colour marker on the violin scroll (see CameraMarker.h).
#include "CameraMarker.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace cam
{

namespace
{
    // Pipette.
    constexpr int   kSeedRadius = 4;          // px around the click where the sticker's seed is looked for
    constexpr float kSeedMinSat = 0.18f;      // a seed's 3 x 3 mean must have at least this much colour (else: grey, nothing)
    constexpr int   kFillRadius = 16;         // the sticker is filled inside this box around the seed
    constexpr int   kFillSide = 2 * kFillRadius + 1;
    constexpr int   kFillCells = kFillSide * kFillSide;
    constexpr float kFillHue = 20.0f, kFillSat = 0.25f, kFillVal = 0.35f;   // a sticker pixel against the seed
    constexpr int   kMinPixels = 4;
    constexpr float kCommonShare = 0.003f;    // the colour elsewhere in the picture above this share: a warning

    // Finder.
    constexpr double kTrackedSec = 0.5;       // seen this recently: nearness counts, and far jumps wait
    constexpr double kNearSigma = 0.12;
    constexpr float  kFarJump = 0.25f, kConfirmJump = 0.05f;
    constexpr float  kAmbiguousShare = 0.6f;

    inline float clampf (float v, float lo, float hi) noexcept { return std::min (hi, std::max (lo, v)); }

    /** a - b in degrees, -180 .. 180. */
    inline float hueDelta (float a, float b) noexcept
    {
        float d = std::fmod (a - b, 360.0f);
        if (d < -180.0f) d += 360.0f;
        if (d >= 180.0f) d -= 360.0f;
        return d;
    }

    inline const uint8_t* pixelAt (const PixelView& v, int x, int y) noexcept
    {
        return v.data + (size_t) y * (size_t) v.rowBytes + (size_t) x * (size_t) v.pixelBytes;
    }

    inline Hsv hsvAt (const PixelView& v, int x, int y) noexcept
    {
        const uint8_t* p = pixelAt (v, x, y);
        return toHsv (p[v.red], p[v.green], p[v.blue]);
    }

    /** Median of the first n values (reordered); n > 0. */
    float median (float* values, int n) noexcept
    {
        float* mid = values + n / 2;
        std::nth_element (values, mid, values + n);
        return *mid;
    }

    /** Median and median absolute deviation; `scratch` holds n floats. */
    void medianAndSpread (const float* values, int n, float* scratch, float& med, float& mad) noexcept
    {
        std::copy (values, values + n, scratch);
        med = median (scratch, n);
        for (int i = 0; i < n; ++i)
            scratch[i] = std::abs (values[i] - med);
        mad = median (scratch, n);
    }
}

//==============================================================================
Hsv toHsv (int r, int g, int b) noexcept
{
    const int mx = std::max (r, std::max (g, b)), mn = std::min (r, std::min (g, b)), d = mx - mn;
    Hsv out;
    out.v = (float) mx / 255.0f;
    out.s = mx > 0 ? (float) d / (float) mx : 0.0f;
    if (d == 0)
        return out;

    float h = 0.0f;
    if (mx == r)
        h = 60.0f * (float) (g - b) / (float) d;
    else if (mx == g)
        h = 60.0f * (2.0f + (float) (b - r) / (float) d);
    else
        h = 60.0f * (4.0f + (float) (r - g) / (float) d);
    out.h = h < 0.0f ? h + 360.0f : h;
    return out;
}

bool MarkerColour::matches (const Hsv& p, float toleranceScale) const noexcept
{
    const float k = clampf (toleranceScale, 0.1f, 4.0f);
    if (std::abs (hueDelta (p.h, hue)) > hueTol * k)
        return false;

    const float satLow = std::max (kMinSat, sat - satTol * k), valLow = std::max (kMinVal, val - valTol * k);
    return p.s >= satLow && p.s <= sat + satTol * k && p.v >= valLow && p.v <= val + valTol * k;
}

//==============================================================================
Pick pickColour (const PixelView& view, float x, float y) noexcept
{
    Pick out;
    if (view.data == nullptr || view.width <= 0 || view.height <= 0)
        return out;

    const int w = view.width, h = view.height;
    const float bufferX = view.mirrored ? 1.0f - x : x;
    const int clickX = std::min (w - 1, std::max (0, (int) std::floor (bufferX * (float) w)));
    const int clickY = std::min (h - 1, std::max (0, (int) std::floor (y * (float) h)));

    // 1. The seed: near the click, the most colourful spot (3 x 3 means, so noise on grey is no colour).
    const auto meanHsv = [&view, w, h] (int cx, int cy)
    {
        int r = 0, g = 0, b = 0, n = 0;
        for (int yy = std::max (0, cy - 1); yy <= std::min (h - 1, cy + 1); ++yy)
            for (int xx = std::max (0, cx - 1); xx <= std::min (w - 1, cx + 1); ++xx)
            {
                const uint8_t* p = pixelAt (view, xx, yy);
                r += p[view.red];
                g += p[view.green];
                b += p[view.blue];
                ++n;
            }
        return toHsv (r / n, g / n, b / n);
    };

    int seedX = -1, seedY = -1;
    Hsv seed;
    float bestScore = -1.0f;
    for (int yy = std::max (0, clickY - kSeedRadius); yy <= std::min (h - 1, clickY + kSeedRadius); ++yy)
        for (int xx = std::max (0, clickX - kSeedRadius); xx <= std::min (w - 1, clickX + kSeedRadius); ++xx)
        {
            const Hsv c = meanHsv (xx, yy);
            if (c.s >= kSeedMinSat && c.s * c.v > bestScore)
            {
                bestScore = c.s * c.v;
                seed = c;
                seedX = xx;
                seedY = yy;
            }
        }
    if (seedX < 0)
        return out;   // nothing

    // 2. Flood fill (4-connected) from the seed over pixels close to its colour, inside a box around it.
    const int x0 = std::max (0, seedX - kFillRadius), y0 = std::max (0, seedY - kFillRadius);
    const int x1 = std::min (w - 1, seedX + kFillRadius), y1 = std::min (h - 1, seedY + kFillRadius);
    bool  visited[kFillCells] = {};
    int   stack[kFillCells];
    float hues[kFillCells], sats[kFillCells], vals[kFillCells], scratch[kFillCells];
    int   top = 0, n = 0;

    const auto cell = [x0, y0] (int xx, int yy) { return (yy - y0) * kFillSide + (xx - x0); };
    const auto close = [&seed] (const Hsv& c)
    {
        return std::abs (hueDelta (c.h, seed.h)) <= kFillHue && std::abs (c.s - seed.s) <= kFillSat && std::abs (c.v - seed.v) <= kFillVal;
    };

    visited[cell (seedX, seedY)] = true;
    stack[top++] = cell (seedX, seedY);
    while (top > 0)
    {
        const int c = stack[--top];
        const int cx = x0 + c % kFillSide, cy = y0 + c / kFillSide;
        const Hsv p = hsvAt (view, cx, cy);
        if (! close (p))
            continue;

        hues[n] = hueDelta (p.h, seed.h);   // unwrapped around the seed's hue
        sats[n] = p.s;
        vals[n] = p.v;
        ++n;

        const int nx[4] = { cx - 1, cx + 1, cx, cx };
        const int ny[4] = { cy, cy, cy - 1, cy + 1 };
        for (int k = 0; k < 4; ++k)
        {
            if (nx[k] < x0 || nx[k] > x1 || ny[k] < y0 || ny[k] > y1)
                continue;
            const int next = cell (nx[k], ny[k]);
            if (! visited[next])
            {
                visited[next] = true;
                stack[top++] = next;
            }
        }
    }
    if (n < kMinPixels)
        return out;   // nothing

    // 3. Median and spread of each channel.
    float hueMed = 0.0f, hueMad = 0.0f, satMed = 0.0f, satMad = 0.0f, valMed = 0.0f, valMad = 0.0f;
    medianAndSpread (hues, n, scratch, hueMed, hueMad);
    medianAndSpread (sats, n, scratch, satMed, satMad);
    medianAndSpread (vals, n, scratch, valMed, valMad);

    // 4. Tolerances from the spread; value gets the widest, stage light changes brightness most.
    MarkerColour& c = out.colour;
    c.hue = std::fmod (seed.h + hueMed + 360.0f, 360.0f);
    c.sat = satMed;
    c.val = valMed;
    c.hueTol = clampf (3.0f * hueMad + 6.0f, 8.0f, 30.0f);
    c.satTol = clampf (3.0f * satMad + 0.12f, 0.15f, 0.45f);
    c.valTol = clampf (3.0f * valMad + 0.25f, 0.40f, 0.60f);
    c.area = (float) n / ((float) w * (float) h);
    out.pixels = n;

    // 5. Too pale or too dark: not saved.
    if (satMed < MarkerColour::kMinSat)
    {
        out.problem = Pick::Problem::pale;
        return out;
    }
    if (valMed < MarkerColour::kMinVal)
    {
        out.problem = Pick::Problem::dark;
        return out;
    }

    // 6. The same colour elsewhere in the picture: usable, with a warning.
    int outside = 0, same = 0;
    for (int yy = 0; yy < h; ++yy)
        for (int xx = 0; xx < w; ++xx)
        {
            if (xx >= x0 && xx <= x1 && yy >= y0 && yy <= y1)
                continue;
            ++outside;
            same += c.matches (hsvAt (view, xx, yy)) ? 1 : 0;
        }
    out.elsewhere = outside > 0 ? (float) same / (float) outside : 0.0f;
    c.valid = true;
    out.problem = out.elsewhere > kCommonShare ? Pick::Problem::common : Pick::Problem::none;
    return out;
}

//==============================================================================
void MarkerFinder::prepare (int maxCells)
{
    labels.assign ((size_t) std::max (0, maxCells), -1);
    parent.assign ((size_t) kMaxLabels, 0);
    blobs.assign ((size_t) kMaxLabels, Blob());
}

void MarkerFinder::reset() noexcept
{
    last = Point();
    lastTime = -1.0;
    lastArea = 0.0f;
    pending = Point();
    hasPending = false;
}

int MarkerFinder::root (int label) noexcept
{
    while (parent[(size_t) label] != label)
    {
        parent[(size_t) label] = parent[(size_t) parent[(size_t) label]];   // path halving
        label = parent[(size_t) label];
    }
    return label;
}

Point MarkerFinder::find (const PixelView& view, int step, const MarkerColour& colour, float toleranceScale, double timeSec) noexcept
{
    const Point none;
    if (! colour.valid || view.data == nullptr || step < 1 || view.width <= 0 || view.height <= 0)
        return none;

    const int gw = view.width / step, gh = view.height / step, cells = gw * gh;
    if (cells <= 0 || (size_t) cells > labels.size() || parent.size() < (size_t) kMaxLabels)
        return none;   // prepare() was not called for this size

    // 1. Mask and provisional labels, joined with union-find against the upper and left neighbours.
    const float k = clampf (toleranceScale, 0.1f, 4.0f);
    const float valLow = std::max (MarkerColour::kMinVal, colour.val - colour.valTol * k);
    const float satLow = std::max (MarkerColour::kMinSat, colour.sat - colour.satTol * k);
    const int minMax = (int) std::ceil (255.0f * valLow);
    int labelCount = 0;

    for (int gy = 0; gy < gh; ++gy)
    {
        const uint8_t* row = view.data + (size_t) (gy * step) * (size_t) view.rowBytes;
        int32_t* out = labels.data() + (size_t) gy * (size_t) gw;
        for (int gx = 0; gx < gw; ++gx)
        {
            const uint8_t* p = row + (size_t) (gx * step) * (size_t) view.pixelBytes;
            const int r = p[view.red], g = p[view.green], b = p[view.blue];
            const int mx = std::max (r, std::max (g, b)), mn = std::min (r, std::min (g, b));
            int32_t label = -1;

            // A quick rejection on value and saturation before the hue is computed.
            if (mx >= minMax && (float) (mx - mn) >= (float) mx * satLow && colour.matches (toHsv (r, g, b), k))
            {
                const int32_t up = gy > 0 ? out[gx - gw] : -1, left = gx > 0 ? out[gx - 1] : -1;
                if (up < 0 && left < 0)
                {
                    if (labelCount == kMaxLabels)
                        return none;   // the colour is everywhere
                    label = labelCount;
                    parent[(size_t) labelCount] = labelCount;
                    ++labelCount;
                }
                else if (up >= 0 && left >= 0)
                {
                    const int a = root (up), c = root (left);
                    label = std::min (a, c);
                    parent[(size_t) std::max (a, c)] = label;
                }
                else
                {
                    label = up >= 0 ? up : left;
                }
            }
            out[gx] = label;
        }
    }

    // 2. Area and centre sums per blob.
    for (int i = 0; i < labelCount; ++i)
        blobs[(size_t) i] = Blob();
    for (int gy = 0; gy < gh; ++gy)
    {
        const int32_t* in = labels.data() + (size_t) gy * (size_t) gw;
        for (int gx = 0; gx < gw; ++gx)
        {
            if (in[gx] < 0)
                continue;
            Blob& blob = blobs[(size_t) root (in[gx])];
            ++blob.area;
            blob.sx += gx;
            blob.sy += gy;
        }
    }

    // 3. + 4. Candidates of about the sticker's size; the nearest to where it was wins while it is tracked.
    const double expected = (double) colour.area * cells;
    const double minArea = std::max (3.0, 0.25 * expected);
    const double maxArea = std::max (12.0, std::min (0.03 * cells, 6.0 * expected));
    const bool tracked = lastTime >= 0.0 && timeSec >= lastTime && timeSec - lastTime <= kTrackedSec;

    struct Candidate { double score = -1.0; int area = 0; float x = 0.0f, y = 0.0f; };
    Candidate best, second;
    for (int i = 0; i < labelCount; ++i)
    {
        const Blob& blob = blobs[(size_t) i];
        if (parent[(size_t) i] != i || blob.area < minArea || blob.area > maxArea)
            continue;

        Candidate c;
        c.area = blob.area;
        const float cx = (float) ((blob.sx / blob.area + 0.5) * step / view.width);
        c.x = view.mirrored ? 1.0f - cx : cx;
        c.y = (float) ((blob.sy / blob.area + 0.5) * step / view.height);
        c.score = blob.area;
        if (tracked)
        {
            const double dx = c.x - last.x, dy = c.y - last.y;
            c.score *= std::exp (-(dx * dx + dy * dy) / (2.0 * kNearSigma * kNearSigma));
        }

        if (c.score > best.score)
        {
            second = best;
            best = c;
        }
        else if (c.score > second.score)
        {
            second = c;
        }
    }

    if (best.score < 0.0)
    {
        hasPending = false;
        return none;
    }

    // 5. A far jump while tracked counts only when the frame before saw the same.
    if (tracked && std::hypot (best.x - last.x, best.y - last.y) > kFarJump)
    {
        const bool confirmed = hasPending && std::hypot (best.x - pending.x, best.y - pending.y) <= kConfirmJump;
        if (! confirmed)
        {
            pending.x = best.x;
            pending.y = best.y;
            hasPending = true;
            return none;
        }
    }
    hasPending = false;

    // 6. The centre, and how sure: the size against the picked one, less if another blob is nearly as big.
    Point found;
    found.x = best.x;
    found.y = best.y;
    found.confidence = expected > 0.0 ? clampf ((float) (best.area / expected), 0.3f, 1.0f) : 0.8f;
    if (second.score >= 0.0 && (float) second.area >= kAmbiguousShare * (float) best.area)
        found.confidence *= 0.6f;

    last = found;
    lastTime = timeSec;
    lastArea = (float) best.area;
    return found;
}

} // namespace cam
