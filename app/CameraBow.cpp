// The bow hand (see CameraBow.h).
#include "CameraBow.h"

#include <algorithm>
#include <cmath>

namespace cam
{

namespace
{
    constexpr float  kMinConfidence = 0.3f;     // below this a point is a guess
    constexpr float  kMinShoulderWidth = 0.03f;

    constexpr double kRefSmoothSec = 0.3;       // the shoulders are smoothed against their jitter ...
    constexpr float  kRefLagLimit = 0.03f;      // ... but never lag more than this (shoulder widths), so swaying is not bowing
    constexpr double kRefHoldSec = 0.5;         // shoulders unseen this long: no reference
    constexpr double kGapSec = 0.25;            // no valid frame this long: the stroke starts afresh

    constexpr double kAxisSec = 1.5;            // the stroke axis from the samples of this long
    constexpr int    kAxisMinSamples = 8;
    constexpr float  kMinSpread = 0.06f;        // shoulder widths along the axis (standard deviation): below, not bowing
    constexpr float  kOrientShare = 0.3f;       // the axis must point this clearly to or from the violin to tell the side
    constexpr int    kFitSamples = 5;           // quadratic fit: position, speed and acceleration now
    constexpr float  kStartSpeed = 0.3f;        // sw/s: the first stroke's direction

    constexpr double kLead = 0.10, kLag = 0.12; // around a turn (confirmed or predicted)
    constexpr float  kZoneShare = 0.7f;         // the end zone: this share of the typical stroke
    constexpr double kZoneBefore = 0.05, kZoneAfter = 1.0, kZoneRenew = 0.5;
    constexpr float  kMinDeceleration = 1.5f;   // sw/s^2 towards a turn
    constexpr float  kSlowShare = 0.6f, kSlowFloor = 0.3f;
    constexpr float  kPredictTravelShare = 0.5f;
    constexpr double kHorizon = 0.25, kWithdrawAhead = 0.04;
    constexpr double kLongestWindow = 1.5;

    constexpr double kLongestCueSec = 5.0;      // a longer window is no window
    constexpr double kLargestClockSec = 1.0e12;

    inline float clampf (float v, float lo, float hi) noexcept { return std::min (hi, std::max (lo, v)); }
    inline bool  seen (const Point& p) noexcept                { return p.confidence >= kMinConfidence; }

    bool shoulders (const Pose& p, float& midX, float& midY, float& width) noexcept
    {
        if (! p.valid || ! seen (p.leftShoulder) || ! seen (p.rightShoulder))
            return false;

        midX = 0.5f * (p.leftShoulder.x + p.rightShoulder.x);
        midY = 0.5f * (p.leftShoulder.y + p.rightShoulder.y);
        width = std::hypot (p.leftShoulder.x - p.rightShoulder.x, p.leftShoulder.y - p.rightShoulder.y);
        return width >= kMinShoulderWidth;
    }

    /** Least squares s(x) = c0 + c1 x + c2 x^2; false if the times do not allow it. */
    bool fitQuadratic (const double* x, const double* y, int n, double& c0, double& c1, double& c2) noexcept
    {
        double sx[5] = {}, sy[3] = {};
        for (int i = 0; i < n; ++i)
        {
            double p = 1.0;
            for (int k = 0; k < 5; ++k)
            {
                sx[k] += p;
                if (k < 3)
                    sy[k] += p * y[i];
                p *= x[i];
            }
        }

        double m[3][4] = { { sx[0], sx[1], sx[2], sy[0] }, { sx[1], sx[2], sx[3], sy[1] }, { sx[2], sx[3], sx[4], sy[2] } };
        for (int c = 0; c < 3; ++c)
        {
            int pivot = c;
            for (int r = c + 1; r < 3; ++r)
                if (std::abs (m[r][c]) > std::abs (m[pivot][c]))
                    pivot = r;
            if (std::abs (m[pivot][c]) < 1.0e-12)
                return false;
            for (int k = 0; k < 4; ++k)
                std::swap (m[c][k], m[pivot][k]);
            for (int r = 0; r < 3; ++r)
            {
                if (r == c)
                    continue;
                const double f = m[r][c] / m[c][c];
                for (int k = 0; k < 4; ++k)
                    m[r][k] -= f * m[c][k];
            }
        }
        c0 = m[0][3] / m[0][0];
        c1 = m[1][3] / m[1][1];
        c2 = m[2][3] / m[2][2];
        return true;
    }

    uint32_t toMs (double seconds) noexcept
    {
        return (uint32_t) (int64_t) std::llround (seconds * 1000.0);   // modulo 2^32: wraps every 49 days
    }
}

//==============================================================================
void BowTracker::reset() noexcept
{
    *this = BowTracker();
}

void BowTracker::restartStroke() noexcept
{
    dir = 0;
    peak = 0.0f;
    win = Window();
    predicted = false;
}

BowTracker::Window BowTracker::published (double readySec) const noexcept
{
    return win.open() && win.until > readySec ? win : Window();
}

BowTracker::Window BowTracker::update (const Pose& p, const Settings& s) noexcept
{
    last.changed = false;
    const double t = p.timeSec;
    const double ready = p.readySec > 0.0 ? p.readySec : t;
    const float threshold = clampf (s.threshold, 0.1f, 1.0f);
    const double debounce = (double) clampf (s.debounceMs, 80.0f, 600.0f) * 0.001;
    const float hysteresis = clampf (0.3f * threshold, 0.06f, 0.15f);

    const auto finish = [this, ready] (bool tracked)
    {
        last.tracked = tracked;
        if (! tracked)
            last.direction = 0;
        const Window w = published (ready);
        last.armed = w.open() && w.from <= ready && ready <= w.until;
        return w;
    };

    // 1. The reference: the middle of the shoulders and their width, smoothed.
    float mx = 0.0f, my = 0.0f, mw = 0.0f;
    if (shoulders (p, mx, my, mw))
    {
        if (! haveRef || ! (t > refTime) || t - refTime > kRefHoldSec)
        {
            refX = mx;
            refY = my;
            refW = mw;
        }
        else
        {
            const float a = (float) (1.0 - std::exp (-(t - refTime) / kRefSmoothSec));
            const float lag = kRefLagLimit * mw;
            refX = clampf (refX + a * (mx - refX), mx - lag, mx + lag);
            refY = clampf (refY + a * (my - refY), my - lag, my + lag);
            refW = clampf (refW + a * (mw - refW), mw * (1.0f - kRefLagLimit), mw * (1.0f + kRefLagLimit));
        }
        haveRef = true;
        refTime = t;

        const Point& violin = s.violinRightHand ? p.rightShoulder : p.leftShoulder;
        violinX = (violin.x - refX) / refW;
        violinY = (violin.y - refY) / refW;
        haveViolin = true;
    }

    // 2. The bow wrist (in the hand that does not hold the violin). A gap starts the stroke afresh.
    if (haveValid && (t < lastValid || t - lastValid > kGapSec))
    {
        restartStroke();
        count = 0;
        haveValid = false;
    }

    const bool refOk = haveRef && t >= refTime && t - refTime <= kRefHoldSec;
    const Point& wrist = s.violinRightHand ? p.leftWrist : p.rightWrist;
    if (! p.valid || ! refOk || ! seen (wrist))
        return finish (false);

    haveValid = true;
    lastValid = t;
    last.x = wrist.x;
    last.y = wrist.y;

    // 3. Its position against the shoulders, in shoulder widths.
    ring[head] = { t, (wrist.x - refX) / refW, (wrist.y - refY) / refW };
    head = (head + 1) % kRing;
    count = std::min (count + 1, kRing);

    // 4. The stroke axis: the main direction of the last 1.5 s.
    int n = 0;
    double meanX = 0.0, meanY = 0.0;
    for (int i = count - 1; i >= 0 && t - at (i).t <= kAxisSec; --i, ++n)
    {
        meanX += at (i).x;
        meanY += at (i).y;
    }
    if (n < kAxisMinSamples)
        return finish (false);
    meanX /= n;
    meanY /= n;

    double cxx = 0.0, cxy = 0.0, cyy = 0.0;
    for (int i = count - n; i < count; ++i)
    {
        const double dx = at (i).x - meanX, dy = at (i).y - meanY;
        cxx += dx * dx;
        cxy += dx * dy;
        cyy += dy * dy;
    }
    cxx /= n;
    cxy /= n;
    cyy /= n;
    const double lambda = 0.5 * (cxx + cyy) + std::sqrt (0.25 * (cxx - cyy) * (cxx - cyy) + cxy * cxy);
    if (std::sqrt (lambda) < (double) kMinSpread)
    {
        restartStroke();   // not bowing
        return finish (false);
    }

    double ex = cxx >= cyy ? lambda - cyy : cxy;
    double ey = cxx >= cyy ? cxy : lambda - cxx;
    const double length = std::hypot (ex, ey);
    if (length < 1.0e-12)
    {
        ex = 1.0;
        ey = 0.0;
    }
    else
    {
        ex /= length;
        ey /= length;
    }

    // The axis keeps its sign from frame to frame (else a stroke would seem to turn); which way is
    // away from the violin (down-bow) is told by where the violin's shoulder is.
    const double relX = meanX - violinX, relY = meanY - violinY, rel = std::hypot (relX, relY);
    const double away = rel > 1.0e-6 ? (ex * relX + ey * relY) / rel : 0.0;
    if (haveAxis ? ex * axisX + ey * axisY < 0.0 : away < 0.0)
    {
        ex = -ex;
        ey = -ey;
    }
    const double awayNow = rel > 1.0e-6 ? (ex * relX + ey * relY) / rel : 0.0;
    if (! haveAxis || std::abs (awayNow) > (double) kOrientShare)
        awaySign = awayNow < 0.0 ? -1 : 1;
    axisX = (float) ex;
    axisY = (float) ey;
    haveAxis = true;
    last.axisX = axisX * (float) awaySign;
    last.axisY = axisY * (float) awaySign;

    // 5. Position, speed and acceleration along the axis now: a quadratic fit over the last samples.
    // Measured from the shoulders, not from the mean of the window: in a stroke longer than the
    // window the mean follows the hand, and the position would stand still.
    if (count < kFitSamples)
        return finish (true);
    double times[kFitSamples], along[kFitSamples];
    for (int k = 0; k < kFitSamples; ++k)
    {
        const Sample& q = at (count - kFitSamples + k);
        times[k] = q.t - t;
        along[k] = q.x * ex + q.y * ey;
    }
    double c0 = 0.0, c1 = 0.0, c2 = 0.0;
    if (! fitQuadratic (times, along, kFitSamples, c0, c1, c2))
        return finish (true);
    const float sNow = (float) c0, v = (float) c1, acc = (float) (2.0 * c2);

    // 6. The zigzag: a turn once the hand is back by the hysteresis from its extreme.
    if (dir == 0)
    {
        if (std::abs (v) > kStartSpeed)
        {
            dir = v > 0.0f ? 1 : -1;
            extS = lastRevS = sNow;
            extT = t;
            peak = 0.0f;
        }
        last.direction = dir * awaySign;
        return finish (true);
    }

    if ((sNow - extS) * (float) dir > 0.0f)
    {
        extS = sNow;
        extT = t;
    }
    else if ((extS - sNow) * (float) dir >= hysteresis)
    {
        const float travel = std::abs (extS - lastRevS);
        if (travel >= threshold && (! haveRev || extT - lastRevT >= debounce))
        {
            ++last.changes;
            last.changed = true;
            travels[travelHead] = travel;
            travelHead = (travelHead + 1) % 4;
            travelCount = std::min (travelCount + 1, 4);

            Window w;
            w.until = extT + kLag;
            w.from = win.open() && win.until > extT && win.from < extT - kLead ? win.from : extT - kLead;   // keeps an earlier start
            win = w;
            predicted = false;
            lastRevT = extT;
            haveRev = true;
        }

        lastRevS = extS;
        dir = -dir;
        extS = sNow;
        extT = t;
        peak = 0.0f;
        last.direction = dir * awaySign;
        return finish (true);
    }

    peak = std::max (peak, v * (float) dir);
    const float travel = (sNow - lastRevS) * (float) dir;

    float typical = 0.0f;
    if (travelCount >= 2)
    {
        float sorted[4];
        std::copy (travels, travels + travelCount, sorted);
        std::sort (sorted, sorted + travelCount);
        typical = travelCount % 2 == 1 ? sorted[travelCount / 2] : 0.5f * (sorted[travelCount / 2 - 1] + sorted[travelCount / 2]);
    }

    // 7. The end zone of a typical stroke: a turn is near.
    if (typical > 0.0f && travel >= kZoneShare * typical)
    {
        if (! (win.from <= t && win.until >= t + kZoneRenew))
        {
            Window w;
            w.from = t - kZoneBefore;
            w.until = t + kZoneAfter;
            if (w.until > ready)
            {
                win = w;
                predicted = false;
            }
        }
    }
    // 8. Otherwise slowing down towards a turn: announce it around the predicted time.
    else if (v * (float) dir > 0.0f && acc * (float) dir < -kMinDeceleration
             && std::abs (v) <= kSlowShare * std::max (peak, kSlowFloor)
             && travel >= std::max (threshold, kPredictTravelShare * typical))
    {
        const double turn = t + std::min (kHorizon, (double) (std::abs (v) / std::abs (acc)));
        if (! haveRev || turn - lastRevT >= debounce)
        {
            Window w;
            w.from = turn - kLead;
            w.until = turn + kLag;
            if (w.until > ready)
            {
                win = w;
                predicted = true;
                predictedTurn = turn;
            }
        }
    }
    else if (predicted && predictedTurn > t + kWithdrawAhead && win.until > ready)
    {
        win = Window();   // this frame no longer supports the prediction
        predicted = false;
    }

    // 9. Never longer than 1.5 s.
    if (win.open() && win.until - win.from > kLongestWindow)
        win.from = win.until - kLongestWindow;

    // 10. What the preview shows.
    last.direction = dir * awaySign;
    return finish (true);
}

//==============================================================================
uint64_t packCue (const BowTracker::Window& w) noexcept
{
    if (! w.open() || ! (std::abs (w.from) < kLargestClockSec) || ! (std::abs (w.until) < kLargestClockSec)
        || w.until - w.from > kLongestCueSec)
        return 0;

    const uint32_t from = toMs (w.from), until = toMs (w.until);
    if (from == until)
        return 0;
    return ((uint64_t) from << 32) | (uint64_t) until;
}

bool cueContains (uint64_t word, double nowSec) noexcept
{
    if (word == 0 || ! (std::abs (nowSec) < kLargestClockSec))
        return false;

    const uint32_t from = (uint32_t) (word >> 32), until = (uint32_t) (word & 0xffffffffu);
    const uint32_t span = until - from;   // wrap-safe
    if (span == 0 || span > (uint32_t) (kLongestCueSec * 1000.0))
        return false;
    return (uint32_t) (toMs (nowSec) - from) <= span;
}

} // namespace cam
