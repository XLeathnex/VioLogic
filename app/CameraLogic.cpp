#include "CameraLogic.h"

#include <algorithm>
#include <cmath>

namespace cam
{

namespace
{
    constexpr float  kMinConfidence = 0.3f;     // below this a point is a guess
    constexpr float  kMinShoulderWidth = 0.03f; // of the frame: narrower, and nothing can be measured against it
    constexpr double kLongestStep = 0.5;        // s: a longer pause between frames starts afresh

    // Gestures. All sizes are in shoulder widths, so the distance to the camera does not matter.
    constexpr double kGestureWindow = 1.0;      // s: there and back must fit into this
    constexpr int    kMinSamples = 5;
    constexpr float  kLargestThreshold = 0.24f; // sensitivity 0: only a big movement counts
    constexpr float  kSmallestThreshold = 0.12f; // sensitivity 1; below this the jitter of the points alone looks like nodding
    constexpr float  kReturnShare = 0.5f;       // back to within this share of the movement = "back"
    constexpr float  kOtherAxisShare = 0.8f;    // the other direction may move at most this much of it
    constexpr float  kSecondSideShare = 0.4f;   // shaking: the weaker side, relative to the threshold

    // 2.1: the pad's sources and the scroll flick. Flick sizes in shoulder widths, up positive.
    constexpr float  kDefaultShoulderWidth = 0.2f;  // no shoulders ever seen (marker only)
    constexpr double kRefHoldSec = 0.1;         // shoulders held longer than this: their return is a jump
    constexpr float  kOffsetFollow = 0.2f;      // the marker-hand offset follows this share per frame
    constexpr double kEpisodeRestSec = 0.15;    // after a flick: this long back in the zone, then the pad moves again
    constexpr double kLongestFrameAge = 0.5;    // s: older is not the host clock

    constexpr float  kMinFlickSpeed = 0.6f, kMaxFlickSpeed = 4.0f;
    constexpr float  kMinFlickCooldownMs = 300.0f, kMaxFlickCooldownMs = 3000.0f;
    constexpr double kFlickGapSec = 0.2;        // a longer gap between frames starts afresh
    constexpr double kFlickSmoothSec = 0.05;
    constexpr double kFlickHistorySec = 0.6;
    constexpr double kFlickMinSpan = 0.06, kFlickMaxSpan = 0.25;
    constexpr float  kFlickMinTravel = 0.15f;   // shoulder widths ...
    constexpr float  kFlickMinPicture = 0.03f;  // ... and at least this share of the picture
    constexpr float  kFlickSideShare = 0.6f;    // sideways at most this share of the vertical travel (about 31 degrees)
    constexpr float  kFlickHoldShare = 0.7f;    // confirmation: the newest frame still holds this much
    constexpr float  kFlickStepShare = 0.25f;   // ... or every step went this share of the mean step the same way,
    constexpr float  kFlickLargestStep = 0.75f; // and none carried more than this share (a jump of one frame is a glitch)
    constexpr double kFlickPriorSec = 0.15;     // the start must not have been reached by a jump the other way ...
    constexpr float  kFlickPriorShare = 0.5f;   // ... of this share of the flick, within this time
    constexpr double kCheckWindowSec = 0.12;    // a possible flick is checked: within this time ...
    constexpr float  kCheckShare = 0.5f;        // ... this share of the speed and the travel
    constexpr float  kCheckSlowShare = 0.3f;    // slower than this share for two frames: not a flick
    constexpr double kCheckLongestSec = 0.4;
    constexpr double kSlowBaseSec = 0.1;

    inline float clampf (float v, float lo, float hi) noexcept { return std::min (hi, std::max (lo, v)); }
    inline bool  seen (const Point& p) noexcept                { return p.confidence >= kMinConfidence; }

    /** The middle between the shoulders and their distance; false if they are not both visible. */
    bool shoulders (const Pose& p, float& midX, float& midY, float& width) noexcept
    {
        if (! p.valid || ! seen (p.leftShoulder) || ! seen (p.rightShoulder))
            return false;

        midX = 0.5f * (p.leftShoulder.x + p.rightShoulder.x);
        midY = 0.5f * (p.leftShoulder.y + p.rightShoulder.y);
        width = std::hypot (p.leftShoulder.x - p.rightShoulder.x, p.leftShoulder.y - p.rightShoulder.y);
        return width >= kMinShoulderWidth;
    }
}

//==============================================================================
bool PadTracker::measure (const Pose& p, bool rightHand, float& dx, float& dy) noexcept
{
    const Point& wrist = rightHand ? p.rightWrist : p.leftWrist;
    float midX = 0.0f, midY = 0.0f, width = 0.0f;

    if (! shoulders (p, midX, midY, width) || ! seen (wrist))
        return false;

    dx = wrist.x - midX;
    dy = wrist.y - midY;
    return true;
}

float PadTracker::shape (float deflection, int response) noexcept
{
    const float d = clampf (deflection, -1.0f, 1.0f);
    const float a = std::abs (d);
    float out = a;

    if (response == fine)
        out = a * a;                                        // exponential: gentle near the zone, steep at the edge
    else if (response == fast)
        out = std::log1p (9.0f * a) / std::log (10.0f);     // logarithmic: quick off the mark

    return d < 0.0f ? -out : out;
}

int PadTracker::toValue (float v) noexcept
{
    return (int) std::lround (clampf (v, 0.0f, 1.0f) * 127.0f);
}

bool PadTracker::update (const Pose& p, const Settings& s) noexcept
{
    newFlick = Flick::none;
    const int beforeX = valueX(), beforeY = valueY();
    const auto changed = [&] { return valueX() != beforeX || valueY() != beforeY; };

    // A different anchor acts like recalibrate(); another violin hand makes the learned marker offset stale.
    const int anchor = s.anchor == centre ? centre : posture;
    if (anchor != lastAnchor)
    {
        lastAnchor = anchor;
        needZero = true;
    }
    if (s.rightHand != lastRightHand)
    {
        lastRightHand = s.rightHand;
        offsetKnown = false;
    }
    if (! s.flick && (checking || episode))
    {
        endFlickHold (true);   // switched off: what was held back is applied, as 2.0 would have moved
        episode = false;
        flicks.reset();
    }

    // Centre: the zero point is the middle of the picture at once, with or without a body.
    if (needZero && anchor == centre)
    {
        zeroX = zeroY = 0.5f;
        needZero = false;
        needInside = true;
        moving = false;
        endFlickHold (false);
    }

    const double t = p.timeSec;

    // 1. The reference: the shoulders, or the last ones seen (only the marker is measured against held ones).
    float seenX = 0.0f, seenY = 0.0f, seenW = 0.0f;
    const bool shouldersSeen = shoulders (p, seenX, seenY, seenW);
    const float oldRefX = haveRef ? refX : 0.0f, oldRefY = haveRef ? refY : 0.0f;
    const float refNowX = shouldersSeen ? seenX : oldRefX;
    const float refNowY = shouldersSeen ? seenY : oldRefY;
    const float width = shouldersSeen ? seenW : (haveRef ? refW : kDefaultShoulderWidth);
    const bool refReturned = shouldersSeen && refHeldUsed && (! haveRef || t - refSeen > kRefHoldSec);

    // 2. The scroll point: the marker, the violin hand (plus the learned offset), or nothing.
    const Point& wrist = s.rightHand ? p.rightWrist : p.leftWrist;
    const bool wristSeen = p.valid && seen (wrist);
    const bool markerSeenNow = s.useMarker && p.marker.confidence >= kMarkerConfidence;
    const bool offsetWasKnown = offsetKnown;
    float sx = 0.0f, sy = 0.0f;
    Source now = Source::none;

    if (markerSeenNow)
    {
        sx = p.marker.x;
        sy = p.marker.y;
        now = Source::marker;
        haveMarkerTime = true;
        markerSeen = t;

        if (wristSeen && shouldersSeen)
        {
            const float ox = p.marker.x - wrist.x, oy = p.marker.y - wrist.y;
            if (offsetKnown)
            {
                offX += kOffsetFollow * (ox - offX);
                offY += kOffsetFollow * (oy - offY);
            }
            else
            {
                offX = ox;
                offY = oy;
                offsetKnown = true;
            }
        }
    }
    else if (s.useMarker && haveMarkerTime && t >= markerSeen && t - markerSeen <= kMarkerGraceSec)
    {
        // Gone for a frame or two: hold everything, the source stays the marker.
        moving = false;
        haveTime = false;
        haveOffset = false;
        return changed();
    }
    else if (wristSeen && shouldersSeen)
    {
        const bool withOffset = s.useMarker && offsetKnown;
        sx = wrist.x + (withOffset ? offX : 0.0f);
        sy = wrist.y + (withOffset ? offY : 0.0f);
        now = Source::body;
    }
    else
    {
        moving = false;
        haveTime = false;   // a gap: the next frame starts the clock afresh
        haveBody = false;
        haveOffset = false;
        src = Source::none;
        return changed();
    }

    // 3. The deflection: against the shoulders (posture), or the picture position (centre).
    const auto deflection = [&] (float x, float y, float rx, float ry, float& dx, float& dy)
    {
        dx = anchor == posture ? x - rx : x;
        dy = anchor == posture ? y - ry : y;
    };
    float dx = 0.0f, dy = 0.0f;
    deflection (sx, sy, refNowX, refNowY, dx, dy);

    // 4. Continuity: a switch between marker and hand without a known offset, or shoulders back after
    // the marker was measured against held ones, must not make the values jump.
    bool continuous = true;
    if (haveD && lastUsed != Source::none && now != lastUsed && ! (s.useMarker && offsetWasKnown))
    {
        continuous = false;
        float prevX = lastDx, prevY = lastDy;   // the old source in this frame where available, else the last frame
        if (lastUsed == Source::body && wristSeen)
            deflection (wrist.x, wrist.y, refNowX, refNowY, prevX, prevY);
        else if (lastUsed == Source::marker && p.marker.confidence >= kMarkerConfidence)
            deflection (p.marker.x, p.marker.y, refNowX, refNowY, prevX, prevY);

        if (anchor == posture)
        {
            zeroX += dx - prevX;
            zeroY += dy - prevY;
        }
        else
        {
            needInside = true;   // the zero stays in the middle; the values wait for the scroll there
        }
    }
    else if (refReturned && now == Source::marker && lastUsed == Source::marker && anchor == posture)
    {
        continuous = false;
        float prevX = 0.0f, prevY = 0.0f;
        deflection (sx, sy, oldRefX, oldRefY, prevX, prevY);
        zeroX += dx - prevX;
        zeroY += dy - prevY;
    }

    if (shouldersSeen)
    {
        refX = seenX;
        refY = seenY;
        refW = seenW;
        refSeen = t;
        haveRef = true;
        refHeldUsed = false;
    }
    else
    {
        refHeldUsed = true;
    }

    midX = refNowX;
    midY = refNowY;
    handX = sx;
    handY = sy;
    haveBody = true;
    src = now;
    lastUsed = now;
    lastDx = dx;
    lastDy = dy;
    haveD = true;
    haveOffset = true;

    const double step = haveTime ? t - lastTime : 0.0;
    lastTime = t;
    haveTime = true;

    // 5. Flicks: found, being checked, or not.
    if (s.flick)
    {
        FlickDetector::Params fp;
        fp.speed = s.flickSpeed;
        fp.cooldownMs = s.flickCooldownMs;
        const Flick found = flicks.update (t, dx / width, -dy / width, width, continuous, fp);

        if (found != Flick::none)
        {
            newFlick = found;
            endFlickHold (false);   // what the movement would have done is dropped: the values are those from before
            episode = true;
            insideKnown = false;
        }
        else if (flicks.fastMovement() != checking)
        {
            if (checking)
            {
                endFlickHold (true);   // not a flick: the held-back movement arrives now, at once
            }
            else
            {
                checking = true;
                heldX = px;
                heldY = py;
            }
        }
    }

    if (needZero)   // posture: this frame is the new zero point
    {
        zeroX = dx;
        zeroY = dy;
        needZero = false;
        needInside = false;
        moving = false;
        endFlickHold (false);
        return changed();
    }

    // 6. The dead zone around the zero point.
    const float zone = clampf (s.deadZone, kMinDeadZone, kMaxDeadZone);
    const float ox = dx - zeroX, oy = dy - zeroY;
    const float r = std::sqrt (ox * ox + oy * oy) / zone;
    const bool inside = r <= 1.0f;

    if (needInside)
    {
        needInside = ! inside;
        moving = false;
        return changed();
    }

    if (episode)
    {
        if (! inside)
        {
            insideKnown = false;
        }
        else if (! insideKnown)
        {
            insideKnown = true;
            insideSince = t;
        }

        if (! (inside && t - insideSince >= kEpisodeRestSec))
        {
            moving = false;
            return changed();
        }
        episode = false;   // back at rest: normal again from here
    }

    if (inside)
    {
        moving = false;
        return changed();
    }

    moving = ! checking;

    // A step back in time or a long pause moves nothing.
    if (! (step > 0.0) || step > kLongestStep)
        return changed();

    // Only what lies beyond the edge of the zone counts, so the values set off from zero.
    const float beyond = 1.0f - 1.0f / r;
    const float ex = clampf (ox * beyond / kReach, -1.0f, 1.0f);
    const float ey = clampf (-oy * beyond / kReach, -1.0f, 1.0f);   // up is more

    const float rate = clampf (s.speed, 0.1f, 4.0f) * (float) step;
    float& x = checking ? heldX : px;
    float& y = checking ? heldY : py;
    x = clampf (x + shape (ex, s.responseX) * rate, 0.0f, 1.0f);
    y = clampf (y + shape (ey, s.responseY) * rate, 0.0f, 1.0f);

    return changed();
}

void PadTracker::endFlickHold (bool apply) noexcept
{
    if (checking && apply)
    {
        px = heldX;
        py = heldY;
    }
    checking = false;
}

bool PadTracker::zeroPoint (float& x, float& y) const noexcept
{
    if (needZero)
        return false;

    if (lastAnchor == centre)   // the middle of the picture, also without a body
    {
        x = zeroX;
        y = zeroY;
        return true;
    }

    if (! haveBody)
        return false;
    x = midX + zeroX;
    y = midY + zeroY;
    return true;
}

bool PadTracker::handPoint (float& x, float& y) const noexcept
{
    if (! haveBody)
        return false;
    x = handX;
    y = handY;
    return true;
}

void PadTracker::reset() noexcept
{
    *this = PadTracker();
}

bool PadTracker::waitingForZone() const noexcept
{
    return lastAnchor == centre && needInside;
}

PadTracker::Source PadTracker::source() const noexcept
{
    return src;
}

bool PadTracker::markerOffsetKnown() const noexcept
{
    return offsetKnown;
}

bool PadTracker::lastOffset (float& dx, float& dy) const noexcept
{
    if (! haveOffset)
        return false;
    dx = lastDx;
    dy = lastDy;
    return true;
}

bool PadTracker::flickHeld() const noexcept
{
    return checking || episode;
}

Flick PadTracker::takeFlick() noexcept
{
    const Flick f = newFlick;
    newFlick = Flick::none;
    return f;
}

void PadTracker::setValues (float x, float y) noexcept
{
    px = clampf (x, 0.0f, 1.0f);
    py = clampf (y, 0.0f, 1.0f);
}

//==============================================================================
Gesture GestureDetector::update (const Pose& p, const Settings& s) noexcept
{
    float midX = 0.0f, midY = 0.0f, width = 0.0f;
    if (! shoulders (p, midX, midY, width) || ! seen (p.nose))
        return Gesture::None;

    // Where the nose is against the shoulders: turning the head moves it
    // sideways, nodding moves it down (y points down).
    Sample now;
    now.time = p.timeSec;
    now.turn = (p.nose.x - midX) / width;
    now.tilt = (p.nose.y - midY) / width;

    if (count > 0)
    {
        const Sample& last = history[(head + kHistory - 1) % kHistory];
        if (now.time < last.time || now.time - last.time > kLongestStep)
            count = 0;                              // the picture was gone for a while: start afresh
    }

    // During the cooldown nothing is kept either: a movement made then must not
    // be recognised the moment the cooldown ends.
    if (now.time < blockedUntil)
        count = 0;

    history[head] = now;
    head = (head + 1) % kHistory;
    count = std::min (count + 1, kHistory);

    if (now.time < blockedUntil)
        return Gesture::None;

    // The samples of the last second, oldest first.
    int used = 0;
    for (int i = 1; i <= count; ++i)
    {
        if (now.time - history[(head + kHistory - i) % kHistory].time > kGestureWindow)
            break;
        used = i;
    }

    if (used < kMinSamples)
        return Gesture::None;

    const Sample& first = history[(head + kHistory - used) % kHistory];
    float tiltHigh = first.tilt, tiltLow = first.tilt, turnHigh = first.turn, turnLow = first.turn;
    for (int i = 1; i <= used; ++i)
    {
        const Sample& sample = history[(head + kHistory - i) % kHistory];
        tiltHigh = std::max (tiltHigh, sample.tilt);
        tiltLow = std::min (tiltLow, sample.tilt);
        turnHigh = std::max (turnHigh, sample.turn);
        turnLow = std::min (turnLow, sample.turn);
    }

    const float threshold = kLargestThreshold + clampf (s.sensitivity, 0.0f, 1.0f) * (kSmallestThreshold - kLargestThreshold);
    const float tiltRange = tiltHigh - tiltLow, turnRange = turnHigh - turnLow;
    Gesture found = Gesture::None;

    // Nod: down and back up. How far down, measured from where the head was
    // before and is again now.
    const float down = tiltHigh - std::max (first.tilt, now.tilt);
    if (down >= threshold && std::abs (now.tilt - first.tilt) <= kReturnShare * down && turnRange <= kOtherAxisShare * down)
        found = Gesture::Nod;

    // Shake: to one side and to the other, and back.
    const float oneSide = turnHigh - std::max (first.turn, now.turn);
    const float otherSide = std::min (first.turn, now.turn) - turnLow;
    const float stronger = std::max (oneSide, otherSide), weaker = std::min (oneSide, otherSide);
    if (found == Gesture::None
        && stronger >= threshold && weaker >= kSecondSideShare * threshold
        && std::abs (now.turn - first.turn) <= kReturnShare * stronger && tiltRange <= kOtherAxisShare * turnRange)
        found = Gesture::Shake;

    if (found != Gesture::None)
    {
        blockedUntil = now.time + (double) clampf (s.cooldownMs, 300.0f, 5000.0f) * 0.001;
        count = 0;                                  // the same movement is not read twice
    }
    return found;
}

void GestureDetector::reset() noexcept
{
    *this = GestureDetector();
}

//==============================================================================
// 2.1

double frameAge (double hostNowSec, double presentationSec) noexcept
{
    const double age = hostNowSec - presentationSec;
    return age >= 0.0 && age <= kLongestFrameAge ? age : kFallbackAgeSec;   // also NaN
}

//==============================================================================
void FlickDetector::clearHistory() noexcept
{
    rawCount = 0;
    count = 0;
    head = 0;
    checking = false;
    slowFrames = 0;
}

void FlickDetector::reset() noexcept
{
    *this = FlickDetector();
}

bool FlickDetector::fastMovement() const noexcept
{
    return checking;
}

Flick FlickDetector::update (double t, float x, float y, float width, bool continuous, const Params& params) noexcept
{
    const float speed = clampf (params.speed, kMinFlickSpeed, kMaxFlickSpeed);
    const double cooldown = (double) clampf (params.cooldownMs, kMinFlickCooldownMs, kMaxFlickCooldownMs) * 0.001;

    // A source switch, a gap or time going back: the movement so far means nothing.
    if (! continuous || ! haveLast || ! (t > lastTime) || t - lastTime > kFlickGapSec)
        clearHistory();
    haveLast = true;
    lastTime = t;
    newest = { t, x, y };

    // Smoothing: the mean of the frames of the last 50 ms (2 at 30 fps, 1 at 15 fps).
    if (rawCount == kRaw)
    {
        for (int i = 1; i < kRaw; ++i)
            raw[i - 1] = raw[i];
        --rawCount;
    }
    raw[rawCount++] = newest;
    int drop = 0;
    while (drop < rawCount - 1 && t - raw[drop].t > kFlickSmoothSec)
        ++drop;
    if (drop > 0)
    {
        for (int i = drop; i < rawCount; ++i)
            raw[i - drop] = raw[i];
        rawCount -= drop;
    }

    Sample smooth;
    for (int i = 0; i < rawCount; ++i)
    {
        smooth.t += raw[i].t;
        smooth.x += raw[i].x;
        smooth.y += raw[i].y;
    }
    smooth.t /= rawCount;
    smooth.x /= (float) rawCount;
    smooth.y /= (float) rawCount;

    history[head] = smooth;
    head = (head + 1) % kHistory;
    count = std::min (count + 1, kHistory);
    while (count > 2 && smooth.t - at (0).t > kFlickHistorySec)
        --count;

    if (t < blockedUntil)
    {
        checking = false;
        return Flick::none;
    }

    // Far enough: a share of the shoulder width, and of the picture (so noise far from the camera stays out).
    const float minTravel = std::max (kFlickMinTravel, kFlickMinPicture / std::max (width, kMinShoulderWidth));

    if (count >= 3)
    {
        const Sample& prev = at (count - 2);
        for (int i = 0; i + 2 < count; ++i)
        {
            const Sample& a = at (i);
            const double span = prev.t - a.t;
            if (span > kFlickMaxSpan)
                continue;
            if (span < kFlickMinSpan)
                break;

            const float dy = prev.y - a.y, dx = prev.x - a.x, size = std::abs (dy);
            if (size < minTravel || (double) size < (double) speed * span || std::abs (dx) > kFlickSideShare * size)
                continue;

            // It starts from rest: no jump the other way just before it (the way back from a one-frame
            // glitch would otherwise look like a jerk that holds).
            const float sign = dy > 0.0f ? 1.0f : -1.0f;
            bool fromRest = true;
            for (int k = i - 1; fromRest && k >= 0 && a.t - at (k).t <= kFlickPriorSec; --k)
                fromRest = (a.y - at (k).y) * sign > -kFlickPriorShare * size;
            if (! fromRest)
                continue;

            // Confirmed: the newest frame still holds most of it (and is as vertical), or every step went
            // the same way. A one-frame glitch fails both.
            const bool still = (newest.y - a.y) * sign >= kFlickHoldShare * size
                            && std::abs (newest.x - a.x) <= kFlickSideShare * std::abs (newest.y - a.y);
            const int steps = count - 2 - i;
            bool steady = steps >= 2;
            for (int k = i; steady && k < count - 2; ++k)
            {
                const float stepY = (at (k + 1).y - at (k).y) * sign;
                steady = stepY >= kFlickStepShare * size / (float) steps && stepY <= kFlickLargestStep * size;
            }

            if (! still && ! steady)
                continue;

            blockedUntil = t + cooldown;
            clearHistory();
            return dy > 0.0f ? Flick::up : Flick::down;
        }
    }

    updateChecking (speed, minTravel);
    return Flick::none;
}

void FlickDetector::updateChecking (float speed, float minTravel) noexcept
{
    if (count < 2)
    {
        checking = false;
        return;
    }

    const Sample& now = at (count - 1);

    if (! checking)
    {
        // A movement that may become a flick: half as fast and half as far within 0.12 s. The newest
        // frame as it came, so the check starts before the pad could move.
        for (int i = count - 2; i >= 0; --i)
        {
            const Sample& a = at (i);
            const double dt = newest.t - a.t;
            if (dt > kCheckWindowSec)
                break;
            if (! (dt > 0.0))
                continue;

            const float dy = newest.y - a.y;
            if (std::abs (dy) >= kCheckShare * minTravel && (double) std::abs (dy) >= (double) (kCheckShare * speed) * dt)
            {
                checking = true;
                checkDir = dy > 0.0f ? 1 : -1;
                checkStart = newest.t;
                checkExtreme = now.y;
                slowFrames = 0;
                return;
            }
        }
        return;
    }

    // Not a flick after all: too long, back again, or slow for two frames.
    if ((now.y - checkExtreme) * (float) checkDir > 0.0f)
        checkExtreme = now.y;

    int base = 0;   // the newest sample at least 0.1 s older than now (the speed over a shorter time is noise)
    for (int i = count - 2; i >= 0; --i)
    {
        if (now.t - at (i).t >= kSlowBaseSec)
        {
            base = i;
            break;
        }
    }
    const double dt = now.t - at (base).t;
    const double v = dt > 0.0 ? std::abs ((double) (now.y - at (base).y)) / dt : 0.0;
    slowFrames = v < (double) (kCheckSlowShare * speed) ? slowFrames + 1 : 0;

    if (newest.t - checkStart > kCheckLongestSec
        || (checkExtreme - now.y) * (float) checkDir >= kCheckShare * minTravel
        || slowFrames >= 2)
    {
        checking = false;
    }
}

} // namespace cam
