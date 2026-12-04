// What the camera control remembers between runs.
#pragma once

#include <juce_core/juce_core.h>

#include "CameraBow.h"
#include "CameraLogic.h"
#include "CameraMarker.h"

struct CameraSettings
{
    /** Where an axis of the pad goes: a MIDI controller 0..127, or one of these. */
    enum Target { targetNone = -1, targetHarmonyMix = -2 };

    /** What a gesture does. */
    enum Action { actionNone = 0, actionHarmony, actionFreezeSolo, actionFreezeHarmony,
                  actionPresetNext, actionPresetPrevious, actionDetection, numActions };

    bool enabled = false;            ///< not stored: the camera is switched on by hand each time
    juce::String deviceName;         ///< empty = the first camera

    cam::PadTracker::Settings pad;
    int  xTarget = targetNone;       ///< sideways movement of the scroll
    int  yTarget = targetNone;       ///< up and down

    cam::GestureDetector::Settings gestures;
    int  nodAction = actionNone;
    int  shakeAction = actionNone;
    bool nodOn = true;               ///< 2.2: the nod is recognised at all (its action stays when off)
    bool shakeOn = true;             ///< 2.2: the same for the shake

    // --- 2.1 (keys padAnchor, markerOn, flickOn, flickSpeed, flickCooldownMs live in `pad`;
    // marker, markerTolerance, bowOn, bowThreshold, bowDebounceMs, bowDipDb, tab here)
    cam::MarkerColour marker;          ///< the sticker's colour (pipette); marker.valid false = none
    float markerTolerance = 1.0f;      ///< "Farbtoleranz", 0.5 .. 2, scales its tolerances
    bool  bowOn = false;               ///< "Bogenhand-Erkennung": the camera announces changes of bow
    cam::BowTracker::Settings bow;     ///< threshold, debounce (violinRightHand is filled from pad.rightHand)
    float bowDipDb = 4.5f;             ///< "Neuanschlag ab": the level dip that is a new stroke while announced, 3 .. 8
    int   tab = 0;                     ///< the window's last tab: 0 pad, 1 marker, 2 gestures, 3 bow hand

    /** The object as read: keys of other versions (1.5's heightTarget, low, high,
        smoothingMs, deadZone) are written back unchanged, so switching back keeps them. */
    juce::var stored;

    static bool validTarget (int t) noexcept { return t == targetNone || t == targetHarmonyMix || (t >= 0 && t <= 127); }

    /** 2.2: the camera's part of a Sound-Preset (its "camera" object; spec 2.2 item 1, "Kamera-Zuordnungen"):
        where the pad's axes go with their curve and tempo, the head gestures' actions and switches, and the
        scroll flick's switch. Everything else stays app-wide, because it belongs to camera, room and player,
        not to a song: device, violin hand, zero point, marker, the detection thresholds (gesture sensitivity
        and pause, flick speed and pause), the bow hand, and the dead zone (Geigen-Preset). */
    juce::var assignmentsToVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("xTarget", xTarget);
        o->setProperty ("yTarget", yTarget);
        o->setProperty ("responseX", pad.responseX);
        o->setProperty ("responseY", pad.responseY);
        o->setProperty ("padSpeed", pad.speed);
        o->setProperty ("nodAction", nodAction);
        o->setProperty ("shakeAction", shakeAction);
        o->setProperty ("nodOn", nodOn);
        o->setProperty ("shakeOn", shakeOn);
        o->setProperty ("flickOn", pad.flick);
        return juce::var (o);
    }

    /** 2.2: takes over a preset's "camera" object (assignmentsToVar()). A key that is missing or
        broken keeps this object's value; values are clamped as in fromJson(). */
    void applyAssignments (const juce::var& v)
    {
        if (! v.isObject())
            return;

        const auto has = [&v] (const char* key)
        {
            const auto value = v.getProperty (key, juce::var());
            return value.isInt() || value.isInt64() || value.isDouble();
        };
        const auto number = [&v, &has] (const char* key, double fallback, double low, double high)
        {
            return has (key) ? juce::jlimit (low, high, (double) v.getProperty (key, juce::var())) : fallback;
        };
        const auto whole = [&number] (const char* key, int fallback, int low, int high)
        {
            return (int) std::lround (number (key, fallback, low, high));
        };
        const auto target = [&whole] (const char* key, int fallback)
        {
            const int t = whole (key, fallback, targetHarmonyMix, 127);
            return validTarget (t) ? t : fallback;
        };
        const auto flag = [&v, &has] (const char* key, bool fallback)
        {
            const auto value = v.getProperty (key, juce::var());
            return value.isBool() ? (bool) value : (has (key) ? (int) value != 0 : fallback);
        };

        xTarget = target ("xTarget", xTarget);
        yTarget = target ("yTarget", yTarget);
        pad.responseX = whole ("responseX", pad.responseX, 0, cam::PadTracker::numResponses - 1);
        pad.responseY = whole ("responseY", pad.responseY, 0, cam::PadTracker::numResponses - 1);
        pad.speed = (float) number ("padSpeed", pad.speed, 0.1, 4.0);
        nodAction = whole ("nodAction", nodAction, 0, numActions - 1);
        shakeAction = whole ("shakeAction", shakeAction, 0, numActions - 1);
        nodOn = flag ("nodOn", nodOn);
        shakeOn = flag ("shakeOn", shakeOn);
        pad.flick = flag ("flickOn", pad.flick);
    }

    /** The largest dead zone 2.0 knows, and so the largest written under its key "padDeadZone". */
    static constexpr float kLegacyMaxDeadZone = 0.15f;

    /** For the settings file. */
    juce::String toJson() const
    {
        auto* o = stored.getDynamicObject() != nullptr ? stored.getDynamicObject()->clone().release()
                                                       : new juce::DynamicObject();
        o->setProperty ("device", deviceName);
        o->setProperty ("rightHand", pad.rightHand);
        // 2.0 reads the dead zone clamped to 0.15. From 2.1 the instrument profile holds the
        // full value (up to 0.25); this key keeps what 2.0 can show, nothing more.
        o->setProperty ("padDeadZone", juce::jmin (pad.deadZone, kLegacyMaxDeadZone));
        o->setProperty ("padSpeed", pad.speed);
        o->setProperty ("responseX", pad.responseX);
        o->setProperty ("responseY", pad.responseY);
        o->setProperty ("xTarget", xTarget);
        o->setProperty ("yTarget", yTarget);
        o->setProperty ("sensitivity", gestures.sensitivity);
        o->setProperty ("cooldownMs", gestures.cooldownMs);
        o->setProperty ("nodAction", nodAction);
        o->setProperty ("shakeAction", shakeAction);

        // 2.1 (2.0 and 1.5 carry these unchanged in `stored`)
        o->setProperty ("padAnchor", pad.anchor);
        o->setProperty ("markerOn", pad.useMarker && marker.valid);
        o->setProperty ("marker", markerToVar (marker));
        o->setProperty ("markerTolerance", markerTolerance);
        o->setProperty ("flickOn", pad.flick);
        o->setProperty ("flickSpeed", pad.flickSpeed);
        o->setProperty ("flickCooldownMs", pad.flickCooldownMs);
        o->setProperty ("bowOn", bowOn);
        o->setProperty ("bowThreshold", bow.threshold);
        o->setProperty ("bowDebounceMs", bow.debounceMs);
        o->setProperty ("bowDipDb", bowDipDb);
        o->setProperty ("tab", tab);
        // 2.2 (older versions carry them unchanged in `stored`)
        o->setProperty ("nodOn", nodOn);
        o->setProperty ("shakeOn", shakeOn);
        return juce::JSON::toString (juce::var (o), true);
    }

    static CameraSettings fromJson (const juce::String& text)
    {
        CameraSettings s;
        const auto v = juce::JSON::parse (text);
        if (! v.isObject())
            return s;
        s.stored = v;

        const auto has = [&v] (const char* key)
        {
            const auto value = v.getProperty (key, juce::var());
            return value.isInt() || value.isInt64() || value.isDouble();
        };
        const auto number = [&v, &has] (const char* key, double fallback, double low, double high)
        {
            return has (key) ? juce::jlimit (low, high, (double) v.getProperty (key, juce::var())) : fallback;
        };
        const auto target = [&] (const char* key, int fallback)
        {
            const int t = (int) std::lround (number (key, fallback, -2.0, 127.0));
            return validTarget (t) ? t : fallback;
        };

        s.deviceName = v.getProperty ("device", juce::String()).toString();
        s.pad.rightHand = (bool) v.getProperty ("rightHand", false);
        s.pad.deadZone = (float) number ("padDeadZone", s.pad.deadZone, 0.03, kLegacyMaxDeadZone);   // read once, at start
        s.pad.speed = (float) number ("padSpeed", s.pad.speed, 0.1, 4.0);
        s.pad.responseX = (int) number ("responseX", s.pad.responseX, 0, cam::PadTracker::numResponses - 1);
        s.pad.responseY = (int) number ("responseY", s.pad.responseY, 0, cam::PadTracker::numResponses - 1);
        s.xTarget = target ("xTarget", s.xTarget);

        if (has ("yTarget"))
        {
            s.yTarget = target ("yTarget", s.yTarget);
        }
        else if (has ("heightTarget"))
        {
            // Until 1.5 the height of the violin went to: 0 nothing, 1 CC 1, 2 CC 11, 3 CC 74, 4 the harmony mix.
            // It is the up-and-down axis of the pad now.
            static const int kFromHeight[] = { targetNone, 1, 11, 74, targetHarmonyMix };
            s.yTarget = kFromHeight[(int) number ("heightTarget", 0, 0, 4)];
        }

        s.gestures.sensitivity = (float) number ("sensitivity", s.gestures.sensitivity, 0.0, 1.0);
        s.gestures.cooldownMs = (float) number ("cooldownMs", s.gestures.cooldownMs, 300.0, 5000.0);
        s.nodAction = (int) number ("nodAction", s.nodAction, 0, numActions - 1);
        s.shakeAction = (int) number ("shakeAction", s.shakeAction, 0, numActions - 1);

        // 2.1
        const auto flag = [&v, &has] (const char* key, bool fallback)
        {
            const auto value = v.getProperty (key, juce::var());
            return value.isBool() ? (bool) value : (has (key) ? (int) value != 0 : fallback);
        };
        s.pad.anchor = (int) std::lround (number ("padAnchor", s.pad.anchor, 0, cam::PadTracker::numAnchors - 1));
        s.marker = markerFromVar (v.getProperty ("marker", juce::var()));
        s.pad.useMarker = flag ("markerOn", false) && s.marker.valid;
        s.markerTolerance = (float) number ("markerTolerance", s.markerTolerance, 0.5, 2.0);
        s.pad.flick = flag ("flickOn", false);
        s.pad.flickSpeed = (float) number ("flickSpeed", s.pad.flickSpeed, 0.6, 4.0);
        s.pad.flickCooldownMs = (float) number ("flickCooldownMs", s.pad.flickCooldownMs, 300.0, 3000.0);
        s.bowOn = flag ("bowOn", false);
        s.bow.threshold = (float) number ("bowThreshold", s.bow.threshold, 0.1, 1.0);
        s.bow.debounceMs = (float) number ("bowDebounceMs", s.bow.debounceMs, 80.0, 600.0);
        s.bow.violinRightHand = s.pad.rightHand;
        s.bowDipDb = (float) number ("bowDipDb", s.bowDipDb, 3.0, 8.0);
        s.tab = (int) std::lround (number ("tab", s.tab, 0, 3));
        // 2.2: missing (older versions): both on, as before
        s.nodOn = flag ("nodOn", true);
        s.shakeOn = flag ("shakeOn", true);
        return s;
    }

private:
    static juce::var markerToVar (const cam::MarkerColour& c)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("valid", c.valid);
        o->setProperty ("hue", c.hue);
        o->setProperty ("sat", c.sat);
        o->setProperty ("val", c.val);
        o->setProperty ("hueTol", c.hueTol);
        o->setProperty ("satTol", c.satTol);
        o->setProperty ("valTol", c.valTol);
        o->setProperty ("area", c.area);
        return juce::var (o);
    }

    /** Missing, broken or not a usable marker colour: valid = false. */
    static cam::MarkerColour markerFromVar (const juce::var& m)
    {
        cam::MarkerColour c;
        if (! m.isObject())
            return c;

        bool complete = true;
        const auto number = [&m, &complete] (const char* key, float fallback, double low, double high)
        {
            const auto value = m.getProperty (key, juce::var());
            if (! (value.isInt() || value.isInt64() || value.isDouble()))
            {
                complete = false;
                return fallback;
            }
            return (float) juce::jlimit (low, high, (double) value);
        };
        c.hue = number ("hue", c.hue, 0.0, 360.0);
        c.sat = number ("sat", c.sat, 0.0, 1.0);
        c.val = number ("val", c.val, 0.0, 1.0);
        c.hueTol = number ("hueTol", c.hueTol, 4.0, 40.0);
        c.satTol = number ("satTol", c.satTol, 0.05, 0.6);
        c.valTol = number ("valTol", c.valTol, 0.1, 0.8);
        c.area = number ("area", c.area, 0.0, 0.05);

        const auto valid = m.getProperty ("valid", juce::var());
        c.valid = valid.isBool() && (bool) valid && complete
               && c.sat >= cam::MarkerColour::kMinSat && c.val >= cam::MarkerColour::kMinVal;
        return c;
    }
};
