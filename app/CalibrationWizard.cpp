// The window of the automatic calibration (see CalibrationWizard.h).
#include "CalibrationWizard.h"

#include "Brand.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>

namespace calib = vm::calib;
using namespace brand;

using State = CalibrationSession::State;
using Mode = CalibrationSession::Mode;
using TakeState = CalibrationSession::TakeState;

namespace
{
    juce::String U (const char* utf8)          { return juce::String::fromUTF8 (utf8); }
    juce::String U (const std::string& utf8)   { return juce::String::fromUTF8 (utf8.c_str()); }

    // --- the frame (every page)
    constexpr int kWidth = CalibrationWizard::kWidth;
    constexpr int kMargin = 24, kContentW = kWidth - 2 * kMargin;          // 712
    constexpr int kRight = kWidth - kMargin;                               // 736
    constexpr int kTitleY = 16, kTitleH = 28;
    constexpr int kStripY = 54, kStripH = 6, kStripGap = 4;
    constexpr int kContentY = 76, kContentBottom = 480;
    constexpr int kFooterLineY = 496, kButtonY = 512, kButtonH = 28, kButtonW = 116, kButtonGap = 8;
    constexpr int kBadgeW = 84, kBadgeH = 20;
    constexpr int kNameH = 18;

    // --- intro: mode and strings side by side, the facts, the notes
    constexpr int kGroupRightX = 392, kGroupW = kRight - kGroupRightX;    // 344
    constexpr int kSwitchY = 98, kSwitchH = 28, kModeW = 280, kStringsW = 200;
    constexpr int kGroupTextY = 134;
    constexpr int kIntroSepY = 196, kFactsY = 210, kFactH = 21, kFactNameW = 180;
    constexpr int kNotesSepY = 348, kNotesY = 362, kNotesH = 72;

    // --- step page: the strings on the left, the take on the right
    constexpr int kListW = 240, kColumnSepX = 276, kRightX = 288, kRightW = kRight - kRightX;   // 448
    constexpr int kTakeTitleY = 76, kInstructionY = 100, kInstructionH = 78;
    constexpr int kLevelY = 190, kMeterY = 210, kMeterH = 20;
    constexpr int kHeardY = 240, kProgressY = 268, kBarY = 292, kBarH = 6;
    constexpr int kRingY = 192, kRingSize = 92;
    constexpr int kHintY = 312, kHintH = 36, kCameraY = 356, kTargetY = 430, kTargetH = 46;

    // --- result page
    constexpr int kSideW = 180;
    constexpr int kTableBottom = 440, kReportY = 450, kReportH = 26;
    constexpr int kRevealW = 130, kKeepW = 190, kLatchW = 210, kSkipW = 150;
    constexpr int kExamplesY = 452, kExamplesW = 200, kExampleW = 150;   // 2.2: the examples' switch and button

    // the scale of LevelMeter (Widgets.cpp), for the noise-floor tick over it
    constexpr float kMeterLowDb = -72.0f, kMeterHighDb = 0.0f;

    //==========================================================================
    // tooltips: spec 6 word for word ("Abbrechen"), the others in its style (calibration.md 7.3)

    const char* const kCancelTip =
        "Bricht den aktuellen Vorgang ab und stellt den zuletzt gespeicherten Zustand der aktuellen Programmversion "
        "wieder her \xe2\x80\x93 ohne R\xc3\xbc" "ckfall auf \xc3\xa4ltere Versionen.";
    const char* const kNormalTip =
        "Stellt Verst\xc3\xa4rkung, Schwellen, Tracking-Filter, Kamera-Totzone und die Harmonizer-Kurven automatisch ein. "
        "Du siehst vorher und nachher und entscheidest, ob gespeichert wird.";
    const char* const kProTip =
        "Wie der Normalmodus; zus\xc3\xa4tzlich legt VioLogic die Aufnahmen, die Messdaten und einen Diagnose-Bericht als "
        "Ordner auf dem Schreibtisch ab \xe2\x80\x93 zum Weitergeben an Claude f\xc3\xbcr das n\xc3\xa4" "chste Update.";
    const char* const kStringsTip =
        "Aus \xe2\x80\x9eTiefster Ton\xe2\x80\x9c \xc3\xbc" "bernommen. Die Saiten liegen im Quintabstand, die E-Saite oben. Fehlt eine Saite, im "
        "Schritt \xe2\x80\x9eSaite \xc3\xbc" "berspringen\xe2\x80\x9c w\xc3\xa4hlen.";
    const char* const kStartTip =
        "Startet mit der Ruhe-Messung (3 Sekunden Stille), danach Schritt 1. Gespeichert wird erst am Ende.";
    const char* const kNextTip =
        "Geht zum n\xc3\xa4" "chsten Schritt. Leuchtet, sobald alle Saiten dieses Schritts aufgenommen sind.";
    const char* const kRepeatTip =
        "Nimmt die aktuelle Saite noch einmal auf; die bisherige Aufnahme dieser Saite wird verworfen.";
    const char* const kSkipTip =
        "L\xc3\xa4sst diese Saite in diesem Schritt aus. Ihre Werte werden dann nicht eingemessen.";
    const char* const kSideTip =
        "Schaltet live zwischen den bisherigen und den neuen Werten um, damit du den Unterschied beim Spielen h\xc3\xb6rst. "
        "Gespeichert wird erst mit \xe2\x80\x9eSpeichern\xe2\x80\x9c.";
    const char* const kResetTip =
        "Stellt mit einem Klick die Werte von vor dem Einmessen wieder her \xe2\x80\x93 auch nach dem Speichern, solange dieses "
        "Fenster offen ist.";
    const char* const kSaveTip =
        "\xc3\x9c" "bernimmt die neuen Werte: Erkennung, Kamera-Totzone und Pegel je Saite ins Geigen-Preset, "
        "Harmonizer-Kurven und Harmonie-Pegel ins aktuelle Sound-Preset.";
    const char* const kDoneTip =
        "Schlie\xc3\x9ft das Fenster. Die gespeicherten Werte bleiben.";
    const char* const kAllPresetsTip =
        "\xc3\x9c" "bertr\xc3\xa4gt die eingemessenen Harmonizer-Werte (Formant- und High-Cut-Kurve, Mix-Pegel) beim Speichern auf alle "
        "Presets. Der Pegel wird an die Stimmenzahl jedes Presets angepasst, damit die Stimmen gleich laut wirken.";
    const char* const kAllPresetsNowTip =
        "\xc3\x9c" "bertr\xc3\xa4gt die eingemessenen Harmonizer-Werte (Formant- und High-Cut-Kurve, Mix-Pegel) jetzt auf alle Presets, "
        "den Pegel an die Stimmenzahl jedes Presets angepasst. \xe2\x80\x9eZur\xc3\xbc" "cksetzen\xe2\x80\x9c nimmt es zur\xc3\xbc" "ck.";
    const char* const kKeepTip =
        "An: Der Bericht bleibt auf dem Schreibtisch, auch wenn du abbrichst. Aus: \xe2\x80\x9e" "Abbrechen\xe2\x80\x9c legt ihn in den "
        "Papierkorb.";
    const char* const kRevealTip = "Zeigt den Diagnose-Ordner im Finder.";
    const char* const kExamplesTip =
        "An: Zu Beginn jedes Schritts spielt VioLogic einmal \xc3\xbc" "ber den Hauptausgang vor, wie der Schritt klingen soll "
        "\xe2\x80\x93 passend zur Saitenzahl, zu den T\xc3\xb6nen und zur Spielweise. Die Aufnahme beginnt erst danach.";
    const char* const kExampleTip =
        "Spielt das H\xc3\xb6rbeispiel dieses Schritts noch einmal vor. Die Aufnahme dieser Saite beginnt danach von vorn.";
    const char* const kMeterTip =
        "Pegel am Eingang mit der eingestellten Verst\xc3\xa4rkung. Lange Marke: In-Schwelle, kurze Marke: Out-Schwelle, "
        "graue Marke: das gemessene Grundrauschen.";

    //==========================================================================
    // names as the main window shows them

    const char* const kVoicingNames[] = { "Enger Dreiklang", "Vierklang / Septakkord", "Open / Drop-2", "Power-Voicing",
                                          "Quart-Voicing", "Terz-Duett", "Sexten-Duett", "Sub-Oktave", "Doppel-Sub",
                                          "Oktav-Klammer", "Hohe Oktave", "Shimmer-Oktaven", "Total Free Voicing" };
    const char* const kScaleNames[] = { "Dur (Ionisch)", "Dorisch", "Phrygisch", "Lydisch", "Mixolydisch",
                                        "Nat\xc3\xbcrliches Moll (\xc3\x84olisch)", "Lokrisch", "Harmonisch Moll", "Melodisch Moll",
                                        "Phrygisch Dominant", "Dur-Pentatonik", "Moll-Pentatonik", "Blues-Skala" };
    const char* const kRootNames[] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F", "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    const char* const kVariantNames[] = { "legato", "d\xc3\xa9tach\xc3\xa9", "staccato" };
    const char* const kDoubleStopNames[] = { "Quinte", "Oktave", "Terz + Sexte" };   // 2.2

    template <size_t N>
    juce::String pick (const char* const (&names)[N], int index)
    {
        return index >= 0 && index < (int) N ? U (names[index]) : juce::String();
    }

    //==========================================================================
    // numbers as the 2.0 panels write them: decimal comma, real minus sign

    juce::String num (double v, int decimals)        { return U (calib::detail::number (v, decimals)); }
    juce::String signedNum (double v, int decimals)  { return U (calib::detail::signedNumber (v, decimals)); }
    juce::String quoted (const juce::String& s)      { return U ("\xe2\x80\x9e") + s + U ("\xe2\x80\x9c"); }

    juce::String decibel (double v, bool withSign)   { return (withSign ? signedNum (v, 1) : num (v, 1)) + " dB"; }
    juce::String millis (double v)                   { return num (v, 0) + " ms"; }
    juce::String percentText (double v)              { return num (v, 0) + " %"; }
    juce::String kiloHertz (double hz)
    {
        const double k = hz / 1000.0;
        return num (k, std::abs (k - std::round (k)) < 0.05 ? 0 : 1) + " kHz";
    }
    juce::String noteLabel (double note)              { return U (calib::noteText ((float) note, false)); }
    juce::String guardText (bool on, double ms)      { return on ? U ("an \xc2\xb7 ") + millis (ms) : juce::String ("aus"); }
    juce::String jumpText (bool on, int semis, double windowMs, double lockMs)
    {
        return on ? U ("an \xc2\xb7 ") + juce::String (semis) + U (" HT \xc2\xb7 ") + num (windowMs, 0) + "/" + num (lockMs, 0) + " ms"
                  : juce::String ("aus");
    }

    bool differs (double a, double b) noexcept   { return std::abs (a - b) > 1.0e-4; }

    /** "28.11.2026 (Geigen-Preset \"Meine Geige\")" from AppSettings::lastCalibration, "noch nie" without one. */
    juce::String lastCalibrationText (const juce::String& json)
    {
        if (json.isEmpty())
            return U ("noch nie");
        const auto v = juce::JSON::parse (json);
        const auto date = v["date"].toString();
        if (date.length() < 10)
            return U ("noch nie");
        auto text = date.substring (8, 10) + "." + date.substring (5, 7) + "." + date.substring (0, 4);
        const auto profile = v["profile"].toString();
        if (profile.isNotEmpty())
            text << " (Geigen-Preset " << quoted (profile) << ")";
        if (v["mode"].toString() == "pro")
            text << ", Profimodus";
        return text;
    }

    /** The voicing and key the harmonizer part measures with (calibration.md 7.2). */
    juce::String measuredWith (const vm::Settings& s)
    {
        if (! s.triad)
            return U ("Enger Dreiklang \xe2\x80\x93 Referenz, im Preset ist die Harmonie aus");
        return pick (kVoicingNames, s.voicing) + ", " + pick (kRootNames, s.keyRoot) + " " + pick (kScaleNames, s.scaleMode);
    }

    juce::String homeShortened (const juce::String& path)
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        return home.isNotEmpty() && path.startsWith (home) ? "~" + path.substring (home.length()) : path;
    }

    juce::Colour verdictColour (calib::Verdict v)
    {
        switch (v)
        {
            case calib::Verdict::ok:        return colour::tertiary;
            case calib::Verdict::values:    return colour::emerald;
            case calib::Verdict::setup:     return colour::problem;
            case calib::Verdict::parameter: return colour::problem;
            case calib::Verdict::program:   return colour::crimson;
        }
        return colour::tertiary;
    }

    juce::String verdictLabel (calib::Verdict v)
    {
        switch (v)
        {
            case calib::Verdict::ok:        return U ("Info");
            case calib::Verdict::values:    return U ("Werte \xe2\x80\x93 vom Einmessen eingestellt");
            case calib::Verdict::setup:     return U ("Aufbau oder Spielweise");
            case calib::Verdict::parameter: return U ("Ein Regler fehlt oder ist zu eng");
            case calib::Verdict::program:   return U ("Programm \xe2\x80\x93 f\xc3\xbcr das n\xc3\xa4" "chste Update");
        }
        return {};
    }

    void drawStateIcon (juce::Graphics& g, juce::Point<float> c, TakeState s)
    {
        switch (s)
        {
            case TakeState::done:
            {
                juce::Path tick;
                tick.startNewSubPath (c.x - 5.0f, c.y + 0.5f);
                tick.lineTo (c.x - 1.5f, c.y + 4.0f);
                tick.lineTo (c.x + 5.5f, c.y - 4.0f);
                g.setColour (colour::emerald);
                g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                break;
            }
            case TakeState::current:
                g.setColour (colour::crimson);
                g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
                break;
            case TakeState::open:
                g.setColour (colour::tertiary);
                g.drawEllipse (c.x - 4.5f, c.y - 4.5f, 9.0f, 9.0f, 1.5f);
                break;
            case TakeState::skipped:
                g.setColour (colour::tertiary);
                g.fillRoundedRectangle (c.x - 5.0f, c.y - 1.0f, 10.0f, 2.0f, 1.0f);
                break;
        }
    }

    /** Name on the left (secondary), value on the right (silver): the 2.0 panels' name line. */
    void nameLine (juce::Graphics& g, const juce::String& name, const juce::String& value, juce::Rectangle<int> line,
                   juce::Colour valueColour = colour::silver)
    {
        g.setFont (font (12.5f));
        g.setColour (colour::secondary);
        g.drawText (name, line, juce::Justification::centredLeft, false);
        g.setColour (valueColour);
        g.drawText (value, line, juce::Justification::centredRight, true);
    }

    void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float fraction, juce::Colour fill)
    {
        g.setColour (colour::control.brighter (0.12f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        const float f = juce::jlimit (0.0f, 1.0f, fraction);
        if (f > 0.0f)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * f)), r.getHeight() * 0.5f);
        }
    }
}

//==============================================================================
/** The strings of the step on the page, E at the top (step 7: its three takes). A string that is
    done can be clicked to record it again. */
class CalibrationWizard::TakeList final : public juce::Component,
                                          public juce::TooltipClient
{
public:
    struct Row
    {
        int index = -1;
        juce::String name;
        int open = 76;
        TakeState state = TakeState::open;
        bool clickable = false;

        bool operator== (const Row& o) const noexcept
        {
            return index == o.index && name == o.name && open == o.open && state == o.state && clickable == o.clickable;
        }
    };

    std::function<void (int takeIndex)> onRedo;

    void setRows (std::vector<Row> next)
    {
        if (next == rows)
            return;
        rows = std::move (next);
        hover = -1;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const int h = rowHeight();
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const Row& row = rows[i];
            const auto area = juce::Rectangle<int> (0, (int) i * h, getWidth(), h).reduced (0, 2).toFloat();
            const bool current = row.state == TakeState::current;

            if (current)
            {
                g.setColour (colour::crimson.withAlpha (0.15f));
                g.fillRoundedRectangle (area, kControlRadius);
            }
            else if ((int) i == hover && row.clickable)
            {
                g.setColour (juce::Colours::white.withAlpha (0.04f));
                g.fillRoundedRectangle (area, kControlRadius);
            }

            g.setFont (font (12.5f, current));
            g.setColour (current ? colour::text : (row.state == TakeState::done ? colour::silver : colour::secondary));
            g.drawText (row.name, juce::Rectangle<float> (area.getX() + 10.0f, area.getY(), 68.0f, area.getHeight()),
                        juce::Justification::centredLeft, true);

            // the string, thicker the lower it is
            const float thickness = 1.0f + 2.0f * (float) juce::jlimit (0, 42, 76 - row.open) / 42.0f;
            const juce::Colour line = current ? colour::crimson
                                    : (row.state == TakeState::done ? colour::silver.withAlpha (0.55f) : colour::tertiary.withAlpha (0.7f));
            g.setColour (line);
            g.fillRoundedRectangle (area.getX() + 84.0f, area.getCentreY() - thickness * 0.5f, 112.0f, thickness, thickness * 0.5f);

            drawStateIcon (g, { area.getX() + 218.0f, area.getCentreY() }, row.state);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.y);
        if (i != hover)
        {
            hover = i;
            repaint();
        }
        const bool canClick = i >= 0 && rows[(size_t) i].clickable;
        setMouseCursor (canClick ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hover = -1;
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.y);
        if (i >= 0 && rows[(size_t) i].clickable && onRedo != nullptr && e.mouseWasClicked())
            onRedo (rows[(size_t) i].index);
    }

    juce::String getTooltip() override
    {
        const int i = rowAt (getMouseXYRelative().y);
        if (i < 0 || ! rows[(size_t) i].clickable)
            return {};
        return rows[(size_t) i].state == TakeState::skipped ? U ("Diese Saite doch aufnehmen")
                                                            : U ("Diese Saite neu aufnehmen");
    }

private:
    int rowHeight() const noexcept
    {
        return rows.empty() ? 48 : juce::jmin (48, 336 / (int) rows.size());
    }

    int rowAt (int y) const noexcept
    {
        const int i = y / rowHeight();
        return y >= 0 && i < (int) rows.size() ? i : -1;
    }

    std::vector<Row> rows;
    int hover = -1;
};

//==============================================================================
/** Before and after: the values, the measurements and the findings. */
class CalibrationWizard::ResultTable final : public juce::Component,
                                             public juce::TooltipClient
{
public:
    enum class Kind { section, columns, value, note, finding };

    struct Row
    {
        Kind kind = Kind::value;
        juce::String name, before, after, hint, tip;
        bool changed = false, atLimit = false, notMeasured = false;
        juce::Colour accent = colour::secondary;   ///< a note's text, a finding's dot
        int height = 22;
    };

    static constexpr int kNameW = 214, kValueW = 118, kHintX = kNameW + 2 * kValueW + 12;

    void setRows (std::vector<Row> next, bool afterLive)
    {
        rows = std::move (next);
        live = afterLive;
        int h = 0;
        for (const auto& r : rows)
            h += r.height;
        setSize (getWidth(), h);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const int w = getWidth();
        int y = 0;
        for (const Row& row : rows)
        {
            const juce::Rectangle<int> area (0, y, w, row.height);
            switch (row.kind)
            {
                case Kind::section:
                    g.setFont (font (13.0f, true));
                    g.setColour (colour::text);
                    g.drawText (row.name, area.withTrimmedTop (8).withTrimmedBottom (2), juce::Justification::centredLeft, true);
                    g.setColour (colour::hairline);
                    g.fillRect (0, y + row.height - 1, w, 1);
                    break;

                case Kind::columns:
                {
                    g.setFont (font (11.5f));
                    g.setColour (colour::tertiary);
                    g.drawText (U ("Wert"), area.withX (8).withWidth (kNameW - 8), juce::Justification::centredLeft, false);
                    g.drawText (U ("Hinweis"), area.withX (kHintX).withWidth (w - kHintX), juce::Justification::centredLeft, false);
                    for (int side = 0; side < 2; ++side)
                    {
                        const bool shown = (side == 1) == live;
                        const auto cell = area.withX (kNameW + side * kValueW).withWidth (kValueW);
                        if (shown)
                        {
                            g.setColour (colour::crimson);
                            g.fillEllipse ((float) cell.getX() - 9.0f, (float) cell.getCentreY() - 2.5f, 5.0f, 5.0f);
                        }
                        g.setColour (shown ? colour::text : colour::tertiary);
                        g.drawText (side == 0 ? U ("Vorher") : U ("Nachher"), cell, juce::Justification::centredLeft, false);
                    }
                    break;
                }

                case Kind::value:
                {
                    g.setFont (font (12.5f));
                    g.setColour (colour::secondary);
                    g.drawText (row.name, area.withX (8).withWidth (kNameW - 12), juce::Justification::centredLeft, true);

                    g.setColour (colour::silver);
                    g.drawText (row.before, area.withX (kNameW).withWidth (kValueW - 6), juce::Justification::centredLeft, true);
                    g.setFont (font (12.5f, row.changed));
                    g.setColour (row.changed ? colour::text : colour::silver);
                    g.drawText (row.after, area.withX (kNameW + kValueW).withWidth (kValueW - 6), juce::Justification::centredLeft, true);

                    g.setFont (font (12.0f));
                    g.setColour (row.atLimit ? colour::problem : (row.notMeasured ? colour::tertiary : colour::secondary));
                    g.drawFittedText (row.hint, area.withX (kHintX).withWidth (w - kHintX - 4), juce::Justification::centredLeft, 2, 1.0f);
                    break;
                }

                case Kind::note:
                    g.setFont (font (12.5f));
                    g.setColour (row.accent);
                    g.drawFittedText (row.name, area.reduced (8, 2), juce::Justification::centredLeft, 2, 1.0f);
                    break;

                case Kind::finding:
                    g.setColour (row.accent);
                    g.fillEllipse (10.0f, (float) y + 8.0f, 7.0f, 7.0f);
                    g.setFont (font (12.5f));
                    g.setColour (colour::text);
                    g.drawFittedText (row.name, area.withX (26).withWidth (w - 34).withTrimmedTop (2).withTrimmedBottom (2),
                                      juce::Justification::topLeft, 2, 1.0f);
                    break;
            }
            y += row.height;
        }
    }

    juce::String getTooltip() override
    {
        const int my = getMouseXYRelative().y;
        int y = 0;
        for (const Row& row : rows)
        {
            if (my >= y && my < y + row.height)
                return row.tip;
            y += row.height;
        }
        return {};
    }

private:
    std::vector<Row> rows;
    bool live = true;
};

//==============================================================================
CalibrationWizard::CalibrationWizard (CalibrationSession& s)
    : session (s),
      takeList (std::make_unique<TakeList>()),
      table (std::make_unique<ResultTable>())
{
    setupButton (cancelButton, U ("Abbrechen"), U (kCancelTip), false);
    cancelButton.onClick = [this] { session.abort(); };

    setupButton (startButton, U ("Start"), U (kStartTip), true);
    startButton.onClick = [this] { session.start(); };

    setupButton (skipButton, U ("Saite \xc3\xbc" "berspringen"), U (kSkipTip), false);
    skipButton.onClick = [this] { session.skipCurrent(); };
    setupButton (repeatButton, U ("Wiederholen"), U (kRepeatTip), false);
    repeatButton.onClick = [this] { session.repeatCurrent(); };
    setupButton (nextButton, U ("Weiter"), U (kNextTip), true);
    nextButton.onClick = [this] { session.next(); };

    // 2.2: the sound examples
    setupButton (examplesButton, U ("H\xc3\xb6rbeispiele vorspielen"), U (kExamplesTip), false);
    setSwitchStyle (examplesButton, SwitchStyle::latch);
    examplesButton.onClick = [this] { session.setExamples (! session.examples()); };
    setupButton (exampleButton, U ("Beispiel anh\xc3\xb6ren"), U (kExampleTip), false);
    exampleButton.onClick = [this] { session.replayExample(); };

    setupButton (allPresetsButton, U ("Auf alle Presets anwenden"), U (kAllPresetsTip), false);
    allPresetsButton.onClick = [this]
    {
        if (session.isSaved())
            session.save (true);            // after saving: at once
        else
        {
            allPresetsLatched = ! allPresetsLatched;   // before: takes effect at "Speichern"
            refresh();
        }
    };
    setupButton (resetButton, U ("Zur\xc3\xbc" "cksetzen"), U (kResetTip), false);
    resetButton.onClick = [this] { session.revert(); };
    setupButton (saveButton, U ("Speichern"), U (kSaveTip), true);
    saveButton.onClick = [this]
    {
        if (session.isSaved())
            session.close();
        else
            session.save (allPresetsLatched);
    };

    setupButton (revealButton, U ("Im Finder zeigen"), U (kRevealTip), false);
    revealButton.onClick = [this]
    {
        const juce::File folder (session.reportFolder());
        if (folder.isDirectory())
            folder.revealToUser();
    };
    setupButton (keepButton, U ("Diagnose-Ordner behalten"), U (kKeepTip), false);
    setSwitchStyle (keepButton, SwitchStyle::latch);
    keepButton.onClick = [this] { session.setKeepReport (! session.keepReport()); };

    setupSegments (modeButtons, 2, modeRow, 1, { U ("Normalmodus"), U ("Profimodus") }, {});
    modeButtons[0].setTooltip (U (kNormalTip));
    modeButtons[1].setTooltip (U (kProTip));
    modeButtons[0].onClick = [this] { session.setMode (Mode::normal); };
    modeButtons[1].onClick = [this] { session.setMode (Mode::professional); };

    setupSegments (stringButtons, 4, stringsRow, 2, { "4", "5", "6", "7" }, U (kStringsTip));
    for (int i = 0; i < 4; ++i)
        stringButtons[i].onClick = [this, i] { session.setStrings (4 + i); };

    setupSegments (sideButtons, 2, sideRow, 3, { U ("Vorher"), U ("Nachher") }, U (kSideTip));
    sideButtons[0].onClick = [this] { session.showSide (false); };
    sideButtons[1].onClick = [this] { session.showSide (true); };

    takeList->onRedo = [this] (int index) { session.redo (index); };
    addChildComponent (*takeList);

    meter.setTooltip (U (kMeterTip));
    addChildComponent (meter);

    viewport.setViewedComponent (table.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addChildComponent (viewport);

    setWantsKeyboardFocus (true);
    setOpaque (true);
    setSize (kWidth, kHeight);

    session.onChange = [this] { refresh(); };
    refresh();
}

CalibrationWizard::~CalibrationWizard()
{
    session.onChange = nullptr;
}

void CalibrationWizard::setupButton (juce::TextButton& b, const juce::String& text, const juce::String& tip, bool primary)
{
    b.setButtonText (text);
    b.setTooltip (tip);
    b.setWantsKeyboardFocus (false);
    if (primary)
    {
        // the one prominent button of a page, as the main window's update button
        b.setColour (juce::TextButton::buttonColourId, colour::accent);
        b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff1a1a1a));
    }
    addChildComponent (b);
}

void CalibrationWizard::setupSegments (juce::TextButton* buttons, int count, ButtonRow& row, int radioGroup,
                                       const juce::StringArray& names, const juce::String& tip)
{
    for (int i = 0; i < count; ++i)
    {
        auto& b = buttons[i];
        b.setButtonText (names[i]);
        b.setClickingTogglesState (true);
        b.setRadioGroupId (radioGroup);
        b.setWantsKeyboardFocus (false);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < count - 1 ? juce::Button::ConnectedOnRight : 0));
        if (tip.isNotEmpty())
            b.setTooltip (tip);
        row.add (b);
    }
    addChildComponent (row);
}

//==============================================================================
CalibrationWizard::Page CalibrationWizard::page() const noexcept
{
    switch (session.state())
    {
        case State::intro:     return Page::intro;
        case State::silence:
        case State::take:
        case State::stepDone:  return Page::step;
        case State::analysing: return Page::analysis;
        case State::result:
        case State::saved:     return Page::result;
        case State::closed:    return shownPage;   // the window goes; the page stays as it was
    }
    return Page::intro;
}

void CalibrationWizard::refresh()
{
    const Page p = page();
    const State st = session.state();
    const bool pro = session.mode() == Mode::professional;
    const auto* r = session.result();
    const bool ok = r != nullptr && r->ok;
    const bool saved = session.isSaved();

    if (p != shownPage)
    {
        shownPage = p;
        if (p == Page::analysis)
        {
            analysisSince = juce::Time::getMillisecondCounterHiRes();
            etaSeconds = -1.0f;
        }
        if (isShowing())
            grabKeyboardFocus();
    }

    // --- intro
    const bool intro = p == Page::intro;
    modeRow.setVisible (intro);
    stringsRow.setVisible (intro);
    startButton.setVisible (intro);
    modeButtons[0].setToggleState (! pro, juce::dontSendNotification);
    modeButtons[1].setToggleState (pro, juce::dontSendNotification);
    for (int i = 0; i < 4; ++i)
        stringButtons[i].setToggleState (session.instrument().strings == 4 + i, juce::dontSendNotification);
    startButton.setEnabled (session.startProblem().isEmpty());
    examplesButton.setVisible (intro);
    examplesButton.setToggleState (session.examples(), juce::dontSendNotification);

    // --- steps
    const bool steps = p == Page::step && st != State::closed;
    const int t = session.currentTake();
    const int shown = session.shownStep();
    takeList->setVisible (steps);
    meter.setVisible (steps && st == State::take);
    skipButton.setVisible (steps && shown > 0);
    skipButton.setEnabled (t > 0);
    repeatButton.setVisible (steps);
    repeatButton.setEnabled (t >= 0);
    nextButton.setVisible (steps);
    nextButton.setEnabled (session.canGoOn());
    nextButton.setButtonText (session.flow.complete() ? U ("Auswerten") : U ("Weiter"));
    exampleButton.setVisible (steps && shown > 0);
    exampleButton.setEnabled (session.hasExample() && ! session.examplePlaying());

    if (steps)
    {
        const auto& protocol = session.protocol();
        const auto& inst = session.instrument();
        const int listStep = juce::jmax (shown, 1);   // the quiet take shows the strings ahead
        std::vector<int> indices;
        for (int i = 0; i < (int) protocol.size(); ++i)
            if (session.flow.stepOf (i) == listStep)   // 2.4: steps in playing order
                indices.push_back (i);
        const auto listed = session.flow.stepAt (listStep);
        if (listed != calib::Step::eHigh && listed != calib::Step::doubleStop)
            std::reverse (indices.begin(), indices.end());   // E at the top

        std::vector<TakeList::Row> rows;
        for (int i : indices)
        {
            const auto& id = protocol[(size_t) i];
            TakeList::Row row;
            row.index = i;
            row.open = id.step == calib::Step::eHigh ? calib::kOpenNotes[calib::kMaxStrings - 1]
                     : (id.step == calib::Step::doubleStop ? calib::doubleStopOf (id, inst).low[0]
                                                           : inst.open[juce::jlimit (0, inst.strings - 1, id.string)]);
            row.name = id.step == calib::Step::eHigh ? pick (kVariantNames, id.variant)
                     : (id.step == calib::Step::doubleStop ? pick (kDoubleStopNames, id.variant) : U (calib::stringName (row.open)));
            row.state = shown == 0 ? TakeState::open : session.takeState (i);
            row.clickable = shown > 0 && (row.state == TakeState::done || row.state == TakeState::skipped);
            rows.push_back (row);
        }
        takeList->setRows (std::move (rows));

        const auto& m = session.meters();
        const auto prog = session.progress();
        meter.update (m.levelDb, session.before.gateDb, session.before.gateOffDb, m.inputPeak >= 0.98f || prog.clipped);
    }

    // --- analysis
    if (p == Page::analysis)
    {
        const float done = session.analysisProgress();
        const double elapsed = (juce::Time::getMillisecondCounterHiRes() - analysisSince) / 1000.0;
        if (done > 0.05f && elapsed > 1.0)
            etaSeconds = (float) (elapsed * (1.0 - (double) done) / (double) done);
    }

    // --- result
    const bool result = p == Page::result;
    sideRow.setVisible (result && ok);
    sideButtons[0].setToggleState (! session.showingAfter(), juce::dontSendNotification);
    sideButtons[1].setToggleState (session.showingAfter(), juce::dontSendNotification);
    viewport.setVisible (result);
    viewport.setBounds (kMargin, kContentY, kContentW, (pro && ok ? kTableBottom : kContentBottom) - kContentY);   // Profimodus: the report line below

    allPresetsButton.setVisible (result && ok);
    if (saved)
    {
        setSwitchStyle (allPresetsButton, SwitchStyle::plain);
        allPresetsButton.setToggleState (false, juce::dontSendNotification);
        allPresetsButton.setButtonText (session.appliedToAll ? U ("Auf alle Presets angewendet") : U ("Auf alle Presets anwenden"));
        allPresetsButton.setTooltip (U (kAllPresetsNowTip));
        allPresetsButton.setEnabled (ok && r->soundMeasured && ! session.appliedToAll);
    }
    else
    {
        setSwitchStyle (allPresetsButton, SwitchStyle::latch);
        allPresetsButton.setToggleState (allPresetsLatched, juce::dontSendNotification);
        allPresetsButton.setButtonText (U ("Auf alle Presets anwenden"));
        allPresetsButton.setTooltip (U (kAllPresetsTip));
        allPresetsButton.setEnabled (ok && r->soundMeasured);
    }

    resetButton.setVisible (result && ok);
    saveButton.setVisible (result);
    saveButton.setButtonText (saved ? U ("Fertig") : U ("Speichern"));
    saveButton.setTooltip (U (saved ? kDoneTip : kSaveTip));
    saveButton.setEnabled (ok || saved);

    const bool folderShown = result && pro && session.reportFolder().isNotEmpty();
    revealButton.setVisible (folderShown);
    keepButton.setVisible (result && pro && ok && ! saved && session.exportStarted);
    keepButton.setToggleState (session.keepReport(), juce::dontSendNotification);
    revealButton.setBounds (keepButton.isVisible() ? kRight - kKeepW - kButtonGap - kRevealW : kRight - kRevealW,
                            kReportY, kRevealW, kReportH);

    cancelButton.setVisible (! (result && saved));

    if (result)
        rebuildTable();

    repaint();
}

void CalibrationWizard::rebuildTable()
{
    using Row = ResultTable::Row;
    using Kind = ResultTable::Kind;

    const auto* r = session.result();
    const bool pro = session.mode() == Mode::professional;
    const juce::String key = juce::String::toHexString ((juce::pointer_sized_int) r) + "|" + juce::String ((int) session.showingAfter())
                           + "|" + juce::String ((int) session.isSaved()) + "|" + session.saveProblem + "|" + juce::String ((int) pro);
    if (key == tableKey)
        return;
    tableKey = key;

    const int width = viewport.getWidth() - viewport.getScrollBarThickness();
    std::vector<Row> rows;

    const auto note = [&rows] (const juce::String& text, juce::Colour c, int height)
    {
        Row row;
        row.kind = Kind::note;
        row.name = text;
        row.tip = text;
        row.accent = c;
        row.height = height;
        rows.push_back (row);
    };
    const auto section = [&rows] (const juce::String& title)
    {
        Row row;
        row.kind = Kind::section;
        row.name = title;
        row.height = 30;
        rows.push_back (row);
    };

    if (r == nullptr)
    {
        table->setSize (width, 0);
        table->setRows (std::move (rows), true);
        return;
    }

    if (! r->ok)
    {
        section (U ("Auswertung nicht m\xc3\xb6glich"));
        note (r->error.empty() ? U ("Die Auswertung wurde abgebrochen.") : U ("Grund: ") + U (r->error), colour::problem, 36);
        note (U ("\xe2\x80\x9e" "Abbrechen\xe2\x80\x9c schlie\xc3\x9ft das Fenster; es bleibt alles, wie es war."), colour::secondary, 26);
        table->setSize (width, 0);
        table->setRows (std::move (rows), true);
        return;
    }

    // --- at the top: a problem while saving, or that nothing needs to change
    if (session.saveProblem.isNotEmpty())
        note (session.saveProblem, colour::problem, 28);
    bool anyChange = false;
    for (const auto& c : r->changes)
        anyChange = anyChange || c.changed;
    if (! anyChange)
        note (U ("Alles passt \xe2\x80\x93 keine \xc3\x84nderung n\xc3\xb6tig."), colour::emerald, 28);

    {
        Row cols;
        cols.kind = Kind::columns;
        cols.height = 22;
        cols.tip = U (kSideTip);
        rows.push_back (cols);
    }

    const auto change = [r] (const std::string& k) -> const calib::Change*
    {
        for (const auto& c : r->changes)
            if (c.key == k)
                return &c;
        return nullptr;
    };

    /** One row; `parts` are the changes behind it (a switch and its times). */
    const auto value = [&rows, width] (const juce::String& name, const juce::String& was, const juce::String& now, bool changed,
                                       std::initializer_list<const calib::Change*> parts, const juce::String& wanted)
    {
        Row row;
        row.kind = Kind::value;
        row.name = name;
        row.before = was;
        row.after = now;
        row.changed = changed;

        bool any = false, measured = false;
        const calib::Change* limit = nullptr;
        juce::String reason;
        for (const auto* c : parts)
        {
            if (c == nullptr)
                continue;
            any = true;
            measured = measured || c->measured;
            if (c->limit != calib::Limit::none && c->measured && limit == nullptr)
                limit = c;
            if (reason.isEmpty() && ! c->reason.empty())
                reason = U (c->reason);
        }

        if (limit != nullptr)
        {
            row.atLimit = true;
            row.hint = U ("am Anschlag");
            row.tip = U ("Gew\xc3\xbcnscht: ") + wanted + U (" \xe2\x80\x93 m\xc3\xb6glich: ") + now + ". " + reason;
        }
        else if (any && ! measured)
        {
            row.notMeasured = true;
            row.hint = U ("nicht gemessen");
            row.tip = reason.isNotEmpty() ? reason : row.hint;
        }
        else
        {
            row.hint = reason;
            row.tip = reason;
        }

        // a hint longer than its column takes a second line
        if (juce::GlyphArrangement::getStringWidth (font (12.0f), row.hint) > (float) (width - ResultTable::kHintX - 4))
            row.height = 36;
        rows.push_back (row);
    };

    // --- detection: the instrument profile
    const auto& b = r->detectionBefore;
    const auto& a = r->detectionAfter;
    section (U ("Erkennung \xe2\x80\x93 Geigen-Preset ") + quoted (session.host.profileName()));
    {
        const auto* c = change ("gainDb");
        value (U ("Verst\xc3\xa4rkung"), decibel (b.inputGainDb, true), decibel (a.inputGainDb, true),
               differs (b.inputGainDb, a.inputGainDb), { c }, c != nullptr ? decibel (c->wanted, true) : juce::String());
    }
    {
        const auto* c = change ("gateDb");
        value (U ("In-Schwelle"), decibel (b.gateDb, false), decibel (a.gateDb, false), differs (b.gateDb, a.gateDb), { c },
               c != nullptr ? decibel (c->wanted, false) : juce::String());
    }
    {
        const auto* c = change ("gateOffDb");
        value (U ("Out-Schwelle"), decibel (b.gateOffDb, false), decibel (a.gateOffDb, false), differs (b.gateOffDb, a.gateOffDb),
               { c }, c != nullptr ? decibel (c->wanted, false) : juce::String());
    }
    value (U ("Tiefster Ton"), noteLabel (b.lowestNote), noteLabel (a.lowestNote), b.lowestNote != a.lowestNote,
           { change ("lowestNote") }, noteLabel (a.lowestNote));
    {
        const auto* ms = change ("octaveAttackMs");
        value (U ("Anstreich-Schutz"), guardText (b.octaveAttackGuard, b.octaveAttackMs), guardText (a.octaveAttackGuard, a.octaveAttackMs),
               b.octaveAttackGuard != a.octaveAttackGuard || differs (b.octaveAttackMs, a.octaveAttackMs),
               { change ("octaveAttackGuard"), ms }, ms != nullptr ? millis (ms->wanted) : juce::String());
    }
    {
        const auto* ms = change ("octaveSustainMs");
        value (U ("Oktavsprung-Sperre"), guardText (b.octaveSustainGuard, b.octaveSustainMs), guardText (a.octaveSustainGuard, a.octaveSustainMs),
               b.octaveSustainGuard != a.octaveSustainGuard || differs (b.octaveSustainMs, a.octaveSustainMs),
               { change ("octaveSustainGuard"), ms }, ms != nullptr ? millis (ms->wanted) : juce::String());
    }
    {
        const auto* window = change ("jumpWindowMs");
        value (U ("Sprungschutz"), jumpText (b.jumpGuard, b.jumpIntervalSemis, b.jumpWindowMs, b.jumpLockMs),
               jumpText (a.jumpGuard, a.jumpIntervalSemis, a.jumpWindowMs, a.jumpLockMs),
               b.jumpGuard != a.jumpGuard || b.jumpIntervalSemis != a.jumpIntervalSemis
                   || differs (b.jumpWindowMs, a.jumpWindowMs) || differs (b.jumpLockMs, a.jumpLockMs),
               { change ("jumpGuard"), change ("jumpIntervalSemis"), window, change ("jumpLockMs") },
               window != nullptr ? millis (window->wanted) : juce::String());
        rows.back().tip = (rows.back().tip.isNotEmpty() ? rows.back().tip + "\n" : juce::String())
                        + U ("Intervall in Halbt\xc3\xb6nen (HT) \xc2\xb7 Fenster/Sperrzeit");
    }
    {
        const auto* c = change ("bridgeMs");
        value (U ("\xc3\x9c" "berbr\xc3\xbc" "ckung"), millis (b.bridgeMs), millis (a.bridgeMs), differs (b.bridgeMs, a.bridgeMs), { c },
               c != nullptr ? millis (c->wanted) : juce::String());
    }

    // --- camera
    section (U ("Kamera"));
    {
        const auto* c = change ("padDeadZone");
        value (U ("Kamera-Totzone"), percentText (b.deadZone * 100.0), percentText (a.deadZone * 100.0),
               differs (b.deadZone, a.deadZone), { c }, c != nullptr ? percentText (c->wanted) : juce::String());
    }

    // --- the audio harmonizer: the preset
    const int slot = session.host.presetSlot();
    section (slot > 0 ? U ("Audio-Harmonizer \xe2\x80\x93 Sound-Preset ") + quoted (session.host.presetLabel())
                      : U ("Audio-Harmonizer \xe2\x80\x93 aktuelle Einstellungen"));
    if (slot <= 0)
        note (U ("Kein Sound-Preset geladen \xe2\x80\x93 die Harmonizer-Werte gelten f\xc3\xbcr die aktuellen Einstellungen."), colour::secondary, 24);
    for (const auto& c : r->changes)
        if (c.key.rfind ("formantCurve@", 0) == 0)
            value (U (c.label), percentText (c.before), percentText (c.after), c.changed, { &c }, percentText (c.wanted));
    for (const auto& c : r->changes)
        if (c.key.rfind ("hiCutCurve@", 0) == 0)
            value (U (c.label), kiloHertz (c.before), kiloHertz (c.after), c.changed, { &c }, kiloHertz (c.wanted));
    {
        const auto* c = change ("harmonyGainDb");
        value (U ("Harmonie-Pegel"), decibel (r->soundBefore.harmonyGainDb, true), decibel (r->soundAfter.harmonyGainDb, true),
               differs (r->soundBefore.harmonyGainDb, r->soundAfter.harmonyGainDb), { c },
               c != nullptr ? decibel (c->wanted, true) : juce::String());
    }
    // 2.2: the harmony level per string (the curve's point at each open string), strings with E first;
    // it is kept in the Geigen-Preset, not in the Sound-Preset
    bool levelMeasured = false;
    for (const auto& c : r->changes)
        levelMeasured = levelMeasured || (c.key.rfind ("harmonyLevelCurve@", 0) == 0 && c.measured);
    if (levelMeasured)
        section (U ("Pegel je Saite \xe2\x80\x93 Geigen-Preset ") + quoted (session.host.profileName()));
    for (auto it = r->changes.rbegin(); it != r->changes.rend(); ++it)
        if (it->key.rfind ("harmonyLevelCurve@", 0) == 0 && it->measured)
            value (U (it->label), decibel (it->before, true), decibel (it->after, true), it->changed, { &*it }, decibel (it->wanted, true));

    // --- what the measurement found before and after
    section (U ("Messung (alle Aufnahmen)"));
    const auto count = [&value] (const char* name, int was, int now)
    {
        value (U (name), juce::String (was), juce::String (now), was != now, {}, {});
    };
    const auto ms = [&value] (const char* name, float was, float now)
    {
        value (U (name), was < 0.0f ? U ("\xe2\x80\x93") : millis (was), now < 0.0f ? U ("\xe2\x80\x93") : millis (now),
               differs (was, now), {}, {});
    };
    count ("Oktavspr\xc3\xbcnge", r->before.octaveErrors, r->after.octaveErrors);
    count ("Aussetzer", r->before.dropouts, r->after.dropouts);
    count ("Fehlnoten", r->before.wrongNotes, r->after.wrongNotes);
    count ("Verpasste T\xc3\xb6ne", r->before.missed, r->after.missed);
    count ("Geisternoten", r->before.spurious, r->after.spurious);
    count ("Verpasste Neuanschl\xc3\xa4ge", r->before.missedRetriggers, r->after.missedRetriggers);
    ms ("Latenz (Median)", r->before.latencyMedianMs, r->after.latencyMedianMs);
    ms ("Nachh\xc3\xa4ngen (90 %)", r->before.hangP90Ms, r->after.hangP90Ms);

    // --- findings: all in Profimodus, the three most important in Normalmodus
    std::vector<const calib::Finding*> findings;
    for (const auto& f : r->findings)
        if (pro || f.severity >= 2)
            findings.push_back (&f);
    std::stable_sort (findings.begin(), findings.end(),
                      [] (const calib::Finding* x, const calib::Finding* y) { return x->severity > y->severity; });
    if (! pro && findings.size() > 3)
        findings.resize (3);
    if (! findings.empty())
    {
        section (pro ? U ("Befunde (") + juce::String ((int) findings.size()) + ")" : U ("Hinweise"));
        const auto textFont = font (12.5f);
        for (const auto* f : findings)
        {
            Row row;
            row.kind = Kind::finding;
            row.name = U (f->text);
            row.accent = verdictColour (f->verdict);
            row.tip = verdictLabel (f->verdict) + (pro && ! f->dev.empty() ? "\n" + U (f->dev) : juce::String());
            const float textWidth = juce::GlyphArrangement::getStringWidth (textFont, row.name);
            row.height = textWidth > (float) (width - 40) ? 38 : 22;
            rows.push_back (row);
        }
    }

    table->setSize (width, 0);
    table->setRows (std::move (rows), session.showingAfter());
}

//==============================================================================
void CalibrationWizard::resized()
{
    const int footerRight = kRight - kButtonW;   // the primary button

    cancelButton.setBounds (kMargin, kButtonY, kButtonW, kButtonH);
    startButton.setBounds (footerRight, kButtonY, kButtonW, kButtonH);
    nextButton.setBounds (footerRight, kButtonY, kButtonW, kButtonH);
    repeatButton.setBounds (footerRight - kButtonGap - kButtonW, kButtonY, kButtonW, kButtonH);
    skipButton.setBounds (repeatButton.getX() - kButtonGap - kSkipW, kButtonY, kSkipW, kButtonH);
    saveButton.setBounds (footerRight, kButtonY, kButtonW, kButtonH);
    resetButton.setBounds (footerRight - kButtonGap - kButtonW, kButtonY, kButtonW, kButtonH);
    {
        const int left = kMargin + kButtonW, right = resetButton.getX();
        allPresetsButton.setBounds ((left + right) / 2 - kLatchW / 2, kButtonY, kLatchW, kButtonH);
    }

    modeRow.setBounds (kMargin, kSwitchY, kModeW, kSwitchH);
    examplesButton.setBounds (kMargin, kExamplesY, kExamplesW, kReportH);              // 2.2
    exampleButton.setBounds (kMargin + kButtonW + kButtonGap, kButtonY, kExampleW, kButtonH);
    stringsRow.setBounds (kGroupRightX, kSwitchY, kStringsW, kSwitchH);

    takeList->setBounds (kMargin, kContentY, kListW, kContentBottom - kContentY);
    meter.setBounds (kRightX, kMeterY, kRightW, kMeterH);

    sideRow.setBounds (kRight - kSideW, kTitleY, kSideW, kTitleH);
    keepButton.setBounds (kRight - kKeepW, kReportY, kKeepW, kReportH);
    revealButton.setBounds (keepButton.isVisible() ? keepButton.getX() - kButtonGap - kRevealW : kRight - kRevealW,
                            kReportY, kRevealW, kReportH);

    tableKey.clear();   // the table's width follows the viewport
    refresh();
}

bool CalibrationWizard::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::returnKey && page() == Page::step)
    {
        if (nextButton.isVisible() && nextButton.isEnabled())
            session.next();
        return true;
    }
    return false;
}

void CalibrationWizard::visibilityChanged()
{
    if (! isVisible())
        return;
    // once it is on the screen: Enter means "Weiter"
    juce::Component::SafePointer<CalibrationWizard> self (this);
    juce::MessageManager::callAsync ([self]
    {
        if (self != nullptr && self->isShowing())
            self->grabKeyboardFocus();
    });
}

//==============================================================================
void CalibrationWizard::paint (juce::Graphics& g)
{
    const Page p = page();
    g.fillAll (colour::window);
    paintHeader (g, p);
    paintStrip (g, p);

    // the footer's hairline, as the main window's status line
    g.setColour (colour::hairline);
    g.fillRect (0, kFooterLineY, getWidth(), 1);

    switch (p)
    {
        case Page::intro:    paintIntro (g); break;
        case Page::step:     paintStep (g); break;
        case Page::analysis: paintAnalysis (g); break;
        case Page::result:   paintResult (g); break;
    }
}

void CalibrationWizard::paintHeader (juce::Graphics& g, Page p)
{
    juce::String title, right;
    switch (p)
    {
        case Page::intro:
            title = U ("Automatisch einmessen");
            // 2.4: + the 3rd position (about a minute)
            right = session.stepCount() > 8 ? U ("9 Schritte \xc2\xb7 etwa 12 Minuten")
                                            : U ("8 Schritte \xc2\xb7 etwa 11 Minuten");
            break;
        case Page::step:
        {
            const int step = session.shownStep();
            title = step == 0 ? U ("Ruhe-Messung") : U (calib::stepTitle (session.flow.stepAt (step)));   // 2.4
            right = step == 0 ? U ("Vorbereitung") : "Schritt " + juce::String (step) + " von " + juce::String (session.stepCount());
            break;
        }
        case Page::analysis:
            title = U ("Auswertung");
            break;
        case Page::result:
            title = U ("Ergebnis");
            break;
    }

    g.setFont (font (15.0f, true));
    g.setColour (colour::text);
    g.drawText (title, kMargin, kTitleY, 420, kTitleH, juce::Justification::centredLeft, true);

    // the Profimodus badge at the right (on the result page left of Vorher | Nachher)
    int rightEdge = p == Page::result ? kRight - kSideW - 12 : kRight;
    if (session.mode() == Mode::professional)
    {
        const auto badge = juce::Rectangle<float> ((float) (rightEdge - kBadgeW), (float) (kTitleY + (kTitleH - kBadgeH) / 2),
                                                   (float) kBadgeW, (float) kBadgeH);
        g.setColour (colour::problem.withAlpha (0.12f));
        g.fillRoundedRectangle (badge, 4.0f);
        g.setColour (colour::problem);
        g.drawRoundedRectangle (badge.reduced (0.5f), 4.0f, 1.0f);
        g.setFont (font (11.5f, true));
        g.drawText (U ("Profimodus"), badge, juce::Justification::centred, false);
        rightEdge -= kBadgeW + 12;
    }

    if (right.isNotEmpty())
    {
        g.setFont (font (12.5f));
        g.setColour (colour::silver);
        g.drawText (right, kMargin + 430, kTitleY, rightEdge - kMargin - 430, kTitleH, juce::Justification::centredRight, true);
    }
}

void CalibrationWizard::paintStrip (juce::Graphics& g, Page p)
{
    // 7 segments (8 with the Profimodus double stops): done emerald, the current step crimson, the rest open
    const int count = session.stepCount();
    const float w = (float) (kContentW - (count - 1) * kStripGap) / (float) count;
    const int reached = session.flow.step();
    const int shown = session.shownStep();
    const bool waiting = session.currentTake() < 0;

    for (int s = 1; s <= count; ++s)
    {
        juce::Colour c = colour::control.brighter (0.08f);
        switch (p)
        {
            case Page::intro:
                break;
            case Page::step:
                if (s < reached || (s == reached && waiting))
                    c = colour::emeraldDim;
                if (s == shown && ! waiting)
                    c = colour::crimson;
                break;
            case Page::analysis:
            case Page::result:
                c = colour::emeraldDim;
                break;
        }
        g.setColour (c);
        g.fillRoundedRectangle ((float) kMargin + (float) (s - 1) * (w + (float) kStripGap), (float) kStripY, w, (float) kStripH, 2.0f);
    }
}

void CalibrationWizard::paintIntro (juce::Graphics& g)
{
    const bool pro = session.mode() == Mode::professional;
    const auto& inst = session.instrument();
    auto& host = session.host;

    g.setFont (font (12.5f));
    g.setColour (colour::secondary);
    g.drawText (U ("Modus"), kMargin, kContentY, kModeW, kNameH, juce::Justification::centredLeft, false);
    g.drawText (U ("Saiten"), kGroupRightX, kContentY, kGroupW, kNameH, juce::Justification::centredLeft, false);

    // what the chosen mode does
    g.drawFittedText (pro ? U ("Wie der Normalmodus, dazu Aufnahmen, Messdaten und ein Diagnose-Bericht f\xc3\xbcr Claude "
                               "als Ordner auf dem Schreibtisch.")
                          : U ("Stellt die vorhandenen Regler ein und zeigt vorher und nachher. Gespeichert wird erst, "
                               "wenn du es willst."),
                      kMargin, kGroupTextY, kGroupRightX - kMargin - 24, 36, juce::Justification::topLeft, 2, 1.0f);

    // the strings, E first
    juce::StringArray names;
    for (int i = inst.strings - 1; i >= 0; --i)
        names.add (noteLabel (inst.open[i]));
    g.setColour (colour::silver);
    g.drawText (names.joinIntoString (U (" \xc2\xb7 ")), kGroupRightX, kGroupTextY, kGroupW, kNameH, juce::Justification::centredLeft, true);

    juce::String stringsHint;
    if (session.stringsFromFactoryValue())
        stringsHint = U ("Stimmt die Saitenzahl? Ab Werk steht \xe2\x80\x9eTiefster Ton\xe2\x80\x9c auf 7 Saiten.");
    else if (host.savedEngine().lowestNote > calib::kOpenNotes[3])
        stringsHint = U ("\xe2\x80\x9eTiefster Ton\xe2\x80\x9c liegt \xc3\xbc" "ber der G-Saite \xe2\x80\x93 die G-Saite wird erst nach dem Einmessen erkannt.");
    if (stringsHint.isNotEmpty())
    {
        g.setFont (font (12.0f));
        g.setColour (colour::problem);
        g.drawFittedText (stringsHint, kGroupRightX, kGroupTextY + 22, kGroupW, 34, juce::Justification::topLeft, 2, 1.0f);
    }

    g.setColour (colour::hairline);
    g.fillRect (kMargin, kIntroSepY, kContentW, 1);

    // what the calibration starts from
    const vm::Settings& engine = host.savedEngine();
    const bool camera = host.cameraDelivering();
    const std::pair<juce::String, juce::String> facts[] = {
        { U ("Geigen-Preset"), quoted (host.profileName()) },
        { U ("Sound-Preset"), host.presetSlot() > 0 ? host.presetLabel() : U ("kein Sound-Preset geladen") },
        { U ("Harmonizer gemessen mit"), measuredWith (engine) },
        { U ("Kamera"), camera ? U ("an \xe2\x80\x93 die Totzone wird beim Spielen gemessen.") : U ("aus \xe2\x80\x93 die Totzone bleibt, wie sie ist.") },
        { U ("Audio"), host.audioDescription() },
        { U ("Zuletzt eingemessen"), lastCalibrationText (host.lastCalibration()) }
    };
    int y = kFactsY;
    for (const auto& fact : facts)
    {
        g.setFont (font (12.5f));
        g.setColour (colour::secondary);
        g.drawText (fact.first, kMargin, y, kFactNameW, kFactH, juce::Justification::centredLeft, false);
        g.setColour (colour::text);
        g.drawText (fact.second, kMargin + kFactNameW, y, kContentW - kFactNameW, kFactH, juce::Justification::centredLeft, true);
        y += kFactH;
    }

    g.setColour (colour::hairline);
    g.fillRect (kMargin, kNotesSepY, kContentW, 1);

    juce::String notes = U ("Am besten am Spielort einmessen, mit laufender Anlage. Dauer etwa 10 Minuten. Jede Saite "
                            "wird einzeln aufgenommen; sobald genug erkannt ist, geht es von selbst zur n\xc3\xa4" "chsten. "
                            "Gespeichert wird erst am Ende; \xe2\x80\x9e" "Abbrechen\xe2\x80\x9c verwirft alles.");
    if (pro)
        notes << U (" Die Aufnahmen werden als Ordner auf dem Schreibtisch abgelegt.");
    g.setFont (font (12.5f));
    g.setColour (colour::secondary);
    g.drawFittedText (notes, kMargin, kNotesY, kContentW, kNotesH, juce::Justification::topLeft, 4, 1.0f);

    // why "Start" is not possible
    const auto problem = session.startProblem();
    if (problem.isNotEmpty())
    {
        g.setColour (colour::crimson);
        g.drawFittedText (problem, kMargin + kButtonW + 16, kButtonY, kContentW - 2 * kButtonW - 32, kButtonH,
                          juce::Justification::centredRight, 2, 1.0f);
    }
}

void CalibrationWizard::paintStep (juce::Graphics& g)
{
    g.setColour (colour::hairline);
    g.fillRect (kColumnSepX, kContentY, 1, kContentBottom - kContentY);

    const auto& protocol = session.protocol();
    const auto& inst = session.instrument();
    const int t = session.currentTake();

    if (t < 0 || t >= (int) protocol.size())
    {
        // every string of the step is in: waiting for "Weiter"
        const int step = session.shownStep();
        juce::String title, text;
        if (step == 0)
        {
            title = U ("Ruhe-Messung fertig");
            text = U ("Das Grundrauschen ist gemessen. \xe2\x80\x9eWeiter\xe2\x80\x9c startet Schritt 1: ") + U (calib::stepTitle (calib::Step::openLong)) + ".";
        }
        else if (step < session.stepCount())
        {
            title = "Schritt " + juce::String (step) + U (" geschafft");
            text = U ("Alle Saiten sind aufgenommen. \xe2\x80\x9eWeiter\xe2\x80\x9c startet Schritt ") + juce::String (step + 1) + ": "
                 + U (calib::stepTitle (session.flow.stepAt (step + 1))) + ".";   // 2.4: steps in playing order
        }
        else
        {
            title = U ("Alle Schritte geschafft");
            text = U ("Alle Aufnahmen sind da. \xe2\x80\x9e" "Auswerten\xe2\x80\x9c rechnet sie durch \xe2\x80\x93 das dauert etwa eine halbe Minute. "
                      "Gespeichert wird danach erst, wenn du es willst.");
        }

        juce::Path tick;
        tick.startNewSubPath ((float) kRightX + 2.0f, (float) kTakeTitleY + 9.0f);
        tick.lineTo ((float) kRightX + 6.0f, (float) kTakeTitleY + 13.0f);
        tick.lineTo ((float) kRightX + 14.0f, (float) kTakeTitleY + 4.0f);
        g.setColour (colour::emerald);
        g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setFont (font (13.0f, true));
        g.setColour (colour::text);
        g.drawText (title, kRightX + 22, kTakeTitleY, kRightW - 22, kNameH, juce::Justification::centredLeft, true);
        g.setFont (font (14.0f));
        g.drawFittedText (text, kRightX, kInstructionY, kRightW, kInstructionH, juce::Justification::topLeft, 4, 1.0f);
        if (step > 0)
        {
            g.setFont (font (12.5f));
            g.setColour (colour::secondary);
            g.drawFittedText (U ("Eine Saite neu aufnehmen: links auf ihren Haken klicken."),
                              kRightX, kLevelY, kRightW, 36, juce::Justification::topLeft, 2, 1.0f);
        }
        return;
    }

    const auto& id = protocol[(size_t) t];
    const auto prog = session.progress();
    const calib::Goal goal = calib::goalFor (id, inst);
    const bool quiet = id.step == calib::Step::silence;
    const int open = id.step == calib::Step::eHigh ? calib::kOpenNotes[calib::kMaxStrings - 1]
                   : (id.step == calib::Step::doubleStop ? calib::doubleStopOf (id, inst).low[0]
                                                         : inst.open[juce::jlimit (0, inst.strings - 1, juce::jmax (id.string, 0))]);

    // the take and what to play
    juce::String takeTitle = quiet ? U ("Stille") : U (calib::stringName (open));
    if (id.step == calib::Step::eHigh)
        takeTitle << U (" \xe2\x80\x93 ") << pick (kVariantNames, id.variant);
    if (id.step == calib::Step::doubleStop)
        takeTitle = U ("Doppelgriff \xe2\x80\x93 ") + pick (kDoubleStopNames, id.variant);
    g.setFont (font (13.0f, true));
    g.setColour (colour::text);
    g.drawText (takeTitle, kRightX, kTakeTitleY, kRightW, kNameH, juce::Justification::centredLeft, true);
    g.setFont (font (14.0f));
    g.drawFittedText (U (calib::instruction (id, inst)), kRightX, kInstructionY, kRightW, kInstructionH,
                      juce::Justification::topLeft, 4, 1.0f);

    if (quiet)
    {
        // a ring that fills over the 3 seconds of silence
        const auto ring = juce::Rectangle<float> ((float) (kRightX + (kRightW - kRingSize) / 2), (float) kRingY,
                                                  (float) kRingSize, (float) kRingSize).reduced (4.0f);
        const float fraction = goal.sustainSec > 0.0f ? juce::jlimit (0.0f, 1.0f, prog.sustainSec / goal.sustainSec) : 0.0f;
        g.setColour (colour::control.brighter (0.12f));
        g.drawEllipse (ring, 5.0f);
        if (fraction > 0.0f)
        {
            juce::Path arc;
            arc.addCentredArc (ring.getCentreX(), ring.getCentreY(), ring.getWidth() * 0.5f, ring.getHeight() * 0.5f, 0.0f,
                               0.0f, juce::MathConstants<float>::twoPi * fraction, true);
            g.setColour (prog.done ? colour::emerald : colour::crimson);
            g.strokePath (arc, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setFont (font (15.0f, true));
        g.setColour (colour::text);
        g.drawText (num (juce::jmax (0.0f, goal.sustainSec - prog.sustainSec), 1) + " s", ring, juce::Justification::centred, false);
    }
    else
    {
        const auto& m = session.meters();
        nameLine (g, U ("Pegel"), m.levelDb > -100.0f ? num (m.levelDb, 0) + " dB" : U ("\xe2\x80\x93"), { kRightX, kLevelY, kRightW, kNameH });
        nameLine (g, U ("Geh\xc3\xb6rt"), U (calib::noteText (prog.heardPitch, true)), { kRightX, kHeardY, kRightW, kNameH });

        juce::String progressText;
        if (session.examplePlaying())
            progressText = U ("H\xc3\xb6rbeispiel l\xc3\xa4uft \xe2\x80\x93 danach spielen");   // 2.2
        else if (prog.done)
            progressText = U ("geschafft \xe2\x80\x93 ausklingen lassen");
        else if (goal.sustainSec > 0.0f)
            progressText = num (juce::jmin (prog.sustainSec, goal.sustainSec), 1) + " von " + num (goal.sustainSec, 0) + " s";
        else
        {
            const bool strokes = id.step == calib::Step::openShort || id.step == calib::Step::openStaccato;
            progressText = juce::String (prog.notes) + " von " + juce::String (goal.notes) + (strokes ? U (" Strichen") : U (" T\xc3\xb6nen"));
        }
        nameLine (g, U ("Fortschritt"), progressText, { kRightX, kProgressY, kRightW, kNameH }, prog.done ? colour::emerald : colour::silver);
        drawBar (g, juce::Rectangle<int> (kRightX, kBarY, kRightW, kBarH).toFloat(), prog.fraction,
                 prog.done ? colour::emerald : colour::crimson);
    }

    // the hint: device restarted, clipping, wrong string, too quiet, tuning, too little detected
    const auto hint = session.hint();
    if (hint.isNotEmpty())
    {
        g.setFont (font (12.5f));
        g.setColour (colour::problem);
        g.drawFittedText (hint, kRightX, kHintY, kRightW, kHintH, juce::Justification::topLeft, 2, 1.0f);
    }

    // the camera, while it runs
    if (session.cameraAtStart && ! quiet)
    {
        const bool seen = session.lastCameraSeen >= 0.0 && juce::Time::getMillisecondCounterHiRes() - session.lastCameraSeen < 500.0;
        g.setColour (seen ? colour::emerald : colour::crimson);
        g.fillEllipse ((float) kRightX + 1.0f, (float) kCameraY + 5.0f, 8.0f, 8.0f);
        g.setFont (font (12.5f));
        g.setColour (colour::secondary);
        g.drawText (seen ? U ("Kamera: Schnecke erkannt") : U ("Kamera: Schnecke nicht im Bild"),
                    kRightX + 16, kCameraY, kRightW - 16, kNameH, juce::Justification::centredLeft, true);
    }

    // what this step measures (the spec's "Messziel")
    g.setFont (font (12.0f));
    g.setColour (colour::tertiary);
    g.drawFittedText (U ("Gemessen wird: ") + U (calib::stepTarget (id.step)), kRightX, kTargetY, kRightW, kTargetH,
                      juce::Justification::bottomLeft, 3, 1.0f);
}

void CalibrationWizard::paintOverChildren (juce::Graphics& g)
{
    // the measured noise floor at the live gain, as a grey tick on the level meter
    if (! meter.isVisible())
        return;
    float noise = -120.0f;
    {
        const std::lock_guard<std::mutex> lockGuard (session.lock);
        noise = session.noiseFloor;
    }
    if (noise < -119.0f)
        return;
    const float db = noise + session.before.inputGainDb;
    const auto r = meter.getBounds().toFloat();
    const float x = r.getX() + juce::jlimit (0.0f, 1.0f, (db - kMeterLowDb) / (kMeterHighDb - kMeterLowDb)) * r.getWidth();
    g.setColour (colour::tertiary);
    g.fillRect (std::round (x) - 0.5f, r.getCentreY() - 5.0f, 1.0f, 10.0f);
}

void CalibrationWizard::paintAnalysis (juce::Graphics& g)
{
    const float done = session.analysisProgress();
    juce::String phase;
    switch (session.analysisPhase())
    {
        case 0:  phase = U ("Erkennung wird eingemessen \xe2\x80\xa6"); break;
        case 1:  phase = U ("Harmonizer wird eingemessen \xe2\x80\xa6"); break;
        default: phase = U ("Bericht wird vorbereitet \xe2\x80\xa6"); break;
    }

    const int barW = 400;
    const int x = (getWidth() - barW) / 2;
    g.setFont (font (14.0f));
    g.setColour (colour::text);
    g.drawText (phase, x, 206, barW, 22, juce::Justification::centred, false);
    drawBar (g, juce::Rectangle<int> (x, 238, barW, 8).toFloat(), done, colour::crimson);

    juce::String eta = U ("einen Moment \xe2\x80\xa6");
    if (etaSeconds >= 0.0f)
        eta = U ("noch etwa ") + juce::String (juce::jmax (5, (int) std::ceil (etaSeconds / 5.0f) * 5)) + " s";
    g.setFont (font (12.5f));
    g.setColour (colour::secondary);
    g.drawText (eta, x, 254, barW, 20, juce::Justification::centred, false);

    g.setColour (colour::tertiary);
    g.drawFittedText (U ("Alle Aufnahmen laufen noch einmal durch dieselbe Erkennung, die beim Spielen arbeitet, mit "
                         "verschiedenen Werten. Gespeichert wird noch nichts."),
                      x - 60, 300, barW + 120, 40, juce::Justification::centredTop, 2, 1.0f);
}

void CalibrationWizard::paintResult (juce::Graphics& g)
{
    const auto* r = session.result();
    if (r == nullptr || ! r->ok || session.mode() != Mode::professional || ! session.exportStarted)
        return;

    // the Profimodus report: being written, where it is, or why not
    const int textRight = revealButton.isVisible() ? revealButton.getX() - 12 : (keepButton.isVisible() ? keepButton.getX() - 12 : kRight);
    const juce::Rectangle<int> line (kMargin, kReportY, textRight - kMargin, kReportH);
    g.setFont (font (12.5f));

    if (! session.exportDone.load (std::memory_order_acquire))
    {
        g.setColour (colour::secondary);
        g.drawText (U ("Bericht wird geschrieben \xe2\x80\xa6 ") + juce::String (juce::roundToInt (session.exportProgress.load() * 100.0f)) + " %",
                    line, juce::Justification::centredLeft, true);
        return;
    }

    const auto folder = session.reportFolder();
    if (folder.isEmpty())
    {
        g.setColour (colour::problem);
        g.drawFittedText (U ("Bericht lie\xc3\x9f sich nicht schreiben: ") + U (session.exportError), line, juce::Justification::centredLeft, 2, 1.0f);
        return;
    }

    g.setColour (colour::secondary);
    const auto label = U ("Bericht: ");
    g.drawText (label, line, juce::Justification::centredLeft, false);
    const int labelW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12.5f), label));
    g.setColour (session.exportFallback ? colour::problem : colour::silver);
    g.drawText (homeShortened (folder) + (session.exportFallback ? U (" (Schreibtisch nicht erlaubt)") : juce::String()),
                line.withTrimmedLeft (labelW), juce::Justification::centredLeft, true);
}
