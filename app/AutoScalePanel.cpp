// The callout of "Auto-Scale" (see AutoScalePanel.h).
#include "Language.h"
#include "AutoScalePanel.h"

#include "Brand.h"
#include "Theme.h"

#include "../core/Chord.h"
#include "../core/Scale.h"

#include <cmath>

namespace
{
    constexpr int kPad = 16;
    constexpr int kContentW = AutoScalePanel::kWidth - 2 * kPad;   // 348

    constexpr int kTitleY = 16, kTitleH = 24;
    constexpr int kNameH = 16, kControlOffset = 22, kControlH = 24;   // one item: name 16 + 6 + control 24 (+ 12)
    constexpr int kConfidenceY = 52, kNotesY = 110, kLockY = 168;
    constexpr int kSwitchW = 96;
    constexpr int kFoundY = 226;
    constexpr int kHintY = 252, kHintH = 64;

    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    const char* const kConfidenceTip =
        "So sicher muss die Erkennung sein, bevor die Akkorde einer neuen Tonart folgen. H\xc3\xb6her: ruhiger, wechselt erst bei "
        "deutlicher Modulation. Niedriger: folgt schneller. Standard: 60 %.";
    const char* const kNotesTip =
        "Wie viele der zuletzt gespielten T\xc3\xb6ne die Tonart bestimmen (nach Dauer und Betonung gewichtet). Weniger: folgt "
        "Modulationen schneller. Mehr: ruhiger. Standard: 12 T\xc3\xb6ne.";
    const char* const kLockTip =
        "Rastet die gerade erkannte Tonart ein: Die Akkorde bleiben in ihr, bis Lock Scale wieder aus ist. "
        "Auch per Klick auf die Tonart neben \xe2\x80\x9e" "Akkordquelle\xe2\x80\x9c oder per MIDI-Zuweisung.";

    const char* const kModeNames[vm::scale::kScaleCount] = {
        "Dur", "Dorisch", "Phrygisch", "Lydisch", "Mixolydisch", "Moll", "Lokrisch", "Moll harmonisch", "Moll melodisch",
        "Phrygisch-Dominant", "Dur-Pentatonik", "Moll-Pentatonik", "Blues"
    };
    const char* const kShortNames[vm::scale::kScaleCount] = {
        "Dur", "dor.", "phryg.", "lyd.", "mix.", "Moll", "lokr.", "harm.", "mel.", "phr.-dom.", "Penta", "Penta", "Blues"
    };

    /** The minor modes are named from a lower-case root (German usage: "a-Moll"). */
    bool lowerCase (int mode) noexcept    { return mode == 5 || mode == 7 || mode == 8 || mode == 11; }
    /** "D-Dur", "a-Moll", but "D Dorisch". */
    bool hyphen (int mode) noexcept       { return mode == 0 || mode == 5 || mode == 7 || mode == 8; }

    juce::String rootName (int root, int mode)
    {
        vm::chord::Chord c;
        c.root = (int8_t) vm::scale::pitchClass (root);
        const bool flats = vm::chord::usesFlats (vm::chord::homeCollection (root, mode));
        auto name = juce::String::fromUTF8 (vm::chord::symbol (c, flats).c_str());
        if (lowerCase (vm::scale::clampMode (mode)))
            name = name.substring (0, 1).toLowerCase() + name.substring (1);
        return name;
    }

    int percent (float confidence) noexcept
    {
        return juce::jlimit (0, 99, juce::roundToInt (confidence * 100.0f));   // never "100 %": it is an estimate
    }
}

namespace autoscale
{
juce::String keyName (int root, int mode)
{
    mode = vm::scale::clampMode (mode);
    const juce::String r = rootName (root, mode);
    if (mode == 7 || mode == 8)
        return r + U ("-Moll ") + (mode == 7 ? U ("harmonisch") : U ("melodisch"));
    return r + (hyphen (mode) ? "-" : " ") + U (kModeNames[mode]);
}

juce::String shortName (int root, int mode)
{
    mode = vm::scale::clampMode (mode);
    return rootName (root, mode) + (mode == 0 || mode == 5 ? "-" : " ") + U (kShortNames[mode]);
}

juce::StringArray valueTexts (int root, int mode, float confidence, bool locked)
{
    const juce::String key = shortName (root, mode);
    const juce::String dot = U (" \xc2\xb7 ");
    const juce::String tail = locked ? juce::String ("Lock") : juce::String (percent (confidence)) + " %";
    return { key + dot + tail, key + " " + tail, key };
}

juce::String stateText (int root, int mode, float confidence, bool locked)
{
    return keyName (root, mode) + U (" \xc2\xb7 ") + (locked ? juce::String ("Lock") : juce::String (percent (confidence)) + " %");
}
} // namespace autoscale

//==============================================================================
AutoScalePanel::AutoScalePanel (const Values& v) : current (v)
{
    for (auto* s : { &confidenceSlider, &notesSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s->setWantsKeyboardFocus (false);
        addAndMakeVisible (*s);
    }
    confidenceSlider.setRange (30.0, 95.0, 1.0);
    confidenceSlider.setDoubleClickReturnValue (true, 60.0);
    confidenceSlider.setTooltip (U (kConfidenceTip));
    confidenceSlider.onValueChange = [this]
    {
        current.confidence = (float) confidenceSlider.getValue() * 0.01f;
        changed();
    };
    notesSlider.setRange (8.0, 16.0, 1.0);
    notesSlider.setDoubleClickReturnValue (true, 12.0);
    notesSlider.setTooltip (U (kNotesTip));
    notesSlider.onValueChange = [this]
    {
        current.notes = juce::roundToInt (notesSlider.getValue());
        changed();
    };

    for (auto* b : { &lockOff, &lockOn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (U (kLockTip));
        b->onClick = [this]
        {
            current.lock = lockOn.getToggleState();
            changed();
        };
        lockRow.add (*b);
    }
    lockOff.setConnectedEdges (juce::Button::ConnectedOnRight);
    lockOn.setConnectedEdges (juce::Button::ConnectedOnLeft);
    setSwitchStyle (lockRow, SwitchStyle::status);   // AN emerald, AUS crimson, like every switch
    addAndMakeVisible (lockRow);

    showValues();
    setSize (kWidth, kHeight);
}

void AutoScalePanel::setValues (const Values& v)
{
    current = v;
    showValues();
    repaint();
}

void AutoScalePanel::setLive (const Live& l)
{
    const bool changedKey = l.root != live.root || l.mode != live.mode || l.locked != live.locked
                         || percent (l.confidence) != percent (live.confidence);
    live = l;
    if (changedKey)
    {
        repaint (kPad, kTitleY, kContentW, kTitleH);
        repaint (kPad, kFoundY, kContentW, kNameH);
    }
}

void AutoScalePanel::showValues()
{
    confidenceSlider.setValue (juce::jlimit (30.0, 95.0, std::round ((double) current.confidence * 100.0)), juce::dontSendNotification);
    notesSlider.setValue (juce::jlimit (8, 16, current.notes), juce::dontSendNotification);
    lockOn.setToggleState (current.lock, juce::dontSendNotification);
    lockOff.setToggleState (! current.lock, juce::dontSendNotification);
}

void AutoScalePanel::changed()
{
    showValues();
    repaint();
    if (onChange)
        onChange (current);
}

void AutoScalePanel::resized()
{
    confidenceSlider.setBounds (kPad, kConfidenceY + kControlOffset, kContentW, kControlH);
    notesSlider.setBounds (kPad, kNotesY + kControlOffset, kContentW, kControlH);
    lockRow.setBounds (kPad, kLockY + kControlOffset, kSwitchW, kControlH);
}

void AutoScalePanel::paint (juce::Graphics& g)
{
    using namespace brand;

    // Title, and on the right the key found (silver while locked)
    g.setColour (colour::text);
    g.setFont (font (15.0f, true));
    g.drawText (lang::tr ("Auto-Scale"), juce::Rectangle<int> (kPad, kTitleY, kContentW, kTitleH), juce::Justification::centredLeft, false);
    if (live.root >= 0)
    {
        g.setFont (font (12.5f));
        g.setColour (live.locked ? colour::silver : colour::emerald);
        g.drawText (autoscale::stateText (live.root, live.mode, live.confidence, live.locked),
                    juce::Rectangle<int> (kPad + 110, kTitleY, kContentW - 110, kTitleH), juce::Justification::centredRight, true);
    }

    const auto nameLine = [&g] (const juce::String& name, const juce::String& value, int top)
    {
        const juce::Rectangle<int> line (kPad, top, kContentW, kNameH);
        g.setFont (font (12.5f));
        g.setColour (colour::secondary);
        g.drawText (name, line, juce::Justification::centredLeft, false);
        g.setColour (colour::text);
        g.drawText (value, line, juce::Justification::centredRight, false);
    };
    nameLine (U ("Confidence-Schwelle"), juce::String (juce::roundToInt (confidenceSlider.getValue())) + " %", kConfidenceY);
    nameLine (U ("Analysefenster"), juce::String (juce::roundToInt (notesSlider.getValue())) + U (" T\xc3\xb6ne"), kNotesY);
    nameLine (U ("Lock Scale"), {}, kLockY);

    // What is found now
    juce::String found;
    if (live.root < 0)
        found = U ("Erkannt: \xe2\x80\x93 (Erkennung aus)");
    else
        found = U ("Erkannt: ") + autoscale::stateText (live.root, live.mode, live.confidence, live.locked);
    g.setFont (font (12.5f));
    g.setColour (colour::text);
    g.drawText (found, juce::Rectangle<int> (kPad, kFoundY, kContentW, kNameH), juce::Justification::centredLeft, true);

    g.setFont (font (12.0f));
    g.setColour (colour::secondary);
    g.drawFittedText (U ("Die Akkorde (MIDI und Audio) folgen der Tonart der zuletzt gespielten T\xc3\xb6ne. Start ist die eingestellte "
                         "Tonart / Skala; eine neue Wahl dort startet die Erkennung neu. Kurze Durchgangs- und Chromatik-T\xc3\xb6ne "
                         "wechseln die Tonart nicht."),
                      juce::Rectangle<int> (kPad, kHintY, kContentW, kHintH), juce::Justification::topLeft, 4, 1.0f);
}
