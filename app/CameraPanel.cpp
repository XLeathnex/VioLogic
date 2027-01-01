#include "Language.h"
#include "CameraPanel.h"

#include "Brand.h"
#include "CameraMarker.h"
#include "Theme.h"

#include <cmath>

namespace
{
    constexpr int kMargin = 20;
    constexpr int kContentW = CameraPanel::kWidth - 2 * kMargin;               // 400

    // Two columns of 192 with a gap of 16, as everywhere under the preview.
    constexpr int kColW = 192, kColGap = 16;
    constexpr int kCol1X = kMargin;                                            // 20
    constexpr int kCol2X = kMargin + kColW + kColGap;                          // 228

    // Top row: switch, then the camera list; docked, the close button at its end.
    constexpr int kHeaderY = 12, kHeaderH = 26;
    constexpr int kSwitchW = 96, kSwitchGap = 12;
    constexpr int kCameraX = kMargin + kSwitchW + kSwitchGap;                  // 128
    constexpr int kCameraW = CameraPanel::kWidth - kMargin - kCameraX;         // 292
    constexpr int kCloseW = 32, kCloseX = CameraPanel::kWidth - kMargin - kCloseW;   // 388
    constexpr int kCameraDockedW = kCloseX - 6 - kCameraX;                     // 254

    // The picture (4:3) and the two lines under it.
    constexpr int kPreviewY = 48, kPreviewH = kContentW * 3 / 4;               // 400 x 300
    constexpr int kLineH = 15;
    constexpr int kStatusY = kPreviewY + kPreviewH + 6;                        // 354
    constexpr int kEventLineY = kStatusY + kLineH;                             // 369
    constexpr int kSep1Y = kEventLineY + kLineH + 10;                          // 394

    constexpr int kHeadingH = 20, kNameH = 18, kRowH = 26, kControlH = 24, kSliderH = 20;

    // The tab row and the tab body under it.
    constexpr int kTabY = kSep1Y + 10, kTabH = 24;                             // 404
    constexpr int kBodyY = kTabY + kTabH + 12;                                 // 440
    constexpr int kBodyBottom = CameraPanel::kHeight - 14;                     // 642

    // "Geigenhand", "Marker", "Bogenhand": a label of 80 and a switch of 112 in one column.
    constexpr int kLabelW = 80, kSmallSwitchW = kColW - kLabelW;               // 112

    // Tab "Schnecken-Pad": the two zero points; violin hand; per axis (one column each) the name with
    // the live value, the target and the response curve; dead zone and tempo.
    constexpr int kAnchorY = kBodyY;                                           // 440
    constexpr int kHandY = kAnchorY + kRowH + 6;                               // 472
    constexpr int kAxisNameY = kHandY + kRowH + 10;                            // 508
    constexpr int kAxisTargetY = kAxisNameY + kNameH + 2;                      // 528
    constexpr int kAxisCurveY = kAxisTargetY + kControlH + 6;                  // 558
    constexpr int kPadSliderNameY = kAxisCurveY + kControlH + 10;              // 592
    constexpr int kPadSliderY = kPadSliderNameY + kNameH + 2;                  // 612
    static_assert (kPadSliderY + kSliderH <= kBodyBottom, "the pad tab fits");

    // Tab "Farb-Marker": pipette and switch; the colour; tolerance and forget; a short help.
    constexpr int kMarkerRowY = kBodyY;                                        // 440
    constexpr int kSwatchY = kMarkerRowY + kRowH + 10;                         // 476
    constexpr int kSwatchSize = 36, kSwatchTextX = kMargin + kSwatchSize + 10; // 66
    constexpr int kSwatchTextW = CameraPanel::kWidth - kMargin - kSwatchTextX; // 354
    constexpr int kToleranceNameY = kSwatchY + kSwatchSize + 12;               // 524
    constexpr int kToleranceY = kToleranceNameY + kNameH + 2;                  // 544
    constexpr int kForgetY = kToleranceNameY + 16;                             // 540
    constexpr int kInfoH = 48;
    constexpr int kMarkerInfoY = kToleranceY + kSliderH + 14;                  // 578
    static_assert (kMarkerInfoY + kInfoH <= kBodyBottom, "the marker tab fits");

    // Tab "Gesten": the scroll flick (Chord Freeze), then the head gestures of 2.0.
    constexpr int kFlickHeadingY = kBodyY, kFlickHeadingH = 22;                // 440
    constexpr int kFlickHeadingW = 290;
    constexpr int kFlickSwitchX = CameraPanel::kWidth - kMargin - kSwitchW;    // 324
    constexpr int kFlickNameY = kFlickHeadingY + kFlickHeadingH + 4;           // 466
    constexpr int kFlickSliderY = kFlickNameY + kNameH + 2;                    // 486
    constexpr int kSep2Y = kFlickSliderY + kSliderH + 10;                      // 516
    constexpr int kGestureHeadingY = kSep2Y + 8;                               // 524
    constexpr int kGestureNameY = kGestureHeadingY + kHeadingH + 4;            // 548
    constexpr int kGestureBoxY = kGestureNameY + kNameH + 2;                   // 568
    constexpr int kGestureSliderNameY = kGestureBoxY + kControlH + 8;          // 600
    constexpr int kGestureSliderY = kGestureSliderNameY + kNameH + 2;          // 620
    static_assert (kGestureSliderY + kSliderH <= kBodyBottom, "the gestures tab fits");
    constexpr int kGestureSwitchW = 72;                                        // 2.2: Aus | An of nod and shake

    // Tab "Bogenhand": switch and live state; threshold and debounce; the dip and the counters; a short help.
    constexpr int kBowRowY = kBodyY;                                           // 440
    constexpr int kBowNameY = kBowRowY + kRowH + 10;                           // 476
    constexpr int kBowSliderY = kBowNameY + kNameH + 2;                        // 496
    constexpr int kBowDipNameY = kBowSliderY + kSliderH + 12;                  // 528
    constexpr int kBowDipY = kBowDipNameY + kNameH + 2;                        // 548
    constexpr int kBowInfoY = kBowDipY + kSliderH + 14;                        // 582
    static_assert (kBowInfoY + kInfoH <= kBodyBottom, "the bow tab fits");

    // The HUD in a top corner of the preview, smaller than in the main window.
    constexpr int kHudW = 99, kHudH = 118, kHudInset = 8;                         // a pad square of 83
    constexpr float kHudSwitchLeft = 0.55f, kHudSwitchRight = 0.45f;          // hysteresis for the side it sits on

    // The picture is dimmed a little so the drawing on it reads.
    constexpr float kVeil = 0.18f;
    constexpr float kMinConfidence = 0.3f;
    constexpr int   kMissingFrames = 8;                                        // about half a second without the hand

    // The emblem in place of the picture: dim while off, breathing while the camera starts.
    constexpr float kEmblemOff = 0.10f, kEmblemLow = 0.12f, kEmblemHigh = 0.34f;
    constexpr double kBreathSeconds = 2.4;

    constexpr juce::uint32 kEventShownMs = 1200, kNoticeShownMs = 2500, kPickShownMs = 4000;
    constexpr juce::uint32 kBowChangeShownMs = 250, kFlickEpisodeMs = 400;
    constexpr int kPulseIntervalMs = 33, kExpiryIntervalMs = 100;

    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    //==========================================================================
    const char* const kPowerTip =
        "Schaltet die Kamera-Steuerung ein und aus: gr\xc3\xbcn an, rot aus. Beim Einschalten wird die Haltung, in der "
        "die Geige gerade ist, zum Nullpunkt des Schnecken-Pads. Das Bild wird nur auf diesem Mac ausgewertet und "
        "nicht gespeichert.";

    const char* const kCameraTip =
        "Welche Kamera das Bild liefert. \xe2\x80\x9e" "Erste Kamera\xe2\x80\x9c nimmt die erste, die macOS meldet. "
        "Am besten so aufstellen, dass Kopf, Schultern und beide H\xc3\xa4nde im Bild sind.";

    const char* const kPreviewTip =
        "Das Kamerabild, seitenverkehrt wie in einem Spiegel. Silbern: der Nullpunkt (die Ruhehaltung der Geige) mit dem "
        "Totzonen-Oval; solange die Geigenhand darin bleibt, stehen die Werte still. Rot: die Geigenhand, sie steht "
        "f\xc3\xbcr die Schnecke. Verl\xc3\xa4sst sie das Oval, wandern die Werte, je weiter drau\xc3\x9f" "en, desto "
        "schneller, und das Fadenkreuz in der Ecke zeigt sie an. Das Bild bleibt auf diesem Mac. "
        "Gr\xc3\xbcn: die Bogenhand, wenn ihre Erkennung an ist.";

    const char* const kStatusTip =
        "Was die Kamera gerade tut, oder was nicht stimmt (gelb). Darunter erscheint kurz jede erkannte Geste "
        "mit ihrer Aktion, und was der Farb-Marker meldet.";

    const char* const kPadTip =
        "Schnecken-Pad: Die Geigenschnecke steuert zwei Werte wie ein XY-Pad, seitlich (X) und auf und ab (Y). "
        "Relativ wie ein Joystick: In der Ruhehaltung und im Oval darum bleiben die Werte stehen; erst au\xc3\x9f" "erhalb "
        "wandern sie, und sie bleiben, wo sie sind, sobald die Geige wieder ruht.";

    const char* const kRecalibrateTip =
        "Macht die jetzige Haltung der Geige zum Nullpunkt: Um ihn liegt das silberne Totzonen-Oval, darin bewegt "
        "sich nichts. In normaler Spielhaltung dr\xc3\xbc" "cken. Geschieht auch bei jedem Einschalten. (Taste N)";

    const char* const kCentreTip =
        "Setzt den Nullpunkt genau in die Mitte des Kamerabilds \xe2\x80\x93 stell dich so hin, dass die Schnecke im Oval "
        "liegt. \xe2\x80\x9aNullpunkt setzen\xe2\x80\x98 \xc3\xbc" "bernimmt dagegen die aktuelle Haltung der Schnecke.\n\n(Taste M)";

    const char* const kHandTip =
        "Welche Hand den Geigenhals h\xc3\xa4lt; sie steht im Bild f\xc3\xbcr die Schnecke. \xc3\x9c" "blich ist die "
        "linke, \xe2\x80\x9eRechts\xe2\x80\x9c f\xc3\xbcr links gespielte Geigen.";

    const char* const kSourceTip =
        "Was gerade f\xc3\xbcr die Schnecke steht: die Geigenhand, oder der Farb-Marker mit der Sicherheit, mit der er "
        "gefunden wird.";

    const char* const kTargetXTip =
        "Wohin die seitliche Bewegung der Schnecke geht: ein beliebiger MIDI-Controller (CC 0 bis 127) oder der "
        "Harmonie-Mix, der die Harmoniestimmen zwischen leise (0 %) und der eingestellten Lautst\xc3\xa4rke (100 %) "
        "blendet. Rechts au\xc3\x9f" "erhalb des Ovals w\xc3\xa4" "chst der Wert, links davon sinkt er. Die Prozentzahl "
        "dar\xc3\xbc" "ber zeigt, wo er gerade steht.";

    const char* const kTargetYTip =
        "Wohin das Heben und Senken der Schnecke geht: ein beliebiger MIDI-Controller (CC 0 bis 127) oder der "
        "Harmonie-Mix, der die Harmoniestimmen zwischen leise (0 %) und der eingestellten Lautst\xc3\xa4rke (100 %) "
        "blendet. Oberhalb des Ovals w\xc3\xa4" "chst der Wert, unterhalb sinkt er. Die Prozentzahl dar\xc3\xbc" "ber "
        "zeigt, wo er gerade steht.";

    const char* const kLinearTip =
        "Linear: Je weiter die Schnecke aus dem Oval kommt, desto schneller wandert der Wert, gleichm\xc3\xa4\xc3\x9fig "
        "\xc3\xbc" "ber den ganzen Weg.";

    const char* const kFineTip =
        "Fein (exponentiell): Knapp au\xc3\x9f" "erhalb des Ovals wandert der Wert sehr langsam, f\xc3\xbcr feine "
        "Fahrten; erst weit drau\xc3\x9f" "en wird er schnell.";

    const char* const kFastTip =
        "Schnell (logarithmisch): Schon knapp au\xc3\x9f" "erhalb des Ovals wandert der Wert z\xc3\xbcgig, f\xc3\xbcr "
        "kr\xc3\xa4" "ftige Sweeps.";

    const char* const kDeadZoneTip =
        "Legt den neutralen Ruhebereich (Bewegungstoleranz) um die Ausgangsposition der Schnecke/Bogenhand fest. "
        "Bewegungen innerhalb dieser Totzone werden ignoriert, damit normale Spielbewegungen oder leichtes Wippen "
        "keinen versehentlichen Trigger ausl\xc3\xb6sen. Maximalwert f\xc3\xbcr unruhige B\xc3\xbchnenbedingungen auf 25 % erweitert.";

    const char* const kTempoTip =
        "Wie lange ein Wert bei voller Auslenkung f\xc3\xbcr seinen ganzen Bereich braucht, von 0 bis 100 %. Kurze "
        "Zeiten f\xc3\xbcr schnelle Sweeps, lange f\xc3\xbcr langsame Fahrten. Voll ausgelenkt ist die Schnecke etwa ein "
        "F\xc3\xbcnftel des Bildes au\xc3\x9f" "erhalb des Ovals; n\xc3\xa4her daran wandert der Wert langsamer.";

    const char* const kGestureTip =
        "Kopf-Gesten: Nicken und Kopfsch\xc3\xbctteln schalten freih\xc3\xa4ndig Harmonie, Halten, Presets oder die "
        "Erkennung, w\xc3\xa4hrend beide H\xc3\xa4nde an der Geige sind.";

    const char* const kNodTip =
        "Was ein Nicken (Kopf kurz nach unten und wieder hoch) ausl\xc3\xb6st. Eine Kopfbewegung, die zur Musik "
        "geh\xc3\xb6rt, kann wie ein Nicken aussehen: Was auf der B\xc3\xbchne nicht versehentlich passieren darf, "
        "besser auf einen Fu\xc3\x9fschalter legen.";

    const char* const kShakeTip =
        "Was ein Kopfsch\xc3\xbctteln (kurz zur einen und zur anderen Seite) ausl\xc3\xb6st. Was auf der B\xc3\xbchne "
        "nicht versehentlich passieren darf, besser auf einen Fu\xc3\x9fschalter legen.";

    // 2.2
    const char* const kNodOnTip =
        "Nicken an oder aus. Aus: Ein Nicken l\xc3\xb6st nichts aus, die Zuordnung bleibt gespeichert. Auch per MIDI "
        "schaltbar (\xe2\x80\x9eKamera: Kopfnicken an/aus\xe2\x80\x9c), etwa f\xc3\xbcr Songs mit viel Kopfbewegung.";

    const char* const kShakeOnTip =
        "Kopfsch\xc3\xbctteln an oder aus. Aus: Ein Kopfsch\xc3\xbctteln l\xc3\xb6st nichts aus, die Zuordnung bleibt "
        "gespeichert. Auch per MIDI schaltbar (\xe2\x80\x9eKamera: Kopfsch\xc3\xbctteln an/aus\xe2\x80\x9c).";

    const char* const kSensitivityTip =
        "Wie deutlich eine Kopfbewegung sein muss. H\xc3\xb6her erkennt auch kleine Bewegungen, l\xc3\xb6st aber "
        "leichter versehentlich aus.";

    const char* const kCooldownTip =
        "Nach einer erkannten Geste wird f\xc3\xbcr diese Zeit keine weitere ausgel\xc3\xb6st. Verhindert "
        "Doppelausl\xc3\xb6sungen.";

    // 2.1
    const char* const kGesturesTabTip = "Schnecken-Geste (Chord Freeze) und Kopf-Gesten.";

    const char* const kFlickTip =
        "Steuert Chord Freeze per Kamera: Hebe die Geigenschnecke schnell nach oben, um den aktuellen Akkord "
        "einzufrieren; bewege sie schnell nach unten, um den Freeze wieder aufzuheben.";

    const char* const kFlickSpeedTip =
        "Wie schnell die Schnecke sich bewegen muss, damit es als Geste z\xc3\xa4hlt, in Schulterbreiten pro Sekunde: "
        "150 %/s hei\xc3\x9ft anderthalb Schulterbreiten in einer Sekunde. Am besten ein kurzer, klarer Ruck um etwa eine "
        "Handbreite. Langsamere Bewegungen steuern weiter das Pad.";

    const char* const kFlickCooldownTip =
        "Nach einer erkannten Schnecken-Geste wird f\xc3\xbcr diese Zeit keine weitere ausgel\xc3\xb6st. So schaltet das "
        "Zur\xc3\xbc" "ckbewegen der Schnecke den Freeze nicht gleich wieder aus.";

    const char* const kPipetteTip =
        "Klicke mit der Pipette auf einen farbigen Sticker an der Geigenschnecke (z. B. Neongr\xc3\xbcn oder Cyan), um die "
        "Gestenerkennung bei wechselndem B\xc3\xbchnenlicht zu stabilisieren.";

    const char* const kMarkerSwitchTip =
        "Schaltet den Farb-Marker ein und aus. An: Der Sticker steht f\xc3\xbcr die Schnecke, sobald die Kamera ihn sieht. "
        "Aus: wie bisher die Geigenhand.";

    const char* const kToleranceTip =
        "Wie genau die Farbe passen muss. Gr\xc3\xb6\xc3\x9f" "er findet den Sticker auch unter farbigem oder gedimmtem Licht, "
        "verwechselt ihn aber leichter mit \xc3\xa4hnlichen Farben im Bild.";

    const char* const kForgetTip =
        "L\xc3\xb6scht die mit der Pipette gew\xc3\xa4hlte Farbe. Danach steht wieder die Geigenhand f\xc3\xbcr die Schnecke.";

    const char* const kMarkerInfo =
        "Ein kleiner Sticker in kr\xc3\xa4" "ftiger Farbe (Neongr\xc3\xbcn, Cyan, Pink), 2 bis 3 cm gro\xc3\x9f, an der Schnecke. Ist er "
        "l\xc3\xa4nger als 0,4 s nicht zu sehen, steht wieder die Geigenhand f\xc3\xbcr die Schnecke.";

    const char* const kBowTip =
        "Erkennt den Richtungswechsel deiner Bogenhand (Ab-/Aufstrich) \xc3\xbc" "ber die Kamera: Wechselt die Tonh\xc3\xb6he, springt "
        "die Harmonie sauber mit; bleibt der Ton gleich, wird er beim Bogenwechsel rhythmisch neu angeschlagen "
        "(Re-Trigger).";

    const char* const kBowThresholdTip =
        "Wie weit die Bogenhand mindestens in eine Richtung gezogen haben muss, damit ein Richtungswechsel z\xc3\xa4hlt, "
        "in Prozent der Schulterbreite. Gr\xc3\xb6\xc3\x9f" "er \xc3\xbc" "bergeht kleine Zuckungen, k\xc3\xbcrzeste Striche werden dann nicht mehr "
        "erkannt.";

    const char* const kDebounceTip =
        "Nach einem erkannten Bogenwechsel z\xc3\xa4hlt f\xc3\xbcr diese Zeit kein weiterer. Verhindert doppelte Neuanschl\xc3\xa4ge, "
        "wenn die Kamera die Hand unruhig sieht.";

    const char* const kDipTip =
        "Wie stark der Ton bei einem angek\xc3\xbcndigten Bogenwechsel einbrechen muss, damit er neu angeschlagen wird. "
        "Ohne Kamera braucht es etwa 9 dB. Kleiner erkennt auch weiche Bogenwechsel, kann aber bei starkem Vibrato "
        "einen Ton zu viel anschlagen.";

    const char* const kBowCountTip =
        "Wie viele Bogenwechsel die Kamera seit dem Einschalten gesehen hat, und wie oft der Ton dabei neu "
        "angeschlagen wurde.";

    const char* const kBowInfo =
        "Den Zeitpunkt bestimmt der Ton. Die Kamera sieht einen Bogenwechsel etwa 0,1 s zu sp\xc3\xa4t, um ihn selbst "
        "auszul\xc3\xb6sen; sie k\xc3\xbcndigt ihn an, und dann gen\xc3\xbcgt ein leiser Einbruch im Ton f\xc3\xbcr den Neuanschlag. Gutes Licht "
        "und 30 Bilder pro Sekunde helfen.";

    const char* const kCloseTip =
        "Kamera-Steuerung ausblenden. Die Kamera l\xc3\xa4uft weiter; \xe2\x80\x9eKamera\xe2\x80\x9c oben blendet sie wieder ein.";

    // The tabs, in the order of CameraPanel::Tab.
    const char* const kTabNames[] = { "Schnecken-Pad", "Farb-Marker", "Gesten", "Bogenhand" };
    const char* const kTabTips[] = { kPadTip, kPipetteTip, kGesturesTabTip, kBowTip };

    // The actions, in the order of CameraSettings::Action.
    const char* const kActionNames[] = { "Keine Aktion", "Harmonie an/aus", "Solo halten", "Harmonie halten",
                                         "N\xc3\xa4" "chstes Preset", "Vorheriges Preset", "Erkennung an/aus" };
    static_assert (sizeof (kActionNames) / sizeof (kActionNames[0]) == CameraSettings::numActions, "one name per action");

    const char* const kCurveNames[] = { "Linear", "Fein", "Schnell" };
    const char* const kCurveTips[] = { kLinearTip, kFineTip, kFastTip };
    static_assert (cam::PadTracker::numResponses == 3, "one segment per response curve");

    //==========================================================================
    // The target lists: 1 "Kein Ziel", 2 "Harmonie-Mix", then CC 0 .. 127 as 3 .. 130.
    int idForTarget (int target) noexcept
    {
        if (target == CameraSettings::targetHarmonyMix)
            return 2;
        if (target >= 0 && target <= 127)
            return target + 3;
        return 1;
    }

    int targetForId (int id) noexcept
    {
        if (id == 2)
            return CameraSettings::targetHarmonyMix;
        if (id >= 3 && id <= 130)
            return id - 3;
        return CameraSettings::targetNone;
    }

    /** The usual meaning of the common controllers, as instruments and Logic name them. */
    const char* controllerName (int cc) noexcept
    {
        switch (cc)
        {
            case 1:  return "Modwheel";
            case 2:  return "Breath";
            case 7:  return "Volume";
            case 10: return "Pan";
            case 11: return "Expression";
            case 71: return "Resonanz";
            case 74: return "Filter/Brightness";
            case 91: return "Reverb";
            case 93: return "Chorus";
            default: return nullptr;
        }
    }

    /** Short, for the HUD: the same names the main window gives it. */
    juce::String hudName (int target)
    {
        if (target == CameraSettings::targetHarmonyMix)
            return "Harmonie-Mix";
        if (target >= 0 && target <= 127)
            return "CC " + juce::String (target);
        return "aus";
    }

    // True once `deadline` (millisecond counter, 0 = none) has passed, also across the counter's wrap.
    bool passed (juce::uint32 now, juce::uint32 deadline) noexcept
    {
        return (juce::int32) (now - deadline) >= 0;
    }

    juce::uint32 deadlineIn (juce::uint32 ms) noexcept
    {
        const auto d = juce::Time::getMillisecondCounter() + ms;
        return d == 0 ? 1 : d;   // 0 means "not shown"
    }

    juce::String oneDecimal (double v)
    {
        return juce::String (v, 1).replaceCharacter ('.', ',');
    }

    juce::String percent (float share)
    {
        return juce::String (juce::roundToInt (share * 100.0f)) + " %";
    }

    /** How long full deflection takes from 0 to 100 %: "0,25 s", "1,25 s", "2,5 s", "10 s". */
    juce::String sweepTime (double speed)
    {
        const double seconds = 1.0 / juce::jmax (0.1, speed);
        const int decimals = seconds < 2.0 ? 2 : (seconds < 9.95 ? 1 : 0);

        auto number = decimals == 0 ? juce::String (juce::roundToInt (seconds)) : juce::String (seconds, decimals);
        if (number.containsChar ('.'))
            number = number.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");

        return number.replaceCharacter ('.', ',') + U (" s f\xc3\xbcr 0\xe2\x80\x93" "100 %");
    }

    juce::Colour colourOf (const cam::MarkerColour& c)
    {
        return juce::Colour::fromHSV (c.hue / 360.0f, juce::jlimit (0.0f, 1.0f, c.sat), juce::jlimit (0.0f, 1.0f, c.val), 1.0f);
    }

    /** A plain name for the sticker's colour, from its hue. */
    juce::String colourName (const cam::MarkerColour& c)
    {
        const float h = c.hue;
        if (h < 15.0f || h >= 345.0f) return "Rot";
        if (h < 45.0f)  return "Orange";
        if (h < 70.0f)  return "Gelb";
        if (h < 165.0f) return c.sat >= 0.6f ? U ("Neongr\xc3\xbcn") : U ("Gr\xc3\xbcn");
        if (h < 200.0f) return "Cyan";
        if (h < 255.0f) return "Blau";
        if (h < 290.0f) return "Violett";
        return "Pink";
    }

    /** Both lines under the picture: one line, a little narrower if it must, never cut short. */
    void drawLine (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area)
    {
        g.drawFittedText (text, area, juce::Justification::centredLeft, 1, 0.8f);
    }
}

//==============================================================================
CameraPanel::CurveSwitch::CurveSwitch (int radioGroup)
{
    constexpr int n = cam::PadTracker::numResponses;
    for (int i = 0; i < n; ++i)
    {
        auto& b = buttons[i];
        b.setButtonText (kCurveNames[i]);
        b.setClickingTogglesState (true);
        b.setRadioGroupId (radioGroup);
        b.setWantsKeyboardFocus (false);
        b.setTooltip (U (kCurveTips[i]));
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < n - 1 ? juce::Button::ConnectedOnRight : 0));
        row.add (b);
    }
}

void CameraPanel::CurveSwitch::set (int response)
{
    const int r = juce::jlimit (0, (int) cam::PadTracker::numResponses - 1, response);
    for (int i = 0; i < cam::PadTracker::numResponses; ++i)
        buttons[i].setToggleState (i == r, juce::dontSendNotification);
}

int CameraPanel::CurveSwitch::get() const
{
    for (int i = 0; i < cam::PadTracker::numResponses; ++i)
        if (buttons[i].getToggleState())
            return i;
    return cam::PadTracker::linear;
}

//==============================================================================
CameraPanel::CameraPanel (const CameraSettings& s, const juce::StringArray& cameraNames)
    : current (s), cameras (cameraNames)
{
    current.tab = juce::jlimit (0, (int) numTabs - 1, current.tab);
    current.pad.useMarker = current.pad.useMarker && current.marker.valid;

    // An Aus | An switch: ON on emerald, OFF on crimson, reports through readControls().
    const auto setupSwitch = [this] (juce::TextButton& off, juce::TextButton& on, ButtonRow& row, int radioGroup,
                                     bool isOn, const char* tip)
    {
        for (auto* b : { &off, &on })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (radioGroup);
            b->setWantsKeyboardFocus (false);
            b->setTooltip (U (tip));
            row.add (*b);
            b->onClick = [this] { readControls(); notify(); };
        }
        off.setConnectedEdges (juce::Button::ConnectedOnRight);
        on.setConnectedEdges (juce::Button::ConnectedOnLeft);
        on.setToggleState (isOn, juce::dontSendNotification);
        off.setToggleState (! isOn, juce::dontSendNotification);
        setSwitchStyle (row, SwitchStyle::status);
    };

    // Switch Aus | An: the module's main switch, ON on emerald, OFF on crimson.
    setupSwitch (offButton, onButton, powerRow, 1, current.enabled, kPowerTip);
    addAndMakeVisible (powerRow);

    cameraBox.setWantsKeyboardFocus (false);
    cameraBox.setTooltip (U (kCameraTip));
    cameraBox.onChange = [this] { readControls(); notify(); };
    addAndMakeVisible (cameraBox);
    fillCameraList();

    closeButton.setButtonText (U ("\xc3\x97"));
    closeButton.setWantsKeyboardFocus (false);
    closeButton.setTooltip (U (kCloseTip));
    closeButton.onClick = [this] { if (onCloseDock) onCloseDock(); };
    addChildComponent (closeButton);

    // The tabs.
    for (int i = 0; i < numTabs; ++i)
    {
        auto& b = tabButtons[i];
        b.setButtonText (U (kTabNames[i]));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (5);
        b.setWantsKeyboardFocus (false);
        b.setTooltip (U (kTabTips[i]));
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < numTabs - 1 ? juce::Button::ConnectedOnRight : 0));
        b.setToggleState (i == current.tab, juce::dontSendNotification);
        b.onClick = [this, i]
        {
            if (! tabButtons[i].getToggleState() || current.tab == i)
                return;
            current.tab = i;
            showTab (i);
            notify();   // remembered for the next time the window opens
        };
        tabRow.add (b);
    }
    addAndMakeVisible (tabRow);

    // --- Schnecken-Pad: the two zero points (the one in force latched), the violin hand.
    recalibrateButton.setTooltip (U (kRecalibrateTip));
    recalibrateButton.onClick = [this]
    {
        const bool changed = current.pad.anchor != cam::PadTracker::posture;
        setAnchor (cam::PadTracker::posture, padView.hasHand);
        if (changed)
            notify();   // the new anchor; the pad takes a new zero point with it
        if (onRecalibrate)
            onRecalibrate();
    };
    centreButton.setTooltip (U (kCentreTip));
    centreButton.onClick = [this]
    {
        const bool changed = current.pad.anchor != cam::PadTracker::centre;
        setAnchor (cam::PadTracker::centre, padView.hasHand);
        if (changed)
            notify();
        if (onCentre)
            onCentre();
    };
    for (auto* b : { &recalibrateButton, &centreButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setEnabled (current.enabled);
        setSwitchStyle (*b, SwitchStyle::latch);
        place (*b, tabPad);
    }
    updateAnchorButtons();

    for (auto* b : { &leftHandButton, &rightHandButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (2);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (U (kHandTip));
        handRow.add (*b);
        b->onClick = [this] { readControls(); notify(); };
    }
    leftHandButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    rightHandButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    rightHandButton.setToggleState (current.pad.rightHand, juce::dontSendNotification);
    leftHandButton.setToggleState (! current.pad.rightHand, juce::dontSendNotification);
    place (handRow, tabPad);

    // Per axis: target and response curve.
    for (auto* box : { &targetX, &targetY })
    {
        fillTargetList (*box);
        box->setWantsKeyboardFocus (false);
        box->onChange = [this] { readControls(); notify(); };
        place (*box, tabPad);
    }
    targetX.setSelectedId (idForTarget (current.xTarget), juce::dontSendNotification);
    targetY.setSelectedId (idForTarget (current.yTarget), juce::dontSendNotification);
    targetX.setTooltip (U (kTargetXTip));
    targetY.setTooltip (U (kTargetYTip));

    for (auto* curve : { &curveX, &curveY })
    {
        for (auto& b : curve->buttons)
            b.onClick = [this] { readControls(); notify(); };
        place (curve->row, tabPad);
    }
    curveX.set (current.pad.responseX);
    curveY.set (current.pad.responseY);

    const auto setupSlider = [this] (juce::Slider& sl, int tab, double low, double high, double step, double defaultValue,
                                     double value, const char* tip)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setRange (low, high, step);
        sl.setDoubleClickReturnValue (true, defaultValue);
        sl.setWantsKeyboardFocus (false);
        sl.setTooltip (U (tip));
        sl.setValue (value, juce::dontSendNotification);
        sl.onValueChange = [this] { readControls(); notify(); repaint (bodyArea()); repaint (previewArea()); };
        place (sl, tab);
    };
    setupSlider (deadZoneSlider, tabPad, cam::PadTracker::kMinDeadZone * 100.0, cam::PadTracker::kMaxDeadZone * 100.0, 1.0, 6.0,
                 current.pad.deadZone * 100.0, kDeadZoneTip);
    setupSlider (tempoSlider, tabPad, 0.1, 4.0, 0.05, 0.8, current.pad.speed, kTempoTip);
    tempoSlider.setSkewFactorFromMidPoint (0.8);   // the useful range (about 0.3 to 2) gets most of the travel

    // --- Farb-Marker: pipette, switch (only with a colour), tolerance, forget.
    pipetteButton.setWantsKeyboardFocus (false);
    pipetteButton.setTooltip (U (kPipetteTip));
    pipetteButton.setEnabled (current.enabled);
    setSwitchStyle (pipetteButton, SwitchStyle::latch);
    pipetteButton.onClick = [this] { if (picking) endPipette(); else startPipette(); };
    place (pipetteButton, tabMarker);

    setupSwitch (markerOffButton, markerOnButton, markerRow, 6, current.pad.useMarker, kMarkerSwitchTip);
    place (markerRow, tabMarker);

    setupSlider (toleranceSlider, tabMarker, 50.0, 200.0, 5.0, 100.0, current.markerTolerance * 100.0, kToleranceTip);

    forgetButton.setWantsKeyboardFocus (false);
    forgetButton.setTooltip (U (kForgetTip));
    forgetButton.onClick = [this]
    {
        current.marker = cam::MarkerColour();
        current.pad.useMarker = false;
        updateMarkerControls();
        showNotice (U ("Farbe vergessen: die Geigenhand steht wieder f\xc3\xbcr die Schnecke."), false);
        notify();
    };
    place (forgetButton, tabMarker);
    updateMarkerControls();

    // --- Gesten: the scroll flick, then the head gestures.
    setupSwitch (flickOffButton, flickOnButton, flickRow, 7, current.pad.flick, kFlickTip);
    place (flickRow, tabGestures);
    setupSlider (flickSpeedSlider, tabGestures, 60.0, 400.0, 5.0, 150.0, current.pad.flickSpeed * 100.0, kFlickSpeedTip);
    flickSpeedSlider.setSkewFactorFromMidPoint (150.0);
    setupSlider (flickCooldownSlider, tabGestures, 0.3, 3.0, 0.1, 0.8, current.pad.flickCooldownMs / 1000.0, kFlickCooldownTip);

    fillActionList (nodBox);
    fillActionList (shakeBox);
    nodBox.setSelectedId (current.nodAction + 1, juce::dontSendNotification);
    shakeBox.setSelectedId (current.shakeAction + 1, juce::dontSendNotification);
    nodBox.setTooltip (U (kNodTip));
    shakeBox.setTooltip (U (kShakeTip));
    for (auto* b : { &nodBox, &shakeBox })
    {
        b->setWantsKeyboardFocus (false);
        b->onChange = [this] { readControls(); notify(); };
        place (*b, tabGestures);
    }
    // 2.2: nod and shake each on or off
    setupSwitch (nodOffButton, nodOnButton, nodRow, 9, current.nodOn, kNodOnTip);
    setupSwitch (shakeOffButton, shakeOnButton, shakeRow, 10, current.shakeOn, kShakeOnTip);
    place (nodRow, tabGestures);
    place (shakeRow, tabGestures);
    showGestureSwitches();
    setupSlider (sensitivitySlider, tabGestures, 0.0, 100.0, 1.0, 50.0, current.gestures.sensitivity * 100.0, kSensitivityTip);
    setupSlider (cooldownSlider, tabGestures, 0.3, 5.0, 0.1, 1.2, current.gestures.cooldownMs / 1000.0, kCooldownTip);

    // --- Bogenhand.
    setupSwitch (bowOffButton, bowOnButton, bowRow, 8, current.bowOn, kBowTip);
    place (bowRow, tabBow);
    setupSlider (bowThresholdSlider, tabBow, 10.0, 100.0, 5.0, 25.0, current.bow.threshold * 100.0, kBowThresholdTip);
    setupSlider (bowDebounceSlider, tabBow, 80.0, 600.0, 10.0, 180.0, current.bow.debounceMs, kDebounceTip);
    setupSlider (bowDipSlider, tabBow, 3.0, 8.0, 0.5, 4.5, current.bowDipDb, kDipTip);

    // The names and headings explain themselves like the control they belong to.
    const auto tip = [this] (juce::Rectangle<int> area, const char* text, int tab) { nameTips.push_back ({ area, U (text), tab }); };
    tip ({ kMargin, kStatusY, kContentW, 2 * kLineH }, kStatusTip, -1);
    tip ({ kCol1X, kHandY, kLabelW, kRowH }, kHandTip, tabPad);
    tip ({ kCol2X, kHandY, kColW, kRowH }, kSourceTip, tabPad);
    tip ({ kCol1X, kAxisNameY, kColW, kNameH }, kTargetXTip, tabPad);
    tip ({ kCol2X, kAxisNameY, kColW, kNameH }, kTargetYTip, tabPad);
    tip ({ kCol1X, kPadSliderNameY, kColW, kNameH }, kDeadZoneTip, tabPad);
    tip ({ kCol2X, kPadSliderNameY, kColW, kNameH }, kTempoTip, tabPad);
    tip ({ kCol2X, kMarkerRowY, kLabelW, kRowH }, kMarkerSwitchTip, tabMarker);
    tip ({ kMargin, kSwatchY, kContentW, kSwatchSize }, kPipetteTip, tabMarker);
    tip ({ kCol1X, kToleranceNameY, kColW, kNameH }, kToleranceTip, tabMarker);
    tip ({ kMargin, kFlickHeadingY, kFlickHeadingW, kFlickHeadingH }, kFlickTip, tabGestures);
    tip ({ kCol1X, kFlickNameY, kColW, kNameH }, kFlickSpeedTip, tabGestures);
    tip ({ kCol2X, kFlickNameY, kColW, kNameH }, kFlickCooldownTip, tabGestures);
    tip ({ kMargin, kGestureHeadingY, kContentW, kHeadingH }, kGestureTip, tabGestures);
    tip ({ kCol1X, kGestureNameY, kColW, kNameH }, kNodTip, tabGestures);
    tip ({ kCol2X, kGestureNameY, kColW, kNameH }, kShakeTip, tabGestures);
    tip ({ kCol1X, kGestureSliderNameY, kColW, kNameH }, kSensitivityTip, tabGestures);
    tip ({ kCol2X, kGestureSliderNameY, kColW, kNameH }, kCooldownTip, tabGestures);
    tip ({ kCol1X, kBowRowY, kLabelW, kRowH }, kBowTip, tabBow);
    tip ({ kCol2X, kBowRowY, kColW, kRowH }, kBowTip, tabBow);
    tip ({ kCol1X, kBowNameY, kColW, kNameH }, kBowThresholdTip, tabBow);
    tip ({ kCol2X, kBowNameY, kColW, kNameH }, kDebounceTip, tabBow);
    tip ({ kCol1X, kBowDipNameY, kColW, kNameH }, kDipTip, tabBow);
    tip ({ kCol2X, kBowDipNameY, kColW, 2 * kNameH }, kBowCountTip, tabBow);

    updateHudNames();
    addAndMakeVisible (hud);

    tooltips = std::make_unique<juce::TooltipWindow> (this, 700);

    setSize (kWidth, kHeight);
    showTab (current.tab);
    placeHud();
}

//==============================================================================
void CameraPanel::place (juce::Component& c, int tab)
{
    tabbed.emplace_back (&c, tab);
    addChildComponent (c);
}

void CameraPanel::showTab (int tab)
{
    const int t = juce::jlimit (0, (int) numTabs - 1, tab);
    for (int i = 0; i < numTabs; ++i)
        tabButtons[i].setToggleState (i == t, juce::dontSendNotification);
    for (const auto& [component, owner] : tabbed)
        component->setVisible (owner == t);

    if (picking && t != tabMarker)
        endPipette();
    repaint (bodyArea());
}

void CameraPanel::updateAnchorButtons()
{
    recalibrateButton.setToggleState (current.pad.anchor == cam::PadTracker::posture, juce::dontSendNotification);
    centreButton.setToggleState (current.pad.anchor == cam::PadTracker::centre, juce::dontSendNotification);
}

void CameraPanel::updateMarkerControls()
{
    const bool valid = current.marker.valid;
    current.pad.useMarker = current.pad.useMarker && valid;
    markerOnButton.setEnabled (valid);
    markerOnButton.setToggleState (current.pad.useMarker, juce::dontSendNotification);
    markerOffButton.setToggleState (! current.pad.useMarker, juce::dontSendNotification);
    markerRow.repaint();
    forgetButton.setEnabled (valid);
    repaint (bodyArea());
}

juce::Rectangle<int> CameraPanel::bodyArea() const
{
    return { 0, kBodyY - 2, kWidth, kHeight - (kBodyY - 2) };
}

//==============================================================================
void CameraPanel::fillActionList (juce::ComboBox& box)
{
    for (int i = 0; i < CameraSettings::numActions; ++i)
        box.addItem (U (kActionNames[i]), i + 1);
}

void CameraPanel::fillTargetList (juce::ComboBox& box)
{
    box.addItem ("Kein Ziel", idForTarget (CameraSettings::targetNone));
    box.addItem ("Harmonie-Mix", idForTarget (CameraSettings::targetHarmonyMix));
    box.addSeparator();

    for (int cc = 0; cc <= 127; ++cc)
    {
        auto text = "CC " + juce::String (cc);
        if (const char* name = controllerName (cc))
            text << " (" << name << ")";
        box.addItem (text, idForTarget (cc));
    }
}

// Item 1 is the first camera (empty name), then the names, then the stored name if it is not among them.
void CameraPanel::fillCameraList()
{
    lang::keepItems (cameraBox, 2, 1 + cameras.size());
    cameraBox.clear (juce::dontSendNotification);
    cameraBox.addItem (U ("Erste Kamera"), 1);

    for (int i = 0; i < cameras.size(); ++i)
        cameraBox.addItem (cameras[i], i + 2);

    int selected = 1;
    if (current.deviceName.isNotEmpty())
    {
        const int index = cameras.indexOf (current.deviceName);
        if (index >= 0)
            selected = index + 2;
        else
        {
            selected = cameras.size() + 2;
            cameraBox.addItem (current.deviceName + " (nicht angeschlossen)", selected);
        }
    }
    cameraBox.setSelectedId (selected, juce::dontSendNotification);
}

void CameraPanel::setCameras (const juce::StringArray& names)
{
    cameras = names;
    fillCameraList();
}

//==============================================================================
// Takes everything the controls show into `current`.
void CameraPanel::readControls()
{
    const bool wasOn = current.enabled;
    current.enabled = onButton.getToggleState();

    const int camera = cameraBox.getSelectedId();
    if (camera == 1)
        current.deviceName = juce::String();
    else if (camera >= 2 && camera - 2 < cameras.size())
        current.deviceName = cameras[camera - 2];
    // else: the stored camera that is not connected stays as it is

    current.pad.rightHand = rightHandButton.getToggleState();
    current.pad.deadZone = (float) (deadZoneSlider.getValue() / 100.0);
    current.pad.speed = (float) tempoSlider.getValue();
    current.pad.responseX = curveX.get();
    current.pad.responseY = curveY.get();
    current.xTarget = targetForId (targetX.getSelectedId());
    current.yTarget = targetForId (targetY.getSelectedId());

    current.nodAction = juce::jlimit (0, (int) CameraSettings::numActions - 1, nodBox.getSelectedId() - 1);
    current.shakeAction = juce::jlimit (0, (int) CameraSettings::numActions - 1, shakeBox.getSelectedId() - 1);
    current.gestures.sensitivity = (float) (sensitivitySlider.getValue() / 100.0);
    current.gestures.cooldownMs = (float) (juce::roundToInt (cooldownSlider.getValue() * 10.0) * 100);
    current.nodOn = nodOnButton.getToggleState();       // 2.2
    current.shakeOn = shakeOnButton.getToggleState();
    showGestureSwitches();

    // 2.1
    current.pad.useMarker = markerOnButton.getToggleState() && current.marker.valid;
    current.markerTolerance = (float) (toleranceSlider.getValue() / 100.0);
    current.pad.flick = flickOnButton.getToggleState();
    current.pad.flickSpeed = (float) (flickSpeedSlider.getValue() / 100.0);
    current.pad.flickCooldownMs = (float) (juce::roundToInt (flickCooldownSlider.getValue() * 10.0) * 100);
    current.bowOn = bowOnButton.getToggleState();
    current.bow.threshold = (float) (bowThresholdSlider.getValue() / 100.0);
    current.bow.debounceMs = (float) bowDebounceSlider.getValue();
    current.bow.violinRightHand = current.pad.rightHand;
    current.bowDipDb = (float) bowDipSlider.getValue();

    // Switched on or off: the old picture means nothing any more.
    if (current.enabled != wasOn)
    {
        for (auto* b : { &recalibrateButton, &centreButton, &pipetteButton })
            b->setEnabled (current.enabled);
        if (! current.enabled && picking)
            endPipette();
        dropPicture();
    }
    updateHudNames();
}

void CameraPanel::notify()
{
    if (onChange)
        onChange (current);
}

void CameraPanel::updateHudNames()
{
    hud.setAxisNames (hudName (current.xTarget), hudName (current.yTarget));
}

void CameraPanel::dropPicture()
{
    hud.setState (padView.x, padView.y, false);   // fades out where it stood

    picture = juce::Image();
    lastPose = cam::Pose();
    padView = PadView();
    framesWithoutHand = 0;
    heldSince = 0;

    updateTimer();
    repaintLiveParts();
}

//==============================================================================
void CameraPanel::setStatus (const juce::String& text, bool isProblem)
{
    if (text == statusText && isProblem == statusIsProblem)
        return;

    statusText = text;
    statusIsProblem = isProblem;
    repaint (kMargin, kStatusY, kContentW, kLineH);
}

void CameraPanel::showNotice (const juce::String& text, bool isProblem)
{
    noticeText = text;
    noticeIsProblem = isProblem;
    noticeUntil = deadlineIn (kNoticeShownMs);
    updateTimer();
    repaint (kMargin, kStatusY, kContentW, kLineH);
}

void CameraPanel::showEventLine (const juce::String& text, bool isProblem, juce::uint32 ms)
{
    eventText = text;
    eventIsProblem = isProblem;
    eventUntil = deadlineIn (ms);
    updateTimer();
    repaint (kMargin, kEventLineY, kContentW, kLineH);
}

void CameraPanel::setWaiting (bool waitingForPicture)
{
    if (waitingForPicture == waiting)
        return;

    waiting = waitingForPicture;
    if (waiting)
        dropPicture();   // a picture from before (another camera, an earlier run) is not what is coming

    updateTimer();
    repaint (previewArea());
}

//==============================================================================
// 2.1
void CameraPanel::setDocked (bool shouldBeDocked)
{
    docked = shouldBeDocked;

    // Docked, the main window's TooltipWindow shows the tips; two would show each twice.
    if (docked)
        tooltips.reset();
    else if (tooltips == nullptr)
        tooltips = std::make_unique<juce::TooltipWindow> (this, 700);

    closeButton.setVisible (docked);
    resized();
}

void CameraPanel::setGesturesOn (bool nodOn, bool shakeOn)
{
    current.nodOn = nodOn;
    current.shakeOn = shakeOn;
    nodOnButton.setToggleState (nodOn, juce::dontSendNotification);
    nodOffButton.setToggleState (! nodOn, juce::dontSendNotification);
    shakeOnButton.setToggleState (shakeOn, juce::dontSendNotification);
    shakeOffButton.setToggleState (! shakeOn, juce::dontSendNotification);
    showGestureSwitches();
}

void CameraPanel::setAssignments (const CameraSettings& from)
{
    current.applyAssignments (from.assignmentsToVar());   // the same keys as the preset, nothing else
    targetX.setSelectedId (idForTarget (current.xTarget), juce::dontSendNotification);
    targetY.setSelectedId (idForTarget (current.yTarget), juce::dontSendNotification);
    curveX.set (current.pad.responseX);
    curveY.set (current.pad.responseY);
    tempoSlider.setValue (current.pad.speed, juce::dontSendNotification);
    nodBox.setSelectedId (current.nodAction + 1, juce::dontSendNotification);
    shakeBox.setSelectedId (current.shakeAction + 1, juce::dontSendNotification);
    flickOnButton.setToggleState (current.pad.flick, juce::dontSendNotification);
    flickOffButton.setToggleState (! current.pad.flick, juce::dontSendNotification);
    setGesturesOn (current.nodOn, current.shakeOn);
    updateHudNames();
    repaint();
}

/** 2.2: a gesture that is off dims its action box (the action stays chosen). */
void CameraPanel::showGestureSwitches()
{
    nodBox.setAlpha (current.nodOn ? 1.0f : 0.5f);
    shakeBox.setAlpha (current.shakeOn ? 1.0f : 0.5f);
}

void CameraPanel::setDeadZone (float zone)
{
    current.pad.deadZone = juce::jlimit (cam::PadTracker::kMinDeadZone, cam::PadTracker::kMaxDeadZone, zone);
    deadZoneSlider.setValue (current.pad.deadZone * 100.0, juce::dontSendNotification);
    repaint();
}

void CameraPanel::setAnchor (int anchor, bool handSeen)
{
    current.pad.anchor = anchor == cam::PadTracker::centre ? cam::PadTracker::centre : cam::PadTracker::posture;
    updateAnchorButtons();

    if (current.pad.anchor == cam::PadTracker::centre)
    {
        showNotice (U ("Nullpunkt in der Bildmitte."), false);
        showEventLine (U ("Die Werte bewegen sich, sobald die Schnecke einmal im Oval war."), false, kNoticeShownMs);
    }
    else if (handSeen)
    {
        showNotice (U ("Neuer Nullpunkt: die jetzige Haltung der Geige."), false);
    }
    else
    {
        const bool marker = current.pad.useMarker && current.marker.valid;
        showNotice (marker ? U ("Die Schnecke ist nicht zu sehen. Der Nullpunkt folgt, sobald sie im Bild ist.")
                           : U ("Die Geigenhand ist nicht zu sehen. Der Nullpunkt folgt, sobald sie im Bild ist."), true);
    }
    repaint (previewArea());
}

bool CameraPanel::isPicking() const noexcept
{
    return picking;
}

void CameraPanel::cancelPipette()
{
    if (picking)
        endPipette();
}

void CameraPanel::startPipette()
{
    if (! current.enabled)
        return;

    picking = true;
    pipetteButton.setToggleState (true, juce::dontSendNotification);
    hud.setVisible (false);   // the whole picture takes the click

    // ESC ends it: the panel takes the keys while it waits (its controls never do), and passes on
    // every other key to the window or the main window around it.
    setWantsKeyboardFocus (true);
    if (isShowing())
        grabKeyboardFocus();
    repaint (previewArea());
}

void CameraPanel::endPipette()
{
    picking = false;
    pipetteButton.setToggleState (false, juce::dontSendNotification);
    hud.setVisible (true);
    setMouseCursor (juce::MouseCursor::NormalCursor);

    const bool hadFocus = hasKeyboardFocus (true);
    setWantsKeyboardFocus (false);
    if (hadFocus)
    {
        auto* parent = getParentComponent();
        if (parent != nullptr && parent->getWantsKeyboardFocus() && parent->isShowing())
            parent->grabKeyboardFocus();   // docked: the main window gets its keys back
        else
            giveAwayKeyboardFocus();
    }
    repaint (previewArea());
}

void CameraPanel::pickAt (juce::Point<float> position)
{
    const auto pic = pictureArea();
    if (! picture.isValid() || ! pic.contains (position))
        return;

    // A copy of the preview as plain RGB: once per click, and no assumption about the image's own layout.
    const int w = picture.getWidth(), h = picture.getHeight();
    std::vector<uint8_t> rgb ((size_t) w * (size_t) h * 3);
    {
        const juce::Image::BitmapData data (picture, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto c = data.getPixelColour (x, y);
                uint8_t* p = &rgb[((size_t) y * (size_t) w + (size_t) x) * 3];
                p[0] = c.getRed();
                p[1] = c.getGreen();
                p[2] = c.getBlue();
            }
    }

    const cam::PixelView view { rgb.data(), w, h, w * 3, 3, 0, 1, 2, false };   // the preview is mirrored already
    const float x = (position.x - pic.getX()) / pic.getWidth(), y = (position.y - pic.getY()) / pic.getHeight();
    const cam::Pick pick = cam::pickColour (view, x, y);

    switch (pick.problem)
    {
        case cam::Pick::Problem::none:
        case cam::Pick::Problem::common:
            current.marker = pick.colour;
            current.pad.useMarker = true;
            updateMarkerControls();
            endPipette();
            showNotice (U ("Farbe \xc3\xbc" "bernommen: der Marker steht jetzt f\xc3\xbcr die Schnecke."), false);
            if (pick.problem == cam::Pick::Problem::common)
                showEventLine (U ("Achtung: Diese Farbe kommt auch anderswo im Bild vor. Ein Sticker in einer anderen Farbe ist sicherer."),
                               true, kPickShownMs);
            notify();
            break;

        case cam::Pick::Problem::pale:
        case cam::Pick::Problem::dark:
            showNotice (pick.problem == cam::Pick::Problem::pale ? U ("Diese Farbe ist zu blass f\xc3\xbcr einen Marker.")
                                                                  : U ("Diese Farbe ist zu dunkel f\xc3\xbcr einen Marker."), true);
            showEventLine (U ("Neongr\xc3\xbcn, Cyan oder Pink eignen sich am besten."), false, kPickShownMs);
            break;

        case cam::Pick::Problem::nothing:
            showNotice (U ("An dieser Stelle ist kein farbiger Fleck."), true);
            showEventLine (U ("Genau auf den Sticker klicken."), false, kPickShownMs);
            break;
    }
}

void CameraPanel::showEvent (const juce::String& text, bool isProblem)
{
    showEventLine (text, isProblem, kEventShownMs);
}

void CameraPanel::setFreeze (bool on)
{
    if (on == freezeOn)
        return;
    freezeOn = on;
    repaint (previewArea());
}

void CameraPanel::setBowStats (int seen, unsigned used)
{
    if (seen == bowSeen && used == bowUsed)
        return;
    bowSeen = seen;
    bowUsed = used;
    if (current.tab == tabBow)
        repaint (kCol2X, kBowDipNameY, kColW, 2 * kNameH);
}

//==============================================================================
void CameraPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (picking && pictureArea().contains (e.position) ? juce::MouseCursor::CrosshairCursor
                                                                   : juce::MouseCursor::NormalCursor);
}

void CameraPanel::mouseExit (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void CameraPanel::mouseDown (const juce::MouseEvent& e)
{
    if (picking)
        pickAt (e.position);
}

bool CameraPanel::keyPressed (const juce::KeyPress& key)
{
    if (picking && key == juce::KeyPress::escapeKey)
    {
        cancelPipette();
        return true;
    }
    return false;   // everything else goes on to the window or the main window
}

void CameraPanel::visibilityChanged()
{
    if (! isVisible() && picking)
        endPipette();
}

//==============================================================================
void CameraPanel::setPowerState (bool on)
{
    onButton.setToggleState (on, juce::dontSendNotification);
    offButton.setToggleState (! on, juce::dontSendNotification);
    powerRow.repaint();

    if (on != current.enabled)
    {
        current.enabled = on;
        for (auto* b : { &recalibrateButton, &centreButton, &pipetteButton })
            b->setEnabled (on);
        if (! on && picking)
            endPipette();
        dropPicture();
    }
}

void CameraPanel::showFrame (const juce::Image& preview, const cam::Pose& pose, const cam::PadTracker& pad, cam::Gesture gesture)
{
    if (preview.isValid())
    {
        const bool first = ! picture.isValid();
        picture = preview;
        if (first)
            updateTimer();   // the emblem stops breathing
    }
    lastPose = pose;

    padView.known = true;
    padView.zeroTaken = pad.hasZero();
    padView.hasZero = pad.zeroPoint (padView.zeroX, padView.zeroY);
    padView.hasHand = pad.handPoint (padView.handX, padView.handY);
    padView.active = pad.active();
    padView.x = pad.x();
    padView.y = pad.y();
    padView.centred = current.pad.anchor == cam::PadTracker::centre;
    padView.waiting = pad.waitingForZone();
    padView.flickHeld = pad.flickHeld();
    padView.source = pad.source();
    framesWithoutHand = padView.hasHand ? 0 : juce::jmin (framesWithoutHand + 1, kMissingFrames);

    if (! padView.flickHeld)
        heldSince = 0;
    else if (heldSince == 0)
        heldSince = deadlineIn (0);

    if (pose.bow.changed)
    {
        bowChangedUntil = deadlineIn (kBowChangeShownMs);
        updateTimer();
    }

    placeHud();
    hud.setState (padView.x, padView.y, padView.active && picture.isValid());

    if (gesture != cam::Gesture::None)
    {
        const bool nod = gesture == cam::Gesture::Nod;
        const int action = nod ? current.nodAction : current.shakeAction;
        const bool on = nod ? current.nodOn : current.shakeOn;   // 2.2
        showEventLine ((nod ? juce::String ("Nicken erkannt") : U ("Kopfsch\xc3\xbctteln erkannt")) + ": "
                           + (! on ? juce::String ("ausgeschaltet")
                                   : action > CameraSettings::actionNone && action < CameraSettings::numActions
                                         ? U (kActionNames[action]) : juce::String ("keine Aktion zugewiesen")),
                       false, kEventShownMs);
    }

    repaintLiveParts();
}

void CameraPanel::repaintLiveParts()
{
    repaint (previewArea());
    switch (current.tab)
    {
        case tabPad:
            repaint (kCol2X, kHandY, kColW, kRowH);
            repaint (kMargin, kAxisNameY, kContentW, kNameH);
            break;
        case tabMarker:
            repaint (kSwatchTextX, kSwatchY, kSwatchTextW, kSwatchSize);
            break;
        case tabBow:
            repaint (kCol2X, kBowRowY, kColW, kRowH);
            break;
        default:
            break;
    }
}

// The HUD goes into the top corner away from the zero point, so it never covers the violin. It sits on the
// picture itself: a 16:9 camera is letterboxed in the 4:3 preview, and the HUD should not straddle the band.
void CameraPanel::placeHud()
{
    if (padView.hasZero)
    {
        if (padView.zeroX > kHudSwitchLeft)
            hudOnLeft = true;
        else if (padView.zeroX < kHudSwitchRight)
            hudOnLeft = false;
    }

    const auto area = pictureArea().getSmallestIntegerContainer().getIntersection (previewArea());
    const int x = hudOnLeft ? area.getX() + kHudInset : area.getRight() - kHudInset - kHudW;
    const int h = juce::jlimit (0, kHudH, area.getHeight() - 2 * kHudInset);   // a very flat picture: the HUD shrinks
    const juce::Rectangle<int> bounds (x, area.getY() + kHudInset, kHudW, h);
    if (hud.getBounds() != bounds)
        hud.setBounds (bounds);
}

//==============================================================================
void CameraPanel::updateTimer()
{
    // Fast while the emblem breathes, slow while only a line has to disappear in time.
    const bool pulsing = waiting && ! picture.isValid();
    const bool expiring = eventUntil != 0 || noticeUntil != 0 || bowChangedUntil != 0;
    const int interval = pulsing ? kPulseIntervalMs : (expiring ? kExpiryIntervalMs : 0);

    if (interval == 0)
        stopTimer();
    else if (getTimerInterval() != interval)
        startTimer (interval);
}

void CameraPanel::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();

    if (eventUntil != 0 && passed (now, eventUntil))
    {
        eventUntil = 0;
        eventText = juce::String();
        repaint (kMargin, kEventLineY, kContentW, kLineH);
    }
    if (noticeUntil != 0 && passed (now, noticeUntil))
    {
        noticeUntil = 0;
        noticeText = juce::String();
        repaint (kMargin, kStatusY, kContentW, kLineH);
    }
    if (bowChangedUntil != 0 && passed (now, bowChangedUntil))
    {
        bowChangedUntil = 0;
        repaint (previewArea());
    }
    if (waiting && ! picture.isValid())
        repaint (previewArea());

    updateTimer();
}

//==============================================================================
juce::String CameraPanel::getTooltip()
{
    const auto p = getMouseXYRelative();
    if (previewArea().contains (p))
        return U (picking ? kPipetteTip : kPreviewTip);

    for (const auto& t : nameTips)
        if ((t.tab < 0 || t.tab == current.tab) && t.area.contains (p))
            return t.text;

    return {};
}

void CameraPanel::resized()
{
    powerRow.setBounds (kMargin, kHeaderY, kSwitchW, kHeaderH);
    cameraBox.setBounds (kCameraX, kHeaderY, docked ? kCameraDockedW : kCameraW, kHeaderH);
    closeButton.setBounds (kCloseX, kHeaderY, kCloseW, kHeaderH);
    tabRow.setBounds (kMargin, kTabY, kContentW, kTabH);

    // Schnecken-Pad
    recalibrateButton.setBounds (kCol1X, kAnchorY, kColW, kRowH);
    centreButton.setBounds (kCol2X, kAnchorY, kColW, kRowH);
    handRow.setBounds (kCol1X + kLabelW, kHandY, kSmallSwitchW, kRowH);
    targetX.setBounds (kCol1X, kAxisTargetY, kColW, kControlH);
    targetY.setBounds (kCol2X, kAxisTargetY, kColW, kControlH);
    curveX.row.setBounds (kCol1X, kAxisCurveY, kColW, kControlH);
    curveY.row.setBounds (kCol2X, kAxisCurveY, kColW, kControlH);
    deadZoneSlider.setBounds (kCol1X, kPadSliderY, kColW, kSliderH);
    tempoSlider.setBounds (kCol2X, kPadSliderY, kColW, kSliderH);

    // Farb-Marker
    pipetteButton.setBounds (kCol1X, kMarkerRowY, kColW, kRowH);
    markerRow.setBounds (kCol2X + kLabelW, kMarkerRowY, kSmallSwitchW, kRowH);
    toleranceSlider.setBounds (kCol1X, kToleranceY, kColW, kSliderH);
    forgetButton.setBounds (kCol2X, kForgetY, kColW, kControlH);

    // Gesten
    flickRow.setBounds (kFlickSwitchX, kFlickHeadingY, kSwitchW, kFlickHeadingH);
    flickSpeedSlider.setBounds (kCol1X, kFlickSliderY, kColW, kSliderH);
    flickCooldownSlider.setBounds (kCol2X, kFlickSliderY, kColW, kSliderH);
    nodBox.setBounds (kCol1X, kGestureBoxY, kColW, kControlH);
    shakeBox.setBounds (kCol2X, kGestureBoxY, kColW, kControlH);
    // 2.2: the switches on the name lines, at the right of their column
    nodRow.setBounds (kCol1X + kColW - kGestureSwitchW, kGestureNameY - 2, kGestureSwitchW, kNameH + 2);
    shakeRow.setBounds (kCol2X + kColW - kGestureSwitchW, kGestureNameY - 2, kGestureSwitchW, kNameH + 2);
    sensitivitySlider.setBounds (kCol1X, kGestureSliderY, kColW, kSliderH);
    cooldownSlider.setBounds (kCol2X, kGestureSliderY, kColW, kSliderH);

    // Bogenhand
    bowRow.setBounds (kCol1X + kLabelW, kBowRowY, kSmallSwitchW, kRowH);
    bowThresholdSlider.setBounds (kCol1X, kBowSliderY, kColW, kSliderH);
    bowDebounceSlider.setBounds (kCol2X, kBowSliderY, kColW, kSliderH);
    bowDipSlider.setBounds (kCol1X, kBowDipY, kColW, kSliderH);

    placeHud();
}

//==============================================================================
juce::Rectangle<int> CameraPanel::previewArea() const
{
    return { kMargin, kPreviewY, kContentW, kPreviewH };
}

juce::Rectangle<float> CameraPanel::pictureArea() const
{
    const auto area = previewArea().toFloat();
    if (! picture.isValid())
        return area;

    return juce::RectanglePlacement (juce::RectanglePlacement::centred).appliedTo (picture.getBounds().toFloat(), area);
}

void CameraPanel::paintPlaceholder (juce::Graphics& g, juce::Rectangle<float> area)
{
    using namespace brand;

    // The emblem a little above the middle, the caption under it.
    const float side = area.getHeight() * 0.44f;
    const auto rest = juce::Rectangle<float> (side, side).withCentre (area.getCentre().translated (0.0f, -12.0f));

    auto emblemArea = rest;
    float opacity = kEmblemOff;
    if (waiting)
    {
        // A slow breath: brighter and a touch larger, then back.
        const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const float phase = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * t / kBreathSeconds));
        opacity = kEmblemLow + (kEmblemHigh - kEmblemLow) * phase;
        emblemArea = rest.withSizeKeepingCentre (side * (0.95f + 0.05f * phase), side * (0.95f + 0.05f * phase));
    }
    drawEmblem (g, emblemArea, opacity);

    const auto caption = waiting ? U ("Warte auf das Bild \xe2\x80\xa6")
                                 : (current.enabled ? juce::String ("Kein Bild") : juce::String ("Kamera aus"));
    g.setFont (font (12.5f));
    g.setColour (waiting ? colour::secondary : colour::tertiary);
    g.drawText (caption, juce::Rectangle<float> (area.getX(), rest.getBottom() + 12.0f, area.getWidth(), 18.0f),
                juce::Justification::centred, false);
}

void CameraPanel::paintBody (juce::Graphics& g, juce::Rectangle<float> pictureBounds) const
{
    using namespace brand;

    if (! lastPose.valid)
        return;

    const auto at = [&pictureBounds] (const cam::Point& p)
    {
        return juce::Point<float> (pictureBounds.getX() + p.x * pictureBounds.getWidth(),
                                   pictureBounds.getY() + p.y * pictureBounds.getHeight());
    };
    const auto seen = [] (const cam::Point& p) { return p.confidence >= kMinConfidence; };

    // Quiet, in cool white: the body is the background for the pad, not the message.
    g.setColour (colour::text.withAlpha (0.38f));
    const auto line = [&] (const cam::Point& a, const cam::Point& b)
    {
        if (seen (a) && seen (b))
            g.drawLine (juce::Line<float> (at (a), at (b)), 1.25f);
    };
    line (lastPose.leftShoulder, lastPose.rightShoulder);
    line (lastPose.leftShoulder, lastPose.leftElbow);
    line (lastPose.leftElbow, lastPose.leftWrist);
    line (lastPose.rightShoulder, lastPose.rightElbow);
    line (lastPose.rightElbow, lastPose.rightWrist);

    g.setColour (colour::text.withAlpha (0.6f));
    const auto dot = [&] (const cam::Point& p, float size)
    {
        if (seen (p))
            g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (at (p)));
    };
    for (const auto* p : { &lastPose.nose, &lastPose.leftEye, &lastPose.rightEye, &lastPose.leftEar, &lastPose.rightEar })
        dot (*p, 3.5f);
    for (const auto* p : { &lastPose.leftShoulder, &lastPose.rightShoulder, &lastPose.leftElbow, &lastPose.rightElbow,
                           &lastPose.leftWrist, &lastPose.rightWrist })
        dot (*p, 5.0f);
}

// The bow hand: an emerald ring with an arrow along the stroke; filled while a change of bow is
// announced, thicker for a moment when one was seen.
void CameraPanel::paintBow (juce::Graphics& g, juce::Rectangle<float> pictureBounds) const
{
    using namespace brand;

    const auto& bow = lastPose.bow;
    if (! current.bowOn || ! bow.tracked)
        return;

    constexpr float kRing = 8.0f, kArrow = 20.0f;
    const juce::Point<float> hand (pictureBounds.getX() + bow.x * pictureBounds.getWidth(),
                                   pictureBounds.getY() + bow.y * pictureBounds.getHeight());
    const auto ring = juce::Rectangle<float> (2.0f * kRing, 2.0f * kRing).withCentre (hand);

    if (bow.armed)
    {
        g.setColour (colour::emerald.withAlpha (0.35f));
        g.fillEllipse (ring);
    }
    g.setColour (colour::emerald);
    g.drawEllipse (ring, bowChangedUntil != 0 ? 3.0f : 1.5f);

    // The axis is in picture units: on the preview its x and y scale with the picture's width and height.
    const float dx = bow.axisX * (float) bow.direction * pictureBounds.getWidth();
    const float dy = bow.axisY * (float) bow.direction * pictureBounds.getHeight();
    const float length = std::hypot (dx, dy);
    if (bow.direction != 0 && length > 1.0e-3f)
    {
        const juce::Point<float> unit (dx / length, dy / length);
        const auto start = hand + unit * kRing, end = hand + unit * (kRing + kArrow);
        juce::Path arrow;
        arrow.addArrow (juce::Line<float> (start, end), 1.5f, 7.0f, 6.0f);
        g.fillPath (arrow);
    }
}

void CameraPanel::paintPad (juce::Graphics& g, juce::Rectangle<float> pictureBounds) const
{
    using namespace brand;

    const auto at = [&pictureBounds] (float x, float y)
    {
        return juce::Point<float> (pictureBounds.getX() + x * pictureBounds.getWidth(),
                                   pictureBounds.getY() + y * pictureBounds.getHeight());
    };

    const auto zero = at (padView.zeroX, padView.zeroY);
    if (padView.hasZero)
    {
        // The dead zone is a circle of `deadZone` of the picture in its own coordinates, so an oval on the
        // 4:3 picture. Brighter while the hand rests in it: that is when the values are held. In the middle
        // of the picture ("Totzone mittig setzen") it is dashed until the scroll has been in it once.
        const float zone = juce::jlimit (cam::PadTracker::kMinDeadZone, cam::PadTracker::kMaxDeadZone, current.pad.deadZone);
        const auto oval = juce::Rectangle<float> (2.0f * zone * pictureBounds.getWidth(), 2.0f * zone * pictureBounds.getHeight())
                              .withCentre (zero);
        const bool resting = padView.hasHand && ! padView.active && ! padView.waiting;

        g.setColour (colour::silver.withAlpha (resting ? 0.10f : 0.05f));
        g.fillEllipse (oval);
        g.setColour (colour::silver.withAlpha (resting ? 0.95f : 0.65f));
        if (padView.centred && padView.waiting)
        {
            juce::Path outline, dashed;
            outline.addEllipse (oval);
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
            g.fillPath (dashed);
        }
        else
        {
            g.drawEllipse (oval, 1.5f);
        }

        // The zero point itself: a small cross.
        g.setColour (colour::silver);
        g.fillRect (juce::Rectangle<float> (9.0f, 1.0f).withCentre (zero));
        g.fillRect (juce::Rectangle<float> (1.0f, 9.0f).withCentre (zero));
    }

    if (! padView.hasHand)
        return;

    constexpr float kRing = 9.0f;   // radius of the hand's ring
    const auto hand = at (padView.handX, padView.handY);

    // While the values move: a thin line from the zero point to the edge of the hand's ring.
    if (padView.active && padView.hasZero)
    {
        const float distance = zero.getDistanceFrom (hand);
        if (distance > kRing)
        {
            const auto end = hand + (zero - hand) * (kRing / distance);
            g.setColour (colour::crimson.withAlpha (0.75f));
            g.drawLine (juce::Line<float> (zero, end), 1.25f);
        }
    }

    g.setColour (colour::crimson.withAlpha (padView.active ? 1.0f : 0.85f));
    g.drawEllipse (juce::Rectangle<float> (2.0f * kRing, 2.0f * kRing).withCentre (hand), 2.0f);
    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (hand));

    // The marker stands for the scroll: a dot in its own colour in the middle of the ring.
    if (padView.source == cam::PadTracker::Source::marker && current.marker.valid)
    {
        g.setColour (colourOf (current.marker));
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (hand));
    }
}

// "CHORD FREEZE" at the top of the picture while the harmony is frozen, as in the main window.
void CameraPanel::paintFreezeBadge (juce::Graphics& g, juce::Rectangle<float> pictureBounds) const
{
    using namespace brand;

    if (! freezeOn)
        return;

    const auto pill = juce::Rectangle<float> (132.0f, 22.0f).withCentre ({ pictureBounds.getCentreX(), pictureBounds.getY() + 8.0f + 11.0f });
    g.setColour (colour::display.withAlpha (0.85f));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (colour::emerald);
    g.drawRoundedRectangle (pill.reduced (0.75f), pill.getHeight() * 0.5f, 1.5f);
    g.setFont (font (11.5f, true));
    g.drawText (lang::tr ("CHORD FREEZE"), pill, juce::Justification::centred, false);
}

void CameraPanel::paintCaption (juce::Graphics& g, juce::Rectangle<float> pictureBounds) const
{
    using namespace brand;

    // One message at a time, the most urgent first. The hand's only once it has been missing for a
    // moment, so a single lost frame does not flash a message.
    juce::String text;
    juce::Colour tint = colour::problem;
    const bool markerLost = current.pad.useMarker && current.marker.valid && padView.known
                         && padView.source != cam::PadTracker::Source::marker;

    if (picking)
    {
        text = U ("Auf den Sticker an der Schnecke klicken");
        tint = colour::text;
    }
    else if (padView.waiting)
        text = U ("Schnecke ins Oval in der Bildmitte bringen");
    else if (heldSince != 0 && passed (juce::Time::getMillisecondCounter(), heldSince + kFlickEpisodeMs))
        text = U ("Pad wartet: Schnecke zur\xc3\xbc" "ck in die Ruhehaltung");
    else if (markerLost)
        text = U ("Marker nicht zu sehen \xe2\x80\x93 die Geigenhand steht f\xc3\xbcr die Schnecke");
    else if (framesWithoutHand >= kMissingFrames)
        text = padView.zeroTaken ? U ("Die Geigenhand ist nicht zu sehen")
                                 : U ("Nullpunkt folgt, sobald die Geigenhand zu sehen ist");

    if (text.isEmpty())
        return;

    const auto f = font (11.5f);
    const float w = juce::GlyphArrangement::getStringWidth (f, text) + 20.0f, h = 20.0f;
    const auto pill = juce::Rectangle<float> (juce::jmin (w, pictureBounds.getWidth() - 16.0f), h)
                          .withCentre ({ pictureBounds.getCentreX(), pictureBounds.getBottom() - 10.0f - h * 0.5f });

    g.setColour (colour::display.withAlpha (0.82f));
    g.fillRoundedRectangle (pill, kControlRadius);
    g.setFont (f);
    g.setColour (tint);
    g.drawText (text, pill, juce::Justification::centred, true);
}

void CameraPanel::paintPreview (juce::Graphics& g)
{
    using namespace brand;

    const auto area = previewArea().toFloat();
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path frame;
        frame.addRoundedRectangle (area, kControlRadius);
        g.reduceClipRegion (frame);

        g.setColour (colour::display);
        g.fillRect (area);

        if (picture.isValid())
        {
            const auto pic = pictureArea();
            g.drawImage (picture, pic);
            g.setColour (juce::Colours::black.withAlpha (kVeil));
            g.fillRect (pic);

            paintBody (g, pic);
            paintBow (g, pic);
            paintPad (g, pic);
            paintFreezeBadge (g, pic);
            paintCaption (g, pic);
        }
        else
        {
            paintPlaceholder (g, area);
        }
    }

    g.setColour (colour::separator);
    g.drawRoundedRectangle (area.reduced (0.5f), kControlRadius, 1.0f);
}

//==============================================================================
namespace
{
    // Name lines: the name in grey on the left, the value in silver on the right.
    void nameLine (juce::Graphics& g, const juce::String& name, const juce::String& value, juce::Rectangle<int> r)
    {
        g.setFont (brand::font (12.5f));
        g.setColour (brand::colour::secondary);
        g.drawText (name, r, juce::Justification::centredLeft, false);
        if (value.isNotEmpty())
        {
            g.setColour (brand::colour::silver);
            g.drawText (value, r, juce::Justification::centredRight, false);
        }
    }

    juce::Rectangle<int> column (int x, int y)
    {
        return { x, y, kColW, kNameH };
    }

    void infoText (juce::Graphics& g, const char* text, int y)
    {
        g.setFont (brand::font (11.5f));
        g.setColour (brand::colour::secondary);
        g.drawFittedText (U (text), { kMargin, y, kContentW, kInfoH }, juce::Justification::topLeft, 3, 0.9f);
    }

    void liveText (juce::Graphics& g, const juce::String& text, juce::Colour colour, juce::Rectangle<int> r)
    {
        g.setFont (brand::font (12.5f));
        g.setColour (colour);
        g.drawFittedText (text, r, juce::Justification::centredLeft, 1, 0.85f);
    }
}

void CameraPanel::paintPadTab (juce::Graphics& g)
{
    using namespace brand;

    nameLine (g, "Geigenhand", {}, { kCol1X, kHandY, kLabelW, kRowH });

    // What stands for the scroll now.
    if (padView.known && current.enabled)
    {
        if (padView.source == cam::PadTracker::Source::marker)
            liveText (g, U ("Schnecke: Farb-Marker ") + percent (lastPose.marker.confidence), colour::secondary, { kCol2X, kHandY, kColW, kRowH });
        else if (padView.source == cam::PadTracker::Source::body)
            liveText (g, "Schnecke: Geigenhand", colour::secondary, { kCol2X, kHandY, kColW, kRowH });
        else
            liveText (g, "Schnecke: nicht zu sehen", colour::problem, { kCol2X, kHandY, kColW, kRowH });
    }

    const auto live = [this] (float v) { return padView.known ? percent (v) : U ("\xe2\x80\x93"); };
    nameLine (g, U ("X \xc2\xb7 seitlich"), live (padView.x), column (kCol1X, kAxisNameY));
    nameLine (g, U ("Y \xc2\xb7 auf und ab"), live (padView.y), column (kCol2X, kAxisNameY));
    nameLine (g, "Totzone", juce::String (juce::roundToInt (deadZoneSlider.getValue())) + " %", column (kCol1X, kPadSliderNameY));
    nameLine (g, "Tempo", sweepTime (tempoSlider.getValue()), column (kCol2X, kPadSliderNameY));
}

void CameraPanel::paintMarkerTab (juce::Graphics& g)
{
    using namespace brand;

    nameLine (g, "Marker", {}, { kCol2X, kMarkerRowY, kLabelW, kRowH });

    // The colour as the pipette took it, or a hatched grey square.
    const auto swatch = juce::Rectangle<float> ((float) kMargin, (float) kSwatchY, (float) kSwatchSize, (float) kSwatchSize);
    const auto& c = current.marker;
    if (c.valid)
    {
        g.setColour (colourOf (c));
        g.fillRoundedRectangle (swatch, kControlRadius);
    }
    else
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (swatch, kControlRadius);
        g.reduceClipRegion (clip);
        g.setColour (colour::control);
        g.fillRect (swatch);
        g.setColour (colour::hairline);
        for (float d = -swatch.getHeight(); d < swatch.getWidth(); d += 6.0f)
            g.drawLine (swatch.getX() + d, swatch.getBottom(), swatch.getX() + d + swatch.getHeight(), swatch.getY(), 1.0f);
    }
    g.setColour (colour::separator);
    g.drawRoundedRectangle (swatch.reduced (0.5f), kControlRadius, 1.0f);

    const juce::Rectangle<int> line1 (kSwatchTextX, kSwatchY, kSwatchTextW, kNameH), line2 = line1.translated (0, kNameH);
    if (c.valid)
        liveText (g, colourName (c) + U (" \xc2\xb7 H ") + juce::String (juce::roundToInt (c.hue)) + U ("\xc2\xb0 \xc2\xb7 S ") + percent (c.sat)
                         + U (" \xc2\xb7 V ") + percent (c.val), colour::text, line1);
    else
        liveText (g, "Noch keine Farbe", colour::secondary, line1);

    if (! current.pad.useMarker)
        liveText (g, U ("Aus \xe2\x80\x93 die Geigenhand steht f\xc3\xbcr die Schnecke"), colour::secondary, line2);
    else if (padView.known && lastPose.marker.confidence >= cam::PadTracker::kMarkerConfidence)
        liveText (g, "Im Bild gefunden (" + percent (lastPose.marker.confidence) + ")", colour::emerald, line2);
    else if (padView.known)
        liveText (g, U ("Nicht im Bild \xe2\x80\x93 die Geigenhand steht f\xc3\xbcr die Schnecke"), colour::problem, line2);
    else
        liveText (g, U ("An \xe2\x80\x93 sobald die Kamera l\xc3\xa4uft, wird der Sticker gesucht"), colour::secondary, line2);

    nameLine (g, "Farbtoleranz", juce::String (juce::roundToInt (toleranceSlider.getValue())) + " %", column (kCol1X, kToleranceNameY));
    infoText (g, kMarkerInfo, kMarkerInfoY);
}

void CameraPanel::paintGestureTab (juce::Graphics& g)
{
    using namespace brand;

    g.setColour (colour::text);
    g.setFont (font (13.0f, true));
    g.drawText (U ("Schnecken-Geste \xc2\xb7 Chord Freeze"), juce::Rectangle<int> (kMargin, kFlickHeadingY, kFlickHeadingW, kFlickHeadingH),
                juce::Justification::centredLeft, false);
    nameLine (g, "Schwelle", juce::String (juce::roundToInt (flickSpeedSlider.getValue())) + " %/s", column (kCol1X, kFlickNameY));
    nameLine (g, "Sperrzeit", oneDecimal (flickCooldownSlider.getValue()) + " s", column (kCol2X, kFlickNameY));

    g.setColour (colour::hairline);
    g.fillRect (kMargin, kSep2Y, kContentW, 1);

    g.setColour (colour::text);
    g.setFont (font (13.0f, true));
    g.drawText (lang::tr ("Kopf-Gesten"), juce::Rectangle<int> (kMargin, kGestureHeadingY, kContentW, kHeadingH), juce::Justification::centredLeft, false);
    nameLine (g, "Nicken", {}, column (kCol1X, kGestureNameY));
    nameLine (g, U ("Kopfsch\xc3\xbctteln"), {}, column (kCol2X, kGestureNameY));
    nameLine (g, "Empfindlichkeit", juce::String (juce::roundToInt (sensitivitySlider.getValue())) + " %",
              column (kCol1X, kGestureSliderNameY));
    nameLine (g, "Sperrzeit", oneDecimal (cooldownSlider.getValue()) + " s", column (kCol2X, kGestureSliderNameY));
}

void CameraPanel::paintBowTab (juce::Graphics& g)
{
    using namespace brand;

    nameLine (g, "Bogenhand", {}, { kCol1X, kBowRowY, kLabelW, kRowH });

    // What the camera sees of the bow hand now.
    const juce::Rectangle<int> live (kCol2X, kBowRowY, kColW, kRowH);
    const auto& bow = lastPose.bow;
    const auto& bowWrist = current.pad.rightHand ? lastPose.leftWrist : lastPose.rightWrist;
    if (! current.bowOn)
        liveText (g, "aus", colour::secondary, live);
    else if (! padView.known || ! current.enabled)
        liveText (g, U ("\xe2\x80\x93"), colour::secondary, live);
    else if (bow.armed)
        liveText (g, "Bogenwechsel kommt", colour::emerald, live);
    else if (bow.tracked && bow.direction != 0)
        liveText (g, bow.direction > 0 ? "Abstrich" : "Aufstrich", colour::secondary, live);
    else if (lastPose.valid && bowWrist.confidence >= kMinConfidence)
        liveText (g, "ruht", colour::secondary, live);
    else
        liveText (g, "nicht im Bild", colour::problem, live);

    nameLine (g, "Schwelle", juce::String (juce::roundToInt (bowThresholdSlider.getValue())) + " %", column (kCol1X, kBowNameY));
    nameLine (g, "Entprellung", juce::String (juce::roundToInt (bowDebounceSlider.getValue())) + " ms", column (kCol2X, kBowNameY));
    nameLine (g, "Neuanschlag ab", oneDecimal (bowDipSlider.getValue()) + " dB", column (kCol1X, kBowDipNameY));
    nameLine (g, "Bogenwechsel gesehen: " + juce::String (bowSeen), {}, column (kCol2X, kBowDipNameY));
    nameLine (g, "im Ton neu angeschlagen: " + juce::String (bowUsed), {}, column (kCol2X, kBowDipNameY + kNameH));
    infoText (g, kBowInfo, kBowInfoY);
}

void CameraPanel::paint (juce::Graphics& g)
{
    using namespace brand;

    g.fillAll (colour::window);

    // The preview repaints about 15 times a second on its own; the text below only when it is part of the area.
    if (g.clipRegionIntersects (previewArea()))
        paintPreview (g);

    if (! g.clipRegionIntersects ({ 0, kStatusY, getWidth(), getHeight() - kStatusY }))
        return;

    // Status line, or the notice that replaces it for a moment; the event line below.
    g.setFont (font (11.5f));
    const bool notice = noticeText.isNotEmpty();
    g.setColour ((notice ? noticeIsProblem : statusIsProblem) ? colour::problem : colour::secondary);
    drawLine (g, notice ? noticeText : statusText, { kMargin, kStatusY, kContentW, kLineH });

    g.setColour (eventIsProblem ? colour::problem : colour::secondary);
    drawLine (g, eventText, { kMargin, kEventLineY, kContentW, kLineH });

    g.setColour (colour::hairline);
    g.fillRect (kMargin, kSep1Y, kContentW, 1);

    if (! g.clipRegionIntersects (bodyArea()))
        return;

    switch (current.tab)
    {
        case tabPad:      paintPadTab (g); break;
        case tabMarker:   paintMarkerTab (g); break;
        case tabGestures: paintGestureTab (g); break;
        case tabBow:      paintBowTab (g); break;
        default: break;
    }
}
