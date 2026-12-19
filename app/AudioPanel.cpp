#include "AudioPanel.h"

#include "Brand.h"
#include "DescribedMenu.h"
#include "OutputRouting.h"
#include "Theme.h"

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
    constexpr int kOffsetAudioX = kRightX + kSwitchW + 24;    // beside Drop-Voicing
    static_assert (kOffsetAudioX + kSwitchW <= kMargin + kContentW, "the offset switch fits next to Drop-Voicing");
    // trim under the level | ensemble, coupling, 2.3: pitch smoothing (under the coupling), spread
    constexpr int kBlockY[] = { kTopY + 58, kTopY, kDropY + 62, kDropY + 120, kDropY + 236, kDropY + 178 };
    constexpr int kHallX = kRightX + kRightW - kSwitchW;
    constexpr int kHallY = kBlockY[4] + kSliderOffset + kSliderH + 6;   // beneath the stereo slider
    constexpr int kSep2Y = kHallY + kSwitchH + 6;
    constexpr int kApplyY = kSep2Y + 10;                 // the name line over the bulk apply button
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

    juce::String U (const char* utf8) { return juce::String::fromUTF8 (utf8); }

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

    const char* const kOffsetAudioTip =
        "Harmonie-Offset aus dem Hauptfenster auch auf Audio anwenden. \xe2\x88\x92" "50 % halbiert den Pegel "
        "der verschobenen Stimmen; der Grundton wird nicht direkt abgesenkt. "
        "Der Wet-Limiter bleibt aktiv. Aus (Standard): Der Offset wirkt nur auf MIDI. Geh\xc3\xb6rt zum Sound-Preset.";

    const char* const kHallTip =
        "Kurze Striche und Tonwechsel klingen in einem dichten Stereo-Hall aus, statt ein St\xc3\xbc" "ck des "
        "Bogenstrichs erneut abzuspielen. Das direkte Geigensignal und MIDI bleiben unver\xc3\xa4ndert. "
        "Bewusst gehaltene Harmonien (Freeze) bleiben eine Schleife. Standard: Aus. Geh\xc3\xb6rt zum Sound-Preset.";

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
        "die Intonation wird weiter korrigiert. Neue T\xc3\xb6ne werden sofort \xc3\xbc" "bernommen. 0 % = wie bisher. Geh\xc3\xb6rt zum Sound-Preset.";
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
        "Reines Wet-Routing: Am gew\xc3\xa4hlten Ausgang kommen nur die Harmoniestimmen, ohne die Geige selbst \xe2\x80\x93 "
        "f\xc3\xbcr eine eigene MainStage-Eingangsspur, w\xc3\xa4hrend das trockene Geigensignal direkt in MainStage anliegt "
        "(bisher \xe2\x80\x9e" "Dry-Kill\xe2\x80\x9c). Gilt f\xc3\xbcr alle Presets, weil es zur Verkabelung geh\xc3\xb6rt.";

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
      onSwitch (1, U (kMainTip)),
      dropSwitch (2, U (kDropTip)),
      dryKillSwitch (3, U (kWetTip)),
      offsetAudioSwitch (4, U (kOffsetAudioTip)),
      hallSwitch (5, U (kHallTip)),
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
    dryKillSwitch.set (current.dryKill);
    offsetAudioSwitch.set (current.harmonyOffsetAudio);
    hallSwitch.set (current.harmonyHall);
    for (auto* s : { &onSwitch, &dropSwitch, &dryKillSwitch, &offsetAudioSwitch, &hallSwitch })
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
    dryKillSwitch.set (v.dryKill);
    offsetAudioSwitch.set (v.harmonyOffsetAudio);
    hallSwitch.set (v.harmonyHall);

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
    current.formant = formantEditor.getCurve();
    current.hiCut = hiCutEditor.getCurve();
    current.level = levelEditor.getCurve();
    showEnabledState();
    repaint();
}

void AudioPanel::showEnabledState()
{
    // The routing band (device, pair, wet) stays usable: it can be set up before the harmonizer is on.
    const bool on = current.on;
    formantEditor.setEnabled (on);
    hiCutEditor.setEnabled (on);
    levelEditor.setEnabled (on);
    clipLamp.setAlpha (on ? 1.0f : 0.5f);
    dropSwitch.row.setEnabled (on);
    offsetAudioSwitch.row.setEnabled (on);
    hallSwitch.row.setEnabled (on);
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
    current.dryKill = dryKillSwitch.isOn();
    current.harmonyOffsetAudio = offsetAudioSwitch.isOn();
    current.harmonyHall = hallSwitch.isOn();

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
    showOutput();
    repaint (kMargin, kInfoY, kContentW, kInfoH);
}

void AudioPanel::showOutput()
{
    // the device box: Automatisch, the devices, and a chosen one that is not connected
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
    const auto wet = current.dryKill ? U ("nur Harmoniestimmen") : U ("Geige und Harmoniestimmen");

    if (output.chosen.isNotEmpty() && output.chosenMissing)
    {
        isProblem = current.on;
        // what to do about it stands in the two lines under the boxes (ClockHint)
        return U ("\xe2\x80\x9e") + output.chosen + U ("\xe2\x80\x9c ist nicht verbunden \xe2\x80\x93 die Harmoniestimmen sind stumm.");
    }

    if (output.outputDevice.isEmpty())
    {
        if (current.on)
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
    onSwitch.row.setBounds (kMargin + kContentW - kSwitchW, kMainSwitchY, kSwitchW, kSwitchH);

    deviceBox.setBounds (kDeviceX, kRouteControlY, kDeviceW, kBoxH);
    pairBox.setBounds (kPairX, kRouteControlY, kPairW, kBoxH);
    dryKillSwitch.row.setBounds (kWetX, kWetY, kSwitchW, kSwitchH);
    clockHint.setBounds (kMargin, kHintY, kContentW, kHintH);

    formantEditor.setBounds (kMargin, kColumnsY, kLeftW, kEditorH);
    hiCutEditor.setBounds (kMargin, kColumnsY + kEditorH + kEditorGap, kLeftW, kEditorH);
    levelEditor.setBounds (kMargin, kColumnsY + 2 * (kEditorH + kEditorGap), kLeftW, kEditorH);
    clipLamp.setBounds (kLampX, kBlockY[0] + (kNameH - kLampSize) / 2, kLampSize, kLampSize);

    dropSwitch.row.setBounds (kRightX, kDropY + kRowOffset, kSwitchW, kSwitchH);
    offsetAudioSwitch.row.setBounds (kOffsetAudioX, kDropY + kRowOffset, kSwitchW, kSwitchH);
    for (size_t i = 0; i < blocks.size(); ++i)
        blocks[i].slider.setBounds (kRightX, kBlockY[i] + kSliderOffset, kRightW, kSliderH);
    hallSwitch.row.setBounds (kHallX, kHallY, kSwitchW, kSwitchH);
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
    g.drawText ("Audio-Harmonizer", juce::Rectangle<int> (kMargin, kHeadingY, kContentW - kSwitchW - 16, kHeadingH),
                juce::Justification::centredLeft, false);

    // the info line: where the voices go, once the routing is known (2.1); before, what MainComponent said
    bool problem = outputIsProblem;
    const auto info = haveOutput ? routingInfo (problem) : outputInfo;
    g.setFont (font (11.5f));
    g.setColour (problem ? colour::problem : colour::secondary);
    g.drawText (info, juce::Rectangle<int> (kMargin, kInfoY, kContentW - kSwitchW - 16, kInfoH),
                juce::Justification::centredLeft, true);

    // hairlines: under the header, under the routing band, between the columns, between the groups on the right
    g.setColour (colour::hairline);
    g.fillRect (kMargin, kTopSepY, kContentW, 1);
    g.fillRect (kMargin, kRouteSepY, kContentW, 1);
    g.fillRect (kMargin + kLeftW + kColumnGap / 2, kColumnsY, 1, kColumnsBottom - kColumnsY);
    g.fillRect (kRightX, kSep1Y, kRightW, 1);
    g.fillRect (kRightX, kSep2Y, kRightW, 1);
    g.fillRect (kMargin, kEqSepY, kContentW, 1);   // 2.4: the piezo EQ band

    // the names of the routing band, never dimmed
    g.setFont (font (12.5f));
    g.setColour (colour::secondary);
    g.drawText (U ("Ausgang f\xc3\xbcr die Harmoniestimmen"), juce::Rectangle<int> (kDeviceX, kRouteNameY, kDeviceW, kNameH),
                juce::Justification::centredLeft, true);
    g.drawText ("Kanalpaar", juce::Rectangle<int> (kPairX, kRouteNameY, kPairW, kNameH), juce::Justification::centredLeft, true);
    g.drawText ("Nur Harmoniestimmen (Wet)", juce::Rectangle<int> (kWetX, kRouteNameY, kWetW, kNameH),
                juce::Justification::centredLeft, true);

    // Name lines, value on the right in silver; dimmed while the harmonizer is off.
    const float alpha = current.on ? 1.0f : 0.5f;
    const auto nameLine = [&g, alpha] (const juce::String& name, const juce::String& value, int top)
    {
        const juce::Rectangle<int> line (kRightX, top, kRightW, kNameH);

        g.setFont (font (12.5f));
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (name, line, juce::Justification::centredLeft, false);

        if (value.isNotEmpty())
        {
            g.setColour (colour::silver.withMultipliedAlpha (alpha));
            g.drawText (value, line, juce::Justification::centredRight, false);
        }
    };

    nameLine ("Drop-Voicing", {}, kDropY);
    g.setColour (colour::secondary.withMultipliedAlpha (alpha));
    g.drawText ("Offset auch in Audio", juce::Rectangle<int> (kOffsetAudioX, kDropY, kMargin + kContentW - kOffsetAudioX, kNameH),
                juce::Justification::centredLeft, false);
    for (size_t i = 0; i < blocks.size(); ++i)
        nameLine (blocks[i].label, valueText (blocks[i]), kBlockY[i]);
    g.setFont (font (12.5f));
    g.setColour (colour::secondary.withMultipliedAlpha (alpha));
    g.drawText ("Harmonie-Hall", juce::Rectangle<int> (kRightX, kHallY, kHallX - kRightX - 12, kSwitchH),
                juce::Justification::centredLeft, false);
    nameLine ("Kurven und Pegel", {}, kApplyY);

    // 2.4: the piezo EQ band: the two sliders' name lines, and the string / position the EQ follows
    for (size_t i = 0; i < eqBlocks.size(); ++i)
    {
        const juce::Rectangle<int> line (kEqBlockX[i], kEqNameY, kEqBlockW, kNameH);
        g.setFont (font (12.5f));
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (eqBlocks[i].label, line, juce::Justification::centredLeft, false);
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
