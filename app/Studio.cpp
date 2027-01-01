#include "Studio.h"
#include "Brand.h"
#include "MainComponent.h"
#include "Language.h"
#include "RackPanel.h"
#include "TrackingPanel.h"
#include "Theme.h"
#include <cmath>

using namespace brand;
namespace
{
    constexpr auto quiet = juce::dontSendNotification;
    juce::String tr (const char* s) { return lang::tr (juce::String::fromUTF8 (s)); }
    const char* const titles[] = { "Eingang", "Erkennung", "Filter", "Tonart", "Akkorde", "Effekte" };
    const char* const descriptions[] = {
        "Audioquelle, Geigenprofil, Verstärkung und Abhören.",
        "Ansprache, Spielweise, Tonhöhenerkennung, MIDI und Diagnose.",
        "Frequenzfilter, Audio-Störfilter, Tracking und theoretische Latenz.",
        "Grundton, Skala und automatische Tonarterkennung.",
        "Voicing, Intervalle, Lautstärke und Panorama der einzelnen Stimmen.",
        "Audio-Harmonizer und vier frei belegbare Effekte. Jeder Effekt hat einen eigenen Mischregler." };
    void slider (juce::Slider& s, double lo, double hi, double step, double reset, const char* unit, int width, const char* help)
    {
        s.setRange (lo, hi, step);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, width, 22);
        s.setDoubleClickReturnValue (true, reset);
        s.setTextValueSuffix (unit);
        s.setTooltip (tr (help));
    }
}

void Studio::Tab::paintButton (juce::Graphics& g, bool hover, bool down)
{
    auto r = getLocalBounds();
    bool on = getToggleState();
    if (on || hover || down || hasKeyboardFocus (true))
    {
        g.setColour (on ? pure ? colour::controlHi : juce::Colour (0xff48212e) : colour::control);
        g.fillRoundedRectangle (r.toFloat(), pure ? 2.0f : 6.0f);
        if (on) { g.setColour (colour::crimson); g.fillRect (0, 0, 3, getHeight()); }
    }
    const float y = (float) getHeight() * 0.5f;
    g.setColour (on ? colour::crimson.brighter (0.32f) : colour::secondary);
    g.setFont (font (12.0f, true));
    g.drawText ("0" + juce::String (index + 1), 8, 0, 32, getHeight(), juce::Justification::centred);
    g.setColour (on ? colour::text : colour::silver);
    g.setFont (font (15.0f, on));
    g.drawText (getButtonText(), r.withTrimmedLeft (47), juce::Justification::centredLeft);
    if (on)
    {
        const float x = (float) getWidth() - 19;
        g.drawLine (x, y-4, x+4, y, 1.4f);
        g.drawLine (x+4, y, x, y+4, 1.4f);
    }
}

Studio::Studio (MainComponent& owner, const juce::File& folder) : app (owner)
{
    setComponentID ("studio");
    for (auto& group : app.columns)
        for (auto& i : group.items)
        {
            addChildComponent (i.name);
            addChildComponent (i.control);
            if (i.value) addChildComponent (i.value);
        }
    for (int i = 0; i < 6; ++i)
    {
        auto& b = tabs[i];
        b.index = i;
        b.setComponentID ("tab" + juce::String (i));
        b.onClick = [this, i] { app.showPage (i); };
        addAndMakeVisible (b);
    }
    rack = std::make_unique<RackPanel> (app.settings.engine, folder, [this] { app.pushSettings(); },
        [this] { app.askApplySoundToAllPresets(); });
    addChildComponent (*rack);
    addChildComponent (source);
    lang::keepText (source);
    source.onClick = [this] { app.options.settingsPage = 0; app.showSettings(); };
    addChildComponent (monitor);
    monitor.onClick = [this] { app.toggleLane (0); };
    addChildComponent (diagnose);
    diagnose.onClick = [this] { app.options.settingsPage = 3; app.showSettings(); };
    filters = std::make_unique<TrackingPanel> (app.settings.engine, [this] { app.pushSettings(); });
    addChildComponent (*filters);
    setSwitchStyle (monitor, SwitchStyle::status);
    addChildComponent (channels);
    channels.onClick = [this] { app.options.settingsPage = 1; app.showSettings(); };
    for (int i = 0; i < 2; ++i)
    {
        addChildComponent (tolerance[i]);
        slider (tolerance[i], 0, 300, 1, 100, " ms", 66, i == 0
            ? "Solo Step wartet so lange auf einen neuen Ton. Ohne Ton gibt Step das gehaltene Solo frei."
            : "Akkord-Step wartet so lange auf einen neuen Ton. Ohne Ton gibt Step die gehaltenen Akkorde frei.");
        tolerance[i].onValueChange = [this, i]
        {
            auto& e = app.settings.engine;
            (i == 0 ? e.freezeSoloGraceMs : e.freezeGraceMs) = (float) tolerance[i].getValue();
            app.pushSettings();
        };
        offset[i].setComponentID (i == 0 ? "audioOffset" : "midiOffset");
        addChildComponent (offset[i]);
        slider (offset[i], -50, 0, 1, 0, " %", 58, i == 0
            ? "Audio · Nur bei Solo + Akkorde. Senkt die zusätzlichen Stimmen gegenüber der gespielten Note ab."
            : "MIDI · Senkt Anschlag und Dynamik der Akkordstimmen. Die gespielte Note bleibt gleich laut.");
        offset[i].onValueChange = [this,i]
        {
            auto& e = app.settings.engine;
            if (i == 0 && ! e.audioIncludesSolo()) return;
            e.splitChords (i == 1);
            (i == 0 ? e.audioChordsOffset : e.harmonyOffset) = (float) (offset[i].getValue() / 100.0);
            app.pushSettings();
        };
        for (int j = 0; j < 2; ++j)
        {
            auto& b = channelMode[i][j];
            addChildComponent (b);
            b.setConnectedEdges (j == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
            b.setComponentID (juce::String (i == 0 ? "audioChords" : "midiChords") + juce::String (j));
            b.setColour (juce::TextButton::buttonOnColourId, colour::emeraldDim);
            b.onClick = [this,i,j]
            {
                auto& e = app.settings.engine;
                e.splitChords (i == 1);
                if (i == 0)
                {
                    e.audioChordsWithSolo = j == 0;
                    if (e.audioChordsWithSolo)
                    {
                        e.soloExplicit = true;
                        e.audioSolo = false;
                    }
                }
                else e.rootInHarmony = j == 0;
                app.pushSettings();
            };
        }
    }
    for (int i = 0; i < 12; ++i)
    {
        addChildComponent (roots[i]);
        roots[i].onClick = [this, i] { app.rootBox.setSelectedId (i+1, juce::sendNotificationSync); };
    }
    for (int i = 0; i < vm::scale::kMaxVoices; ++i)
    {
        addChildComponent (mute[i]);
        mute[i].setColour (juce::TextButton::buttonOnColourId, colour::crimsonDim);
        mute[i].onClick = [this, i]
        {
            auto& v = app.settings.engine.voiceMute[i];
            v = ! v;
            app.pushSettings();
        };
        addChildComponent (gain[i]);
        addChildComponent (pan[i]);
        slider (gain[i], -60, 6, 0.5, 0, " dB", 62, "Pegel der Akkordstimme. Doppelklick stellt 0 dB ein.");
        slider (pan[i], -100, 100, 1, 0, "", 40, "Stereo-Position relativ zur Verteilung. Links −100, rechts +100.");
        gain[i].onValueChange = [this, i] { app.settings.engine.voiceGainDb[i] = (float) gain[i].getValue(); app.pushSettings(); };
        pan[i].onValueChange = [this, i] { app.settings.engine.voicePan[i] = (float) pan[i].getValue() / 100; app.pushSettings(); };
    }
}

Studio::~Studio() = default;
void Studio::show (int index)
{
    tab = index;
    sync();
    resized();
    repaint();
}

void Studio::sync()
{
    const auto& e = app.settings.engine;
    for (int i = 0; i < 6; ++i)
    {
        tabs[i].setButtonText (tr (titles[i]));
        tabs[i].setTooltip (tr (descriptions[i]));
        tabs[i].setToggleState (i == tab, quiet);
        tabs[i].pure = app.settings.classicPure;
    }
    const auto input = app.deviceManager.getAudioDeviceSetup().inputDeviceName;
    source.setButtonText (input.isEmpty() ? tr ("Eingang wählen …") : input);
    source.setTooltip (tr ("Eingabegerät und Kanal in den Audio-Einstellungen auswählen."));
    monitor.setButtonText (e.soloEnabled() ? tr ("Abhören an") : tr ("Abhören aus"));
    monitor.setToggleState (e.soloEnabled(), quiet);
    const bool blocked = e.audioSoloBlocked() || (! e.splitChordChannels && e.triad && e.audioHarmony && e.audioIncludesSolo());
    monitor.setEnabled (! blocked);
    monitor.setTooltip (blocked ? tr ("Audio Solo ist gesperrt. Wähle unter Akkorde für Audio den Modus Nur Akkorde.")
                                : tr ("Die Geige über Audio Solo abhören. Bei einem offenen Mikrofon auf Rückkopplungen achten."));
    diagnose.setButtonText (tr ("Diagnose öffnen …"));
    diagnose.setTooltip (tr ("Aufnahmestatus, verfügbare Länge und Protokoll der Erkennung öffnen."));
    channels.setButtonText (tr ("MIDI-Einstellungen …"));
    channels.setTooltip (tr ("MIDI-Kanäle für Solo und Akkorde sowie MPE in den Einstellungen wählen."));
    filters->sync();
    for (int i = 0; i < 2; ++i)
    {
        tolerance[i].setValue (i == 0 ? e.freezeSoloGraceMs : e.freezeGraceMs, quiet);
        const bool include = i == 0 ? e.audioIncludesSolo() : e.midiIncludesSolo();
        offset[i].setValue ((i == 0 && e.splitChordChannels ? e.audioChordsOffset : e.harmonyOffset) * 100.0, quiet);
        offset[i].setEnabled (i != 0 || include);
        channelMode[i][0].setButtonText (tr ("Solo + Akkorde"));
        channelMode[i][1].setButtonText (tr ("Nur Akkorde"));
        channelMode[i][0].setToggleState (include, quiet);
        channelMode[i][1].setToggleState (! include, quiet);
        channelMode[i][0].setTooltip (tr (i == 0
            ? "Audio · Der Akkordkanal enthält den gespielten Ton. Audio Solo wird zum Schutz vor Phasenauslöschung stummgeschaltet."
            : "MIDI · Der Akkordkanal enthält auch die gespielte Note. Auf demselben Kanal wird sie nur einmal gesendet."));
        channelMode[i][1].setTooltip (tr (i == 0
            ? "Audio · Nur die zusätzlichen Stimmen. Audio Solo kann separat eingeschaltet werden."
            : "MIDI · Nur die zusätzlichen Stimmen. MIDI Solo bleibt unabhängig."));
    }
    for (int i = 0; i < 12; ++i)
    {
        roots[i].setButtonText (app.rootBox.getItemText (i));
        roots[i].setToggleState (e.keyRoot == i, quiet);
        roots[i].setEnabled (app.rootBox.isEnabled());
        roots[i].setTooltip (tr ("Grundton der festen Tonart oder Starttonart der automatischen Erkennung wählen."));
    }
    for (int i = 0; i < vm::scale::kMaxVoices; ++i)
    {
        mute[i].setButtonText ((e.voiceMute[i] ? "M " : "") + juce::String (i+1));
        mute[i].setTooltip (tr ("Diese Stimme stummschalten oder wieder einschalten."));
        mute[i].setToggleState (e.voiceMute[i], quiet);
        gain[i].setValue (e.voiceGainDb[i], quiet);
        pan[i].setValue (e.voicePan[i] * 100, quiet);
    }
    rack->sync (app.settings.classicPure);
    repaint();
}

void Studio::meters (float p, float r, bool active, float db)
{
    peak = juce::Decibels::gainToDecibels (p);
    rms = juce::Decibels::gainToDecibels (r);
    tracking = active;
    level = db;
    if (tab == 0 && ++tick % 15 == 0)
    {
        auto input = app.deviceManager.getAudioDeviceSetup().inputDeviceName;
        source.setButtonText (input.isEmpty() ? tr ("Eingang wählen …") : input);
    }
    if (tab <= 1 || tab == 3) repaint (chart);
}

void Studio::soundMeters (float pitch, bool clipped, int openNote, int position, bool compared, float reduction)
{
    if (tab == 2) filters->meters (pitch, reduction, app.deviceManager.getCurrentAudioDevice());
    if (tab == 5) rack->meters (pitch, clipped, openNote, position, compared);
}

void Studio::place (juce::Component& c, Rect r) { c.setBounds (r); c.setVisible (true); }

void Studio::item (int group, int idx, Rect area)
{
    const auto& i = app.columns[(size_t) group].items[(size_t) idx];
    auto row = area.removeFromTop (19);
    if (i.value != nullptr) place (*i.value, row.removeFromRight (84));
    place (*i.name, row);
    area.removeFromTop (4);
    place (*i.control, area.removeFromTop (26));
}

void Studio::resized()
{
    if (getWidth() < 200) return;
    for (auto* c : getChildren())
        if (! c->getComponentID().startsWith ("tab")) c->setVisible (false);
    auto area = getLocalBounds();
    auto rail = area.removeFromLeft (juce::jlimit (205, 260, getWidth() / 5)).reduced (11, 8);
    int h = rail.getHeight() / 6;
    for (auto& b : tabs) b.setBounds (rail.removeFromTop (h).reduced (0, 2));
    body = area;
    area.reduce (20, 12);
    labels.clear();
    chart = {};
    auto heading = [this] (Rect& r, const char* text) { labels.push_back ({ r.removeFromTop (38), juce::String::fromUTF8 (text) }); };
    auto column = [&] (int w, const char* title)
    {
        auto r = area.removeFromLeft (w).reduced (10, 0);
        heading (r, title);
        return r;
    };
    const int w = area.getWidth();
    if (tab == 0)
    {
        auto r = column (w / 3, "Eingang");
        place (source, r.removeFromTop (30));
        r.removeFromTop (14);
        item (0,0,r.removeFromTop (66));
        item (0,2,r.removeFromTop (66));
        heading (r, "Direktes Abhören");
        place (monitor, r.removeFromTop (28));
        auto gates = column (w / 3, "Erkennung · Schwellen");
        gates.removeFromTop (6);
        for (int i = 3; i <= 4; ++i) item (0,i,gates.removeFromTop (66));
        item (0,1,gates.removeFromTop (58));
        auto right = column (area.getWidth(), "Pegel nach Verstärkung");
        chart = right.removeFromTop (150);
    }
    if (tab == 1)
    {
        const int col = w / 4;
        auto r = column (col, "Ansprache");
        item (1,0,r.removeFromTop (60));
        item (1,3,r.removeFromTop (60));
        chart = r.removeFromTop (32);
        place (diagnose, r.removeFromTop (26));
        auto l = column (col, "Instrument");
        for (int i = 1; i < 3; ++i) item (1,i,l.removeFromTop (55));
        heading (l, "Mute-Toleranz · Step");
        for (int i = 0; i < 2; ++i)
        {
            labels.push_back ({ l.removeFromTop (20), juce::String::fromUTF8 (i == 0 ? "Solo" : "Akkorde") });
            place (tolerance[i], l.removeFromTop (27));
        }
        auto pitch = column (col, "MIDI · Tonhöhe");
        for (int i = 0; i < 3; ++i) item (2,i,pitch.removeFromTop (60));
        place (channels, pitch.removeFromTop (26));
        auto dynamics = column (area.getWidth(), "MIDI · Dynamik");
        for (int i = 0; i < 3; ++i) item (5,i,dynamics.removeFromTop (60));
    }
    if (tab == 2) place (*filters, area.reduced (8,0));
    if (tab == 3)
    {
        auto r = column (w / 3, "Tonart");
        for (int i = 0; i < 5; ++i) item (3,i,r.removeFromTop (55));
        auto k = column (area.getWidth(), "Grundton");
        chart = k.removeFromTop (112);
        k.removeFromTop (16);
        const int keyWidth = k.getWidth() / 6;
        for (int i = 0; i < 2; ++i)
        {
            auto row = k.removeFromTop (54);
            for (int j = 0; j < 6; ++j) place (roots[6*i+j], row.removeFromLeft (keyWidth).reduced (3));
        }
    }
    if (tab == 4)
    {
        auto r = column (220, "MIDI + Audio · Akkorde");
        for (int i = 0; i < 3; ++i) item (4,i,r.removeFromTop (62));
        auto routing = area.removeFromLeft (246).reduced (9,0);
        for (int i = 0; i < 2; ++i)
        {
            heading (routing, i == 0 ? "Audio · Akkordkanal" : "MIDI · Akkordkanal");
            auto row = routing.removeFromTop (29);
            place (channelMode[i][0], row.removeFromLeft (row.getWidth() * 54 / 100));
            place (channelMode[i][1], row);
            routing.removeFromTop (8);
            labels.push_back ({ routing.removeFromTop (22), juce::String::fromUTF8 (i == 0 ? "Audio · Akkord-Offset" : "MIDI · Akkord-Offset") });
            place (offset[i], routing.removeFromTop (26));
            routing.removeFromTop (16);
        }
        const int width = area.getWidth() / 2;
        for (int group = 0; group < 2; ++group)
        {
            auto mix = column (width, "Audio · Pegel / Panorama");
            for (int i = group*5; i < group*5+5; ++i)
            {
                auto row = mix.removeFromTop (55).reduced (0, 14);
                place (mute[i], row.removeFromLeft (36));
                row.removeFromLeft (4);
                place (pan[i], row.removeFromRight (row.getWidth()*43/100));
                row.removeFromRight (5);
                place (gain[i], row);
            }
        }
    }
    if (tab == 5) place (*rack, body);
}

void Studio::paint (juce::Graphics& g)
{
    g.fillAll (colour::window);
    g.setColour (colour::hairline);
    g.fillRect (body.getX()-1, 0, 1, getHeight());
    g.fillRect (0, 0, getWidth(), 1);
    g.setFont (font (15.5f, true));
    g.setColour (colour::text);
    for (auto& label : labels) g.drawText (lang::tr (label.second), label.first, juce::Justification::centredLeft);
    auto db = [] (float v) { return juce::Decibels::toString (v, 1, -96.0f) + "FS"; };
    if (tab == 0)
    {
        auto rows = chart;
        for (int i = 0; i < 2; ++i)
        {
            const auto v = i == 0 ? peak : rms;
            auto r = rows.removeFromTop (60);
            auto text = r.removeFromTop (31);
            g.setColour (colour::silver);
            g.setFont (font (14.0f));
            g.drawText (i == 0 ? tr ("Spitze") : "RMS", text, juce::Justification::centredLeft);
            g.drawText (db (v), text, juce::Justification::centredRight);
            g.setColour (colour::controlHi);
            r = r.withHeight (9);
            g.fillRect (r);
            g.setColour (v > -0.5f ? colour::crimson : v > -6 ? colour::problem : colour::emerald);
            g.fillRect (r.withWidth (juce::roundToInt ((float) r.getWidth() * juce::jlimit (0.0f, 1.0f, 1+v/72))));
        }
    }
    if (tab == 1)
    {
        g.setColour (tracking ? colour::emerald : colour::secondary);
        g.setFont (font (13));
        g.drawText ((tracking ? tr ("Ton erkannt") : tr ("Kein Ton")) + "   " + db (level), chart, juce::Justification::centredLeft);
    }
    if (tab == 3)
    {
        g.setFont (font (36, true));
        g.setColour (colour::text);
        g.drawText (app.rootBox.getText() + "  " + app.scaleBox.getText(), chart, juce::Justification::centredLeft);
    }
}
