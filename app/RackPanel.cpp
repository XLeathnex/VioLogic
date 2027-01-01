#include "RackPanel.h"
#include "AudioPanel.h"
#include "Brand.h"
#include "Theme.h"
#include "FxPresets.h"
#include "Language.h"
#include <cmath>

using namespace brand;
namespace
{
    constexpr auto quiet = juce::dontSendNotification;
    using Rect = juce::Rectangle<int>;
    using Type = vm::FxType;
    juce::String tr (const char* text) { return lang::tr (juce::String::fromUTF8 (text)); }
    juce::String word (const char* de, const char* en)
    {
        return juce::String::fromUTF8 (lang::english() ? en : de);
    }

    const vm::FxParam blend { "Mix", "%", 0, 100, 1, 35, "" };
    constexpr int mixParameter = -1;
}

void RackPanel::Grip::paintButton (juce::Graphics& g, bool hover, bool)
{
    g.setColour (hover ? colour::text : colour::secondary);
    float x = 0.5f * (float) getWidth(), y = 0.5f * (float) getHeight();
    if (index == 0)
    {
        g.drawRoundedRectangle (x-4, y-1, 8, 7, 1.5f, 1.2f);
        g.drawRoundedRectangle (x-2.5f, y-6, 5, 5, 2.0f, 1.2f);
    }
    else
        for (float dx : { -3.0f, 1.0f })
            for (float dy : { -5.0f, -1.0f, 3.0f }) g.fillEllipse (x+dx, y+dy, 2, 2);
}

void RackPanel::Grip::mouseDrag (const juce::MouseEvent& event)
{
    if (index == 0 || ! event.mouseWasDraggedSinceMouseDown()) return;
    auto& p = *static_cast<RackPanel*> (getParentComponent());
    const auto at = event.getEventRelativeTo (&p).getPosition();
    p.target = -1;
    for (int i = 1; i < 5; ++i)
        if (p.rows[i].bounds.contains (at)) p.target = i;
    p.repaint();
}

void RackPanel::Grip::mouseUp (const juce::MouseEvent& event)
{
    auto& p = *static_cast<RackPanel*> (getParentComponent());
    const int dest = p.target;
    p.target = -1;
    if (event.mouseWasDraggedSinceMouseDown())
    {
        setState (buttonNormal);
        if (index > 0 && dest > 0) p.move (index, dest);
        p.repaint();
    }
    else juce::TextButton::mouseUp (event);
}

void RackPanel::Power::paintButton (juce::Graphics& g, bool hover, bool)
{
    auto c = getLocalBounds().toFloat().getCentre();
    auto colour = getToggleState() ? brand::colour::emerald : brand::colour::crimson;
    g.setColour (hover ? colour.brighter() : colour);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 6, 6, 0, 0.64f, 5.64f, true);
    g.strokePath (arc, juce::PathStrokeType (1.6f));
    g.drawLine (c.x, c.y - 7, c.x, c.y, 1.8f);
}

void RackPanel::Knob::paint (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState save (g);
    if (! isEnabled()) g.setOpacity (0.45f);
    const auto area = getLocalBounds().toFloat().withTrimmedBottom (24);
    const auto c = area.getCentre();
    const float r = juce::jmin (30.0f, area.getHeight() * 0.5f - 3, area.getWidth() * 0.5f - 3);
    if (r <= 5) return;
    const float angle = -2.35f + 4.7f * (float) valueToProportionOfLength (getValue());
    auto arc = [&] (float end, juce::Colour color)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, r, r, 0, -2.35f, end, true);
        g.setColour (color);
        g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (2.35f, colour::hairline);
    arc (angle, colour::crimson);
    const float radius = r - 5;
    g.setColour (isMouseOverOrDragging() ? colour::selected : colour::controlHi);
    g.fillEllipse (c.x-radius, c.y-radius, 2*radius, 2*radius);
    g.setColour (colour::text);
    g.drawLine (c.x + std::sin (angle) * radius * 0.44f, c.y - std::cos (angle) * radius * 0.44f,
                c.x + std::sin (angle) * (radius-2), c.y - std::cos (angle) * (radius-2), 2.1f);
}

RackPanel::RackPanel (vm::Settings& live, const juce::File& folder, std::function<void()> save, std::function<void()> applyAll)
    : e (live), changed (std::move (save))
{
    setComponentID ("rack");
    presets = std::make_unique<FxPresets> (folder, e, [this] { changed(); select (1); });
    addAndMakeVisible (*presets);
    grainPresets = std::make_unique<FxPresets> (folder, e, changed, FxPresets::Kind::grains);
    hallPresets = std::make_unique<FxPresets> (folder, e, changed, FxPresets::Kind::hall);
    sound = std::make_unique<AudioPanel> (e, changed, std::move (applyAll));
    addChildComponent (*sound);
    addChildComponent (*grainPresets);
    addChildComponent (*hallPresets);
    for (int i = 0; i < 5; ++i)
    {
        auto& row = rows[i];
        addAndMakeVisible (row.grip);
        addAndMakeVisible (row.power);
        addAndMakeVisible (row.name);
        addAndMakeVisible (row.mix);
        row.grip.index = i;
        row.grip.onClick = [this, i] { if (i == 0) select (i); else menu (i); };
        row.grip.setMouseCursor (i == 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::DraggingHandCursor);
        row.power.onClick = [this, i]
        {
            if (i == 0) e.slot1Enabled = ! e.slot1Enabled;
            else
            {
                auto s = vm::fx::slot (e, i-1);
                if (s.type == Type::Empty) { menu (i); return; }
                s.enabled = ! s.enabled;
                vm::fx::setSlot (e, i-1, s);
            }
            changed();
        };
        row.name.onClick = [this, i]
        {
            if (i != 0 && (active == i || vm::fx::slot (e, i-1).type == Type::Empty)) menu (i);
            else select (i);
        };
        row.name.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        row.mix.setComponentID ("mix" + juce::String (i));
        row.mix.setRange (0, 100, 1);
        row.mix.setDoubleClickReturnValue (true, 100);
        row.mix.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
        row.mix.setTextValueSuffix (" %");
        row.mix.onValueChange = [this, i]
        {
            const float m = (float) rows[i].mix.getValue() / 100;
            if (i == 0) e.slot1Mix = m;
            else
            {
                auto s = vm::fx::slot (e, i-1);
                s.mix = m;
                vm::fx::setSlot (e, i-1, s);
            }
            changed();
        };
        for (int j = 0; j < 4; ++j)
        {
            auto& lane = row.route[j];
            addAndMakeVisible (lane);
            setSwitchStyle (lane, SwitchStyle::status);
            lane.setEnabled (i > 0 || j < 2);
            lane.onClick = [this, i, j]
            {
                if (i == 0)
                {
                    if (j == 0) e.slot1AS = ! e.slot1AS;
                    if (j == 1) e.slot1AH = ! e.slot1AH;
                }
                else
                {
                    auto s = vm::fx::slot (e, i-1);
                    bool* states[] = { &s.as, &s.ah, &s.ms, &s.mh };
                    *states[j] = ! *states[j];
                    vm::fx::setSlot (e, i-1, s);
                }
                changed();
            };
        }
    }
    for (int i = 0; i < 2; ++i)
    {
        addChildComponent (ab[i]);
        ab[i].setColour (juce::TextButton::buttonOnColourId, colour::crimson);
        ab[i].onClick = [this, i] { e.harmonizerB = i == 1; changed(); };
    }
    addChildComponent (mode);
    mode.addItemList ({ "Microloop", "Grains", "Granular", "Multidelay", "Spiegel" }, 1);
    mode.onChange = [this]
    {
        auto slot = vm::fx::slot (e, active-1);
        if (slot.type != Type::Grains || mode.getSelectedId() <= 0) return;
        slot.params[0] = (float) mode.getSelectedItemIndex();
        vm::fx::setSlot (e, active-1, slot);
        changed();
    };
    addChildComponent (octaves);
    setSwitchStyle (octaves, SwitchStyle::status);
    octaves.onClick = [this]
    {
        auto slot = vm::fx::slot (e, active-1);
        if (slot.type != Type::Grains) return;
        slot.params[5] = slot.params[5] > 0 ? 0.0f : 1.0f;
        vm::fx::setSlot (e, active-1, slot);
        changed();
    };
    addChildComponent (mixLabel);
    mixLabel.setFont (font (12.5f));
    mixLabel.setColour (juce::Label::textColourId, colour::silver);
    addChildComponent (hallMix);
    hallMix.setRange (0, 100, 1);
    hallMix.setTextBoxStyle (juce::Slider::TextBoxRight, false, 61, 22);
    hallMix.setTextValueSuffix (" %");
    hallMix.setDoubleClickReturnValue (true, 25);
    hallMix.onValueChange = [this]
    {
        auto slot = vm::fx::slot (e, active-1);
        if (slot.type != Type::Hall) return;
        slot.mix = (float) hallMix.getValue() / 100;
        vm::fx::setSlot (e, active-1, slot);
        changed();
    };
    addChildComponent (effect);
    effect.onChange = [this]
    {
        if (active == 0 || effect.getSelectedId() <= 0) return;
        vm::fx::assign (e, active-1, (Type) (effect.getSelectedId()-1));
        changed();
    };
    for (int i = 0; i < 7; ++i)
    {
        addChildComponent (names[i]);
        names[i].setJustificationType (juce::Justification::centred);
        names[i].setFont (font (12.5f));
        names[i].setColour (juce::Label::textColourId, colour::silver);
        addChildComponent (knobs[i]);
        knobs[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knobs[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 83, 21);
        knobs[i].onValueChange = [this, i] { changeParameter (i); };
    }
}

RackPanel::~RackPanel() = default;

void RackPanel::meters (float pitch, bool clipped, int openNote, int position, bool compared)
{
    sound->meters (pitch, clipped, openNote, position, compared);
}

void RackPanel::select (int index)
{
    active = juce::jlimit (0, 4, index);
    sync (flat);
}

void RackPanel::move (int from, int to)
{
    if (from != to && from > 0 && to > 0 && from < 5 && to < 5)
    {
        vm::fx::move (e, from-1, to-1);
        active = to;
        changed();
    }
}

void RackPanel::menu (int index)
{
    select (index);
    juce::PopupMenu popup;
    popup.addItem (101, tr ("Nach oben"), index > 1);
    popup.addItem (102, tr ("Nach unten"), index < 4);
    popup.addSeparator();
    for (int i = 0; i < (int) Type::Count; ++i)
        popup.addItem (i+1, tr (vm::fx::name ((Type) i)), true, vm::fx::slot (e, index-1).type == (Type) i);
    popup.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rows[index].name),
        [safe = juce::Component::SafePointer<RackPanel> (this), index] (int id)
        {
            if (!safe || id <= 0) return;
            if (id > 100) safe->move (index, index + (id == 101 ? -1 : 1));
            else
            {
                vm::fx::assign (safe->e, index-1, (Type) (id-1));
                safe->changed();
            }
        });
}

void RackPanel::changeParameter (int i)
{
    if (active == 0 || i >= params) return;
    auto s = vm::fx::slot (e, active-1);
    const float value = (float) knobs[i].getValue();
    if (binding[i] == mixParameter) s.mix = value / 100;
    else s.params[binding[i]] = value;
    vm::fx::setSlot (e, active-1, s);
    changed();
}

void RackPanel::sync (bool pure)
{
    flat = pure;
    presets->sync();
    for (int i = 0; i < 5; ++i)
    {
        auto& row = rows[i];
        auto s = i > 0 ? vm::fx::slot (e, i-1) : vm::FxSlot();
        if (i == 0)
        {
            s.as = e.slot1AS; s.ah = e.slot1AH; s.ms = s.mh = false;
            s.enabled = e.slot1Enabled; s.mix = e.slot1Mix;
        }
        row.grip.setTitle (tr (i ? "Effekt verschieben" : "Fester Platz"));
        row.grip.setTooltip (tr (i ? "Zum Umsortieren ziehen oder klicken und im Menü verschieben." : "Der Audio-Harmonizer bleibt an erster Stelle."));
        row.power.setToggleState (s.enabled, quiet);
        row.power.setTitle (tr ("Effekt ein oder aus"));
        row.power.setTooltip (i ? tr ("Effekt ein- oder ausschalten. Der Mischwert bleibt erhalten.")
                                : word ("Klangformung und Akkordstimmen gemeinsam ein- oder ausschalten.",
                                        "Enable or bypass tone shaping and chord voices together."));
        const auto title = i == 0 ? tr ("Harmonizer") : tr (vm::fx::name (s.type));
        row.name.setButtonText (title);
        row.name.setTooltip (i ? tr ("Parameter rechts anzeigen. Erneut klicken, um den Effekt zu wechseln.")
                               : word ("Klang der Geige und der Akkordstimmen einstellen.", "Adjust the sound of the violin and chord voices."));
        bool assigned = i == 0 || s.type != Type::Empty;
        row.mix.setEnabled (assigned);
        row.mix.setValue (100*s.mix, quiet);
        row.mix.setTooltip (i ? tr ("Effektanteil von 0 bis 100 Prozent. Wert anklicken und eingeben oder den Regler ziehen.")
                              : word ("Anteil der Solobearbeitung und der Akkordstimmen. Der direkte Solo-Ausgang bleibt unverändert.",
                                      "Blend solo processing and chord voices. The direct solo output stays unchanged."));
        const bool states[] = { s.as, s.ah, s.ms, s.mh };
        const juce::String routes[] = { "Audio Solo", word ("Audio-Akkorde", "Audio chords"), "MIDI Solo", word ("MIDI-Akkorde", "MIDI chords") };
        const char* codes[] = { "AS", lang::english() ? "AC" : "AA", "MS", lang::english() ? "MC" : "MA" };
        for (int j = 0; j < 4; ++j)
        {
            auto& lane = row.route[j];
            lane.setButtonText (codes[j]);
            lane.setTitle (routes[j]);
            const bool available = assigned && (i > 0 || j < 2);
            lane.setEnabled (available);
            setSwitchStyle (lane, available ? SwitchStyle::status : SwitchStyle::plain);
            lane.setToggleState (assigned && states[j], quiet);
            lane.setTooltip (routes[j] + juce::String::fromUTF8 (" · ") +
                             (j < 2 ? tr ("Effekt für diesen Signalweg aktivieren.") :
                              i == 0 ? tr ("Der Harmonizer verarbeitet nur Audio.") : tr (vm::fx::midiHint (s.type))));
        }
    }
    configure();
    resized();
    repaint();
}

void RackPanel::configure()
{
    const bool main = active == 0;
    for (int i = 0; i < 2; ++i)
    {
        ab[i].setVisible (main);
        ab[i].setToggleState (e.harmonizerB == (i == 1), quiet);
        ab[i].setButtonText (tr (i == 0 ? "A  Original" : "B  Neu"));
        ab[i].setTooltip (tr (i == 0 ? "Originalklang aus Version 2.7 mit denselben Einstellungen."
                                      : "Optimierter Harmonizer mit verbesserter Ansprache und geglätteten Übergängen."));
    }
    auto s = main ? vm::FxSlot() : vm::fx::slot (e, active-1);
    effect.setVisible (! main);
    if (! main)
    {
        for (int i = 0; i < (int) Type::Count; ++i)
        {
            const auto title = tr (vm::fx::name ((Type) i));
            if (effect.getNumItems() <= i) effect.addItem (title, i+1);
            else if (effect.getItemText (i) != title) effect.changeItemText (i+1, title);
        }
        effect.setSelectedId ((int) s.type + 1, quiet);
        effect.setTooltip (tr ("Effekt für diesen Platz wählen. Leer entfernt ihn aus der Kette."));
    }
    sound->setVisible (main);
    if (main) sound->sync();

    const bool grains = s.type == Type::Grains, hall = s.type == Type::Hall;
    const bool midiOnly = (s.ms || s.mh) && ! (s.as || s.ah);
    grainPresets->setVisible (grains);
    hallPresets->setVisible (hall);
    if (grains) grainPresets->showSlot (active-1);
    if (hall) hallPresets->showSlot (active-1);
    mode.setVisible (grains);
    octaves.setVisible (grains);
    hallMix.setVisible (hall);
    mixLabel.setVisible (hall);
    if (grains)
    {
        mode.changeItemText (5, word ("Spiegel", "Mirror"));
        mode.setSelectedItemIndex (juce::roundToInt (s.params[0]), quiet);
        mode.setTooltip (word ("Audio und MIDI. Modus für kurze Wiederholungen, Partikel oder gespiegelte Verläufe.",
                               "Audio and MIDI. Choose short repeats, granular textures or mirrored patterns."));
        const bool on = s.params[5] > 0;
        octaves.setButtonText (on ? word ("Nur Oktaven an", "Octaves only on") : word ("Nur Oktaven aus", "Octaves only off"));
        octaves.setToggleState (on, quiet);
        octaves.setTooltip (word ("Audio und MIDI. Nur Oktaven erhalten die Tonklasse. Aus erlaubt zusätzlich Quinten.",
                                  "Audio and MIDI. Octaves preserve the pitch class. Turn off to allow fifths as well."));
    }
    if (hall)
    {
        mixLabel.setText (word ("Diffuser Hall · Mix", "Diffuse reverb · Mix"), quiet);
        hallMix.setValue (s.mix * 100, quiet);
        const auto tip = word ("Audio und MIDI. Anteil des diffusen Halls. MIDI sendet CC 91 an das Zielinstrument.",
                               "Audio and MIDI. Amount of diffuse reverb. MIDI sends CC 91 to the target instrument.");
        mixLabel.setTooltip (tip);
        hallMix.setTooltip (tip);
    }

    // Mode and octave restriction are named controls; keep Mix in both views.
    constexpr int grainsOrder[] { 1, 2, mixParameter, 3, 4, 6 };
    params = main ? 0 : grains ? (int) std::size (grainsOrder) : vm::fx::paramCount (s.type);
    for (int i = 0; i < 7; ++i)
    {
        auto& k = knobs[i];
        k.setVisible (i < params);
        names[i].setVisible (i < params);
        if (i >= params) continue;
        const int parameter = grains ? grainsOrder[i] : i;
        binding[i] = parameter;
        const auto& d = parameter == mixParameter ? blend : vm::fx::param (s.type, parameter);
        const bool audioOnly = hall || (grains && parameter == 3);
        auto label = tr (d.name);
        auto tip = tr (d.tip);
        if (hall || grains)
        {
            if (hall && parameter == 2) label = word ("Dämpfung", "High cut");
            if (hall && parameter == 4) label = word ("Tiefensperre", "Low cut");
            if (grains && parameter == 4) label = word ("Bling-Bling", "Activity");
            if (parameter == mixParameter)
                tip = word ("Anteil der Partikel am Klang und Stärke der zusätzlichen MIDI-Noten.",
                            "Particle level in the mix and velocity of the extra MIDI notes.");
            if (grains && parameter == 3)
                tip = word ("Ab 50 % verschmelzen die Partikel zu einer schwebenden Stereofläche. Funktioniert auch ohne Hall.",
                            "Above 50%, particles blend into a floating stereo texture, even without reverb.");
            tip = (audioOnly ? juce::String::fromUTF8 ("Audio · ") : word ("Audio und MIDI · ", "Audio and MIDI · ")) + tip;
            if (midiOnly && audioOnly)
                tip = word ("Dieser Regler wirkt nur auf Audio. Aktiviere einen Audio-Signalweg in diesem Platz.",
                            "This control affects audio only. Enable an audio route in this slot.");
        }
        names[i].setText (label, quiet);
        names[i].setTooltip (tip);
        names[i].setEnabled (! (midiOnly && audioOnly));
        k.setEnabled (! (midiOnly && audioOnly));
        k.setName (label);
        k.setTooltip (tip);
        const float step = hall && parameter == 0 ? .05f : d.step;
        if (std::abs (k.getMinimum()-d.min) > 1e-6 || std::abs (k.getMaximum()-d.max) > 1e-6 || std::abs (k.getInterval()-step) > 1e-6)
            k.setRange (d.min, d.max, step);
        k.setDoubleClickReturnValue (true, d.initial);
        k.setTextValueSuffix (juce::String (" ") + tr (d.unit));
        k.setValue (parameter == mixParameter ? s.mix * 100 : s.params[parameter], quiet);
    }
}

void RackPanel::resized()
{
    if (getWidth() < 500) return;
    auto r = getLocalBounds();
    split = juce::roundToInt (0.54f * (float) getWidth());
    auto left = r.removeFromLeft (split).reduced (13, 9);
    auto top = left.removeFromTop (34);
    presets->setBounds (top.removeFromRight (juce::jmin (354, top.getWidth()-115)).withHeight (26));
    const int h = left.getHeight() / 5;
    for (int i = 0; i < 5; ++i)
    {
        auto& row = rows[i];
        row.bounds = left.removeFromTop (h).reduced (0, 2);
        auto b = row.bounds.reduced (5, 0);
        auto mix = b.removeFromRight (juce::jmax (138, b.getWidth()*30/100));
        row.mix.setBounds (mix.withSizeKeepingCentre (mix.getWidth(), 22).translated (0, 7));
        b = b.withSizeKeepingCentre (b.getWidth(), 26);
        row.grip.setBounds (b.removeFromLeft (19));
        row.power.setBounds (b.removeFromLeft (25));
        b.removeFromLeft (24);
        b.removeFromRight (7);
        for (int j = 3; j >= 0; --j)
        {
            row.route[j].setBounds (b.removeFromRight (37));
            b.removeFromRight (2);
        }
        row.name.setBounds (b);
    }
    panel = r.reduced (16, 10);
    auto area = panel;
    auto header = area.removeFromTop (31);
    ab[1].setBounds (header.removeFromRight (78).withHeight (27));
    header.removeFromRight (4);
    ab[0].setBounds (header.removeFromRight (86).withHeight (27));
    effect.setBounds (panel.withHeight (28).withTrimmedLeft (panel.getWidth()/2));
    if (active == 0)
    {
        sound->setBounds (area);
        return;
    }
    const auto type = vm::fx::slot (e, active-1).type;
    const bool ambient = type == Type::Grains || type == Type::Hall;
    bottom = area.removeFromBottom (ambient ? 23 : 32);
    if (ambient)
    {
        auto& bar = type == Type::Grains ? *grainPresets : *hallPresets;
        bar.setBounds (area.removeFromTop (32).withTrimmedTop (4).withHeight (26));
        auto row = area.removeFromTop (33).withTrimmedTop (4).withHeight (26);
        if (type == Type::Grains)
        {
            octaves.setBounds (row.removeFromRight (160));
            mode.setBounds (row.withTrimmedRight (8));
        }
        else
        {
            mixLabel.setBounds (row.removeFromLeft (144));
            hallMix.setBounds (row);
        }
    }
    int columns = ambient ? 3 : juce::jlimit (1, 4, params);
    const int w = area.getWidth()/columns;
    const int height = area.getHeight()/(params > 4 ? 2 : 1);
    for (int i = 0; i < params; ++i)
    {
        Rect cell (area.getX() + i%columns*w, area.getY() + i/columns*height, w, height);
        cell = cell.withSizeKeepingCentre (w, juce::jmin (height, 125));
        names[i].setBounds (cell.removeFromTop (21));
        knobs[i].setBounds (cell.reduced (1));
    }
}

void RackPanel::paint (juce::Graphics& g)
{
    g.setColour (colour::hairline);
    g.fillRect (split, 1, 1, getHeight()-1);
    g.setColour (colour::text);
    g.setFont (font (16, true));
    g.drawText (tr ("Effektkette"), 15, 8, 118, 28, juce::Justification::centredLeft);
    g.drawText (active == 0 ? tr ("Audio-Harmonizer") : tr ("Effekt") + " 0" + juce::String (active+1),
                panel.withHeight (27), juce::Justification::centredLeft);
    for (int i = 0; i < 5; ++i)
    {
        auto& row = rows[i];
        auto b = row.bounds;
        if (i == active)
        {
            if (flat)
            {
                g.setColour (colour::control);
                g.fillRect (b);
                g.setColour (colour::crimson);
                g.fillRect (b.withWidth (3));
            }
            else
            {
                g.setColour (juce::Colour (0xff36232c));
                g.fillRoundedRectangle (b.toFloat(), 5);
                g.setColour (colour::crimson);
                g.drawRoundedRectangle (b.toFloat().reduced (0.5f), 5, 1);
            }
        }
        else
        {
            g.setColour (colour::separator);
            if (flat) g.fillRect (b.withHeight (1));
            else g.fillRoundedRectangle (b.toFloat(), 5);
        }
        if (i == target) { g.setColour (colour::emerald); g.drawRect (b, 2); }
        g.setColour (colour::secondary);
        g.setFont (font (12.0f));
        g.drawText ("0"+juce::String (i+1), b.getX()+51, b.getY(), 20, b.getHeight(), juce::Justification::centred);
        g.drawText (tr ("Direkt / Effekt"), row.mix.getX()+5, row.mix.getY()-15, row.mix.getWidth()-7, 16, juce::Justification::centredLeft);
    }
    if (active > 0)
    {
        g.setColour (colour::silver);
        g.setFont (font (13));
        if (params == 0) g.drawText (tr ("Oben einen Effekt auswählen."), panel, juce::Justification::centred);
        else g.drawFittedText (tr (vm::fx::midiHint (vm::fx::slot (e, active-1).type)), bottom,
                               juce::Justification::centredLeft, 2);
    }
}
