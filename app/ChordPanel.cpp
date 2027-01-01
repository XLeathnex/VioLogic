// The callout of "Externe Akkorde" (see ChordPanel.h).
#include "Language.h"
#include "ChordPanel.h"

#include "Brand.h"
#include "Theme.h"

#include "../core/Chord.h"

#include <cmath>
#include <cstring>

namespace
{
    constexpr int kPad = 16;
    constexpr int kContentW = ChordPanel::kWidth - 2 * kPad;   // 348

    constexpr int kTitleY = 16, kTitleH = 24;
    constexpr int kNameH = 16, kControlOffset = 22, kControlH = 24;   // one item: name 16 + 6 + control 24 (+ 12)
    constexpr int kInputY = 52, kRangeY = 110, kSplitY = 168, kLatchY = 226, kLockY = 284;
    constexpr int kSplitBoxW = 252, kLearnW = 90, kSwitchW = 96;
    constexpr int kRecognisedY = 342, kStripY = 364, kStripH = 28;
    constexpr int kResetY = 410, kResetH = 26, kResetW = 170;
    constexpr int kHintY = 448, kHintH = 36;

    constexpr int kAbsentInputId = 1000;   // the chosen device, not connected
    constexpr int kLowestKey = 21, kHighestKey = 108;   // A0 .. C8

    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    const char* const kInputTip =
        "Empf\xc3\xa4ngt live die gespielten Akkorde eines externen Keyboards \xc3\xbc" "ber macOS Network MIDI (Ethernet empfohlen). "
        "Wertet physisch gehaltene Tasten und das Sustain-Pedal (CC 64) gemeinsam aus. "
        "Alle MIDI-Kan\xc3\xa4le des Ger\xc3\xa4ts werden ausgewertet, z. B. die Network-MIDI-Session aus dem Audio-MIDI-Setup.";
    const char* const kRangeTip =
        "Begrenzt die Akkorderkennung auf den Bereich unterhalb der gew\xc3\xa4hlten Trenn-Note (z. B. C4), damit Melodien und "
        "Soli in der rechten Hand die Akkorde nicht ver\xc3\xa4ndern.";
    const char* const kSplitExtra = " C4 ist das mittlere C (MIDI 60); MainStage und Logic nennen es C3.";
    const char* const kLearnTip = "Dr\xc3\xbc" "cke danach auf dem Keyboard die erste Taste, die nicht mehr zum Akkordbereich geh\xc3\xb6rt.";
    const char* const kLatchTip =
        "H\xc3\xa4lt den zuletzt erkannten Akkord auch nach dem Loslassen von Tasten und Sustain-Pedal solange aktiv, bis ein "
        "neuer Akkord angeschlagen wird.";
    const char* const kLockTip =
        "So lange muss ein Nicht-Akkordton in Hybrid B klingen, bis die Stimmen auf Akkordt\xc3\xb6ne springen. Standard: 330 ms.";
    const char* const kResetTip =
        "Vergisst gehaltene Tasten, den Akkord und die erkannte Tonart \xe2\x80\x93 etwa nach einer abgerissenen "
        "Netzwerkverbindung. Danach gilt wieder die Start-Tonart.";

    bool isBlack (int note) noexcept
    {
        const int pc = note % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }

    bool keyHeld (const uint32_t (&keys)[4], int note) noexcept
    {
        return note >= 0 && note < 128 && ((keys[note / 32] >> (note % 32)) & 1u) != 0;
    }

    /** A pitch class with the letters of the app's root menu and the sharps or flats of the key. */
    juce::String pcName (int pitchClass, bool flats)
    {
        vm::chord::Chord c;
        c.root = (int8_t) (((pitchClass % 12) + 12) % 12);
        return juce::String::fromUTF8 (vm::chord::symbol (c, flats).c_str());
    }
}

//==============================================================================
ChordPanel::ChordPanel (const Values& v) : current (v)
{
    inputBox.setTooltip (U (kInputTip));
    inputBox.onChange = [this]
    {
        const int id = inputBox.getSelectedId();
        if (id == kAbsentInputId)
            return;   // still the one that is not connected
        current.input = id >= 2 && id - 2 < current.inputs.size() ? current.inputs[id - 2] : juce::String();
        changed();
    };
    addAndMakeVisible (inputBox);

    belowButton.setButtonText (U ("Unterhalb der Trenn-Note"));
    wholeButton.setButtonText (U ("Ganzes Keyboard"));
    for (auto* b : { &belowButton, &wholeButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (U (kRangeTip));
        b->onClick = [this]
        {
            current.wholeKeyboard = wholeButton.getToggleState();
            changed();
        };
        rangeRow.add (*b);
    }
    belowButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    wholeButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    addAndMakeVisible (rangeRow);

    for (int n = 24; n <= 96; ++n)
    {
        juce::String item = noteName (n) + " (" + juce::String (n);
        item << (n == 60 ? U (", mittleres C)") : juce::String (")"));
        splitBox.addItem (item, n);
    }
    splitBox.setTooltip (U (kRangeTip) + U (kSplitExtra));
    splitBox.onChange = [this]
    {
        current.split = juce::jlimit (24, 96, splitBox.getSelectedId());
        changed();
    };
    addAndMakeVisible (splitBox);

    learnButton.setWantsKeyboardFocus (false);
    learnButton.setTooltip (U (kLearnTip));
    learnButton.onClick = [this] { if (onLearn) onLearn(); };
    addAndMakeVisible (learnButton);

    for (auto* b : { &latchOff, &latchOn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (2);
        b->setWantsKeyboardFocus (false);
        b->setTooltip (U (kLatchTip));
        b->onClick = [this]
        {
            current.latch = latchOn.getToggleState();
            changed();
        };
        latchRow.add (*b);
    }
    latchOff.setConnectedEdges (juce::Button::ConnectedOnRight);
    latchOn.setConnectedEdges (juce::Button::ConnectedOnLeft);
    setSwitchStyle (latchRow, SwitchStyle::status);   // AN emerald, AUS crimson, like every switch
    addAndMakeVisible (latchRow);

    lockSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    lockSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    lockSlider.setRange (150.0, 1000.0, 10.0);
    lockSlider.setDoubleClickReturnValue (true, 330.0);
    lockSlider.setWantsKeyboardFocus (false);
    lockSlider.setTooltip (U (kLockTip));
    lockSlider.onValueChange = [this]
    {
        current.hybridLockMs = (float) lockSlider.getValue();
        changed();
    };
    addAndMakeVisible (lockSlider);

    resetButton.setButtonText (U ("Akkord zur\xc3\xbc" "cksetzen"));
    resetButton.setWantsKeyboardFocus (false);
    resetButton.setTooltip (U (kResetTip));
    resetButton.onClick = [this] { if (onReset) onReset(); };
    addAndMakeVisible (resetButton);

    showValues();
    setLearning (false);
    setSize (kWidth, kHeight);
}

//==============================================================================
void ChordPanel::setValues (const Values& v)
{
    current = v;
    showValues();
    repaint();
}

void ChordPanel::setLive (const Live& l)
{
    const bool keysChanged = std::memcmp (l.keys, live.keys, sizeof (l.keys)) != 0;
    const bool chordChanged = l.root != live.root || l.quality != live.quality || l.bass != live.bass || l.scaleRoot != live.scaleRoot
                           || l.scaleType != live.scaleType || l.keyTonic != live.keyTonic || l.active != live.active;
    const bool activity = l.messages != live.messages;
    live = l;

    if (activity && blink == 0)
        repaint (kPad, kTitleY, kContentW, kTitleH);
    if (activity)
        blink = 3;
    else if (blink > 0 && --blink == 0)
        repaint (kPad, kTitleY, kContentW, kTitleH);

    if (chordChanged)
        repaint (kPad, kRecognisedY, kContentW, kNameH);
    if (keysChanged)
        repaint (kPad, kStripY, kContentW, kStripH);
}

void ChordPanel::setLearning (bool on)
{
    learning = on;
    learnButton.setButtonText (on ? U ("Taste dr\xc3\xbc" "cken \xe2\x80\xa6") : U ("Lernen"));
    learnButton.setToggleState (on, juce::dontSendNotification);
}

void ChordPanel::fillInputs()
{
    lang::keepItems (inputBox, 2, 1 + current.inputs.size());
    inputBox.clear (juce::dontSendNotification);
    inputBox.addItem (U ("Kein Eingang"), 1);
    for (int i = 0; i < current.inputs.size(); ++i)
        inputBox.addItem (current.inputs[i], i + 2);

    if (current.input.isEmpty())
    {
        inputBox.setSelectedId (1, juce::dontSendNotification);
        return;
    }

    const int index = current.inputs.indexOf (current.input);
    if (index >= 0)
    {
        inputBox.setSelectedId (index + 2, juce::dontSendNotification);
    }
    else
    {
        // chosen, but not there now: it stays chosen and is opened when it appears
        inputBox.addItem (current.input + U (" (nicht verbunden)"), kAbsentInputId);
        inputBox.setSelectedId (kAbsentInputId, juce::dontSendNotification);
    }
}

void ChordPanel::showValues()
{
    fillInputs();
    belowButton.setToggleState (! current.wholeKeyboard, juce::dontSendNotification);
    wholeButton.setToggleState (current.wholeKeyboard, juce::dontSendNotification);
    splitBox.setSelectedId (juce::jlimit (24, 96, current.split), juce::dontSendNotification);
    latchOn.setToggleState (current.latch, juce::dontSendNotification);
    latchOff.setToggleState (! current.latch, juce::dontSendNotification);
    lockSlider.setValue (juce::jlimit (150.0, 1000.0, (double) current.hybridLockMs), juce::dontSendNotification);

    // Dimmed: the split with the whole keyboard, the lock time unless the chord mode is Hybrid B.
    splitBox.setEnabled (! current.wholeKeyboard);
    learnButton.setEnabled (! current.wholeKeyboard || learning);
    lockSlider.setEnabled (current.hybridB);
}

void ChordPanel::changed()
{
    showValues();
    repaint();
    if (onChange)
        onChange (current);
}

//==============================================================================
void ChordPanel::resized()
{
    inputBox.setBounds (kPad, kInputY + kControlOffset, kContentW, kControlH);
    rangeRow.setBounds (kPad, kRangeY + kControlOffset, kContentW, kControlH);
    splitBox.setBounds (kPad, kSplitY + kControlOffset, kSplitBoxW, kControlH);
    learnButton.setBounds (kPad + kContentW - kLearnW, kSplitY + kControlOffset, kLearnW, kControlH);
    latchRow.setBounds (kPad, kLatchY + kControlOffset, kSwitchW, kControlH);
    lockSlider.setBounds (kPad, kLockY + kControlOffset, kContentW, kControlH);
    resetButton.setBounds (kPad, kResetY, kResetW, kResetH);
}

juce::String ChordPanel::statusText (juce::Colour& colour) const
{
    if (current.input.isEmpty())
    {
        colour = brand::colour::tertiary;
        return U ("kein Eingang gew\xc3\xa4hlt");
    }
    colour = current.inputOpen ? brand::colour::emerald : brand::colour::problem;
    return current.inputOpen ? U ("verbunden") : U ("nicht verbunden");
}

juce::String ChordPanel::recognisedText() const
{
    const bool flats = vm::chord::usesFlats (live.keyTonic);
    const juce::String dot = U (" \xc2\xb7 ");
    const int type = juce::jlimit (0, vm::chord::kScaleTypeCount - 1, live.scaleType);
    const juce::String scale = pcName (live.scaleRoot, flats) + " " + U (vm::chord::scaleName ((vm::chord::ScaleType) type));

    if (! live.active)
        return U ("Erkannt: \xe2\x80\x93") + dot + scale + U (" (Start-Tonart)");

    juce::String chord = U ("\xe2\x80\x93");
    if (live.root >= 0)
    {
        vm::chord::Chord c;
        c.root = (int8_t) juce::jlimit (0, 11, live.root);
        c.quality = (vm::chord::Quality) juce::jlimit (0, vm::chord::kQualityCount - 1, live.quality);
        c.bass = (int8_t) (live.bass >= 0 ? juce::jlimit (0, 11, live.bass) : -1);
        chord = juce::String::fromUTF8 (vm::chord::symbol (c, flats).c_str());
    }
    return U ("Erkannt: ") + chord + dot + scale + dot + U ("Tonart ")
         + juce::String::fromUTF8 (vm::chord::keyName (live.keyTonic, flats).c_str());
}

juce::String ChordPanel::hintText() const
{
    if (current.sameAsRemote)
        return U ("Dasselbe Ger\xc3\xa4t ist auch f\xc3\xbcr die MIDI-Steuerung gew\xc3\xa4hlt: Noten-Zuweisungen dort reagieren "
                  "auch auf Akkordtasten.");
    if (current.input.isEmpty())
        return U ("Kein Eingang gew\xc3\xa4hlt: Die Akkorde folgen der Start-Tonart.");
    if (! current.inputOpen)
        return U ("\xe2\x80\x9e") + current.input + U ("\xe2\x80\x9c ist nicht verbunden. Sobald das Ger\xc3\xa4t wieder da ist, wird "
                                                     "es ge\xc3\xb6" "ffnet.");
    return {};
}

void ChordPanel::paintKeys (juce::Graphics& g, juce::Rectangle<int> area) const
{
    using namespace brand;

    int whiteKeys = 0;
    for (int n = kLowestKey; n <= kHighestKey; ++n)
        whiteKeys += isBlack (n) ? 0 : 1;
    const float w = (float) area.getWidth() / (float) whiteKeys;
    const float h = (float) area.getHeight();
    const float x0 = (float) area.getX(), y0 = (float) area.getY();

    const auto inRange = [this] (int n) { return current.wholeKeyboard || n < current.split; };
    const auto whiteIndex = [] (int n) {
        int i = 0;
        for (int k = kLowestKey; k < n; ++k)
            i += isBlack (k) ? 0 : 1;
        return i;
    };

    for (int n = kLowestKey; n <= kHighestKey; ++n)
    {
        if (isBlack (n))
            continue;
        const juce::Rectangle<float> key (x0 + (float) whiteIndex (n) * w, y0, w - 1.0f, h);
        const juce::Colour c = keyHeld (live.keys, n) ? colour::crimson : colour::text;
        g.setColour (c.withMultipliedAlpha (inRange (n) ? 0.9f : 0.4f));
        g.fillRect (key);
    }
    for (int n = kLowestKey; n <= kHighestKey; ++n)
    {
        if (! isBlack (n))
            continue;
        const float x = x0 + (float) whiteIndex (n) * w - w * 0.3f;
        const juce::Rectangle<float> key (x, y0, w * 0.6f, h * 0.6f);
        const juce::Colour c = keyHeld (live.keys, n) ? colour::crimson : colour::display;
        g.setColour (c.withMultipliedAlpha (inRange (n) ? 1.0f : 0.4f));
        g.fillRect (key);
    }

    if (! current.wholeKeyboard && current.split > kLowestKey && current.split <= kHighestKey)
    {
        const float x = x0 + (float) whiteIndex (current.split) * w - (isBlack (current.split) ? w * 0.3f : 0.5f);
        g.setColour (colour::silver);
        g.fillRect (x - 1.0f, y0 - 3.0f, 2.0f, h + 6.0f);
    }
}

void ChordPanel::paint (juce::Graphics& g)
{
    using namespace brand;

    // Title, and on the right the state of the input with an activity dot.
    g.setColour (colour::text);
    g.setFont (font (15.0f, true));
    g.drawText (lang::tr ("Externe Akkorde"), juce::Rectangle<int> (kPad, kTitleY, kContentW, kTitleH), juce::Justification::centredLeft, false);

    juce::Colour stateColour;
    const juce::String state = statusText (stateColour);
    const juce::Font small = font (12.0f);
    const int textW = (int) std::ceil (juce::GlyphArrangement::getStringWidth (small, state));
    const int right = kPad + kContentW;
    const int midY = kTitleY + kTitleH / 2;
    g.setFont (small);
    g.setColour (stateColour);
    g.drawText (state, juce::Rectangle<int> (right - textW - 14, kTitleY, textW, kTitleH), juce::Justification::centredRight, false);
    g.fillEllipse ((float) (right - textW - 30), (float) midY - 4.0f, 8.0f, 8.0f);
    g.setColour (blink > 0 ? colour::silver : colour::separator);
    g.fillEllipse ((float) (right - 6), (float) midY - 3.0f, 6.0f, 6.0f);

    // Name lines; dimmed while the control does not apply.
    const auto nameLine = [&g] (const juce::String& name, const juce::String& value, int top, bool enabled)
    {
        const float alpha = enabled ? 1.0f : 0.5f;
        const juce::Rectangle<int> line (kPad, top, kContentW, kNameH);
        g.setFont (font (12.5f));
        g.setColour (colour::secondary.withMultipliedAlpha (alpha));
        g.drawText (name, line, juce::Justification::centredLeft, false);
        g.setColour (colour::text.withMultipliedAlpha (alpha));
        g.drawText (value, line, juce::Justification::centredRight, false);
    };
    nameLine (U ("MIDI-Eingang"), {}, kInputY, true);
    nameLine (U ("Akkordbereich"), {}, kRangeY, true);
    nameLine (U ("Trenn-Note"), {}, kSplitY, ! current.wholeKeyboard);
    nameLine (U ("Akkord halten (Auto-Latch)"), {}, kLatchY, true);
    nameLine (U ("Einrasten nach (Hybrid B)"), juce::String (juce::roundToInt (lockSlider.getValue())) + " ms", kLockY, current.hybridB);

    // What is recognised now, and the keys.
    g.setFont (font (12.5f));
    g.setColour (colour::text);
    g.drawText (recognisedText(), juce::Rectangle<int> (kPad, kRecognisedY, kContentW, kNameH), juce::Justification::centredLeft, true);
    paintKeys (g, juce::Rectangle<int> (kPad, kStripY, kContentW, kStripH));

    const juce::String hint = hintText();
    if (hint.isNotEmpty())
    {
        g.setFont (font (12.0f));
        g.setColour (colour::problem);
        g.drawFittedText (hint, juce::Rectangle<int> (kPad, kHintY, kContentW, kHintH), juce::Justification::topLeft, 2, 1.0f);
    }
}
