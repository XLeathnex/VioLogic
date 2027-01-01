// The "CHORD FREEZE" pill over the live display (see FreezeBadge.h).
#include "Language.h"
#include "FreezeBadge.h"

#include "Brand.h"
#include "Theme.h"

namespace
{
    constexpr int kFlashMs = 400;

    juce::String local (const char* de, const char* en)
    {
        return juce::String::fromUTF8 (lang::english() ? en : de);
    }
}

FreezeBadge::FreezeBadge (bool forSolo) : solo (forSolo)
{
    setInterceptsMouseClicks (true, false);
    updateLanguage();
    setSize (kWidth, kHeight);
    setVisible (false);
}

void FreezeBadge::updateLanguage()
{
    setTooltip (solo ? local ("Solo Freeze ist aktiv. Zum Freigeben Hold erneut drücken oder Step in einer Spielpause auslösen.",
                              "Solo Freeze is active. Press Hold again or trigger Step during a rest to release the note.")
                     : local ("Chord Freeze ist aktiv. Zum Freigeben Hold erneut drücken oder Step in einer Spielpause auslösen.",
                              "Chord Freeze is active. Press Hold again or trigger Step during a rest to release the chord."));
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
    g.drawText (solo ? "SOLO FREEZE" : "CHORD FREEZE", getLocalBounds(), juce::Justification::centred, false);
}

void FreezeBadge::timerCallback()
{
    stopTimer();
    flashing = false;
    repaint();
}

FreezeMatrix::FreezeMatrix()
{
    setComponentID ("freezeMatrix");
    for (auto& b : lanes)
    {
        setSwitchStyle (b, SwitchStyle::status);
        b.setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    for (auto& column : modes)
        for (auto& b : column)
        {
            const bool step = &b == &column[1];
            b.setButtonText (step ? "Step" : "Hold");
            b.setConnectedEdges (step ? juce::Button::ConnectedOnLeft : juce::Button::ConnectedOnRight);
            b.setColour (juce::TextButton::buttonOnColourId, brand::colour::emeraldDim);
            b.setColour (juce::TextButton::textColourOffId, brand::colour::silver);
            b.setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
}

juce::Rectangle<int> FreezeMatrix::cell (int column, int row) const noexcept
{
    const int rowHeight = getHeight() / 4 + 2;
    const int heading = getHeight() - rowHeight * 3;
    const int width = (getWidth() - 54) / 2;
    return { column == 0 ? 0 : getWidth() - (3 - column) * width,
             row == 0 ? 0 : heading + (row - 1) * rowHeight,
             column == 0 ? getWidth() - 2 * width : width, row == 0 ? heading : rowHeight };
}

void FreezeMatrix::paint (juce::Graphics& g)
{
    using namespace brand;
    g.setColour (colour::grid);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4);
    g.setColour (colour::silver);
    g.setFont (font (12.0f, true));
    g.drawText ("Solo", cell (1, 0), juce::Justification::centred);
    g.drawText (local ("Akkorde", "Chords"), cell (2, 0), juce::Justification::centred);
    const juce::Colour tints[] = { juce::Colour (0xff579ceb), colour::orange };
    const char* labels[] = { "Audio", "MIDI", "Freeze" };
    for (int row = 1; row <= 3; ++row)
    {
        const auto label = cell (0, row);
        if (row <= 2)
        {
            const auto ink = tints[row-1];
            g.setColour (colour::display.interpolatedWith (ink, 0.145f));
            g.fillRect (label.withWidth (getWidth()));
            g.setColour (ink);
            g.fillRect (label.withWidth (3));
        }
        g.setColour (colour::text);
        g.drawText (labels[row-1], label.withTrimmedLeft (9), juce::Justification::centredLeft);
        g.setColour (colour::hairline.withAlpha (0.62f));
        g.fillRect (label.withWidth (getWidth()).withHeight (1));
    }
    for (int column = 1; column <= 2; ++column)
        g.fillRect (cell (column, 0).withWidth (1).withHeight (getHeight()));
}

void FreezeMatrix::resized()
{
    for (int i = 0; i < 4; ++i)
        lanes[i].setBounds (cell (1 + i % 2, 1 + i / 2).reduced (12, 2));
    for (int i = 0; i < 2; ++i)
    {
        auto slot = cell (i + 1, 3).reduced (3, 2);
        modes[i][0].setBounds (slot.removeFromLeft (slot.getWidth() / 2));
        modes[i][1].setBounds (slot);
    }
}

void FreezeMatrix::update (const bool (&states)[4], bool soloBlocked, bool soloStep, bool chordStep)
{
    constexpr auto quiet = juce::dontSendNotification;
    const juce::String tips[] = {
        soloBlocked ? local ("Audio Solo ist zum Phasenschutz stumm. Wähle im Akkordbereich für Audio „Nur Akkorde“, um den separaten Soloweg zu nutzen.",
                             "Audio Solo is muted to prevent phase cancellation. Select Chords only for audio to use the separate solo path.")
                    : local ("Audio Solo schaltet die gespielte Geige auf die Solo-Ausgänge.",
                             "Audio Solo sends the live violin to the solo outputs."),
        local ("Audio Akkorde schaltet die vom Harmonizer erzeugten Stimmen ein oder aus.",
               "Audio Chords turns the harmonizer voices on or off."),
        local ("MIDI Solo sendet die gespielte Note auf dem Solo-Kanal.",
               "MIDI Solo sends the played note on the solo channel."),
        local ("MIDI Akkorde sendet die Akkordstimmen auf dem eingestellten MIDI-Kanal.",
               "MIDI Chords sends the chord notes on the selected MIDI channel.")
    };
    for (int i = 0; i < 4; ++i)
    {
        lanes[i].setTitle (juce::String (i < 2 ? "Audio " : "MIDI ") + (i % 2 == 0 ? "Solo" : local ("Akkorde", "Chords")));
        lanes[i].setButtonText (states[i] ? local ("An", "On") : local ("Aus", "Off"));
        lanes[i].setToggleState (states[i], quiet);
        lanes[i].setTooltip (tips[i]);
    }
    lanes[0].setEnabled (! soloBlocked);
    for (int column = 0; column < 2; ++column)
    {
        const juce::String part = column == 0 ? "Solo" : local ("Akkorde", "Chords");
        for (int step = 0; step < 2; ++step)
        {
            auto& b = modes[column][step];
            b.setTitle ("Freeze " + part + " · " + b.getButtonText());
            b.setToggleState ((column == 0 ? soloStep : chordStep) == (step != 0), quiet);
            b.setTooltip (part + " · " + (step == 0
                ? local ("Hold wählen. Bei ausgewähltem Hold erneut drücken, um einzufrieren oder freizugeben.",
                         "Select Hold. Press the selected Hold again to freeze or release.")
                : local ("Step wählen. Bei ausgewähltem Step übernimmt jeder Druck den aktuellen Klang. Ein Druck in einer Pause gibt ihn nach der Mute-Toleranz frei.",
                         "Select Step. Each press on the selected Step captures the current sound. Press during a rest to release it after the mute tolerance.")));
        }
    }
    repaint();
}
