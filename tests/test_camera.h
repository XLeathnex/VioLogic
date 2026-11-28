// ViolinMIDI - tests for the camera's logic (app/CameraLogic.h): the violin hand
// as a two-axis pad (since 2.0), and nodding / shaking the head.
// Synthetic poses only: a person facing the camera, sizes in shoulder widths.
//
// Included by test_main.cpp after test_stage3.h, inside its anonymous namespace;
// CameraLogic.h itself is included at the top of test_main.cpp.
#pragma once

//==============================================================================
// A synthetic person. Body coordinates in shoulder widths (x right, y down),
// the shoulders at (-0.5, 0) and (+0.5, 0), the nose 0.75 above them.
struct CamBody
{
    double cx = 0.5, cy = 0.55;   ///< where the middle of the shoulders is in the frame
    double width = 0.2;           ///< shoulder width as a share of the frame (0.1 = twice as far away)
    double turn = 0.0, tilt = 0.0; ///< nose against its rest position, shoulder widths (tilt > 0 = down)
    double rightShoulderUp = 0.0; ///< frame units: the bow arm's shoulder rising
    double handUp = 0.3;          ///< the violin hand above the shoulder line, shoulder widths
    double handSide = 0.0;        ///< the violin hand moved to the right (in the frame), shoulder widths
    bool   rightHand = false;

    // 2.1
    bool   marker = false;        ///< a colour sticker on the scroll, filled into Pose::marker
    double markerUp = 0.25;       ///< the sticker above the violin hand, shoulder widths
    double markerSide = -0.25;    ///< ... and to the right of it (negative: left)
    bool   markerLost = false;    ///< the finder does not see it (confidence 0)
    bool   shouldersHidden = false; ///< both shoulders below the confidence limit
    double bowAlong = 0.0;        ///< the bow hand along its stroke axis (-35 degrees), shoulder widths; + = down-bow, away from the violin
    double bowTurn = 0.0;         ///< the stroke axis turned by this many degrees
};

struct CamNoise
{
    float jitter = 0.005f;   ///< +- of the frame, every coordinate of every point
    float dip = 0.03f;       ///< chance per point and frame that its confidence drops to 0.2
};

inline cam::Point camPoint (const CamBody& b, double x, double y, std::mt19937* rng, const CamNoise& n)
{
    cam::Point p;
    p.x = (float) (b.cx + x * b.width);
    p.y = (float) (b.cy + y * b.width);
    p.confidence = 0.9f;
    if (rng != nullptr)
    {
        std::uniform_real_distribution<float> j (-n.jitter, n.jitter), u (0.0f, 1.0f);
        p.x += j (*rng);
        p.y += j (*rng);
        if (u (*rng) < n.dip) p.confidence = 0.2f;
    }
    return p;
}

inline cam::Pose camPose (double t, const CamBody& b, std::mt19937* rng = nullptr, const CamNoise& n = CamNoise())
{
    cam::Pose p;
    p.valid = true;
    p.timeSec = t;
    p.nose = camPoint (b, b.turn, -0.75 + b.tilt, rng, n);
    p.leftShoulder = camPoint (b, 0.5, 0.0, rng, n);
    p.rightShoulder = camPoint (b, -0.5, -b.rightShoulderUp / b.width, rng, n);
    p.neck = camPoint (b, 0.0, -0.1, rng, n);
    const double hand = -b.handUp;
    p.leftWrist = camPoint (b, b.rightHand ? 0.9 : 0.6 + b.handSide, b.rightHand ? 0.6 : hand, rng, n);
    p.rightWrist = camPoint (b, b.rightHand ? -0.6 + b.handSide : -0.9, b.rightHand ? hand : 0.6, rng, n);
    p.leftElbow = camPoint (b, 0.8, 0.4, rng, n);
    p.rightElbow = camPoint (b, -0.8, 0.4, rng, n);

    // 2.1: the bow hand moves along its stroke, away from the violin for a down-bow
    if (b.bowAlong != 0.0)
    {
        const double pi = 3.14159265358979, turn = b.bowTurn * pi / 180.0;
        const double bx = std::cos (35.0 * pi / 180.0), by = std::sin (35.0 * pi / 180.0);
        const double ax = bx * std::cos (turn) - by * std::sin (turn), ay = bx * std::sin (turn) + by * std::cos (turn);
        cam::Point& bowWrist = b.rightHand ? p.leftWrist : p.rightWrist;
        bowWrist.x += (float) ((b.rightHand ? ax : -ax) * b.bowAlong * b.width);
        bowWrist.y += (float) (ay * b.bowAlong * b.width);
    }
    if (b.marker)
    {
        const double handX = b.rightHand ? -0.6 + b.handSide : 0.6 + b.handSide;
        p.marker = camPoint (b, handX + b.markerSide, hand - b.markerUp, rng, n);
        if (b.markerLost)
            p.marker.confidence = 0.0f;
    }
    if (b.shouldersHidden)
        p.leftShoulder.confidence = p.rightShoulder.confidence = 0.1f;
    return p;
}

/** Cosine ramp 0 -> 1 over [t0, t0 + d]. */
inline double camRamp (double t, double t0, double d)
{
    if (t <= t0) return 0.0;
    if (t >= t0 + d) return 1.0;
    return 0.5 * (1.0 - std::cos (3.14159265358979 * (t - t0) / d));
}

/** The pad of 2.0, kept here as it was: 2.1 with default settings (posture, no marker, no flick)
    must give exactly its values and answers. */
struct Pad20
{
    bool  needZero = true, haveTime = false;
    float zeroX = 0.0f, zeroY = 0.0f, px = 0.5f, py = 0.5f;
    double lastTime = 0.0;

    static int toValue (float v) { return (int) std::lround (std::min (1.0f, std::max (0.0f, v)) * 127.0f); }
    int valueX() const { return toValue (px); }
    int valueY() const { return toValue (py); }

    bool update (const cam::Pose& p, const cam::PadTracker::Settings& s)
    {
        const auto clampf = [] (float v, float lo, float hi) { return std::min (hi, std::max (lo, v)); };
        float dx = 0.0f, dy = 0.0f;
        if (! cam::PadTracker::measure (p, s.rightHand, dx, dy)) { haveTime = false; return false; }
        const double step = haveTime ? p.timeSec - lastTime : 0.0;
        lastTime = p.timeSec;
        haveTime = true;
        if (needZero) { zeroX = dx; zeroY = dy; needZero = false; return false; }
        const float zone = clampf (s.deadZone, 0.03f, 0.15f);
        const float ox = dx - zeroX, oy = dy - zeroY;
        const float r = std::sqrt (ox * ox + oy * oy) / zone;
        if (r <= 1.0f) return false;
        if (! (step > 0.0) || step > 0.5) return false;
        const float beyond = 1.0f - 1.0f / r;
        const float ex = clampf (ox * beyond / cam::PadTracker::kReach, -1.0f, 1.0f);
        const float ey = clampf (-oy * beyond / cam::PadTracker::kReach, -1.0f, 1.0f);
        const float rate = clampf (s.speed, 0.1f, 4.0f) * (float) step;
        const int bx = valueX(), by = valueY();
        px = clampf (px + cam::PadTracker::shape (ex, s.responseX) * rate, 0.0f, 1.0f);
        py = clampf (py + cam::PadTracker::shape (ey, s.responseY) * rate, 0.0f, 1.0f);
        return valueX() != bx || valueY() != by;
    }
};

/** Raised cosine 0 -> 1 -> 0 over [t0, t0 + d]. */
inline double camBump (double t, double t0, double d)
{
    if (t < t0 || t > t0 + d) return 0.0;
    return 0.5 * (1.0 - std::cos (2.0 * 3.14159265358979 * (t - t0) / d));
}

/** One full sine period 0 -> 1 -> -1 -> 0 over [t0, t0 + d]. */
inline double camSwing (double t, double t0, double d)
{
    if (t < t0 || t > t0 + d) return 0.0;
    return std::sin (2.0 * 3.14159265358979 * (t - t0) / d);
}

struct CamResult
{
    int nods = 0, shakes = 0;
    double firstAt = -1.0;
    std::string list;
};

/** Runs a detector over `seconds` of frames; `move` sets up the body at time t. */
inline CamResult camRun (const std::function<void (double, CamBody&)>& move, double seconds, double fps, float sensitivity,
                         unsigned seed, const CamNoise& noise = CamNoise(), float cooldownMs = 1200.0f, bool withNoise = true)
{
    cam::GestureDetector d;
    cam::GestureDetector::Settings s;
    s.sensitivity = sensitivity;
    s.cooldownMs = cooldownMs;
    std::mt19937 rng (seed);
    CamResult r;
    const int frames = (int) std::lround (seconds * fps);
    for (int i = 0; i < frames; ++i)
    {
        const double t = 10.0 + i / fps;   // any steady clock
        CamBody b;
        move (t - 10.0, b);
        const cam::Gesture g = d.update (camPose (t, b, withNoise ? &rng : nullptr, noise), s);
        if (g == cam::Gesture::None) continue;
        (g == cam::Gesture::Nod ? r.nods : r.shakes) += 1;
        if (r.firstAt < 0.0) r.firstAt = t - 10.0;
        char b2[48];
        std::snprintf (b2, sizeof (b2), "%s%s@%.2f", r.list.empty() ? "" : " ", g == cam::Gesture::Nod ? "nod" : "shake", t - 10.0);
        r.list += b2;
    }
    return r;
}

inline std::function<void (double, CamBody&)> camNod (double amount, double t0 = 1.0, double dur = 0.5)
{
    return [=] (double t, CamBody& b) { b.tilt = amount * camBump (t, t0, dur); };
}

inline std::function<void (double, CamBody&)> camShake (double amount, double t0 = 1.0, double dur = 0.7)
{
    return [=] (double t, CamBody& b) { b.turn = amount * camSwing (t, t0, dur); };
}

//==============================================================================
// 1. The pad: the violin hand moving two values, relative to where it rests.
inline void cameraPad()
{
    using PT = cam::PadTracker;
    PT::Settings s;   // dead zone 0.06 of the picture, speed 0.8, linear

    {   // measure: the hand against the middle of the shoulders, in the picture
        CamBody b;
        b.handUp = 0.5;
        float dx = 0.0f, dy = 0.0f;
        check (PT::measure (camPose (0.0, b), false, dx, dy) && std::abs (dx - 0.12f) < 1e-4f && std::abs (dy + 0.10f) < 1e-4f,
               "measure: expected (0.12, -0.10), found (%.4f, %.4f)", (double) dx, (double) dy);
        cam::Pose hidden = camPose (0.0, b);
        hidden.leftWrist.confidence = 0.1f;
        check (! PT::measure (hidden, false, dx, dy), "measure: a hand that is not seen gives nothing");
        b.rightHand = true;
        check (PT::measure (camPose (0.0, b), true, dx, dy) && std::abs (dx + 0.12f) < 1e-4f, "measure: right hand, found dx %.4f", (double) dx);
    }

    {   // response curves
        for (int r = 0; r < PT::numResponses; ++r)
        {
            check (PT::shape (0.0f, r) == 0.0f && std::abs (PT::shape (1.0f, r) - 1.0f) < 1e-5f && std::abs (PT::shape (-1.0f, r) + 1.0f) < 1e-5f,
                   "response %d: 0 -> 0, +-1 -> +-1", r);
            float last = -2.0f;
            for (float d = -1.0f; d <= 1.0001f; d += 0.05f)
            {
                const float v = PT::shape (d, r);
                check (v >= last - 1e-6f, "response %d not monotonic at %.2f", r, (double) d);
                last = v;
            }
            check (std::abs (PT::shape (3.0f, r) - 1.0f) < 1e-5f, "response %d: deflection beyond 1 is 1", r);
        }
        check (std::abs (PT::shape (0.5f, PT::fine) - 0.25f) < 1e-5f, "fine at 0.5: %.4f", (double) PT::shape (0.5f, PT::fine));
        check (PT::shape (0.2f, PT::fine) < PT::shape (0.2f, PT::linear) && PT::shape (0.2f, PT::linear) < PT::shape (0.2f, PT::fast),
               "near the zone: fine < linear < fast");
    }

    const auto feed = [&s] (PT& pad, double t0, double seconds, const CamBody& b, double fps = 15.0)
    {
        bool changed = false;
        for (int i = 0; i < (int) std::lround (seconds * fps); ++i)
            changed = pad.update (camPose (t0 + i / fps, b), s) || changed;
        return changed;
    };

    {   // zero point, dead zone, movement in all four directions
        PT pad;
        CamBody rest;
        check (! pad.hasZero() && pad.valueX() == 64 && pad.valueY() == 64, "start: no zero point, both values in the middle");
        check (! pad.update (camPose (0.0, rest), s) && pad.hasZero(), "the first frame sets the zero point and changes nothing");

        CamBody inside = rest;
        inside.handSide = 0.2;            // 0.04 of the picture: inside the 0.06 zone
        inside.handUp = 0.3 + 0.15;       // 0.03 up: still inside (0.05 away)
        check (! feed (pad, 0.1, 2.0, inside) && ! pad.active() && pad.valueX() == 64 && pad.valueY() == 64,
               "inside the dead zone nothing moves: %d %d", pad.valueX(), pad.valueY());

        CamBody right = rest;
        right.handSide = 1.3;             // 0.26 to the right: 0.2 beyond the zone, full deflection
        // four frames from 2.2 s: 0.37 s since the last frame at rest (2.03 s)
        check (feed (pad, 2.2, 0.25, right) && pad.active(), "out to the right: the values move");
        check (pad.x() > 0.78f && pad.x() < 0.81f && pad.valueY() == 64,
               "right for 0.37 s at full deflection (speed 0.8): x 0.5 -> 0.79, y stays; found x %.3f y %d", (double) pad.x(), pad.valueY());

        const int heldX = pad.valueX();
        check (! feed (pad, 2.8, 1.0, rest) && ! pad.active() && pad.valueX() == heldX, "back at rest: the value stays where it got to");

        CamBody up = rest;
        up.handUp = 0.3 + 0.8;            // 0.16 up: 0.1 beyond the zone, half deflection
        feed (pad, 4.0, 1.0, up);
        check (pad.y() > 0.80f && pad.y() < 0.99f && pad.valueX() == heldX, "up: y grows (found %.3f), x stays", (double) pad.y());

        CamBody leftDown = rest;
        leftDown.handSide = -2.0;
        leftDown.handUp = 0.3 - 2.0;
        feed (pad, 5.2, 3.0, leftDown);
        check (pad.valueX() == 0 && pad.valueY() == 0, "left and down for long: both at 0, found %d %d", pad.valueX(), pad.valueY());
    }

    {   // the player sways: shoulders and hand move together, nothing changes
        PT pad;
        CamBody b;
        pad.update (camPose (0.0, b), s);
        bool changed = false;
        for (int i = 1; i < 60; ++i)
        {
            b.cx = 0.5 + 0.15 * std::sin (i * 0.2);
            b.cy = 0.55 + 0.05 * std::cos (i * 0.3);
            changed = pad.update (camPose (i / 15.0, b), s) || changed;
        }
        check (! changed && ! pad.active(), "swaying with the violin at rest moves nothing");
    }

    {   // jitter inside the zone moves nothing; update() says true exactly when a value changed
        PT pad;
        std::mt19937 rng (7);
        CamBody b;
        pad.update (camPose (0.0, b), s);
        CamNoise n;
        n.jitter = 0.008f;
        n.dip = 0.0f;
        bool changed = false;
        for (int i = 1; i < 300; ++i)
            changed = pad.update (camPose (i / 15.0, b, &rng), s) || changed;
        check (! changed, "jitter of +-0.008 inside the zone changed a value");

        PT pad2;
        pad2.update (camPose (0.0, b), s);
        int falseClaims = 0, lastX = pad2.valueX(), lastY = pad2.valueY();
        std::uniform_real_distribution<double> u (-3.0, 3.0);
        for (int i = 1; i < 2000; ++i)
        {
            CamBody m;
            m.handSide = u (rng);
            m.handUp = u (rng);
            const bool claimed = pad2.update (camPose (i / 15.0 + (i % 7 == 0 ? 0.6 : 0.0), m, &rng), s);
            const bool really = pad2.valueX() != lastX || pad2.valueY() != lastY;
            falseClaims += claimed != really ? 1 : 0;
            lastX = pad2.valueX();
            lastY = pad2.valueY();
            check (lastX >= 0 && lastX <= 127 && lastY >= 0 && lastY <= 127, "value out of 0..127");
        }
        check (falseClaims == 0, "update must return true exactly when a value changed: %d wrong answers", falseClaims);
    }

    {   // pauses, lost hand, time going back, recalibration
        PT pad;
        CamBody rest, right;
        right.handSide = 1.3;
        pad.update (camPose (0.0, rest), s);
        pad.update (camPose (0.1, right), s);
        const float x0 = pad.x();
        pad.update (camPose (3.0, right), s);   // 2.9 s later: a pause, not 2.9 s of movement
        check (std::abs (pad.x() - x0) < 1e-6f, "a long pause between frames moves nothing (%.3f -> %.3f)", (double) x0, (double) pad.x());
        pad.update (camPose (2.0, right), s);   // back in time
        check (std::abs (pad.x() - x0) < 1e-6f, "a step back in time moves nothing");

        cam::Pose lost = camPose (3.1, right);
        lost.leftWrist.confidence = 0.0f;
        check (! pad.update (lost, s) && ! pad.active(), "hand lost: nothing changes, not active");

        pad.recalibrate();
        check (! pad.update (camPose (3.2, right), s) && pad.hasZero(), "recalibrate: the next frame is the new zero point");
        const int x1 = pad.valueX();
        check (! feed (pad, 3.3, 1.0, right) && pad.valueX() == x1, "after recalibrating where the hand is, it is at rest");
        float zx = 0.0f, zy = 0.0f, hx = 0.0f, hy = 0.0f;
        check (pad.zeroPoint (zx, zy) && pad.handPoint (hx, hy) && std::abs (zx - hx) < 1e-4f && std::abs (zy - hy) < 1e-4f,
               "zero point drawn where the hand rests");

        pad.reset();
        check (! pad.hasZero() && pad.valueX() == 64 && pad.valueY() == 64, "reset: middle and no zero point");
    }

    {   // right hand, and the dead zone size is honoured
        PT pad;
        PT::Settings r = s;
        r.rightHand = true;
        r.deadZone = 0.15f;
        CamBody b;
        b.rightHand = true;
        pad.update (camPose (0.0, b), r);
        CamBody moved = b;
        moved.handSide = 0.6;             // 0.12 of the picture: inside a 0.15 zone
        bool changed = false;
        for (int i = 1; i < 30; ++i)
            changed = pad.update (camPose (i / 15.0, moved), r) || changed;
        check (! changed, "right hand, zone 0.15: 0.12 away moves nothing");
        moved.handSide = 2.0;
        for (int i = 30; i < 45; ++i)
            changed = pad.update (camPose (i / 15.0, moved), r) || changed;
        check (changed && pad.x() > 0.5f, "right hand: moving right raises x (%.3f)", (double) pad.x());
    }

    // --- 2.1: default settings are 2.0, frame for frame (random movements, gaps, lost hands, noise)
    {
        check (s.anchor == PT::posture && ! s.useMarker && ! s.flick, "default settings: posture, no marker, no flick");
        std::mt19937 rng (11);
        std::uniform_real_distribution<double> u (-2.5, 2.5), w (0.0, 1.0);
        for (float zone : { 0.03f, 0.06f, 0.15f })
        {
            PT pad;
            Pad20 old;
            PT::Settings z = s;
            z.deadZone = zone;
            z.responseX = PT::fine;
            z.responseY = PT::fast;
            int differ = 0;
            CamBody m;
            double t = 0.0;
            for (int i = 0; i < 3000; ++i)
            {
                if (i % 40 == 0) { m.handSide = u (rng); m.handUp = 0.3 + u (rng); }
                if (i % 9 == 0) m.cx = 0.5 + 0.1 * (w (rng) - 0.5);
                t += w (rng) < 0.02 ? 0.7 : 1.0 / 15.0;   // now and then a pause
                cam::Pose pose = camPose (t, m, &rng);
                if (i == 1500) { pad.recalibrate(); old.needZero = true; }
                const bool a = pad.update (pose, z), b = old.update (pose, z);
                differ += (a != b || pad.valueX() != old.valueX() || pad.valueY() != old.valueY()) ? 1 : 0;
            }
            check (differ == 0, "zone %.2f: default 2.1 pad differs from 2.0 in %d of 3000 frames", (double) zone, differ);
        }
    }

    // --- 2.1: the dead zone goes up to 25 % (spec 3)
    {
        PT::Settings z = s;
        z.deadZone = 0.25f;
        PT pad;
        CamBody rest, away = rest;
        away.handSide = 1.0;              // 0.2 of the picture: outside 2.0's largest zone, inside 25 %
        pad.update (camPose (0.0, rest), z);
        bool changed = false;
        for (int i = 1; i < 40; ++i)
            changed = pad.update (camPose (i / 15.0, away), z) || changed;
        check (! changed && pad.valueX() == 64 && ! pad.active(), "zone 0.25: 0.2 away moves nothing (x %d)", pad.valueX());

        // 0.4 behaves like 0.25: same values for a movement that leaves it
        PT a, b;
        PT::Settings big = z;
        big.deadZone = 0.4f;
        CamBody far = rest;
        far.handSide = 1.8;               // 0.36 of the picture
        a.update (camPose (0.0, rest), z);
        b.update (camPose (0.0, rest), big);
        for (int i = 1; i < 30; ++i)
        {
            a.update (camPose (i / 15.0, far), z);
            b.update (camPose (i / 15.0, far), big);
        }
        check (a.x() > 0.55f && a.x() == b.x(), "zone 0.4 must act like 0.25: x %.4f / %.4f", (double) a.x(), (double) b.x());
        check (PT::kMinDeadZone == 0.03f && PT::kMaxDeadZone == 0.25f, "dead zone range 3 .. 25 %%");
    }

    // --- 2.1: "Totzone mittig setzen": the zero point in the middle of the picture
    {
        PT::Settings c = s;
        c.anchor = PT::centre;
        PT pad;
        float zx = 0.0f, zy = 0.0f;
        check (! pad.zeroPoint (zx, zy), "before any frame there is no zero point");
        cam::Pose nobody;
        nobody.timeSec = 0.0;
        check (! pad.update (nobody, c) && pad.hasZero() && pad.zeroPoint (zx, zy) && zx == 0.5f && zy == 0.5f && pad.waitingForZone(),
               "centre: the zero point is (0.5, 0.5) at once, also without a body (%.3f, %.3f)", (double) zx, (double) zy);

        // the scroll (violin hand) starts 0.4 shoulder widths beside the middle: nothing moves, it waits
        CamBody b;
        b.cx = 0.5 - 0.12 - 0.08;        // hand at x 0.5 - 0.08 (0.4 sw left of the middle)
        b.cy = 0.5 + 0.06;               // hand at y 0.5
        bool changed = false;
        for (int i = 1; i <= 30; ++i)
            changed = pad.update (camPose (i / 15.0, b), c) || changed;
        check (! changed && pad.valueX() == 64 && pad.valueY() == 64 && pad.waitingForZone() && ! pad.active(),
               "centre: scroll outside the oval after the button: no value moves for 2 s");

        // the player steps over: the scroll passes through the oval, then it is armed
        for (int i = 31; i <= 45; ++i)
        {
            b.cx += 0.08 / 10.0;
            changed = pad.update (camPose (i / 15.0, b), c) || changed;
        }
        check (! pad.waitingForZone(), "centre: after passing the oval the pad is armed");
        check (! changed && pad.valueX() == 64, "centre: passing into the oval moves nothing (x %d)", pad.valueX());
        b.cx += 0.1;                      // now 0.1 right of the middle: beyond the 0.06 zone
        for (int i = 46; i <= 60; ++i)
            changed = pad.update (camPose (i / 15.0, b), c) || changed;
        check (changed && pad.valueX() > 64 && pad.active(), "centre: outside again, the values move (x %d)", pad.valueX());

        // body sway with the violin at rest: moves the values in centre mode, not in posture mode
        PT posturePad, centrePad;
        CamBody sway;
        sway.cx = 0.5 - 0.12;
        sway.cy = 0.56;
        bool postureMoved = false, centreMoved = false;
        for (int i = 0; i < 90; ++i)
        {
            sway.cx = 0.5 - 0.12 + 0.1 * std::sin (i * 0.08);   // up to 0.1 > 0.06 zone, absolute
            postureMoved = posturePad.update (camPose (i / 15.0, sway), s) || postureMoved;
            centreMoved = centrePad.update (camPose (i / 15.0, sway), c) || centreMoved;
        }
        check (! postureMoved && centreMoved, "sway 0.1 with the violin at rest: posture moved %d (no), centre moved %d (yes)",
               (int) postureMoved, (int) centreMoved);

        // a different anchor acts like recalibrate(); reset() with centre waits again
        PT q;
        CamBody r;
        q.update (camPose (0.0, r), s);
        CamBody moved = r;
        moved.handSide = 1.0;
        q.update (camPose (0.1, moved), s);
        check (q.active(), "posture: moved away is active");
        q.update (camPose (0.2, moved), c);
        check (q.waitingForZone() && ! q.active(), "anchor changed to centre: a new zero point, waiting for the zone");
        q.update (camPose (0.3, moved), s);
        check (! q.waitingForZone() && ! q.active() && q.zeroPoint (zx, zy), "anchor back to posture: the posture there is the zero point");
        const int keep = q.valueX();
        q.update (camPose (0.4, moved), s);
        check (q.valueX() == keep && ! q.active(), "posture zero taken where the hand is: at rest");
        q.reset();
        q.update (camPose (0.5, moved), c);
        check (q.waitingForZone() && q.valueX() == 64, "reset() with the centre anchor: waiting for the zone again");
    }
}

//==============================================================================
// 2. Gestures.
inline void cameraGestures()
{
    const unsigned kSeeds = 20;

    // --- a clear nod and a clear shake at the default sensitivity, on top of noise
    for (double fps : { 10.0, 15.0, 30.0 })
    {
        for (double far : { 1.0, 0.5 })
        {
            int nodOk = 0, shakeOk = 0;
            std::string bad;
            for (unsigned seed = 1; seed <= kSeeds; ++seed)
            {
                auto nod = [far, f = camNod (0.3)] (double t, CamBody& b) { f (t, b); b.width = 0.2 * far; };
                auto shake = [far, f = camShake (0.3)] (double t, CamBody& b) { f (t, b); b.width = 0.2 * far; };
                CamNoise noise;
                noise.jitter *= (float) far;   // the points' jitter in proportion to the person (see the report for frame-sized jitter)
                const CamResult n = camRun (nod, 3.0, fps, 0.5f, seed, noise);
                const CamResult s = camRun (shake, 3.0, fps, 0.5f, seed + 100, noise);
                nodOk += n.nods == 1 && n.shakes == 0 ? 1 : 0;
                shakeOk += s.shakes == 1 && s.nods == 0 ? 1 : 0;
                if (! (n.nods == 1 && n.shakes == 0) && bad.size() < 200) bad += " nod seed " + std::to_string (seed) + ": " + (n.list.empty() ? "none" : n.list) + ";";
                if (! (s.shakes == 1 && s.nods == 0) && bad.size() < 200) bad += " shake seed " + std::to_string (seed) + ": " + (s.list.empty() ? "none" : s.list) + ";";
            }
            check (nodOk == (int) kSeeds && shakeOk == (int) kSeeds,
                   "%.0f fps, %s: nod 0.3 / shake 0.3 shoulder widths must give exactly one gesture each: nods %d/%u, shakes %d/%u:%s",
                   fps, far == 1.0 ? "near" : "twice as far", nodOk, kSeeds, shakeOk, kSeeds, bad.c_str());
        }
    }

    // --- the brief's "clear" nod (0.2) and shake: report how reliable at default sensitivity
    {
        int n2 = 0, s2 = 0;
        for (unsigned seed = 1; seed <= kSeeds; ++seed)
        {
            const CamResult n = camRun (camNod (0.2), 3.0, 15.0, 0.5f, seed);
            const CamResult s = camRun (camShake (0.2), 3.0, 15.0, 0.5f, seed);
            n2 += n.nods == 1 && n.shakes == 0 ? 1 : 0;
            s2 += s.shakes == 1 && s.nods == 0 ? 1 : 0;
        }
        info ("default sensitivity, 15 fps, noise: nod 0.2 recognised %d/%u, shake 0.2 recognised %d/%u", n2, kSeeds, s2, kSeeds);
        check (n2 >= (int) kSeeds - 1, "a clear nod of 0.2 shoulder widths in 0.5 s must be recognised at default sensitivity, %d/%u", n2, kSeeds);
    }

    // --- cooldown
    {
        auto twoNods = [] (double gap) {
            return [gap] (double t, CamBody& b) { b.tilt = 0.3 * (camBump (t, 1.0, 0.5) + camBump (t, 1.0 + gap, 0.5)); };
        };
        const CamResult inside = camRun (twoNods (0.9), 5.0, 15.0, 0.5f, 3);
        check (inside.nods == 1, "second nod inside the cooldown (1.2 s): expected one nod, found %s", inside.list.c_str());
        const CamResult after = camRun (twoNods (2.0), 5.0, 15.0, 0.5f, 3);
        check (after.nods == 2, "second nod after the cooldown: expected two nods, found %s", after.list.c_str());
        // a fast double nod is one gesture, not one now and a late one when the cooldown ends
        int late = 0;
        std::string example;
        for (unsigned seed = 1; seed <= kSeeds; ++seed)
        {
            const CamResult dbl = camRun (twoNods (0.55), 5.0, 15.0, 0.5f, seed);
            if (dbl.nods + dbl.shakes != 1) { ++late; if (example.empty()) example = dbl.list; }
        }
        check (late == 0, "fast double nod (2 x 0.5 s): exactly one gesture expected, %d/%u runs gave more (e.g. %s) - a movement made during the cooldown fires when it ends",
               late, kSeeds, example.c_str());
    }

    // --- things that must not trigger at the default sensitivity
    struct Move { const char* what; std::function<void (double, CamBody&)> f; };
    const Move quiet[] = {
        { "standing still", [] (double, CamBody&) {} },
        { "slow drift down and up (4 s)", [] (double t, CamBody& b) { b.tilt = 0.3 * camBump (t, 1.0, 4.0); } },
        { "slow turn and back (3 s)", [] (double t, CamBody& b) { b.turn = 0.3 * camBump (t, 1.0, 3.0); } },
        { "looking down and staying", [] (double t, CamBody& b) { b.tilt = 0.35 * std::min (1.0, std::max (0.0, (t - 1.0) / 0.3)); } },
        { "one turn to the side that stays", [] (double t, CamBody& b) { b.turn = 0.35 * std::min (1.0, std::max (0.0, (t - 1.0) / 0.3)); } },
        { "whole body swaying sideways", [] (double t, CamBody& b) { b.cx = 0.5 + 0.08 * std::sin (2.0 * 3.14159 * t / 1.2); } },
        { "whole body bending (down, nearer)", [] (double t, CamBody& b) { const double k = camBump (t, 1.0, 0.8); b.cy = 0.55 + 0.1 * k; b.width = 0.2 * (1.0 + 0.3 * k); } },
        { "camera shake: all points jump", [] (double t, CamBody& b) { const int f = (int) (t * 15.0); b.cx = 0.5 + ((f % 3) - 1) * 0.03; b.cy = 0.55 + ((f % 2) * 2 - 1) * 0.02; } },
        { "diagonal down-right and back", [] (double t, CamBody& b) { const double k = camBump (t, 1.0, 0.5); b.tilt = 0.3 * k; b.turn = 0.3 * k; } },
    };
    for (const Move& m : quiet)
    {
        int count = 0;
        std::string example;
        for (unsigned seed = 1; seed <= kSeeds; ++seed)
        {
            const CamResult r = camRun (m.f, 8.0, 15.0, 0.5f, seed);
            count += r.nods + r.shakes;
            if (! r.list.empty() && example.empty()) example = r.list;
        }
        check (count == 0, "%s: no gesture expected at default sensitivity, found %d in %u runs (e.g. %s)", m.what, count, kSeeds, example.c_str());
    }

    // --- sensitivity: smallest movement that is recognised reliably (19 of 20 runs) and at all, with noise
    double reliable[2][3] = {}, any[2][3] = {};
    const float sens[3] = { 0.0f, 0.5f, 1.0f };
    for (int kind = 0; kind < 2; ++kind)
        for (int si = 0; si < 3; ++si)
        {
            reliable[kind][si] = any[kind][si] = -1.0;
            for (int step = 2; step <= 80 && reliable[kind][si] < 0.0; ++step)
            {
                const double a = step * 0.01;
                int ok = 0;
                for (unsigned seed = 1; seed <= kSeeds; ++seed)
                {
                    const CamResult r = camRun (kind == 0 ? camNod (a) : camShake (a), 3.0, 15.0, sens[si], seed);
                    ok += (kind == 0 ? r.nods : r.shakes) >= 1 ? 1 : 0;
                }
                if (ok > 0 && any[kind][si] < 0.0) any[kind][si] = a;
                if (ok >= (int) kSeeds - 1) reliable[kind][si] = a;
            }
            info ("sensitivity %.1f: %s recognised from %.2f shoulder widths at all, reliably from %.2f", (double) sens[si], kind == 0 ? "nod  " : "shake",
                  any[kind][si], reliable[kind][si]);
        }
    for (int kind = 0; kind < 2; ++kind)
        check (reliable[kind][0] > 1.8 * reliable[kind][2] && reliable[kind][0] > reliable[kind][1] && reliable[kind][1] > reliable[kind][2],
               "%s: sensitivity 0 must need a clearly bigger movement than 1: %.2f / %.2f / %.2f", kind == 0 ? "nod" : "shake",
               reliable[kind][0], reliable[kind][1], reliable[kind][2]);

    // --- fragile spots and plausible false triggers: reported, not judged
    struct Probe { const char* what; std::function<void (double, CamBody&)> f; int expectNods, expectShakes; };
    const Probe probes[] = {
        { "nod 0.3 with a little turn (30 %)", [] (double t, CamBody& b) { const double k = camBump (t, 1.0, 0.5); b.tilt = 0.3 * k; b.turn = 0.09 * k; }, 1, 0 },
        { "nod 0.3, head rolled 20 deg on the chin rest", [] (double t, CamBody& b) { const double k = camBump (t, 1.0, 0.5); b.tilt = 0.3 * 0.94 * k; b.turn = -0.25 + 0.3 * 0.34 * k; }, 1, 0 },
        { "nod 0.3, head rolled 40 deg", [] (double t, CamBody& b) { const double k = camBump (t, 1.0, 0.5); b.tilt = 0.3 * 0.77 * k; b.turn = 0.3 * 0.64 * k; }, 1, 0 },
        { "slow nod 0.3 in 1.2 s", [] (double t, CamBody& b) { b.tilt = 0.3 * camBump (t, 1.0, 1.2); }, 1, 0 },
        { "shake to one side only and back, 0.3 in 0.5 s", [] (double t, CamBody& b) { b.turn = 0.3 * camBump (t, 1.0, 0.5); }, 0, 0 },
        { "head lifted up and back 0.3 (upward nod)", [] (double t, CamBody& b) { b.tilt = -0.3 * camBump (t, 1.0, 0.5); }, 0, 0 },
        { "bowing: bow shoulder up and down 0.02 frame at 1.5 Hz", [] (double t, CamBody& b) { b.rightShoulderUp = 0.02 * (0.5 + 0.5 * std::sin (2.0 * 3.14159 * 1.5 * t)); }, 0, 0 },
        { "bowing: bow shoulder up and down 0.04 frame at 1 Hz", [] (double t, CamBody& b) { b.rightShoulderUp = 0.04 * (0.5 + 0.5 * std::sin (2.0 * 3.14159 * t)); }, 0, 0 },
        { "phrasing: head dips 0.15 with the music every 2 s", [] (double t, CamBody& b) { b.tilt = 0.15 * camBump (std::fmod (t, 2.0), 0.5, 0.8); }, 0, 0 },
        { "phrasing: head dips 0.2 with the music every 2 s", [] (double t, CamBody& b) { b.tilt = 0.2 * camBump (std::fmod (t, 2.0), 0.5, 0.8); }, 0, 0 },
        { "looking at the music stand and back (0.25 turn, 1 s)", [] (double t, CamBody& b) { b.turn = 0.25 * camBump (std::fmod (t, 4.0), 1.0, 1.0); }, 0, 0 },
    };
    for (const Probe& p : probes)
        for (float s : { 0.5f, 1.0f })
        {
            int nods = 0, shakes = 0;
            for (unsigned seed = 1; seed <= kSeeds; ++seed)
            {
                const CamResult r = camRun (p.f, 8.0, 15.0, s, seed);
                nods += r.nods;
                shakes += r.shakes;
            }
            info ("probe, sensitivity %.1f: %-55s nods %3d, shakes %3d in %u runs of 8 s (wanted %d / %d per run)", (double) s, p.what, nods, shakes, kSeeds,
                  p.expectNods, p.expectShakes);
        }

    // --- distance without noise: exactly the same result
    for (double fps : { 10.0, 15.0, 30.0 })
    {
        auto nearNod = camNod (0.25);
        auto farNod = [f = camNod (0.25)] (double t, CamBody& b) { f (t, b); b.width = 0.1; b.cx = 0.3; };
        const CamResult a = camRun (nearNod, 3.0, fps, 0.5f, 1, CamNoise(), 1200.0f, false);
        const CamResult b = camRun (farNod, 3.0, fps, 0.5f, 1, CamNoise(), 1200.0f, false);
        check (a.list == b.list && a.nods == 1, "%.0f fps, no noise: near and twice as far must give the same, found \"%s\" and \"%s\"", fps, a.list.c_str(), b.list.c_str());
    }

    // --- a person far away with jitter of 0.5 % of the frame (twice as much relative to the person): reported
    for (double fps : { 15.0, 30.0 })
    {
        const CamResult r = camRun ([] (double, CamBody& b) { b.width = 0.1; }, 600.0, fps, 0.5f, 7);
        info ("noise only, person twice as far (shoulders 10 %% of the frame), %.0f fps, sensitivity 0.5: %d nods, %d shakes in 10 minutes", fps, r.nods, r.shakes);
    }

    // --- noise only, long run: false triggers per hour at each sensitivity
    for (float s : { 0.0f, 0.5f, 1.0f })
    {
        const CamResult r = camRun ([] (double, CamBody&) {}, 3600.0, 15.0, s, 99);
        info ("noise only (0.5 %% jitter, 3 %% confidence dips), sensitivity %.1f: %d nods, %d shakes in one hour", (double) s, r.nods, r.shakes);
        if (s <= 0.5f)
            check (r.nods + r.shakes == 0, "noise alone must not trigger at sensitivity %.1f: %d nods, %d shakes per hour", (double) s, r.nods, r.shakes);
    }
}

//==============================================================================
// 2.1: the colour marker as the scroll point, and the scroll flick


// 3. The colour marker as the scroll point: source, grace, fallback with the learned offset, continuity.
inline void cameraMarkerPad()
{
    using PT = cam::PadTracker;
    PT::Settings s;
    s.useMarker = true;

    const auto run = [] (PT& pad, const PT::Settings& st, double t0, double seconds, const CamBody& b, int* changes = nullptr,
                         double fps = 15.0, std::mt19937* rng = nullptr)
    {
        bool changed = false;
        for (int i = 0; i < (int) std::lround (seconds * fps); ++i)
        {
            const bool c = pad.update (camPose (t0 + i / fps, b, rng), st);
            changed = c || changed;
            if (changes != nullptr && c) ++*changes;
        }
        return changed;
    };

    CamBody rest;
    rest.marker = true;

    {   // the marker drives the pad: the marker alone moves the values, the hand alone does not
        PT pad;
        run (pad, s, 0.0, 0.5, rest);
        check (pad.source() == PT::Source::marker && pad.markerOffsetKnown(), "marker seen: it is the source, offset learned");
        float hx = 0.0f, hy = 0.0f;
        const cam::Pose p0 = camPose (0.5, rest);
        check (pad.handPoint (hx, hy) && std::abs (hx - p0.marker.x) < 1e-4f && std::abs (hy - p0.marker.y) < 1e-4f,
               "handPoint() is the marker while it is the source");

        CamBody markerOnly = rest;
        markerOnly.markerUp += 1.0;      // the sticker 0.2 of the picture higher, the hand stays
        check (run (pad, s, 0.6, 1.0, markerOnly) && pad.valueY() > 64, "moving only the marker moves the values (y %d)", pad.valueY());

        PT pad2;
        run (pad2, s, 0.0, 0.5, rest);
        CamBody handOnly = rest;
        handOnly.handUp += 1.0;          // the hand 0.2 higher, the sticker stays where it was
        handOnly.markerUp -= 1.0;
        check (! run (pad2, s, 0.6, 1.0, handOnly) && pad2.valueY() == 64, "moving only the wrist moves nothing (y %d)", pad2.valueY());

        PT body;                          // without useMarker the hand counts, as in 2.0
        PT::Settings off;
        run (body, off, 0.0, 0.5, rest);
        check (body.source() == PT::Source::body && run (body, off, 0.6, 1.0, handOnly) && body.valueY() > 64,
               "marker off: the hand drives the pad (y %d)", body.valueY());
    }

    {   // lost for 0.3 s: everything holds, the source stays the marker
        PT pad;
        CamBody out = rest;
        out.markerUp += 0.6;             // outside the zone: the values move while seen
        run (pad, s, 0.0, 0.3, rest);
        run (pad, s, 0.3, 0.5, out);
        CamBody lost = out;
        lost.markerLost = true;
        const int x = pad.valueX(), y = pad.valueY();
        check (! run (pad, s, 0.8, 0.3, lost) && pad.valueX() == x && pad.valueY() == y && pad.source() == PT::Source::marker && ! pad.active(),
               "marker lost for 0.3 s: no value changes, the source stays the marker");
        float dx = 0.0f, dy = 0.0f;
        check (! pad.lastOffset (dx, dy), "while the marker is held there is no offset for the calibration");
    }

    {   // lost for 0.6 s with a learned offset: the hand takes over without a jump; back again without one
        PT pad;
        run (pad, s, 0.0, 1.0, rest);
        CamBody lost = rest;
        lost.markerLost = true;
        int changes = 0;
        run (pad, s, 1.0, 0.6, lost, &changes);
        check (pad.source() == PT::Source::body && changes == 0 && pad.valueX() == 64 && pad.valueY() == 64,
               "lost 0.6 s, offset known, at rest: the hand stands in, nothing moves (%d changes, %d %d)", changes, pad.valueX(), pad.valueY());
        float hx = 0.0f, hy = 0.0f;
        const cam::Pose p0 = camPose (1.6, rest);
        check (pad.handPoint (hx, hy) && std::abs (hx - p0.marker.x) < 1e-3f && std::abs (hy - p0.marker.y) < 1e-3f,
               "the hand plus the learned offset stands where the marker was");
        run (pad, s, 1.6, 0.5, rest, &changes);
        check (pad.source() == PT::Source::marker && changes == 0, "marker back: the source again, nothing moved");

        // the same while the scroll rests outside the zone: the values keep their pace over both switches
        PT moving;
        CamBody out = rest;
        out.markerUp += 0.5;
        out.markerSide += 0.3;
        run (moving, s, 0.0, 0.5, rest);
        int last = moving.valueY(), worst = 0, steps = 0;
        double t = 0.5;
        const auto stepOnce = [&] (const CamBody& b)
        {
            moving.update (camPose (t, b), s);
            t += 1.0 / 15.0;
            worst = std::max (worst, std::abs (moving.valueY() - last));
            last = moving.valueY();
            ++steps;
        };
        CamBody outLost = out;
        outLost.markerLost = true;
        for (int i = 0; i < 15; ++i) stepOnce (out);
        const int paceBefore = worst;
        for (int i = 0; i < 12; ++i) stepOnce (outLost);   // 0.4 s held, then the hand
        for (int i = 0; i < 15; ++i) stepOnce (out);
        check (moving.valueY() > 70 && paceBefore >= 1 && worst <= paceBefore + 1,
               "outside the zone over both switches: largest step %d, before %d (y %d)", worst, paceBefore, moving.valueY());
    }

    {   // no offset learned (the marker seen only while the shoulders were hidden)
        CamBody hidden = rest;
        hidden.shouldersHidden = true;
        CamBody handBack = rest;          // the shoulders back, the marker gone: the bare hand
        handBack.markerLost = true;

        PT pad;
        run (pad, s, 0.0, 0.6, hidden);
        check (pad.source() == PT::Source::marker && ! pad.markerOffsetKnown(), "marker with hidden shoulders: no offset learned");
        int changes = 0;
        run (pad, s, 0.6, 1.0, handBack, &changes);
        check (pad.source() == PT::Source::body && changes == 0 && pad.valueX() == 64 && pad.valueY() == 64 && ! pad.active(),
               "posture, switch to the hand without an offset: the zero point moves along, no jump (%d changes)", changes);
        float zx = 0.0f, zy = 0.0f, hx = 0.0f, hy = 0.0f;
        check (pad.zeroPoint (zx, zy) && pad.handPoint (hx, hy) && std::abs (zx - hx) < 0.01f && std::abs (zy - hy) < 0.01f,
               "posture, after the switch the zero point lies under the resting hand (%.3f, %.3f) / (%.3f, %.3f)",
               (double) zx, (double) zy, (double) hx, (double) hy);
        CamBody handOut = handBack;
        handOut.handSide += 0.6;          // 0.12 of the picture: out of the zone at once
        check (run (pad, s, 1.6, 0.5, handOut) && pad.valueX() > 64, "posture, after the switch the hand steers at once (x %d)", pad.valueX());

        PT::Settings c = s;
        c.anchor = PT::centre;
        PT centred;
        CamBody middle = hidden;          // the marker in the middle of the picture
        middle.cx = 0.5 - 0.12 + 0.05;
        middle.cy = 0.56 + 0.05;
        run (centred, c, 0.0, 0.6, middle);
        check (! centred.waitingForZone(), "centre: the marker in the middle arms the pad");
        CamBody middleHand = middle;
        middleHand.shouldersHidden = false;
        middleHand.markerLost = true;
        run (centred, c, 0.6, 0.6, middleHand);
        check (centred.source() == PT::Source::body && centred.waitingForZone(), "centre, switch without an offset: the pad waits for the zone");
    }

    {   // shoulders hidden for 1 s while the marker is seen: the held reference works; their return does not jump
        PT pad;
        run (pad, s, 0.0, 0.5, rest);
        CamBody hidden = rest;
        hidden.shouldersHidden = true;
        hidden.markerUp += 0.6;          // the scroll moves up meanwhile: the values follow
        run (pad, s, 0.5, 1.0, hidden);
        check (pad.valueY() > 64 && pad.source() == PT::Source::marker, "shoulders hidden: values still follow the marker (y %d)", pad.valueY());

        CamBody back = rest;              // the scroll back at rest, but the body moved 0.05 meanwhile
        back.cx += 0.05;
        hidden.markerUp = rest.markerUp;
        hidden.cx += 0.05;
        run (pad, s, 1.5, 0.3, hidden);   // at rest against the held reference: 0.05 away, inside the zone
        int changes = 0;
        run (pad, s, 1.8, 1.0, back, &changes);
        check (changes == 0 && ! pad.active(), "shoulders back after the body moved 0.05: no jump (%d changes)", changes);

        // the body moves 0.1 while the shoulders are hidden: against the held reference the scroll is out
        // of the zone and the values move; when the shoulders come back that deflection stays (no jump)
        PT out;
        CamBody start = rest;
        run (out, s, 0.0, 0.5, start);
        CamBody away = rest;
        away.shouldersHidden = true;
        away.cx += 0.1;
        double t = 0.5;
        int before = 0, after = 0;
        for (int i = 0; i < 15; ++i, t += 1.0 / 15.0)
        {
            const int x0 = out.valueX();
            out.update (camPose (t, away), s);
            if (i >= 5) before += out.valueX() - x0;   // the pace while held (after it settled)
        }
        CamBody seen = away;
        seen.shouldersHidden = false;
        for (int i = 0; i < 10; ++i, t += 1.0 / 15.0)
        {
            const int x0 = out.valueX();
            out.update (camPose (t, seen), s);
            after += out.valueX() - x0;
        }
        check (before > 0 && std::abs (after - before) <= 2,
               "shoulders back while the values move: the same pace (%d per 10 frames before, %d after)", before, after);
    }

    {   // lastOffset(): measure() while the body is used, the marker against the shoulders while the marker is
        PT pad;
        PT::Settings off;
        CamBody b = rest;
        b.handSide = 0.4;
        const cam::Pose p = camPose (0.0, b);
        pad.update (p, off);
        float dx = 0.0f, dy = 0.0f, mx = 0.0f, my = 0.0f;
        check (pad.lastOffset (dx, dy) && PT::measure (p, false, mx, my) && std::abs (dx - mx) < 1e-6f && std::abs (dy - my) < 1e-6f,
               "body: lastOffset (%.4f, %.4f) = measure (%.4f, %.4f)", (double) dx, (double) dy, (double) mx, (double) my);
        PT withMarker;
        withMarker.update (p, s);
        const float midX = 0.5f * (p.leftShoulder.x + p.rightShoulder.x), midY = 0.5f * (p.leftShoulder.y + p.rightShoulder.y);
        check (withMarker.lastOffset (dx, dy) && std::abs (dx - (p.marker.x - midX)) < 1e-6f && std::abs (dy - (p.marker.y - midY)) < 1e-6f,
               "marker: lastOffset is the marker against the shoulders");
        PT::Settings c = s;
        c.anchor = PT::centre;
        PT centred;
        centred.update (p, c);
        check (centred.lastOffset (dx, dy) && dx == p.marker.x && dy == p.marker.y, "centre: lastOffset is the picture position");
        cam::Pose gone = p;
        gone.valid = false;
        gone.marker.confidence = 0.0f;
        pad.update (gone, off);
        check (! pad.lastOffset (dx, dy) && pad.source() == PT::Source::none, "nothing seen: no offset, no source");
    }

    {   // noise: a marker with confidence dips and jitter at rest moves nothing in 60 s
        PT pad;
        std::mt19937 rng (5);
        int changes = 0;
        run (pad, s, 0.0, 60.0, rest, &changes, 30.0, &rng);
        check (changes == 0, "marker at rest with noise: %d changes in 60 s", changes);
    }
}

//==============================================================================
// 4. The scroll flick: Chord Freeze up and down, and the pad holding still meanwhile.
struct FlickRun
{
    int  ups = 0, downs = 0;
    bool movedWhileHeld = false;   // update() said true between the movement's start and the end of the episode
    int  beforeX = -1, beforeY = -1, afterX = -1, afterY = -1;   // at the start, and when the episode ended
    bool episodeEnded = false;
    int  checks = 0;               // how often a check began
    int  endX = 64, endY = 64;
};

inline FlickRun flickRun (const std::function<void (double, CamBody&)>& move, double seconds, double fps, unsigned seed,
                          const cam::PadTracker::Settings& s, double moveStart = 1.0, double width = 0.2, bool noise = true)
{
    cam::PadTracker pad;
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> phase (0.0, 1.0);
    FlickRun r;
    bool flicked = false, heldBefore = false;
    for (double t = phase (rng) / fps; t < seconds; t += 1.0 / fps)
    {
        CamBody b;
        b.width = width;
        move (t, b);
        if (t >= moveStart && r.beforeX < 0) { r.beforeX = pad.valueX(); r.beforeY = pad.valueY(); }
        const bool changed = pad.update (camPose (t, b, noise ? &rng : nullptr), s);
        const cam::Flick f = pad.takeFlick();
        r.ups += f == cam::Flick::up ? 1 : 0;
        r.downs += f == cam::Flick::down ? 1 : 0;
        flicked = flicked || f != cam::Flick::none;
        if (pad.flickHeld() && ! heldBefore) ++r.checks;
        if (t >= moveStart && ! r.episodeEnded && changed) r.movedWhileHeld = true;
        if (flicked && ! r.episodeEnded && ! pad.flickHeld())
        {
            r.episodeEnded = true;
            r.afterX = pad.valueX();
            r.afterY = pad.valueY();
        }
        heldBefore = pad.flickHeld();
    }
    for (double t = seconds; t < seconds + 1.0 && pad.flickHeld() && ! r.episodeEnded; t += 1.0 / fps)
    {
        CamBody b;   // a check still running at the end: let it finish at rest, so the values can be compared
        b.width = width;
        move (seconds, b);
        pad.update (camPose (t, b), s);
    }
    r.endX = pad.valueX();
    r.endY = pad.valueY();
    return r;
}

inline void cameraFlick()
{
    using PT = cam::PadTracker;
    PT::Settings s;
    s.flick = true;
    s.deadZone = 0.03f;   // the smallest zone: a flick of 0.3 shoulder widths (0.06 of the picture) leaves it
    PT::Settings noFlick = s;
    noFlick.flick = false;
    const unsigned kSeeds = 20;

    // the movements, as offsets of the violin hand in shoulder widths (up positive)
    const auto flickUp = [] (double amount, double dur, double back) {
        return [=] (double t, CamBody& b) { b.handUp = 0.3 + amount * (t < 1.0 + dur + 0.2 ? camRamp (t, 1.0, dur) : 1.0 - camRamp (t, 1.2 + dur, back)); };
    };
    const auto lift = [] (double amount, double dur) {   // up, a while there, slowly back into the zone
        return [=] (double t, CamBody& b) { b.handUp = 0.3 + amount * (camRamp (t, 1.0, dur) - camRamp (t, 1.5 + dur, 1.2)); };
    };

    {   // flick up and back slowly; flick down likewise: one each, and the pad does not move at all
        for (double fps : { 15.0, 30.0 })
        {
            for (int dir : { 1, -1 })
            {
                int right = 0, wrong = 0, exact = 0, moved = 0;
                std::string bad;
                for (unsigned seed = 1; seed <= kSeeds; ++seed)
                {
                    const FlickRun r = flickRun (flickUp (0.3 * dir, 0.15, 0.6), 3.0, fps, seed, s);
                    const bool ok = dir > 0 ? (r.ups == 1 && r.downs == 0) : (r.downs == 1 && r.ups == 0);
                    right += ok ? 1 : 0;
                    wrong += ok ? 0 : 1;
                    if (ok && r.episodeEnded && ! r.movedWhileHeld && r.afterX == r.beforeX && r.afterY == r.beforeY) ++exact;
                    if (! ok && bad.size() < 120) bad += " seed " + std::to_string (seed) + ": " + std::to_string (r.ups) + " up " + std::to_string (r.downs) + " down;";
                    const FlickRun plain = flickRun (flickUp (0.3 * dir, 0.15, 0.6), 3.0, fps, seed, noFlick);
                    moved += plain.endY != 64 ? 1 : 0;
                }
                check (right >= (dir > 0 ? 19 : 18), "%.0f fps: flick %s 0.3 sw in 0.15 s gave the right single flick in %d/%u runs:%s",
                       fps, dir > 0 ? "up" : "down", right, kSeeds, bad.c_str());
                check (exact == right, "%.0f fps, flick %s: the pad held exactly still in %d of the %d runs with the flick",
                       fps, dir > 0 ? "up" : "down", exact, right);
                check (moved == (int) kSeeds, "%.0f fps, flick %s with the flick off: the movement moves the pad (%d/%u) - else the test means nothing",
                       fps, dir > 0 ? "up" : "down", moved, kSeeds);
            }
        }
    }

    {   // slow and medium lifts: no flick; the values as without the flick (the medium one arrives late)
        for (double fps : { 15.0, 30.0 })
        {
            int flicks = 0, differ = 0, checks = 0;
            for (unsigned seed = 1; seed <= kSeeds; ++seed)
            {
                const FlickRun a = flickRun (lift (0.3, 1.0), 4.0, fps, seed, s);
                const FlickRun b = flickRun (lift (0.3, 1.0), 4.0, fps, seed, noFlick);
                flicks += a.ups + a.downs;
                differ += a.endX != b.endX || a.endY != b.endY ? 1 : 0;
                checks += a.checks;
            }
            check (flicks == 0 && differ == 0, "%.0f fps, slow lift 0.3 sw in 1 s: %d flicks, %d runs with other values than without the flick",
                   fps, flicks, differ);
            info ("%.0f fps, slow lift: %d checks begun in %u runs", fps, checks, kSeeds);
        }
        int flicks = 0, far = 0, maxGap = 0;
        for (unsigned seed = 1; seed <= kSeeds; ++seed)
        {
            const FlickRun a = flickRun (lift (0.3, 0.4), 4.0, 30.0, seed, s);
            const FlickRun b = flickRun (lift (0.3, 0.4), 4.0, 30.0, seed, noFlick);
            flicks += a.ups + a.downs;
            const int gap = std::max (std::abs (a.endX - b.endX), std::abs (a.endY - b.endY));
            maxGap = std::max (maxGap, gap);
            far += gap > 2 ? 1 : 0;
            if (seed == 1) check (b.endY > 70, "medium lift without the flick moves the pad (y %d)", b.endY);
        }
        check (flicks == 0 && far == 0, "30 fps, medium lift 0.3 sw in 0.4 s: %d flicks, %d runs more than 2 off the values without the flick (max %d)",
               flicks, far, maxGap);
    }

    {   // what must not flick
        struct Move { const char* what; std::function<void (double, CamBody&)> f; double seconds; };
        const Move quiet[] = {
            { "fast sideways 0.3 sw in 0.15 s", [] (double t, CamBody& b) { b.handSide = 0.3 * camRamp (t, 1.0, 0.15); }, 3.0 },
            { "45 degree diagonal 0.3/0.3 in 0.15 s", [] (double t, CamBody& b) { const double k = camRamp (t, 1.0, 0.15); b.handSide = 0.3 * k; b.handUp = 0.3 + 0.3 * k; }, 3.0 },
            { "vibrato shake 6 Hz +-0.03 sw", [] (double t, CamBody& b) { b.handUp = 0.3 + 0.03 * std::sin (2.0 * 3.14159265358979 * 6.0 * t); }, 60.0 },
            { "swaying with the music", [] (double t, CamBody& b) { b.handUp = 0.3 + 0.1 * std::sin (2.0 * 3.14159265358979 * t);
                                                                    b.handSide = 0.1 * std::sin (3.14159265358979 * t);
                                                                    b.cx = 0.5 + 0.08 * std::sin (2.0 * 3.14159265358979 * t / 1.2); }, 60.0 },
            { "whole body bending down", [] (double t, CamBody& b) { b.cy = 0.55 + 0.1 * camBump (std::fmod (t, 3.0), 1.0, 0.8); }, 30.0 },
        };
        for (const Move& m : quiet)
            for (double width : { 0.2, 0.1 })
                for (double fps : { 15.0, 30.0 })
                {
                    int count = 0;
                    for (unsigned seed = 1; seed <= kSeeds; ++seed)
                    {
                        const FlickRun r = flickRun (m.f, m.seconds, fps, seed, s, 1.0, width);
                        count += r.ups + r.downs;
                    }
                    check (count == 0, "%s, shoulders %.0f %%, %.0f fps: %d flicks in %u runs", m.what, width * 100.0, fps, count, kSeeds);
                }

        for (double width : { 0.2, 0.1 })
        {
            const FlickRun r = flickRun ([] (double, CamBody&) {}, 600.0, 30.0, 3, s, 1.0, width);
            check (r.ups + r.downs == 0 && r.endX == 64 && r.endY == 64, "standing still 10 min, shoulders %.0f %%: %d flicks", width * 100.0, r.ups + r.downs);
        }
    }

    {   // a one-frame glitch: the wrist 0.3 sw up for one frame
        for (double fps : { 15.0, 30.0 })
        {
            int count = 0;
            for (unsigned seed = 1; seed <= kSeeds; ++seed)
            {
                const int frame = 20 + (int) seed;
                const FlickRun r = flickRun ([fps, frame] (double t, CamBody& b) { if ((int) std::floor (t * fps) == frame) b.handUp = 0.6; },
                                             4.0, fps, seed, s);
                count += r.ups + r.downs;
            }
            check (count == 0, "%.0f fps: a one-frame glitch of 0.3 sw gave %d flicks in %u runs", fps, count, kSeeds);
        }
    }

    {   // the lock time: two flicks 0.5 s apart give one, 1.2 s apart two
        const auto twoFlicks = [] (double gap) {
            return [gap] (double t, CamBody& b) {
                b.handUp = 0.3 + 0.3 * (camRamp (t, 1.0, 0.12) - camRamp (t, 1.12, 0.4))
                               + 0.3 * (camRamp (t, 1.0 + gap, 0.12) - camRamp (t, 1.12 + gap, 0.4));
            };
        };
        int inside = 0, after = 0;
        for (unsigned seed = 1; seed <= kSeeds; ++seed)
        {
            const FlickRun a = flickRun (twoFlicks (0.5), 4.0, 30.0, seed, s, 1.0, 0.2, false);
            const FlickRun b = flickRun (twoFlicks (1.2), 4.0, 30.0, seed, s, 1.0, 0.2, false);
            inside += a.ups == 1 && a.downs == 0 ? 1 : 0;
            after += b.ups == 2 && b.downs == 0 ? 1 : 0;
        }
        check (inside == (int) kSeeds && after == (int) kSeeds, "lock time 0.8 s: 0.5 s apart one flick (%d/%u), 1.2 s apart two (%d/%u)",
               inside, kSeeds, after, kSeeds);
    }

    {   // up, held up for 2 s: nothing moves; back at rest the pad works again; down from up after the lock time
        PT pad;
        std::mt19937 rng (9);
        double t = 0.0;
        int changes = 0;
        cam::Flick seen = cam::Flick::none;
        const auto step = [&] (double handUp, double handSide = 0.0)
        {
            CamBody b;
            b.handUp = handUp;
            b.handSide = handSide;
            changes += pad.update (camPose (t, b, &rng), s) ? 1 : 0;
            const cam::Flick f = pad.takeFlick();
            if (f != cam::Flick::none) seen = f;
            t += 1.0 / 30.0;
        };
        for (int i = 0; i < 30; ++i) step (0.3);
        for (int i = 0; i < 6; ++i) step (0.3 + 0.3 * camRamp (i / 30.0, 0.0, 0.15));
        for (int i = 0; i < 60; ++i) step (0.6);
        check (seen == cam::Flick::up && changes == 0 && pad.flickHeld() && ! pad.active() && pad.valueY() == 64,
               "up and held up for 2 s: Up, and no value moved (%d changes)", changes);
        float zx = 0.0f, zy = 0.0f;
        check (pad.zeroPoint (zx, zy), "the zero point stays during the episode");

        seen = cam::Flick::none;
        for (int i = 0; i < 6; ++i) step (0.6 - 0.3 * camRamp (i / 30.0, 0.0, 0.15));   // down flick from up, lock time long over
        for (int i = 0; i < 12; ++i) step (0.3);   // 0.4 s back at rest
        check (seen == cam::Flick::down, "down flick from the held-up position after the lock time: Down");
        check (! pad.flickHeld() && changes == 0, "back at rest for 0.4 s: the episode is over, still nothing moved");
        for (int i = 0; i < 30; ++i) step (0.3, 1.0 * camRamp (i / 30.0, 0.0, 0.5));   // a slow movement sideways
        check (changes > 0 && pad.valueX() > 64, "after the episode slow movements steer the pad again (x %d)", pad.valueX());
    }

    {   // takeFlick() gives a flick once; flick off: the flick movement moves the pad as 2.0 does
        PT pad;
        double t = 0.0;
        cam::Flick first = cam::Flick::none;
        for (int i = 0; i < 60 && first == cam::Flick::none; ++i, t += 1.0 / 30.0)
        {
            CamBody b;
            b.handUp = 0.3 + 0.3 * camRamp (t, 1.0, 0.15);
            pad.update (camPose (t, b), s);
            first = pad.takeFlick();
        }
        check (first == cam::Flick::up && pad.takeFlick() == cam::Flick::none, "takeFlick(): the flick once, then none");

        PT plain;
        Pad20 old;
        int differ = 0;
        for (int i = 0; i < 90; ++i)
        {
            CamBody b;
            b.handUp = 0.3 + 0.3 * camRamp (i / 30.0, 1.0, 0.15);
            const cam::Pose p = camPose (i / 30.0, b);
            const bool x = plain.update (p, noFlick), y = old.update (p, noFlick);
            differ += x != y || plain.valueY() != old.valueY() ? 1 : 0;
            check (plain.takeFlick() == cam::Flick::none && ! plain.flickHeld(), "flick off: never a flick, never held");
        }
        check (differ == 0 && plain.valueY() > 64, "flick off: the flick movement moves the pad exactly as in 2.0 (%d frames differ, y %d)",
               differ, plain.valueY());
    }

    {   // the detector alone: far from the camera a flick must be bigger (3 % of the picture)
        cam::FlickDetector d;
        cam::FlickDetector::Params p;
        int found = 0;
        for (int i = 0; i < 60; ++i)
        {
            const double t = i / 30.0;
            const float y = (float) (0.2 * camRamp (t, 1.0, 0.12));   // 0.2 sw at shoulders 10 % = 2 % of the picture
            found += d.update (t, 0.0f, y, 0.1f, true, p) != cam::Flick::none ? 1 : 0;
        }
        check (found == 0, "0.2 sw at shoulders 10 %% (2 %% of the picture) is no flick");
        d.reset();
        found = 0;
        for (int i = 0; i < 60; ++i)
        {
            const double t = i / 30.0;
            const float y = (float) (0.2 * camRamp (t, 1.0, 0.12));
            found += d.update (t, 0.0f, y, 0.2f, true, p) == cam::Flick::up ? 1 : 0;
        }
        check (found == 1, "0.2 sw at shoulders 20 %% is a flick (%d)", found);
        d.reset();
        found = 0;
        p.speed = 4.0f;   // the highest threshold: the same movement is too slow
        for (int i = 0; i < 60; ++i)
        {
            const double t = i / 30.0;
            found += d.update (t, 0.0f, (float) (0.3 * camRamp (t, 1.0, 0.25)), 0.2f, true, p) != cam::Flick::none ? 1 : 0;
        }
        check (found == 0, "speed threshold 4 sw/s: 0.3 sw in 0.25 s is no flick");
    }
}
