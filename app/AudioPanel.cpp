#include "Language.h"
#include "AudioPanel.h"

#include "Brand.h"
#include "DescribedMenu.h"
#include "OutputRouting.h"
#include "Theme.h"
#include "HallPresets.h"

namespace
{
    constexpr int kMargin = 16;
    constexpr int kContentW = AudioPanel::kWidth - 2 * kMargin;     // 728

    // Header: heading and info line on the left, the main switch on the right.
    constexpr int kHeadingY = 14, kHeadingH = 20;
    constexpr int kInfoY = 36, kInfoH = 16;
    constexpr int kSwitchW = 96, kSwitchH = 26;
    constexpr int kMainSwitchY = 20;                                   // centred on the two lines
    constexpr int kTopSepY = 64;

    // The routing band (2.1): names, then device box, pair box and the wet switch; the clock hint below.
    constexpr int kRouteNameY = 76, kRouteControlY = 96, kBoxH = 24;
    constexpr int kDeviceX = kMargin, kDeviceW = 340;
    constexpr int kPairX = 372, kPairW = 120;
    constexpr int kWetX = 508, kWetW = 236, kWetY = 95;
    constexpr int kHintY = 128, kHintH = 30;
    constexpr int kRouteSepY = 166;
    static_assert (kWetX + kWetW == kMargin + kContentW, "the routing band ends at the right margin");

    // Two columns: the curves on the left, everything else on the right (2.0's, 102 px lower).
    constexpr int kShift = 102;
    constexpr int kColumnsY = 76 + kShift, kColumnsBottom = 700 - kMargin;   // 178 .. 684 (2.4: the EQ band below)
    constexpr int kLeftW = 440, kColumnGap = 24;
    constexpr int kRightX = kMargin + kLeftW + kColumnGap;             // 480
    constexpr int kRightW = AudioPanel::kWidth - kMargin - kRightX;   // 264
    // 2.2: three curves (formant, high-cut, level per string)
    constexpr int kEditorGap = 10;
    constexpr int kEditorH = (kColumnsBottom - kColumnsY - 2 * kEditorGap) / 3;   // 142
    static_assert (kEditorH >= CurveEditor::kMinHeight, "the three curve editors fit");

    // Right column: name lines with the control below. 2.2: output level and trim at the top.
    constexpr int kNameH = 18;
    constexpr int kRowOffset = 22;                       // a switch row below its name line
    constexpr int kSliderOffset = 20, kSliderH = 24;     // a slider below its name line
    constexpr int kTopY = kColumnsY + 2;                 // centred on the curves' titles
    constexpr int kSep1Y = kTopY + 116;                  // 296: under the trim
    constexpr int kDropY = kSep1Y + 10;                  // switch row 328 .. 354
    // trim under the level | ensemble, coupling, 2.3: pitch smoothing (under the coupling), spread
    constexpr int kBlockY[] = { kTopY + 58, kTopY, kDropY + 62, kDropY + 120, kDropY + 236, kDropY + 178 };
    constexpr int kSep2Y = kBlockY[4] + kSliderOffset + kSliderH + 14;   // 600 (2.3: the spread is the lowest block)
    constexpr int kApplyY = kSep2Y + 10;                 // the name line; the button 574 .. 600
    constexpr int kApplyW = 264, kApplyH = 26;
    constexpr int kLampSize = 10, kLampX = kRightX + 192;   // the clip lamp on the trim's name line
    static_assert (kApplyY + kRowOffset + kApplyH <= kColumnsBottom, "the last control ends inside the columns");

    // 2.4: the piezo EQ band under the columns: two sliders on the left, the string / position on the right
    constexpr int kEqSepY = kColumnsBottom + 8;           // 692
    constexpr int kEqNameY = kEqSepY + 10;                // 702; the sliders 722 .. 746
    constexpr int kEqBlockW = (kLeftW - kColumnGap) / 2;  // 208
    constexpr int kEqBlockX[] = { kMargin, kMargin + kEqBlockW + kColumnGap };
    static_assert (kEqNameY + kSliderOffset + kSliderH <= AudioPanel::kHeight - kMargin, "the EQ band ends inside the margin");
    static_assert (kBlockY[0] + kSliderOffset + kSliderH < kSep1Y && kDropY + kRowOffset + 26 < kBlockY[2],
                   "trim, level and drop-voicing do not touch");

    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    // The real minus sign and the infinity sign, as strings so digits after them are no hex digits.
    const juce::String& minus()
    {
        static const juce::String m = U ("\xe2\x88\x92");
        return m;
    }

    const juce::String& minusInfinity()
    {
        static const juce::String m = U ("\xe2\x88\x92\xe2\x88\x9e");
        return m;
    }

    // Decimal comma: 1.5 -> "1,5".
    juce::String oneDecimal (double v)
    {
        return juce::String (v, 1).replaceCharacter ('.', ',');
    }

    juce::String formatPercent (float share)
    {
        return juce::String (juce::roundToInt (share * 100.0f)) + " %";
    }

    // 2000 -> "2 kHz", 3500 -> "3,5 kHz"; from 10 kHz in whole kilohertz.
    juce::String formatKilohertz (float hz)
    {
        const int tenths = juce::roundToInt (hz / 100.0f);
        if (tenths >= 100 || tenths % 10 == 0)
            return juce::String (juce::roundToInt (hz / 1000.0f)) + " kHz";
        return juce::String (tenths / 10) + "," + juce::String (tenths % 10) + " kHz";
    }

    //==========================================================================
    const char* const kMainTip =
        "Spielt die Harmoniestimmen zus\xc3\xa4tzlich mit dem eigenen Klang der Geige: Das Eingangssignal wird in der "
        "Tonh\xc3\xb6he verschoben und \xc3\xbc" "ber den Audio-Ausgang ausgegeben, die Geige selbst bleibt in der Mitte. "
        "Es gelten Tonart, Voicing und Harmonie-Modus der Harmonie; die Harmonie muss daf\xc3\xbc" "r eingeschaltet sein. "
        "Die Stimmen kommen etwa eine halbe Schwingung des gespielten Tons sp\xc3\xa4ter (unter 2 ms in hohen Lagen, bis "
        "12 ms auf der tiefsten Saite), dazu die Ensemble-Entkopplung.";

    const char* const kFormantTip =
        "Formantkorrektur \xc3\xbc" "ber der gespielten Tonh\xc3\xb6he: wie viel Korpusklang die Harmoniestimmen "
        "behalten. 100 %: Der Klangk\xc3\xb6rper bleibt, wo er ist, hohe Stimmen klingen warm statt nach "
        "\xe2\x80\x9eMickymaus\xe2\x80\x9c. 0 %: Er wandert mit der Tonh\xc3\xb6he. Standard: G- und D-Saite 5 bis 20 % "
        "(nat\xc3\xbc" "rlicher Holzklang und Bogenstrich), ab A4 steigend, E-Saite 75 bis 95 %. Klingen hohe Stimmen "
        "schrill: die Kurve rechts anheben.";

    const char* const kFormantStandardTip =
        "Setzt die Formantkurve auf den Standard zur\xc3\xbc" "ck: G- und D-Saite 5 bis 20 %, ab A4 steigend, "
        "E-Saite 75 bis 95 %.";

    const char* const kHiCutTip =
        "High-Cut \xc3\xbc" "ber der gespielten Tonh\xc3\xb6he: ein Tiefpass (12 dB pro Oktave) nur auf den "
        "Harmoniestimmen, die Geige beh\xc3\xa4lt ihre volle Brillanz. Standard: G- und D-Saite 8 bis 6 kHz, ab E5 "
        "3,5 bis 2,5 kHz. Kratzen die Stimmen: senken; klingen sie dumpf: anheben.";

    const char* const kHiCutStandardTip =
        "Setzt die High-Cut-Kurve auf den Standard zur\xc3\xbc" "ck: G- und D-Saite 8 bis 6 kHz, ab E5 3,5 bis 2,5 kHz.";

    const char* const kDropTip =
        "Drop-Voicing: In Akkorden ab drei T\xc3\xb6nen, gespielt ab A4 (A- und E-Saite), klingt die h\xc3\xb6" "chste "
        "Harmoniestimme eine Oktave tiefer, im Register von Bratsche und Cello. Das gibt ein warmes Fundament statt "
        "schriller Cluster \xc3\xbc" "ber der Melodie. Standard: An. Aus, wenn die Stimmen bewusst \xc3\xbc" "ber der "
        "Geige liegen sollen.";

    const char* const kEnsembleTip =
        "Ensemble-Entkopplung (Humanize): Bei 100 % kommt jede Harmoniestimme etwas sp\xc3\xa4ter (Stimme 1: 8 bis "
        "12 ms, Stimme 2: 16 bis 22 ms usw.) und schwebt langsam um 4 bis 6 Cent (0,2 bis 0,5 Hz), f\xc3\xbc" "r jeden "
        "Akkord neu gew\xc3\xa4hlt. So klingen die Stimmen wie Mitspieler statt wie ein Effekt, ohne Kammfilter und "
        "Phasing gegen die Geige. 0 %: Die Stimmen kommen so fr\xc3\xbc" "h wie m\xc3\xb6glich. Standard 100 %. Weniger "
        "f\xc3\xbc" "r einen engeren, pr\xc3\xa4zisen Satz, etwa bei schnellen Passagen. Doppelklick: Standard.";

    const char* const kCouplingTip =
        "Vibrato-Kopplung: wie stark die Harmoniestimmen deinem Vibrato und deiner Intonation folgen. 100 %: Sie "
        "bewegen sich genau mit der Geige. 0 %: Sie bleiben ruhig auf dem temperierten Ton, ein ruhiger "
        "Streicherteppich unter einem breiten Solo-Vibrato. Standard 100 %. Doppelklick: Standard.";

    // 2.3
    const char* const kSmoothingTip =
        "Tonh\xc3\xb6hen-Gl\xc3\xa4ttung: Wie ruhig die Harmoniestimmen in der Tonh\xc3\xb6he bleiben. Die Stimmen folgen der Geige von "
        "selbst; die Korrektur zur temperierten Stimmung (nach der Vibrato-Kopplung) wird hier gegl\xc3\xa4ttet "
        "(bis 150 ms bei 100 %). Kleines Zittern der Erkennung verschwindet, das Vibrato klingt nat\xc3\xbcrlicher mit, "
        "die Intonation wird weiter korrigiert. Neue T\xc3\xb6ne werden sofort \xc3\xbc" "bernommen. Auch bei 0 % bleiben 5 ms Gl\xc3\xa4ttung. Geh\xc3\xb6rt zum Sound-Preset.";
    // 2.4
    const char* const kPiezoTameTip =
        "Piezo Harshness Tame: Ein mitlaufender Glockenfilter senkt die schrillen Piezo-Resonanzen zwischen 2,8 und "
        "4,2 kHz \xe2\x80\x93 je heller Saite und Bogenstrich, desto mehr (bei 100 % bis \xe2\x88\x92" "9 dB auf der E-Saite). Auf hohen, "
        "obertonreichen T\xc3\xb6nen senkt er au\xc3\x9f" "erdem sanft die H\xc3\xb6hen ab 6,5 kHz (bis \xe2\x88\x92" "6 dB); die tiefen Saiten "
        "bleiben unber\xc3\xbchrt. Wirkt nur auf den Audio-Ausgang (Geige und Harmoniestimmen), nie auf die Tonerkennung. "
        "0 % = aus. Standard 65 %. Geh\xc3\xb6rt zum Sound-Preset. Doppelklick: Standard.";
    const char* const kPresenceTip =
        "Low-String Presence: hebt auf den tiefen Saiten (G, C, F, B) den Bereich 1,8 bis 2,8 kHz an, bis zu diesem Wert, "
        "damit sie neben den hellen Saiten nicht dumpf klingen; auf den hohen Saiten wirkt es nicht. Nur Audio-Ausgang. "
        "0 dB = aus. Standard +2 dB. Geh\xc3\xb6rt zum Sound-Preset. Doppelklick: Standard.";
    const char* const kEstimateTip =
        "Gesch\xc3\xa4tzte Saite und Lage des gespielten Tons, nach der sich der Piezo-EQ richtet: Derselbe Ton klingt in "
        "der 3. Lage auf der tieferen Saite w\xc3\xa4rmer als in der 1. Lage auf der n\xc3\xa4" "chsth\xc3\xb6heren. Mit dem "
        "Klang-Fingerabdruck aus dem Einmessen (1. und 3. Lage) vergleicht VioLogic den Klang, sonst sch\xc3\xa4tzt es aus "
        "der Tonh\xc3\xb6he und den letzten T\xc3\xb6nen. Nur bei eingeschaltetem Harmonizer.";

    /** "D-Saite" for an open note, as the calibration names the strings (B = B-flat). */
    juce::String stringNameOf (int open)
    {
        switch (open)
        {
            case 76: return "E-Saite";
            case 69: return "A-Saite";
            case 62: return "D-Saite";
            case 55: return "G-Saite";
            case 48: return "C-Saite";
            case 41: return "F-Saite";
            case 34: return "B-Saite";
            default: return {};
        }
    }

    const char* const kSpreadTip =
        "Stereo-Panorama: verteilt die Harmoniestimmen abwechselnd nach links und rechts, jede an ihren eigenen Platz; "
        "die Geige bleibt in der Mitte. 35 %: Die \xc3\xa4u\xc3\x9f" "eren Stimmen liegen bei 35 % links und rechts. "
        "0 %: alles in der Mitte, etwa f\xc3\xbc" "r eine Mono-Anlage. Standard 35 %. Doppelklick: Standard.";

    const char* const kLevelTip =
        "Harmonie-Pegel: die Lautst\xc3\xa4rke der Harmoniestimmen gegen\xc3\xbc" "ber der Geige, von aus (ganz links) "
        "bis +6 dB. Standard 0 dB: so laut wie die Geige. Leiser, wenn die Stimmen die Melodie zudecken. "
        "Doppelklick: Standard.";

    // 2.2
    const char* const kTrimTip =
        "Harmonizer-Eingang (Trim): der Pegel des Geigensignals, bevor der Harmonizer daraus die Stimmen macht, "
        "\xe2\x88\x92" "24 bis +12 dB. Wirkt nur auf die Harmoniestimmen; die Verst\xc3\xa4rkung f\xc3\xbcr die MIDI-Erkennung "
        "bleibt, wie sie ist. Leuchtet die rote Lampe bei kr\xc3\xa4" "ftigem Spiel, den Trim senken. Standard 0 dB. "
        "Doppelklick: Standard.";

    const char* const kClipTip =
        "Clip-Anzeige: leuchtet rot, wenn der Harmonizer-Eingang nach dem Trim \xc3\xbc" "bersteuert. Dann klingen die "
        "Stimmen verzerrt: den Trim senken.";

    const char* const kLevelCurveTip =
        "Pegel je Saite: die Lautst\xc3\xa4rke der Harmoniestimmen je nach gespielter Saite, zus\xc3\xa4tzlich zum "
        "Harmonie-Pegel, \xe2\x88\x92" "24 bis +12 dB. Gleicht aus, dass der Tonabnehmer manche Saiten lauter abnimmt als "
        "andere; das Einmessen setzt die Punkte. Jede Saite hat einen eigenen Punkt (Ring: noch nicht gesetzt, ziehen "
        "setzt ihn). Geh\xc3\xb6rt zum Geigen-Preset und bleibt beim Wechsel des Sound-Presets. Standard: 0 dB \xc3\xbc" "berall.";

    const char* const kLevelCurveStandardTip =
        "Setzt den Pegel je Saite zur\xc3\xbc" "ck: 0 dB auf allen Saiten.";

    /** "+3 dB", "0 dB", "-6,5 dB" (real minus; whole values without the decimal, so the axis labels fit). */
    juce::String formatDecibel (float db)
    {
        const int tenths = juce::roundToInt (db * 10.0f);
        if (tenths == 0)
            return "0 dB";
        const auto whole = juce::String (std::abs (tenths) / 10);
        const auto text = (std::abs (tenths) % 10 == 0 ? whole : whole + "," + juce::String (std::abs (tenths) % 10)) + " dB";
        return (tenths > 0 ? juce::String ("+") : U ("\xe2\x88\x92")) + text;
    }

    const char* const kWetTip =
        "Nur Stimmen und Effekte, kein Direktton. So kannst du die Geige separat in MainStage abhören. "
        "Das gilt für alle Presets. Läuft nur der Solo-Effekt bei ausgeschaltetem Harmonizer, bleibt der Direktton immer aus.";

    // spec 6, verbatim: the device box and the pair box
    const char* const kOutputTip =
        "W\xc3\xa4hle hier das Audio-Interface (oder einen virtuellen Audio-Bus wie BlackHole 2ch) und das "
        "Ausgangs-Kanalpaar, \xc3\xbc" "ber das die erzeugten Harmoniestimmen an MainStage oder dein Mischpult "
        "ausgegeben werden.";

    const char* const kAutomaticDescription =
        "Wie bisher: Der Standard-Ausgang von macOS wird ge\xc3\xb6" "ffnet, sobald der Harmonizer an ist.";

    const char* const kApplyTip =
        "\xc3\x9c" "bertr\xc3\xa4gt die Formant- und High-Cut-Kurve, den Harmonie-Pegel und den Harmonizer-Eingang (Trim) "
        "dieses Fensters in alle gespeicherten Presets. Ihre \xc3\xbc" "brigen Einstellungen bleiben, wie sie sind. Vorher wird nachgefragt.";

    const char* const kClockDetailTip =
        "VioLogic gleicht die beiden Taktgeber schon selbst aus (Drift-Korrektur von macOS). Ein eigenes "
        "Aggregate-Device ist trotzdem besser: Du legst fest, welches Ger\xc3\xa4t den Takt vorgibt, und MainStage "
        "kann dasselbe Ger\xc3\xa4t benutzen.";

    /** The clock hint with these device names. */
    juce::String clockText (const juce::String& in, const juce::String& out)
    {
        return U ("Eingang (\xe2\x80\x9e") + in + U ("\xe2\x80\x9c) und Ausgang (\xe2\x80\x9e") + out
             + U ("\xe2\x80\x9c) sind verschiedene Ger\xc3\xa4te: Ihre Taktgeber laufen auseinander. Empfohlen: in "
                  "\xe2\x80\x9e" "Audio-MIDI-Setup\xe2\x80\x9c ein Aggregate-Device mit Drift-Korrektur anlegen und es hier "
                  "und unter \xe2\x80\x9e" "Einstellungen\xe2\x80\x9c w\xc3\xa4hlen.");
    }

    /** A device name cut with an ellipsis to at most `width` px in this font. */
    juce::String shortened (const juce::String& name, const juce::Font& f, float width)
    {
        if (juce::GlyphArrangement::getStringWidth (f, name) <= width)
            return name;
        const auto ellipsis = U ("\xe2\x80\xa6");
        auto cut = name;
        while (cut.isNotEmpty() && juce::GlyphArrangement::getStringWidth (f, cut.trimEnd() + ellipsis) > width)
            cut = cut.dropLastCharacters (1);
        return cut.trimEnd() + ellipsis;
    }

    /** Channel names that say nothing beyond the number ("Output 3 \xc2\xb7 Output 4") are not shown. */
    bool sayNothing (const juce::String& channelNames)
    {
        for (auto part : juce::StringArray::fromTokens (channelNames, U ("\xc2\xb7"), {}))
        {
            part = part.trim();
            const auto word = part.upToLastOccurrenceOf (" ", false, false).trim();
            const auto number = part.fromLastOccurrenceOf (" ", false, false);
            const bool generic = (word.equalsIgnoreCase ("Output") || word.equalsIgnoreCase ("Out") || word.equalsIgnoreCase ("Ausgang"))
                              && number.containsOnly ("0123456789") && number.isNotEmpty();
            if (! generic && part.isNotEmpty())
                return false;
        }
        return true;
    }
}

//==============================================================================
AudioPanel::Switch::Switch (int radioGroup, const juce::String& tip)
{
    for (auto* b : { &offButton, &onButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (radioGroup);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (tip);
        row.add (*b);
    }
    offButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    onButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    setSwitchStyle (row, SwitchStyle::status);
}

void AudioPanel::Switch::set (bool on)
{
    onButton.setToggleState (on, juce::dontSendNotification);
    offButton.setToggleState (! on, juce::dontSendNotification);
}

//==============================================================================
void AudioPanel::setupBlock (Block& b, const juce::String& label, Kind kind, double low, double high, double step,
                             double defaultValue, const juce::String& tip)
{
    b.label = label;
    b.kind = kind;

    auto& s = b.slider;
    s.setSliderStyle (juce::Slider::LinearHorizontal);
    s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    s.setRange (low, high, step);
    s.setDoubleClickReturnValue (true, defaultValue);
    s.setWantsKeyboardFocus (false);
    s.setTooltip (tip);
    s.onValueChange = [this] { changed(); };
    addAndMakeVisible (s);
}

AudioPanel::AudioPanel (const Values& v, const juce::String& info)
    : current (v),
      outputInfo (info),
      hallSwitch (4, U ("Sendet die ausgewählten Audio-Stimmen in einen diffusen Stereo-Hall. Für MIDI sendet Mix den Hallanteil über CC 91.")),
      grainSwitch (5, U ("Schichtet kurze Klangstücke übereinander. Für MIDI erzeugt der Effekt zusätzliche, kurze Noten.")),
      octaveSwitch (6, U ("Nur Oktavsprünge erhalten die Tonklassen aller Stimmen, auch bei wechselnder Auto-Scale. Aus erlaubt zusätzlich Quinten.")),
      gateSwitch (7, U ("Dämpft Kratzen und Griffgeräusche vor dem Audio-Harmonizer. Die trockene Geige und MIDI bleiben unverändert.")),
      rumbleSwitch (8, U ("Filtert tiefe Griff- und Korpusgeräusche unterhalb der tiefsten Saite.")),
      onSwitch (1, U (kMainTip)),
      dropSwitch (2, U (kDropTip)),
      dryKillSwitch (3, U (kWetTip)),
      formantEditor (U ("Formantkorrektur (Korpus)"), vm::curve::kFormantLow, vm::curve::kFormantHigh, false, formatPercent),
      hiCutEditor (U ("High-Cut (Wet)"), vm::curve::kHiCutLowHz, vm::curve::kHiCutHighHz, true, formatKilohertz),
      levelEditor (U ("Pegel je Saite"), vm::curve::kLevelLowDb, vm::curve::kLevelHighDb, false, formatDecibel)
{
    formantEditor.setDefaultCurve (vm::curve::defaultFormant(), U (kFormantStandardTip));
    hiCutEditor.setDefaultCurve (vm::curve::defaultHiCut(), U (kHiCutStandardTip));
    levelEditor.setDefaultCurve (vm::curve::defaultLevel(), U (kLevelCurveStandardTip));
    levelEditor.setValueTicks ({ -24.0f, -12.0f, 0.0f, 12.0f });
    formantEditor.setTooltip (U (kFormantTip) + " " + CurveEditor::mouseHelp());
    hiCutEditor.setTooltip (U (kHiCutTip) + " " + CurveEditor::mouseHelp());
    levelEditor.setTooltip (U (kLevelCurveTip) + " " + CurveEditor::mouseHelp());

    // The editors sanitise what they are given; from here on the panel reports their curves.
    formantEditor.setCurve (current.formant);
    hiCutEditor.setCurve (current.hiCut);
    levelEditor.setCurve (current.level);
    current.formant = formantEditor.getCurve();
    current.hiCut = hiCutEditor.getCurve();
    current.level = levelEditor.getCurve();

    for (auto* e : { &formantEditor, &hiCutEditor, &levelEditor })
    {
        e->setInstrument (current.lowestNote);
        e->onChange = [this] (const vm::Curve&) { changed(); };
        addAndMakeVisible (*e);
    }

    setupBlock (blocks[0], U ("Harmonizer-Eingang (Trim)"), decibel, -24.0, 12.0, 0.5, 0.0, U (kTrimTip));
    setupBlock (blocks[1], U ("Harmonie-Pegel (Ausgang)"), decibel, -60.0, 6.0, 0.5, 0.0, U (kLevelTip));
    setupBlock (blocks[2], U ("Ensemble-Entkopplung"), percent, 0.0, 100.0, 1.0, 100.0, U (kEnsembleTip));
    setupBlock (blocks[3], U ("Vibrato-Kopplung"), percent, 0.0, 100.0, 1.0, 100.0, U (kCouplingTip));
    setupBlock (blocks[4], U ("Stereo-Panorama"), percent, 0.0, 100.0, 1.0, 35.0, U (kSpreadTip));
    setupBlock (blocks[5], U ("Tonh\xc3\xb6hen-Gl\xc3\xa4ttung"), percent, 0.0, 100.0, 1.0, 0.0, U (kSmoothingTip));   // 2.3

    blocks[0].slider.setValue (current.harmonyTrimDb, juce::dontSendNotification);
    blocks[1].slider.setValue (current.harmonyGainDb, juce::dontSendNotification);
    blocks[2].slider.setValue (current.ensemble * 100.0, juce::dontSendNotification);
    blocks[3].slider.setValue (current.vibratoCoupling * 100.0, juce::dontSendNotification);
    blocks[4].slider.setValue (current.stereoSpread * 100.0, juce::dontSendNotification);
    blocks[5].slider.setValue (current.pitchSmoothing * 100.0, juce::dontSendNotification);   // 2.3

    // 2.4: the piezo EQ
    setupBlock (eqBlocks[0], U ("Piezo Harshness Tame"), percent, 0.0, 100.0, 1.0, 65.0, U (kPiezoTameTip));
    setupBlock (eqBlocks[1], U ("Low-String Presence"), decibel, 0.0, 6.0, 0.5, 2.0, U (kPresenceTip));
    eqBlocks[0].slider.setValue (current.piezoTame * 100.0, juce::dontSendNotification);
    eqBlocks[1].slider.setValue (current.lowPresenceDb, juce::dontSendNotification);
    estimateTip.setTooltip (U (kEstimateTip));
    addAndMakeVisible (estimateTip);

    clipLamp.setTooltip (U (kClipTip));
    addAndMakeVisible (clipLamp);

    onSwitch.set (current.on);
    dropSwitch.set (current.dropVoicing);
    dryKillSwitch.row.setComponentID ("wetOnly");
    dryKillSwitch.onButton.setComponentID ("wetOn");
    dryKillSwitch.set (current.dryKill);
    for (auto* s : { &onSwitch, &dropSwitch, &dryKillSwitch })
    {
        addAndMakeVisible (s->row);
        s->offButton.onClick = [this] { changed(); };
        s->onButton.onClick = [this] { changed(); };
    }

    // The routing band: what the user chooses goes to MainComponent, which opens it and answers
    // with setOutput().
    for (auto* box : { &deviceBox, &pairBox })
    {
        box->setWantsKeyboardFocus (false);
        box->setTooltip (U (kOutputTip));
        box->onChange = [this] { outputChosen(); };
        addAndMakeVisible (*box);
    }
    addAndMakeVisible (clockHint);

    applyAllButton.setButtonText (U ("Auf alle Presets anwenden \xe2\x80\xa6"));
    applyAllButton.setTooltip (U (kApplyTip));
    applyAllButton.setWantsKeyboardFocus (false);
    applyAllButton.onClick = [this] { if (onApplyToAllPresets) onApplyToAllPresets(); };
    addAndMakeVisible (applyAllButton);

    setupEffects();
    showPage (Page::sound);
    showOutput();
    showEnabledState();
    setOpaque (true);   // it fills its window; the curves' live line repaints often
    setSize (kWidth, kHeight);
}

void AudioPanel::setOutputInfo (const juce::String& text, bool isProblem)
{
    if (text == outputInfo && isProblem == outputIsProblem)
        return;

    outputInfo = text;
    outputIsProblem = isProblem;
    repaint (kMargin, kInfoY, kContentW, kInfoH);
}

void AudioPanel::setPlayhead (float midiNote)
{
    formantEditor.setPlayhead (midiNote);
    hiCutEditor.setPlayhead (midiNote);
    levelEditor.setPlayhead (midiNote);
}

void AudioPanel::setClip (bool clipped)
{
    clipLamp.set (clipped);
}

// 2.4
void AudioPanel::setStringEstimate (int openNote, int position, bool compared)
{
    if (openNote == estimateOpen && position == estimatePosition && compared == estimateCompared)
        return;
    estimateOpen = openNote;
    estimatePosition = position;
    estimateCompared = compared;
    repaint (kRightX, kEqNameY, kRightW, kSliderOffset + kSliderH);
}

juce::String AudioPanel::estimateText() const
{
    const auto name = stringNameOf (estimateOpen);
    if (name.isEmpty() || estimatePosition <= 0)
        return U ("\xe2\x80\x93");
    const juce::String position = estimatePosition == 1 ? U ("1. Lage") : (estimatePosition == 3 ? U ("3. Lage") : U ("hohe Lage"));
    return name + " / " + position;
}

//==============================================================================
// 2.2: the clip lamp: red for 1.5 s after the input clipped, else a dark dot

void AudioPanel::ClipLamp::set (bool clipped)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (clipped)
        litUntil = now + 1500;
    const bool next = litUntil != 0 && now < litUntil;
    if (next != lit)
    {
        lit = next;
        repaint();
    }
}

void AudioPanel::ClipLamp::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (lit ? brand::colour::crimson : brand::colour::control);
    g.fillEllipse (r);
    g.setColour (lit ? brand::colour::crimson.brighter (0.3f) : brand::colour::separator);
    g.drawEllipse (r, 1.0f);
}

juce::String AudioPanel::valueText (const Block& b) const
{
    const double v = b.slider.getValue();

    switch (b.kind)
    {
        case percent:
            return juce::String (juce::roundToInt (v)) + " %";

        case decibel:
            if (b.slider.getMinimum() <= -59.0 && v <= b.slider.getMinimum() + 0.01)   // the level's "off" (not the trim, 2.2)
                return minusInfinity() + " dB";
            if (v < 0.0)
                return minus() + oneDecimal (-v) + " dB";
            return (v > 0.0 ? juce::String ("+") : juce::String()) + oneDecimal (v) + " dB";
    }
    return {};
}

/** Everything below the routing band is dimmed and locked while the harmonizer is off. */
void AudioPanel::setValues (const Values& v)
{
    onSwitch.set (v.on);
    dropSwitch.set (v.dropVoicing);
    dryKillSwitch.set (output.wetRequired || v.dryKill);

    if (v.formant != formantEditor.getCurve())
        formantEditor.setCurve (v.formant);
    if (v.hiCut != hiCutEditor.getCurve())
        hiCutEditor.setCurve (v.hiCut);
    if (v.level != levelEditor.getCurve())
        levelEditor.setCurve (v.level);
    for (auto* e : { &formantEditor, &hiCutEditor, &levelEditor })
        e->setInstrument (v.lowestNote);   // a profile switch changes the strings

    blocks[0].slider.setValue (v.harmonyTrimDb, juce::dontSendNotification);
    blocks[1].slider.setValue (v.harmonyGainDb, juce::dontSendNotification);
    blocks[2].slider.setValue (v.ensemble * 100.0, juce::dontSendNotification);
    blocks[3].slider.setValue (v.vibratoCoupling * 100.0, juce::dontSendNotification);
    blocks[4].slider.setValue (v.stereoSpread * 100.0, juce::dontSendNotification);
    blocks[5].slider.setValue (v.pitchSmoothing * 100.0, juce::dontSendNotification);   // 2.3
    eqBlocks[0].slider.setValue (v.piezoTame * 100.0, juce::dontSendNotification);   // 2.4
    eqBlocks[1].slider.setValue (v.lowPresenceDb, juce::dontSendNotification);

    current = v;
    refreshEffects();
    current.formant = formantEditor.getCurve();
    current.hiCut = hiCutEditor.getCurve();
    current.level = levelEditor.getCurve();
    showEnabledState();
    repaint();
}

void AudioPanel::showEnabledState()
{
    // The routing band (device, pair, wet) stays usable: it can be set up before the harmonizer is on.
    updateEffectAvailability();
    const bool on = current.on;
    formantEditor.setEnabled (on);
    hiCutEditor.setEnabled (on);
    levelEditor.setEnabled (on);
    clipLamp.setAlpha (on ? 1.0f : 0.5f);
    dropSwitch.row.setEnabled (on);
    applyAllButton.setEnabled (on);
    for (auto& b : blocks)
        b.slider.setEnabled (on);
    for (auto& b : eqBlocks)   // 2.4
        b.slider.setEnabled (on);
}

void AudioPanel::changed()
{
    current.on = onSwitch.isOn();
    current.formant = formantEditor.getCurve();
    current.hiCut = hiCutEditor.getCurve();
    current.level = levelEditor.getCurve();
    current.dropVoicing = dropSwitch.isOn();
    current.harmonyTrimDb = (float) blocks[0].slider.getValue();
    current.harmonyGainDb = (float) blocks[1].slider.getValue();
    current.ensemble = (float) (blocks[2].slider.getValue() / 100.0);
    current.vibratoCoupling = (float) (blocks[3].slider.getValue() / 100.0);
    current.stereoSpread = (float) (blocks[4].slider.getValue() / 100.0);
    current.pitchSmoothing = (float) (blocks[5].slider.getValue() / 100.0);   // 2.3
    current.piezoTame = (float) (eqBlocks[0].slider.getValue() / 100.0);       // 2.4
    current.lowPresenceDb = (float) eqBlocks[1].slider.getValue();
    if (! output.wetRequired)
        current.dryKill = dryKillSwitch.isOn();

    showEnabledState();
    repaint();

    if (onChange)
        onChange (current);
}

//==============================================================================
void AudioPanel::setOutput (const Output& o)
{
    output = o;
    haveOutput = true;
    dryKillSwitch.set (output.wetRequired || current.dryKill);
    dryKillSwitch.row.setEnabled (! output.wetRequired);
    for (auto* b : { &dryKillSwitch.offButton, &dryKillSwitch.onButton })
        b->setTooltip (output.wetRequired ? U ("BlackHole gibt Stimmen und Effekte aus. Die trockene Geige hörst du über MainStage.")
                                          : U (kWetTip));
    showOutput();
    repaint (kMargin, kInfoY, kContentW, kRouteSepY - kInfoY);
}

void AudioPanel::showOutput()
{
    // the device box: Automatisch, the devices, and a chosen one that is not connected
    lang::keepItems (deviceBox, 2, 1 + output.devices.size());
    lang::keepText (pairBox);
    deviceBox.clear (juce::dontSendNotification);
    const auto automatic = output.systemDefault.isNotEmpty() ? U ("Automatisch (") + output.systemDefault + ")"
                                                             : U ("Automatisch");
    addDescribedItem (deviceBox, 1, automatic, U (kAutomaticDescription));
    if (! output.devices.isEmpty())
        deviceBox.addSeparator();
    for (int i = 0; i < output.devices.size(); ++i)
        deviceBox.addItem (output.devices[i], i + 2);

    const int found = output.devices.indexOf (output.chosen);
    if (output.chosen.isEmpty())
        deviceBox.setSelectedId (1, juce::dontSendNotification);
    else if (found >= 0 && ! output.chosenMissing)
        deviceBox.setSelectedId (found + 2, juce::dontSendNotification);
    else
    {
        const int missingId = output.devices.size() + 2;
        deviceBox.addItem (output.chosen + U (" (nicht verbunden)"), missingId);
        deviceBox.setSelectedId (missingId, juce::dontSendNotification);
    }

    // the pair box: the pairs of the open device; without one only the stored pair, disabled
    pairBox.clear (juce::dontSendNotification);
    if (output.pairs.isEmpty())
    {
        const int stored = juce::jmax (0, output.pair);
        pairBox.addItem (routing::pairLabel (stored, 0), stored + 1);
        pairBox.setSelectedId (stored + 1, juce::dontSendNotification);
        pairBox.setEnabled (false);
    }
    else
    {
        for (int i = 0; i < output.pairs.size(); ++i)
        {
            const auto detail = output.pairDetails[i];
            if (detail.isNotEmpty() && ! sayNothing (detail))
                addDescribedItem (pairBox, i + 1, output.pairs[i], detail);
            else
                pairBox.addItem (output.pairs[i], i + 1);
        }
        pairBox.setSelectedId (juce::jlimit (0, output.pairs.size() - 1, output.pair) + 1, juce::dontSendNotification);
        pairBox.setEnabled (true);
    }

    clockHint.show (output.inputDevice, output.outputDevice, output.clocksDiffer,
                    output.chosen.isNotEmpty() && output.chosenMissing
                        ? U ("Ger\xc3\xa4t anschlie\xc3\x9f" "en oder einen anderen Ausgang w\xc3\xa4hlen.") : juce::String());
}

void AudioPanel::outputChosen()
{
    const int id = deviceBox.getSelectedId();
    juce::String device;
    if (id >= 2 && id - 2 < output.devices.size())
        device = output.devices[id - 2];
    else if (id >= 2)
        device = output.chosen;   // the one that is not connected, chosen again

    const int pair = output.pairs.isEmpty() ? output.pair : juce::jmax (0, pairBox.getSelectedId() - 1);
    if (device == output.chosen && pair == output.pair)
        return;

    // what is chosen until MainComponent answers with setOutput()
    output.chosen = device;
    output.pair = pair;
    if (onOutputChange)
        onOutputChange (device, pair);
}

juce::String AudioPanel::routingInfo (bool& isProblem) const
{
    isProblem = false;
    const bool solo = current.effects.fxAudioSolo && (current.effects.hallEnabled || current.effects.crazyGrains);
    const auto wet = ! current.on && solo ? U ("nur Solo-Effekte")
                   : output.wetRequired || current.dryKill ? U ("Stimmen und Effekte ohne Direktton")
                                                          : U ("Geige, Stimmen und Effekte");

    if (output.chosen.isNotEmpty() && output.chosenMissing)
    {
        isProblem = current.on || solo;
        // what to do about it stands in the two lines under the boxes (ClockHint)
        return U ("\xe2\x80\x9e") + output.chosen + U ("\xe2\x80\x9c ist nicht verbunden \xe2\x80\x93 die Harmoniestimmen sind stumm.");
    }

    if (output.outputDevice.isEmpty())
    {
        if (current.on || solo)
        {
            isProblem = true;
            return U ("Kein Audio-Ausgang. Oben ein Ausgabeger\xc3\xa4t w\xc3\xa4hlen.");
        }
        return U ("Ausgang: Automatisch \xe2\x80\x93 der Standard-Ausgang von macOS wird ge\xc3\xb6" "ffnet, sobald der Harmonizer an ist.");
    }

    const auto pair = juce::isPositiveAndBelow (output.pair, output.pairs.size()) ? output.pairs[output.pair]
                                                                                   : juce::String (routing::pairLabel (output.pair, 0));
    return "Ausgang: " + output.outputDevice + U ("  \xc2\xb7  ") + pair + U ("  \xc2\xb7  ") + wet;
}

//==============================================================================
AudioPanel::ClockHint::ClockHint()
{
    setInterceptsMouseClicks (true, false);   // for its tooltip
}

void AudioPanel::ClockHint::show (const juce::String& inputDevice, const juce::String& outputDevice, bool differ,
                                  const juce::String& noticeText)
{
    const bool clocks = differ && inputDevice.isNotEmpty() && outputDevice.isNotEmpty();
    if (inputDevice == input && outputDevice == output && clocks == on && noticeText == notice)
        return;
    input = inputDevice;
    output = outputDevice;
    on = clocks;
    notice = noticeText;
    update();
}

void AudioPanel::ClockHint::resized()
{
    update();
}

void AudioPanel::ClockHint::update()
{
    if (notice.isNotEmpty())
    {
        shown = notice;
        setTooltip ({});
    }
    else if (on)
    {
        // Two lines; long names are cut so the sentence stays whole. Each name gets half the room,
        // and what one does not need goes to the other.
        const auto f = brand::font (11.5f);
        const float room = (float) getWidth() * 2.0f * 0.93f - juce::GlyphArrangement::getStringWidth (f, clockText ({}, {}));
        const float wIn = juce::GlyphArrangement::getStringWidth (f, input), wOut = juce::GlyphArrangement::getStringWidth (f, output);
        float roomIn = juce::jmax (40.0f, room * 0.5f), roomOut = roomIn;
        if (wIn < roomIn)  roomOut += roomIn - wIn;
        if (wOut < roomOut && wIn > roomIn) roomIn += roomOut - wOut;
        shown = clockText (shortened (input, f, roomIn), shortened (output, f, roomOut));
        setTooltip (clockText (input, output) + "\n\n" + U (kClockDetailTip));
    }
    else
    {
        shown.clear();
        setTooltip ({});
    }
    repaint();
}

void AudioPanel::ClockHint::paint (juce::Graphics& g)
{
    if (shown.isEmpty())
        return;
    g.setColour (brand::colour::problem);
    g.setFont (brand::font (11.5f));
    g.drawFittedText (shown, getLocalBounds(), juce::Justification::topLeft, 2, 1.0f);
}

//==============================================================================
void AudioPanel::resized()
{
    tabRow.setBounds (178, 7, 442, 26);
    onSwitch.row.setBounds (kMargin + kContentW - kSwitchW, kMainSwitchY, kSwitchW, kSwitchH);

    deviceBox.setVisible (false);
    pairBox.setVisible (false);
    dryKillSwitch.row.setBounds (kWetX, kWetY, kSwitchW, kSwitchH);
    clockHint.setBounds (kMargin, kHintY, kContentW, kHintH);

    formantEditor.setBounds (kMargin, kColumnsY, kLeftW, kEditorH);
    hiCutEditor.setBounds (kMargin, kColumnsY + kEditorH + kEditorGap, kLeftW, kEditorH);
    levelEditor.setBounds (kMargin, kColumnsY + 2 * (kEditorH + kEditorGap), kLeftW, kEditorH);
    clipLamp.setBounds (kLampX, kBlockY[0] + (kNameH - kLampSize) / 2, kLampSize, kLampSize);

    dropSwitch.row.setBounds (kRightX, kDropY + kRowOffset, kSwitchW, kSwitchH);
    for (size_t i = 0; i < blocks.size(); ++i)
        blocks[i].slider.setBounds (kRightX, kBlockY[i] + kSliderOffset, kRightW, kSliderH);
    applyAllButton.setBounds (kRightX, kApplyY + kRowOffset, kApplyW, kApplyH);
    for (size_t i = 0; i < eqBlocks.size(); ++i)   // 2.4
        eqBlocks[i].slider.setBounds (kEqBlockX[i], kEqNameY + kSliderOffset, kEqBlockW, kSliderH);
    estimateTip.setBounds (kRightX, kEqNameY, kRightW, kSliderOffset + kSliderH);
}

void AudioPanel::paint (juce::Graphics& g)
{
    using namespace brand;

    g.fillAll (colour::window);

    g.setColour (colour::text);
    g.setFont (font (13.0f, true));
    g.drawText (lang::tr ("Audio-Harmonizer"), juce::Rectangle<int> (kMargin, kHeadingY, kContentW - kSwitchW - 16, kHeadingH),
                juce::Justification::centredLeft, false);

    // the info line: where the voices go, once the routing is known (2.1); before, what MainComponent said
    bool problem = outputIsProblem;
    const auto info = haveOutput && output.matrix.enabled
        ? U ("Vier Stereo-Busse · ") + output.outputDevice : haveOutput ? routingInfo (problem) : outputInfo;
    g.setFont (font (11.5f));
    g.setColour (problem ? colour::problem : colour::secondary);
    g.drawText (info, juce::Rectangle<int> (kMargin, kInfoY, kContentW - kSwitchW - 16, kInfoH),
                juce::Justification::centredLeft, true);

    // hairlines: under the header, under the routing band, between the columns, between the groups on the right
    g.setColour (colour::hairline);
    g.fillRect (kMargin, kTopSepY, kContentW, 1);
    g.fillRect (kMargin, kRouteSepY, kContentW, 1);


    g.setFont (font (13.0f));
    g.setColour (colour::silver);
    g.drawText (U ("Gerät und Kanalbelegung unter Einstellungen → Audio"),
                kDeviceX, kRouteControlY, kWetX - kDeviceX - 10, kBoxH, juce::Justification::centredLeft);
    g.drawText (U (output.wetRequired ? "Nur Wet (BlackHole)" : "Stimmen und Effekte (Wet)"), juce::Rectangle<int> (kWetX, kRouteNameY, kWetW, kNameH),
                juce::Justification::centredLeft, true);

    if (page != Page::sound)
    {
        drawEffects (g);
        return;
    }
    g.setColour (colour::hairline);
    g.fillRect (kMargin + kLeftW + kColumnGap / 2, kColumnsY, 1, kColumnsBottom - kColumnsY);
    g.fillRect (kRightX, kSep1Y, kRightW, 1);
    g.fillRect (kRightX, kSep2Y, kRightW, 1);
    g.fillRect (kMargin, kEqSepY, kContentW, 1);

    // Name lines, value on the right in silver; dimmed while the harmonizer is off.
    const float alpha = current.on ? 1.0f : 0.5f;
    const auto nameLine = [&g, alpha] (const juce::String& name, const juce::String& value, int top)
    {
        const juce::Rectangle<int> line (kRightX, top, kRightW, kNameH);

        g.setFont (font (12.5f));
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (lang::tr (name), line, juce::Justification::centredLeft, false);

        if (value.isNotEmpty())
        {
            g.setColour (colour::silver.withMultipliedAlpha (alpha));
            g.drawText (value, line, juce::Justification::centredRight, false);
        }
    };

    nameLine ("Drop-Voicing", {}, kDropY);
    for (size_t i = 0; i < blocks.size(); ++i)
        nameLine (blocks[i].label, valueText (blocks[i]), kBlockY[i]);
    nameLine ("Kurven und Pegel", {}, kApplyY);

    // 2.4: the piezo EQ band: the two sliders' name lines, and the string / position the EQ follows
    for (size_t i = 0; i < eqBlocks.size(); ++i)
    {
        const juce::Rectangle<int> line (kEqBlockX[i], kEqNameY, kEqBlockW, kNameH);
        g.setFont (font (12.5f));
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (lang::tr (eqBlocks[i].label), line, juce::Justification::centredLeft, false);
        g.setColour (colour::silver.withMultipliedAlpha (alpha));
        g.drawText (valueText (eqBlocks[i]), line, juce::Justification::centredRight, false);
    }
    const bool known = current.on && estimateOpen >= 0 && estimatePosition > 0;
    nameLine (U ("Saite / Lage (gesch\xc3\xa4tzt)"), known ? (estimateCompared ? U ("Klangvergleich") : U ("nach Tonh\xc3\xb6he")) : juce::String(),
              kEqNameY);
    g.setFont (font (14.0f, true));
    g.setColour ((known ? colour::text : colour::secondary).withMultipliedAlpha (alpha));
    g.drawText (known ? estimateText() : U ("\xe2\x80\x93"), juce::Rectangle<int> (kRightX, kEqNameY + kSliderOffset, kRightW, kSliderH),
                juce::Justification::centredLeft, true);
}

//==============================================================================
// Assign the two effects together, independently for audio and MIDI.
namespace
{
    constexpr int fxLeft = 16, fxRight = 396, fxWidth = 348;
    constexpr int fxTop = 178, hallTop = 220, fxStart = 254, fxRow = 48;
    constexpr bool vm::Settings::* targets[] {
        &vm::Settings::fxAudioSolo, &vm::Settings::fxAudioHarmony,
        &vm::Settings::fxMidiSolo, &vm::Settings::fxMidiHarmony
    };
    enum class Unit { pct, ms, sec, hz };
    struct FxField
    {
        const char* name;
        float vm::Settings::* member;
        double low, high, step;
        Unit unit;
        int x, y;
        const char* tip;
    };
    constexpr FxField fields[] {
        { "Dauer", &vm::Settings::hallDecaySec, 0.5, 8, 0.05, Unit::sec, fxLeft, fxStart,
          "Nachhallzeit bis zu einem Abfall um 60 dB. Hohe Frequenzen klingen je nach Dämpfung früher ab." },
        { "Mix", &vm::Settings::hallMix, 0, 100, 1, Unit::pct, fxLeft, fxStart + fxRow,
          "Hallanteil der ausgewählten Stimmen. Bei MIDI bestimmt der Wert den Hallanteil über CC 91." },
        { "Pre-Delay", &vm::Settings::hallPreDelayMs, 0, 100, 1, Unit::ms, fxLeft, fxStart + 2 * fxRow,
          "Wartezeit vor dem Hall. Ein kleiner Abstand lässt den Beginn des Strichs deutlich hörbar." },
        { "Dämpfung / High-Cut", &vm::Settings::hallHighCutHz, 1000, 16000, 50, Unit::hz, fxLeft, fxStart + 3 * fxRow,
          "Je niedriger der Wert, desto schneller verlieren sich die Höhen im Raum." },
        { "Diffusion", &vm::Settings::hallDiffusion, 0, 100, 1, Unit::pct, fxLeft, fxStart + 4 * fxRow,
          "Zerstreut Anschläge und bringt die einzelnen Reflexionen langsam in Bewegung." },
        { "Low-Cut", &vm::Settings::hallLowCutHz, 100, 300, 5, Unit::hz, fxLeft, fxStart + 5 * fxRow,
          "Hält tiefe Frequenzen aus dem Hall heraus." },
        { "Ducking", &vm::Settings::hallDucking, 0, 100, 1, Unit::pct, fxLeft, fxStart + 6 * fxRow,
          "Senkt den Hall beim Spielen ab. In den Pausen wird die Fahne wieder hörbar." },
        { "Time", &vm::Settings::grainTimeMs, 15, 500, 1, Unit::ms, fxRight, fxStart + fxRow,
          "Länge des Klangstücks oder Abstand der ersten Wiederholung." },
        { "Repeat", &vm::Settings::grainRepeat, 0, 100, 1, Unit::pct, fxRight, fxStart + 2 * fxRow,
          "Im Microloop die Zahl der Wiederholungen, sonst das Feedback zwischen links und rechts." },
        { "Mix", &vm::Settings::grainMix, 0, 100, 1, Unit::pct, fxRight, fxStart + 3 * fxRow,
          "Anteil der Partikel am Klang der gewählten Stimmen. Bei MIDI regelt Mix die Stärke der zusätzlichen Noten." },
        { "Space", &vm::Settings::grainSpace, 0, 100, 1, Unit::pct, fxRight, fxStart + 4 * fxRow,
          "30 % entspricht dem bisherigen Maximum. Ab 50 % verschmelzen weichere Partikel zu einer schwebenden Stereo-Fläche, auch wenn der Hall links aus ist." },
        { "Bling-Bling", &vm::Settings::grainActivity, 0, 100, 1, Unit::pct, fxRight, fxStart + 5 * fxRow,
          "Mehr Partikel, schnellere Bewegung, weitere Verteilung im Panorama und mehr Tonhöhensprünge." },
        { "Ducking", &vm::Settings::grainDucking, 0, 100, 1, Unit::pct, fxRight, fxStart + 6 * fxRow,
          "Nimmt die Partikel während des Strichs zurück. In Spielpausen werden sie wieder lauter. Wirkt auch auf die zusätzlichen MIDI-Noten." },
        { "Stärke", &vm::Settings::artifactStrength, 0, 100, 1, Unit::pct, fxLeft, 282,
          "Wie weit das Signal bei unsicherer Tonhöhe abgesenkt wird." },
        { "Schwelle", &vm::Settings::artifactThreshold, 0, 100, 1, Unit::pct, fxRight, 282,
          "Bei hohen Werten greift die Dämpfung schon bei kleineren Störgeräuschen." }
    };
    constexpr size_t filterStart = 13;
    constexpr double scaleFor (const FxField& f) { return f.unit == Unit::pct ? 100.0 : 1.0; }
    constexpr bool vm::Settings::* switches[] {
        &vm::Settings::hallEnabled, &vm::Settings::crazyGrains, &vm::Settings::grainOctaves,
        &vm::Settings::artifactGate, &vm::Settings::artifactRumble
    };
}

void AudioPanel::Values::applyEffects (vm::Settings& into) const
{
    for (const auto& f : fields)
        into.*f.member = effects.*f.member;
    for (auto member : switches)
        into.*member = effects.*member;
    for (auto member : targets)
        into.*member = effects.*member;
    into.grainMode = effects.grainMode;
}

void AudioPanel::setupEffects()
{
    const char* names[] = { "Klang", "Krächz-Filter", "Hall / Crazy-Grains" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = tabs[i];
        b.setButtonText (U (names[i]));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (9);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { showPage (static_cast<Page> (i)); };
        tabRow.add (b);
    }
    addAndMakeVisible (tabRow);
    constexpr const char* targetNames[] = { "Audio · Solo", "Audio · Harmonien", "MIDI · Solo", "MIDI · Harmonien" };
    constexpr const char* targetTips[] = {
        "Effekte auf die gespielte Geige. Auch ohne Audio-Harmonizer hörst du Hall und Partikel, ohne zusätzlichen Direktton.",
        "Bearbeitet die Stimmen des Audio-Harmonizers. Schalte dafür den Harmonizer oben und die Harmonie im Hauptfenster ein.",
        "Erzeugt aus der gespielten MIDI-Melodie kurze Zusatznoten oder sendet den Hallanteil als CC 91.",
        "Erzeugt aus den MIDI-Harmoniestimmen kurze Zusatznoten oder sendet den Hallanteil als CC 91."
    };
    static_assert (std::extent_v<decltype (effectTargets)> == std::size (targets));
    for (size_t i = 0; i < std::size (effectTargets); ++i)
    {
        auto& b = effectTargets[i];
        b.setButtonText (U (targetNames[i]));
        b.setTooltip (U (targetTips[i]));
        b.setClickingTogglesState (true);
        b.setWantsKeyboardFocus (false);
        b.setBounds (fxLeft + 184 * (int) i, fxTop, 176, 28);
        b.onClick = [this, i]
        {
            current.effects.*targets[i] = effectTargets[i].getToggleState();
            changed();
        };
        addChildComponent (b);
    }
    Switch* controls[] { &hallSwitch, &grainSwitch, &octaveSwitch, &gateSwitch, &rumbleSwitch };
    static_assert (std::size (controls) == std::size (switches));
    for (size_t i = 0; i < std::size (controls); ++i)
    {
        auto* sw = controls[i];
        addChildComponent (sw->row);
        sw->offButton.onClick = sw->onButton.onClick = [this, i, sw]
        {
            current.effects.*switches[i] = sw->isOn();
            changed();
        };
    }
    static_assert (std::tuple_size<decltype (effects)>::value == std::size (fields));
    const vm::Settings defaults;
    for (size_t i = 0; i < effects.size(); ++i)
    {
        auto& slider = effects[i];
        const auto& f = fields[i];
        slider.setName (U (f.name));
        slider.setTooltip (U (f.tip));
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRange (f.low, f.high, f.step);
        slider.setDoubleClickReturnValue (true, (defaults.*f.member) * scaleFor (f));
        slider.setBounds (f.x, f.y + kSliderOffset, fxWidth, kSliderH);
        slider.onValueChange = [this, i]
        {
            const auto& field = fields[i];
            current.effects.*field.member = (float) (effects[i].getValue() / scaleFor (field));
            changed();
        };
        addChildComponent (slider);
    }
    grainModes.addItemList ({ "Microloop", "Grains", "Granular", "Multidelay", "Spiegel" }, 1);
    grainModes.onChange = [this]
    {
        current.effects.grainMode = grainModes.getSelectedItemIndex();
        changed();
    };
    addChildComponent (grainModes);
    static_assert (std::size (vm::hallNames) == std::extent_v<decltype (hallPresets)>);
    for (int i = 0; i < (int) std::size (hallPresets); ++i)
    {
        auto& button = hallPresets[i];
        button.setButtonText (U (vm::hallNames[i]));
        button.setBounds (fxLeft + 184 * i, 718, 176, 28);
        button.setTooltip (U ("Übernimmt Hall und Crazy-Grains für diesen Klang. Zum Behalten das Sound-Preset speichern."));
        button.onClick = [this, i]
        {
            vm::applyHallPreset (current.effects, i);
            refreshEffects();
            changed();
        };
        addChildComponent (button);
    }
    hallSwitch.row.setBounds (fxLeft + fxWidth - kSwitchW, hallTop, kSwitchW, kSwitchH);
    grainSwitch.row.setBounds (fxRight + fxWidth - kSwitchW, hallTop, kSwitchW, kSwitchH);
    grainModes.setBounds (fxRight, fxStart + 10, fxWidth, kSwitchH);
    octaveSwitch.row.setBounds (fxRight + fxWidth - kSwitchW, fxStart + 7 * fxRow, kSwitchW, kSwitchH);
    gateSwitch.row.setBounds (fxLeft + fxWidth - kSwitchW, fxTop, kSwitchW, kSwitchH);
    rumbleSwitch.row.setBounds (fxRight + fxWidth - kSwitchW, fxTop, kSwitchW, kSwitchH);
    refreshEffects();
}

void AudioPanel::refreshEffects()
{
    const auto& fx = current.effects;
    for (size_t i = 0; i < std::size (effectTargets); ++i)
    {
        effectTargets[i].setEnabled (! fx.rackEnabled);
        effectTargets[i].setToggleState (! fx.rackEnabled && fx.*targets[i], juce::dontSendNotification);
    }
    hallSwitch.set (fx.hallEnabled);
    grainSwitch.set (fx.crazyGrains);
    octaveSwitch.set (fx.grainOctaves);
    gateSwitch.set (fx.artifactGate);
    rumbleSwitch.set (fx.artifactRumble);
    grainModes.setSelectedItemIndex (fx.grainMode, juce::dontSendNotification);
    for (size_t i = 0; i < effects.size(); ++i)
        effects[i].setValue ((fx.*fields[i].member) * scaleFor (fields[i]), juce::dontSendNotification);
}

void AudioPanel::updateEffectAvailability()
{
    const auto& fx = current.effects;
    const bool audio = fx.fxAudioSolo || (fx.fxAudioHarmony && current.on && fx.triad);
    const bool midiOnly = ! fx.rackEnabled && (fx.fxMidiSolo || fx.fxMidiHarmony) && ! audio;
    for (size_t i = 0; i < filterStart; ++i)
    {
        auto& slider = effects[i];
        const auto& f = fields[i];
        const bool audioOnly = (f.x == fxLeft && f.member != &vm::Settings::hallMix)
                            || f.member == &vm::Settings::grainSpace;
        const bool enabled = ! midiOnly;
        if (! audioOnly || slider.isEnabled() == enabled)
            continue;
        slider.setEnabled (enabled);
        slider.setTooltip (midiOnly ? U ("Dieser Regler wirkt nur auf Audio. Wähle Audio · Solo oder schalte für Audio · Harmonien den Harmonizer und die Harmonie ein.")
                                    : U (f.tip));
    }
}

void AudioPanel::showPage (Page chosen)
{
    page = chosen;
    tabs[(int) page].setToggleState (true, juce::dontSendNotification);
    const bool sound = page == Page::sound, hall = page == Page::hall, filter = page == Page::filter;
    for (auto* editor : { &formantEditor, &hiCutEditor, &levelEditor })
        editor->setVisible (sound);
    for (auto& b : blocks)
        b.slider.setVisible (sound);
    for (auto& b : eqBlocks)
        b.slider.setVisible (sound);
    estimateTip.setVisible (sound);
    clipLamp.setVisible (sound);
    dropSwitch.row.setVisible (sound);
    applyAllButton.setVisible (sound);
    for (auto* sw : { &hallSwitch, &grainSwitch, &octaveSwitch })
        sw->row.setVisible (hall);
    for (auto* sw : { &gateSwitch, &rumbleSwitch })
        sw->row.setVisible (filter);
    for (size_t i = 0; i < effects.size(); ++i)
        effects[i].setVisible (i < filterStart ? hall : filter);
    for (auto& b : hallPresets)
        b.setVisible (hall);
    for (auto& b : effectTargets)
        b.setVisible (hall);
    grainModes.setVisible (hall);
    repaint();
}

void AudioPanel::setArtifactReduction (float reduction)
{
    const int next = juce::jlimit (0, 100, juce::roundToInt (100 * reduction));
    if (reductionPercent == next)
        return;
    reductionPercent = next;
    if (page == Page::filter && isShowing())
        repaint (fxLeft, 372, kContentW, 58);
}

void AudioPanel::drawEffects (juce::Graphics& g)
{
    using namespace brand;
    const bool hall = page == Page::hall;
    const auto label = [&g] (const char* text, int x, int y)
    {
        g.setColour (colour::text);
        g.setFont (font (14.0f, true));
        g.drawText (U (text), x, y, fxWidth, kSwitchH, juce::Justification::centredLeft);
    };
    const auto hint = [&g] (const char* text, int x, int y, int w, int h)
    {
        g.setColour (colour::secondary);
        g.setFont (font (13.0f));
        g.drawFittedText (U (text), x, y, w, h, juce::Justification::topLeft, 4, 1.0f);
    };
    g.setColour (colour::hairline);
    const int top = hall ? hallTop : fxTop;
    g.fillRect (380, top, 1, hall ? 451 : 150);
    label (hall ? "Diffuser Hall" : "Krächz-Filter", fxLeft, top);
    label (hall ? "Crazy-Grains" : "Rumpelsperre", fxRight, top);
    for (size_t i = 0; i < effects.size(); ++i)
    {
        if (! effects[i].isVisible())
            continue;
        const auto& f = fields[i];
        const auto v = effects[i].getValue();
        const auto number = f.unit == Unit::sec ? juce::String (v, 2).replaceCharacter ('.', ',')
                                                : juce::String (juce::roundToInt (v));
        const auto value = number + (f.unit == Unit::pct ? " %" : f.unit == Unit::sec ? " s" : f.unit == Unit::ms ? " ms" : " Hz");
        g.setFont (font (12.5f));
        const float alpha = effects[i].isEnabled() ? 1.0f : 0.45f;
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (U (f.name), f.x, f.y, fxWidth, kNameH, juce::Justification::centredLeft);
        g.setColour (colour::silver.withMultipliedAlpha (alpha));
        g.drawText (value, f.x, f.y, fxWidth, kNameH, juce::Justification::centredRight);
    }
    if (hall)
    {
        label ("Nur Oktavsprünge", fxRight, fxStart + 7 * fxRow);
        const char* modes[] {
            "Ein kurzer Ausschnitt läuft im Takt seiner eigenen Länge. Mit Bling-Bling halbierst oder viertelst du den Abstand.",
            "Einzelne, weich ein- und ausgeblendete Partikel. Mit kurzen Zeiten und viel Bling-Bling entstehen helle Kaskaden.",
            "Eine dichte Wolke. Bogen und Bling-Bling bewegen die Partikel im Panorama und lassen einzelne rückwärts fliegen.",
            "Vier leicht verstimmte Wiederholungen. Mit Repeat wandern sie zwischen links und rechts.",
            "Rückwärts anschwellende Stimmen mit wandernder Oktave. Lange Zeiten lassen den Strich erst in der Pause aufblühen."
        };
        const auto& fx = current.effects;
        const bool audio = fx.fxAudioSolo || (current.on && fx.fxAudioHarmony && fx.triad);
        const bool midi = (fx.fxMidiSolo && fx.midiMain) || (fx.fxMidiHarmony && fx.midiHarmony && fx.triad);
        label ("Effektziele", fxLeft, fxStart + 7 * fxRow);
        hint (fx.rackEnabled ? (lang::english() ? "Choose AS, AH, MS and MH for each effect in the rack." : "AS, AH, MS und MH für jeden Effekt direkt in der Effektkette wählen.")
             : (fx.fxMidiSolo || fx.fxMidiHarmony) && ! midi ? "Für MIDI den passenden MIDI-Ausgang im Hauptfenster aktivieren. Für MIDI · Harmonien auch die Harmonie einschalten."
             : audio && midi ? "Audio und MIDI sind gewählt. MIDI sendet den Hallanteil als CC 91 und erzeugt Partikel als einzelne Noten."
             : audio ? "Für Hall und Crazy-Grains gelten dieselben Ziele. Solo funktioniert auch bei ausgeschaltetem Harmonizer."
             : midi ? "Nur MIDI. Hall-Mix sendet CC 91. Crazy-Grains erzeugt kurze Noten. Graue Regler wirken nur auf Audio."
             : fx.fxAudioHarmony ? "Für Audio-Harmonien den Harmonizer oben und die Harmonie im Hauptfenster einschalten."
             : "Wähle oben mindestens ein Ziel für Hall und Crazy-Grains.", fxLeft, 624, fxWidth, 54);
        hint (modes[juce::jlimit (0, 4, fx.grainMode)], fxRight, 624, fxWidth, 54);
        g.setColour (colour::hairline);
        g.fillRect (fxLeft, 683, kContentW, 1);
        label ("Klangvorlagen", fxLeft, 687);
        hint ("Zum Behalten im Sound-Preset speichern.", fxRight, 694, fxWidth, 20);
    }
    else
    {
        hint ("Dämpft Kratzen, Quietschen und Griffgeräusche vor den Harmoniestimmen.", fxLeft, 220, fxWidth, 48);
        hint ("Filtert mit dem Krächz-Filter tiefe Störungen unterhalb der tiefsten Saite heraus.", fxRight, 220, fxWidth, 48);
        g.setColour (colour::hairline);
        g.fillRect (fxLeft, 352, kContentW, 1);
        label ("Aktuelle Dämpfung", fxLeft, 372);
        const int shown = current.on && current.effects.artifactGate ? reductionPercent : 0;
        g.setColour (colour::silver);
        g.drawText (juce::String (shown) + " %", fxLeft, 372, kContentW, kSwitchH, juce::Justification::centredRight);
        g.setColour (colour::controlHi);
        g.fillRoundedRectangle ((float) fxLeft, 408, (float) kContentW, 10, 4);
        g.setColour (colour::emerald);
        g.fillRoundedRectangle ((float) fxLeft, 408, (float) kContentW * (float) shown / 100, 10, 4);
        hint (current.on ? "Die trockene Geige und die MIDI-Erkennung bleiben unverändert."
                         : "Zum Hören den Audio-Harmonizer oben einschalten.", fxLeft, 438, kContentW, 24);
        label ("Beim Einspielen", fxLeft, 506);
        hint ("Spiele zuerst ein paar kurze, dann einige sehr leise Töne. Erhöhe die Schwelle, bis der Filter raue Bogenwechsel abfängt. "
              "Gehen leise Töne verloren, nimm die Schwelle etwas zurück.", fxLeft, 546, kContentW, 70);
        hint ("Mit Stärke bestimmst du, wie weit der Filter das Geräusch absenkt. Speichere die Einstellungen im Sound-Preset.", fxLeft, 618, kContentW, 70);
    }
}
