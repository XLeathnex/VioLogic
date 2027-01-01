#include "Language.h"
#include "IntonationView.h"

#include "Brand.h"

#include <cmath>

using namespace brand;

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    using State = vm::Intonation::State;
    using Reference = vm::Intonation::Reference;

    constexpr float kScaleCents = 50.0f;   // the scale reaches -50 .. +50 cents

    const char* const kTip =
        "Intonation: Wie weit der Ton vom Zielton (gro\xc3\x9f dar\xc3\xbc" "ber) entfernt ist. Die Nadel zeigt den gleitenden "
        "Mittelwert der Tonh\xc3\xb6he ohne das Vibrato; das helle Band um sie ist die Breite des Vibratos. Innerhalb "
        "\xc2\xb1" "5 Cent leuchtet sie ruhig gr\xc3\xbcn, dar\xc3\xbc" "ber oder darunter zeigen \xe2\x96\xb2 zu hoch und "
        "\xe2\x96\xbc zu tief die Richtung. Bezug Temperiert: gleichstufig vom Kammerton aus. Bezug Rein (Tonart): jede Stufe "
        "der aktiven Tonart rein \xc3\xbc" "ber ihrem Grundton (gro\xc3\x9f" "e Terz 5/4, Quinte 3/2 ...), mit externen Akkorden "
        "\xc3\xbc" "ber dem Grundton der Skala des Akkords; T\xc3\xb6ne au\xc3\x9f" "erhalb der Tonart temperiert. "
        "Ein Klick w\xc3\xa4hlt den Bezug oder blendet die Anzeige aus.";

    const char* const kHiddenTip =
        "Stimmung von \xe2\x88\x92" "50 bis +50 Cent und die Frequenz. Ein Klick blendet die Intonationsanzeige ein: "
        "Zielton, Cent-Abweichung ohne Vibrato, gr\xc3\xbcn innerhalb \xc2\xb1" "5 Cent, Bezug temperiert oder rein.";

    juce::Colour stateColour (State s, bool settled)
    {
        if (! settled || s == State::None)
            return colour::silver;   // no verdict (yet)
        switch (s)
        {
            case State::InTune: return colour::emerald.brighter (0.25f);
            case State::Flat:
            case State::Sharp:  return colour::problem;
            case State::None:
            default:            return colour::tertiary;
        }
    }

    juce::String centsText (float cents)
    {
        const int c = juce::roundToInt (cents);
        return (c > 0 ? juce::String ("+") : (c < 0 ? text ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (c)) + " ct";
    }

    /** A triangle pointing up (sharp) or down (flat), or a dot (in tune), in `box`. */
    void paintIndicator (juce::Graphics& g, juce::Rectangle<float> box, State s)
    {
        if (s == State::InTune)
        {
            const float d = box.getHeight() * 0.62f;
            g.fillEllipse (box.withSizeKeepingCentre (d, d));
            return;
        }
        const auto b = box.withSizeKeepingCentre (box.getHeight() * 0.92f, box.getHeight() * 0.78f);
        juce::Path p;
        if (s == State::Sharp)
            p.addTriangle (b.getCentreX(), b.getY(), b.getRight(), b.getBottom(), b.getX(), b.getBottom());
        else
            p.addTriangle (b.getX(), b.getY(), b.getRight(), b.getY(), b.getCentreX(), b.getBottom());
        g.fillPath (p);
    }
}

//==============================================================================
IntonationMeter::IntonationMeter()
{
    setOpaque (true);
    setTooltip (text (kTip));
    update();
}

bool IntonationMeter::Look::operator== (const Look& o) const noexcept
{
    return on == o.on && enabled == o.enabled && active == o.active && settled == o.settled && inScale == o.inScale
        && note == o.note && keyRoot == o.keyRoot && centiCents == o.centiCents && vibrato == o.vibrato
        && hzTenths == o.hzTenths && state == o.state && reference == o.reference;
}

void IntonationMeter::show (uint64_t packedReading, float a4Hz, bool detectionOn)
{
    reading = vm::Intonation::unpack (packedReading);
    if (reading.note != shownNote)
        state = State::None;   // a new target (also one this window missed the start of): the verdict starts again
    shownNote = reading.note;
    a4 = a4Hz > 0.0f ? a4Hz : 440.0f;
    enabled = detectionOn;
    state = enabled && reading.active && reading.settled ? vm::Intonation::classify (reading.centsFor (ref), state, reading.slack())
                                                         : State::None;   // a new note: the verdict starts again
    update();
}

void IntonationMeter::setShown (bool shown)
{
    if (shown == shownOn)
        return;
    shownOn = shown;
    setOpaque (shown);   // off: the host's own line shows through
    setTooltip (text (shown ? kTip : kHiddenTip));
    update();
    repaint();
}

void IntonationMeter::setReference (Reference r)
{
    if (r == ref)
        return;
    ref = r;
    state = State::None;   // the hysteresis starts again on the new deviation
    if (enabled && reading.active && reading.settled)
        state = vm::Intonation::classify (reading.centsFor (ref), state, reading.slack());
    update();
}

void IntonationMeter::update()
{
    Look now;
    now.on = shownOn;
    now.enabled = enabled;
    now.active = reading.active;
    now.settled = reading.settled;
    now.inScale = reading.inScale;
    now.note = reading.note;
    now.keyRoot = reading.keyRoot;
    now.state = state;
    now.reference = ref;
    if (reading.active)
    {
        // a tenth of a cent moves the needle by a fraction of a pixel; the vibrato band to a cent
        now.centiCents = juce::roundToInt (reading.centsFor (ref) * 10.0f);
        now.vibrato = juce::roundToInt (reading.vibrato);
        const float target = (float) reading.note + (ref == Reference::Just ? reading.justOffset * 0.01f : 0.0f);
        now.hzTenths = juce::roundToInt (vm::Intonation::noteHz (target, a4) * 10.0f);
    }
    if (now == look)
        return;
    look = now;
    if (shownOn)
        repaint();   // off: nothing of it is painted (setShown repaints the change)
}

juce::String IntonationMeter::stateText (State s)
{
    switch (s)
    {
        case State::InTune: return text ("sauber");
        case State::Sharp:  return text ("zu hoch");
        case State::Flat:   return text ("zu tief");
        case State::None:
        default:            return {};
    }
}

juce::String IntonationMeter::referenceText (Reference r, const vm::Intonation::Reading& reading)
{
    if (r == Reference::Tempered)
        return text ("Temperiert");
    if (reading.note < 0)
        return text ("Rein (Tonart)");   // no reading yet: the key is named with the first note
    if (reading.keyRoot < 0)
        return text ("Rein: keine Tonart");
    if (! reading.inScale)
        return text ("Temperiert (au\xc3\x9f" "er Tonart)");
    return text ("Rein \xc3\xbc" "ber ") + juce::String::fromUTF8 (vm::Intonation::pitchName (reading.keyRoot));
}

//==============================================================================
void IntonationMeter::paint (juce::Graphics& g)
{
    if (! shownOn)
        return;   // transparent: the host's own tuning line shows

    g.fillAll (colour::display);
    auto r = getLocalBounds().toFloat();
    const float h = r.getHeight();
    auto bar = r.removeFromTop (std::round (h * 0.34f));
    auto info = r.removeFromBottom (std::round (h * 0.25f));
    auto value = r.reduced (0.0f, juce::jmax (1.0f, std::round (h * 0.03f)));

    const bool live = enabled && reading.active;
    const float cents = live ? reading.centsFor (ref) : 0.0f;
    const auto needle = stateColour (state, reading.settled);

    // the scale: a track, the window of +-5 cents, a tick every 10 cents, the centre across the bar
    const auto track = bar.reduced (0.0f, std::round (bar.getHeight() * 0.2f));
    const auto xOf = [&track] (float c)
    {
        return track.getX() + track.getWidth() * (0.5f + juce::jlimit (-kScaleCents, kScaleCents, c) / (2.0f * kScaleCents));
    };
    g.setColour (colour::control);
    g.fillRoundedRectangle (track, 3.0f);
    const bool green = live && reading.settled && state == State::InTune;
    g.setColour (colour::emerald.withAlpha (green ? 0.6f : 0.25f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (-vm::Intonation::kInTuneCents), track.getY(),
                                                            xOf (vm::Intonation::kInTuneCents), track.getBottom()));
    for (int c = -40; c <= 40; c += 10)
    {
        const float x = std::round (xOf ((float) c));
        if (c == 0)
        {
            g.setColour (colour::silver);
            g.fillRect (x - 0.5f, bar.getY(), 1.0f, bar.getHeight());
        }
        else
        {
            const float th = track.getHeight() * (c % 20 == 0 ? 0.55f : 0.35f);
            g.setColour (colour::silver.withAlpha (0.45f));
            g.fillRect (x - 0.5f, track.getBottom() - th, 1.0f, th);
        }
    }

    if (live)
    {
        // the vibrato's width around the needle, faint
        if (reading.vibrato >= 1.0f)
        {
            g.setColour (colour::silver.withAlpha (0.16f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (cents - reading.vibrato), track.getY(),
                                                                    xOf (cents + reading.vibrato), track.getBottom()));
        }

        // the needle; beyond the scale an arrow head at its end, pointing out
        const float w = juce::jmax (4.0f, std::round (h * 0.075f));
        const float x = xOf (cents);
        g.setColour (needle);
        if (std::abs (cents) > kScaleCents)
        {
            const float dir = cents > 0.0f ? 1.0f : -1.0f;
            const float tipX = cents > 0.0f ? bar.getRight() : bar.getX();
            juce::Path p;
            p.addTriangle (tipX, bar.getCentreY(), tipX - dir * bar.getHeight() * 0.6f, bar.getY(),
                           tipX - dir * bar.getHeight() * 0.6f, bar.getBottom());
            g.fillPath (p);
        }
        else
        {
            g.fillRoundedRectangle (juce::jlimit (bar.getX(), bar.getRight() - w, x - w * 0.5f), bar.getY(), w, bar.getHeight(), w * 0.5f);
        }
    }

    // the state with its arrow at the left, the cents large at the right
    const float valueSize = juce::jmin (value.getHeight() * 0.95f, 48.0f);
    if (live)
    {
        const auto big = font (valueSize, true);
        const auto c = centsText (cents);
        const float cw = juce::GlyphArrangement::getStringWidth (big, c) + 2.0f;
        g.setColour (needle);
        g.setFont (big);
        g.drawText (c, value.removeFromRight (cw), juce::Justification::centredRight, false);

        if (reading.settled && state != State::None)
        {
            const float s = value.getHeight() * 0.62f;
            auto indicator = value.removeFromLeft (s);
            paintIndicator (g, indicator.withSizeKeepingCentre (s, s), state);
            value.removeFromLeft (s * 0.35f);
            g.setFont (font (juce::jmin (value.getHeight() * 0.66f, 28.0f), true));
            g.drawText (stateText (state), value, juce::Justification::centredLeft, true);
        }
    }
    else
    {
        g.setColour (colour::tertiary);
        g.setFont (font (juce::jmin (value.getHeight() * 0.62f, 24.0f)));
        g.drawText (enabled ? text ("Kein Ton") : text ("Erkennung aus"), value, juce::Justification::centredLeft, true);
    }

    // the reference at the left, the target's frequency at the right, the vibrato between where it fits
    const auto small = font (juce::jlimit (10.0f, 16.0f, info.getHeight() * 0.85f));
    g.setFont (small);
    const auto refText = referenceText (ref, reading);
    juce::String hz, vibrato;
    if (live)
    {
        const float target = (float) reading.note + (ref == Reference::Just ? reading.justOffset * 0.01f : 0.0f);
        hz = juce::String (vm::Intonation::noteHz (target, a4), 1).replaceCharacter ('.', ',') + " Hz";
        if (reading.vibrato >= 1.0f)
            vibrato = text ("Vibrato \xc2\xb1") + juce::String (juce::roundToInt (reading.vibrato)) + " ct";
    }
    const float wRef = juce::GlyphArrangement::getStringWidth (small, refText);
    const float wHz = juce::GlyphArrangement::getStringWidth (small, hz);
    const float wVib = juce::GlyphArrangement::getStringWidth (small, vibrato);
    const float gap = 12.0f;
    g.setColour (colour::secondary);
    g.drawText (refText, info, juce::Justification::centredLeft, true);
    if (hz.isNotEmpty() && wRef + gap + wHz <= info.getWidth())
    {
        g.setColour (colour::silver);
        g.drawText (hz, info, juce::Justification::centredRight, false);
        if (vibrato.isNotEmpty() && wRef + wVib + wHz + 2.0f * gap <= info.getWidth())
        {
            g.setColour (colour::secondary);
            g.drawText (vibrato, info.withTrimmedLeft (wRef + gap).withTrimmedRight (wHz + gap), juce::Justification::centred, false);
        }
    }
}

void IntonationMeter::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked())
        showMenu();
}

void IntonationMeter::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, text ("Bezug: Temperiert"), true, ref == Reference::Tempered);
    menu.addItem (2, text ("Bezug: Rein (Tonart)"), true, ref == Reference::Just);
    menu.addSeparator();
    menu.addItem (3, shownOn ? text ("Intonationsanzeige ausblenden") : text ("Intonationsanzeige einblenden"));

    juce::Component::SafePointer<IntonationMeter> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0)
            return;
        auto& self = *safeThis;
        if (id == 1 || id == 2)
        {
            const auto chosen = id == 1 ? Reference::Tempered : Reference::Just;
            self.setReference (chosen);
            if (self.onReference)
                self.onReference (chosen);
        }
        else if (id == 3)
        {
            const bool shown = ! self.shownOn;
            self.setShown (shown);
            if (self.onShown)
                self.onShown (shown);
        }
    });
}
