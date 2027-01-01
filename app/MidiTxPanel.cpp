#include "Language.h"
#include "MidiTxPanel.h"

#include "AudioHost.h"
#include "Brand.h"
#include "SettingsStore.h"

#include <algorithm>
#include <array>

namespace
{
    namespace colour = brand::colour;
    using vm::tx::Kind;
    using vm::tx::Port;
    using vm::tx::Row;
    constexpr int kHistory = 160;

    juce::String t (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    juce::String portName (Port p) { return p == Port::standard ? "VioLogic" : "VioLogic VMP"; }

    std::array<juce::String, 4> cells (const Row& row)
    {
        juce::String kind, value;
        const auto note = [&] { return "Note " + juce::String (row.index); };
        switch (row.kind)
        {
            case Kind::noteOn:       kind = "Note an"; value = note() + "  /  Velocity " + juce::String (row.value); break;
            case Kind::noteOff:      kind = "Note aus"; value = note(); break;
            case Kind::polyPressure: kind = "Tastendruck"; value = note() + "  /  " + juce::String (row.value); break;
            case Kind::controller:   kind = row.index == 11 ? "CC 11 / Expression" : "CC " + juce::String (row.index);
                                     value = juce::String (row.value); break;
            case Kind::program:      kind = "Programmwechsel"; value = juce::String (row.value); break;
            case Kind::pressure:     kind = "Kanaldruck"; value = juce::String (row.value); break;
            case Kind::bend:         kind = "Pitch Bend"; value = juce::String (row.value) + "  /  Mitte 8192"; break;
            case Kind::context:      kind = "VMP-Kontext"; value = "Inhalt ausgeblendet"; break;
        }
        return { portName (row.port), row.channel == 0 ? t ("—") : juce::String (row.channel), kind, value };
    }

    void drawCells (juce::Graphics& g, juce::Rectangle<int> r, const std::array<juce::String, 4>& values)
    {
        r.removeFromLeft (10);
        g.drawText (values[0], r.removeFromLeft (114), juce::Justification::centredLeft);
        g.drawText (values[1], r.removeFromLeft (58), juce::Justification::centredLeft);
        g.drawText (values[2], r.removeFromLeft (141), juce::Justification::centredLeft);
        g.drawText (values[3], r.withTrimmedRight (6), juce::Justification::centredLeft);
    }
}

MidiTxPanel::MidiTxPanel (AudioHost& output, const AppSettings& settings)
    : host (output), config (settings)
{
    history.reserve (kHistory + 2 * vm::tx::Monitor::capacity);
    filtered.reserve (kHistory);
    for (auto* l : { &title, &intro, &normal, &bridge, &filterLabel, &logState, &privacy })
    {
        l->setBorderSize ({ 0, 0, 0, 0 });
        l->setFont (brand::font (13.0f));
        l->setJustificationType (juce::Justification::centredLeft);
        l->setColour (juce::Label::textColourId, colour::secondary);
        addAndMakeVisible (*l);
    }
    title.setFont (brand::font (23.0f, true));
    title.setColour (juce::Label::textColourId, colour::text);
    title.setText ("MIDI-Monitor", juce::dontSendNotification);
    intro.setText (t ("Sieh, was VioLogic an die beiden MIDI-Ausgänge übergibt.\n"
                      "Das zeigt nicht, ob das Zielprogramm es empfängt."), juce::dontSendNotification);
    normal.setColour (juce::Label::textColourId, colour::silver);
    bridge.setColour (juce::Label::textColourId, colour::silver);
    filterLabel.setText ("Ausgang:", juce::dontSendNotification);
    privacy.setText (t ("Bis zu 160 Ereignisse, nur in diesem Fenster.\n"
                        "Beim Ausschalten oder Verlassen geleert. Kein Dateiexport."), juce::dontSendNotification);

    capture.setButtonText ("MIDI anzeigen");
    capture.setTooltip (t ("Zeigt neue gesendete Ereignisse, ohne die MIDI-Ausgabe zu verändern."));
    capture.onClick = [this] { setCapture (capture.getToggleState()); };
    addAndMakeVisible (capture);

    clear.setButtonText ("Liste leeren");
    clear.setTooltip ("Entfernt nur die Anzeige. Spiel und MIDI-Ausgabe laufen weiter.");
    clear.onClick = [this]
    {
        host.midiTx.clear();
        clearRows();
        refreshStatus();
    };
    addAndMakeVisible (clear);

    follow.setButtonText ("Automatisch scrollen");
    follow.setToggleState (true, juce::dontSendNotification);
    follow.onClick = [this] { refreshRows(); };
    addAndMakeVisible (follow);

    filter.addItem ("Beide", 1);
    filter.addItem ("VioLogic", 2);
    filter.addItem ("VioLogic VMP", 3);
    filter.setSelectedId (1, juce::dontSendNotification);
    filter.onChange = [this] { refreshRows(); };
    addAndMakeVisible (filter);

    list.setName ("Gesendete MIDI-Ereignisse");
    list.setRowHeight (25);
    list.setColour (juce::ListBox::backgroundColourId, colour::display);
    list.setModel (this);
    addAndMakeVisible (list);
    refreshStatus();
    startTimerHz (8);
}

MidiTxPanel::~MidiTxPanel()
{
    stopTimer();
    list.setModel (nullptr);
    host.midiTx.stop();
}

void MidiTxPanel::setCapture (bool on)
{
    if (on && isShowing())
        host.midiTx.start();
    else
    {
        capture.setToggleState (false, juce::dontSendNotification);
        host.midiTx.stop();
        clearRows();
    }
    refreshStatus();
}

void MidiTxPanel::visibilityChanged()
{
    if (! isShowing() && host.midiTx.active())
        setCapture (false);
}

void MidiTxPanel::clearRows()
{
    history.clear();
    filtered.clear();
    list.updateContent();
    list.repaint();
}

void MidiTxPanel::refreshRows()
{
    const int selection = filter.getSelectedId();
    filtered.clear();
    for (const auto& row : history)
        if (selection == 1 || (selection == 2 && row.port == Port::standard) || (selection == 3 && row.port == Port::vmp))
            filtered.push_back (row);

    list.updateContent();
    if (follow.getToggleState() && ! filtered.empty())
        list.scrollToEnsureRowIsOnscreen ((int) filtered.size() - 1);
    list.repaint();
}

void MidiTxPanel::refreshStatus()
{
    const auto& e = config.engine;
    // Build the string independently from the data in the scrolling list.
    juce::String routes ("VioLogic  /  ");
    routes += host.hasMidiPort() ? juce::String ("Port offen") : t ("Port nicht verfügbar");
    if (! e.enabled)
        routes += "  /  Erkennung aus";
    else
    {
        routes += e.midiMain ? (e.mpe ? t ("  /  Hauptstimme MPE") : "  /  Hauptstimme K" + juce::String (e.midiChannel))
                             : juce::String ("  /  Hauptstimme aus");
        routes += ! e.triad || ! e.midiHarmony ? juce::String ("  /  Harmonie aus")
                : e.lowerZone() ? juce::String ("  /  Harmonie MPE")
                : "  /  Harmonie K" + juce::String (e.triadChannel);
    }
    normal.setText (routes, juce::dontSendNotification);

    juce::String v ("VioLogic VMP  /  ");
    const auto status = host.vmpPort.status.load();
    if (! config.vmp)
        v += "Ausgeschaltet";
    else if (! e.enabled)
        v += "Erkennung aus";
    else if (status < 0)
        v += "Portfehler";
    else if (status == 0)
        v += t ("Port wird geöffnet");
    else if (! e.midiMain)
        v += "Port offen, Hauptstimme aus";
    else if (! e.mpe && e.triad && e.midiChannel == e.triadChannel)
        v += "Port offen, Melodie blockiert (Kanal geteilt)";
    else
        v += e.mpe ? t ("Port offen, Melodie MPE") : "Port offen, Melodie K" + juce::String (e.midiChannel);

    if (config.vmp && e.enabled && status == 1)
        v += config.vmpContext && vmp::configured().valid() ? "  /  Kontext an" : "  /  ohne Kontext";
    bridge.setText (v, juce::dontSendNotification);

    clear.setEnabled (host.midiTx.active());
    const auto lost = host.midiTx.dropped();
    const auto n = (int) filtered.size();
    juce::String text = ! host.midiTx.active() ? juce::String ("Anzeige aus")
                      : n == 0 ? juce::String ("Warte auf gesendete MIDI-Ereignisse")
                               : juce::String (n) + (n == 1 ? " Ereignis" : " Ereignisse");
    if (lost != 0)
        text += "  /  " + juce::String ((juce::int64) lost) + " nur in der Anzeige verworfen";
    logState.setColour (juce::Label::textColourId, lost == 0 ? colour::secondary : colour::problem);
    logState.setText (text, juce::dontSendNotification);
}

void MidiTxPanel::timerCallback()
{
    if (! isShowing())
    {
        if (host.midiTx.active())
            setCapture (false);
        return;
    }
    if (host.midiTx.active())
    {
        bool changed = false;
        for (const auto port : { Port::standard, Port::vmp })
        {
            Row row;
            for (unsigned i = 0; i < vm::tx::Monitor::capacity && host.midiTx.pop (port, row); ++i)
            {
                history.push_back (row);
                changed = true;
            }
        }
        if (changed)
        {
            std::sort (history.begin(), history.end(), [] (const Row& a, const Row& b) { return a.order < b.order; });
            if (history.size() > kHistory)
                history.erase (history.begin(), history.end() - kHistory);
            refreshRows();
        }
    }
    refreshStatus();
}

void MidiTxPanel::resized()
{
    auto r = getLocalBounds().reduced (24, 10);
    title.setBounds (r.removeFromTop (31));
    intro.setBounds (r.removeFromTop (41));
    r.removeFromTop (8);
    normal.setBounds (r.removeFromTop (24));
    bridge.setBounds (r.removeFromTop (24));
    r.removeFromTop (9);
    auto controls = r.removeFromTop (28);
    capture.setBounds (controls.removeFromLeft (143));
    clear.setBounds (controls.removeFromRight (110));
    controls.removeFromLeft (6);
    follow.setBounds (controls.removeFromLeft (170));
    r.removeFromTop (5);
    auto filtering = r.removeFromTop (29);
    filterLabel.setBounds (filtering.removeFromLeft (72));
    filter.setBounds (filtering.removeFromLeft (147));
    r.removeFromTop (8);
    r.removeFromTop (25); // column headings, drawn by paint
    privacy.setBounds (r.removeFromBottom (42));
    logState.setBounds (r.removeFromBottom (25));
    list.setBounds (r);
}

void MidiTxPanel::paint (juce::Graphics& g)
{
    auto header = list.getBounds().withY (list.getY() - 25).withHeight (25);
    if (header.isEmpty())
        return;
    g.setColour (colour::control);
    g.fillRect (header);
    g.setColour (colour::secondary);
    g.setFont (brand::font (12.0f));
    drawCells (g, header, { "Ausgang", "Kanal", "Ereignis", "Wert" });
}

int MidiTxPanel::getNumRows()
{
    return (int) filtered.size();
}

juce::String MidiTxPanel::getNameForRow (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) filtered.size()))
        return {};
    const auto fields = cells (filtered[(size_t) index]);
    return fields[0] + "; Kanal " + fields[1] + "; " + fields[2] + "; " + fields[3];
}

void MidiTxPanel::paintListBoxItem (int index, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (index, (int) filtered.size()))
        return;
    g.fillAll (selected ? colour::selected : index % 2 == 0 ? colour::display : colour::window);
    g.setColour (colour::silver);
    g.setFont (brand::font (13.0f));
    drawCells (g, { 0, 0, w, h }, cells (filtered[(size_t) index]));
}
