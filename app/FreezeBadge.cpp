// The "CHORD FREEZE" pill over the live display (see FreezeBadge.h).
#include "FreezeBadge.h"

#include "Brand.h"

namespace
{
    constexpr int kFlashMs = 400;

    const char* const kBadgeTip =
        "Chord Freeze ist an: Die Harmonie bleibt stehen. Aus mit \xe2\x80\x9aHarmonie halten\xe2\x80\x98, per MIDI oder, mit "
        "eingeschalteter Schnecken-Geste, die Schnecke schnell nach unten.";
}

FreezeBadge::FreezeBadge()
{
    setInterceptsMouseClicks (true, false);   // only for its tooltip; a click does nothing
    setTooltip (juce::String::fromUTF8 (kBadgeTip));
    setSize (kWidth, kHeight);
    setVisible (false);
}

void FreezeBadge::setOn (bool shouldBeOn, bool flash)
{
    if (shouldBeOn != on)
    {
        on = shouldBeOn;
        setVisible (on);
    }

    if (flash && on)
    {
        flashing = true;
        startTimer (kFlashMs);
        repaint();
    }
    else if (! on && flashing)
    {
        flashing = false;
        stopTimer();
    }
}

void FreezeBadge::paint (juce::Graphics& g)
{
    using namespace brand;

    const float border = flashing ? 3.0f : 1.5f;
    const auto pill = getLocalBounds().toFloat().reduced (border * 0.5f);
    const float radius = pill.getHeight() * 0.5f;

    g.setColour (colour::display.withAlpha (0.85f));
    g.fillRoundedRectangle (pill, radius);
    if (flashing)
    {
        g.setColour (colour::emerald.withAlpha (0.25f));
        g.fillRoundedRectangle (pill, radius);
    }

    g.setColour (colour::emerald);
    g.drawRoundedRectangle (pill, radius, border);
    g.setFont (font (12.5f, true));
    g.drawText ("CHORD FREEZE", getLocalBounds(), juce::Justification::centred, false);
}

void FreezeBadge::timerCallback()
{
    stopTimer();
    flashing = false;
    repaint();
}
