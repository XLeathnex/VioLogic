#include "Language.h"
#include "BusPanel.h"
#include "Brand.h"

namespace
{
    constexpr auto quiet = juce::dontSendNotification;
    const char* const names[] = { "Solo Dry", "Solo Wet", "Harmonie Dry", "Harmonie Wet" };
    const char* const tips[] = {
        "Direkt hinter der Eingangsverstärkung. Umgeht alle Effekte.",
        "Solo nach Klangformung ohne Formantenkorrektur und den für AS aktiven Effekten.",
        "Harmoniestimmen aus dem Harmonizer vor den Effekten 2 bis 5.",
        "Harmoniestimmen mit den für AH aktiven Effekten."
    };
    void choose (juce::ComboBox& b, int ch, int count)
    {
        b.clear (quiet);
        b.addItem (lang::tr ("Aus"), 1);
        for (int i = 1; i <= 16; ++i)
        {
            b.addItem (juce::String (i), i + 1);
            b.setItemEnabled (i + 1, i <= count);
        }
        b.setSelectedId (ch + 1, quiet);
    }
}

BusPanel::BusPanel (Read read, Write write) : get (std::move (read)), apply (std::move (write))
{
    for (auto* b : { &device, &legacy }) addAndMakeVisible (b);
    addAndMakeVisible (useBuses);
    device.setTooltip (juce::String::fromUTF8 (lang::english() ? "Output device for the stereo mix and all four buses." : "Ausgabegerät für die Stereosumme und alle vier Busse."));
    legacy.setTooltip (juce::String::fromUTF8 (lang::english() ? "Stereo pair used with the four buses switched off." : "Ausgangspaar der Stereosumme bei ausgeschalteten Bussen."));
    device.onChange = [this]
    {
        const auto id = device.getSelectedId();
        if (id > 0 && id <= current.devices.size() + 1)
            apply (id == 1 ? juce::String() : current.devices[id - 2], 0, current.matrix);
        refresh (get());
    };
    legacy.onChange = [this]
    {
        if (legacy.getSelectedId() > 0)
            apply (current.chosen, legacy.getSelectedId() - 1, current.matrix);
        refresh (get());
    };
    useBuses.onClick = [this]
    {
        current.matrix.enabled = useBuses.getToggleState();
        apply (current.chosen, current.pair, current.matrix);
        refresh (get());
    };
    useBuses.setTooltip (juce::String::fromUTF8 ("Aus behält die bisherige Stereosumme bei. Ein aktiviert die vier globalen Busse, auch für virtuelle Ausgänge."));
    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (pair[i]);
        pair[i].setTooltip (juce::String::fromUTF8 (tips[i]));
        pair[i].onChange = [this, i]
        {
            const int id = pair[i].getSelectedId();
            if (!id) return;
            current.matrix.channels[(size_t) i * 2] = id == 1 ? 0 : (id - 2) * 2 + 1;
            current.matrix.channels[(size_t) i * 2 + 1] = id == 1 ? 0 : (id - 2) * 2 + 2;
            apply (current.chosen, current.pair, current.matrix);
            refresh (get());
        };
        for (int j : { 2 * i, 2 * i + 1 })
        {
            addAndMakeVisible (side[j]);
            side[j].setTooltip (juce::String::fromUTF8 (tips[i]) + juce::String::fromUTF8 (" Links und rechts auf demselben Kanal ergeben Mono."));
            side[j].onChange = [this, j]
            {
                if (!side[j].getSelectedId()) return;
                current.matrix.channels[(size_t) j] = side[j].getSelectedId() - 1;
                apply (current.chosen, current.pair, current.matrix);
                refresh (get());
            };
        }
    }
    refresh (get());
    startTimerHz (2);
}

void BusPanel::timerCallback()
{
    if (!isShowing()) return;
    auto s = get();
    if (s.devices != current.devices || s.outputDevice != current.outputDevice || s.inputDevice != current.inputDevice
        || s.available != current.available || s.systemDefault != current.systemDefault || s.notice != current.notice)
        refresh (std::move (s));
}

void BusPanel::refresh (AudioPanel::Output s)
{
    current = std::move (s);
    const auto& m = current.matrix;
    useBuses.setToggleState (m.enabled, quiet);
    lang::keepItems (device, 2, 1 + current.devices.size());
    lang::keepText (legacy);
    device.clear (quiet);
    device.addItem (lang::tr ("Automatisch") + (current.systemDefault.isEmpty() ? juce::String() : " (" + current.systemDefault + ")"), 1);
    device.addItemList (current.devices, 2);
    if (current.chosenMissing) device.addItem (current.chosen + lang::tr (" (fehlt)"), 1000);
    device.setSelectedId (current.chosenMissing ? 1000 : current.chosen.isEmpty() ? 1 : current.devices.indexOf (current.chosen) + 2, quiet);
    legacy.clear (quiet);
    legacy.addItemList (current.pairs, 1);
    if (legacy.getNumItems() == 0) legacy.addItem (routing::pairLabel (current.pair, 0), current.pair + 1);
    legacy.setSelectedId (current.pair + 1, quiet);
    legacy.setEnabled (!m.enabled && current.available > 0);
    bool overlap = false, missing = false;
    const int count = current.available;
    for (int i = 0; i < 4; ++i)
    {
        auto& menu = pair[i];
        menu.clear (quiet);
        menu.addItem (lang::tr ("Aus"), 1);
        for (int p = 0; p < 8; ++p)
        {
            menu.addItem (juce::String (2 * p + 1) + " / " + juce::String (2 * p + 2), 2 + p);
            menu.setItemEnabled (2 + p, 2 * p + 2 <= count);
        }
        const int l = m.channels[2 * (size_t) i], r = m.channels[2 * (size_t) i + 1];
        menu.setTextWhenNothingSelected (lang::tr ("Einzeln"));
        menu.setSelectedId (l == 0 && r == 0 ? 1 : l % 2 && r == l + 1 ? 2 + l / 2 : 0, quiet);
        choose (side[2 * i], l, count);
        choose (side[2 * i + 1], r, count);
        for (auto* b : { &menu, &side[2 * i], &side[2 * i + 1] })
            b->setEnabled (m.enabled && count > 0);
        overlap |= m.conflict (i);
        missing |= l > count || r > count;
    }
    warning = current.notice;
    if (warning.isEmpty())
    {
        if (current.chosenMissing) warning = juce::String::fromUTF8 ("Das gewählte Gerät ist nicht verbunden.");
        else if (!m.enabled) warning = juce::String::fromUTF8 ("Stereosumme aktiv. Für getrennte Ausgänge „Vier Stereo-Busse“ einschalten.");
        else if (!count) warning = juce::String::fromUTF8 ("Kein Ausgabegerät aktiv.");
        else if (missing) warning = juce::String::fromUTF8 ("Nicht verfügbare Ausgänge bleiben stumm.");
        else if (overlap) warning = juce::String::fromUTF8 ("Kanäle doppelt belegt. Die Signale werden addiert.");
        else warning = juce::String::fromUTF8 ("Die Zuordnung bleibt beim Preset-Wechsel erhalten.");
    }
    repaint();
}

void BusPanel::resized()
{
    auto r = getLocalBounds();
    auto row = r.removeFromTop (30);
    useBuses.setBounds (row.removeFromRight (162));
    row.removeFromRight (12);
    legacy.setBounds (row.removeFromRight (113));
    row.removeFromRight (10);
    device.setBounds (row.withTrimmedLeft (83));
    r.removeFromTop (6);
    r.removeFromBottom (32);
    table = r;
    r.removeFromTop (23);
    const int h = r.getHeight() / 4;
    for (int i = 0; i < 4; ++i)
    {
        auto b = r.removeFromTop (h).reduced (0, 3).withTrimmedLeft (150);
        pair[i].setBounds (b.removeFromLeft (108));
        b.removeFromLeft (16);
        side[2 * i].setBounds (b.removeFromLeft (76));
        b.removeFromLeft (16);
        side[2 * i + 1].setBounds (b.removeFromLeft (76));
    }
}

void BusPanel::paint (juce::Graphics& g)
{
    using namespace brand;
    g.setColour (colour::text);
    g.setFont (font (14, true));
    g.drawText (lang::tr ("Ausgang"), 0, 0, 80, 30, juce::Justification::centredLeft);
    g.setColour (colour::secondary);
    g.setFont (font (12));
    auto r = table;
    auto top = r.removeFromTop (23);
    const int starts[] = { 0, 150, 274, 366, 458 };
    const char* headers[] = { "Stereobus", "Paar", "Links", "Rechts", "Status" };
    for (int i = 0; i < 5; ++i)
        g.drawText (lang::tr (headers[i]), top.getX() + starts[i], top.getY(), 120, 23, juce::Justification::centredLeft);
    int h = r.getHeight() / 4;
    const auto& m = current.matrix;
    for (int i = 0; i < 4; ++i)
    {
        auto b = r.removeFromTop (h);
        g.setColour (colour::separator);
        g.fillRect (b.withHeight (1));
        g.setColour (i < 2 ? colour::emerald : colour::orange);
        g.fillRect (b.reduced (0, 9).withWidth (3));
        g.setColour (colour::text);
        g.setFont (font (13.5f, true));
        g.drawText (lang::tr (names[i]), b.withTrimmedLeft (12), juce::Justification::centredLeft);
        const int l = m.channels[2 * (size_t) i], rr = m.channels[2 * (size_t) i + 1];
        bool active = m.enabled && (l || rr);
        bool missing = l > current.available || rr > current.available || current.outputDevice.isEmpty();
        g.setFont (font (12.5f));
        g.setColour (!active ? colour::secondary : missing || m.conflict (i) ? colour::problem : colour::emerald);
        g.drawText (lang::tr (!active ? "Aus" : missing ? "Fehlt" : m.conflict (i) ? "Doppelt" : l == rr ? "Mono" : "Aktiv"),
                    b.withTrimmedLeft (458), juce::Justification::centredLeft);
    }
    g.setColour (colour::silver);
    g.drawText (lang::tr (warning), getLocalBounds().removeFromBottom (30), juce::Justification::centredLeft);
}
