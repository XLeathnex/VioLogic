#include "RackPanel.h"
#include "Brand.h"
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
    const char* const stringNames[] = { "B", "F", "C", "G", "D", "A", "E" };
    float note (int i) { return 34.0f + (float) i * 7.0f; }

    // Preserve user-defined breakpoints when editing the overview. At capacity,
    // the full editor is needed to move or remove an existing point.
    int point (vm::Curve& c, float x)
    {
        int i = 0;
        while (i < c.count && c.x[i] < x - vm::curve::kMinSpacing) ++i;
        if (i < c.count && std::abs (c.x[i] - x) <= vm::curve::kMinSpacing) return i;
        if (c.count >= vm::Curve::kMaxPoints) return -1;
        for (int j = c.count; j > i; --j) { c.x[j] = c.x[j-1]; c.y[j] = c.y[j-1]; }
        ++c.count;
        c.x[i] = x;
        return i;
    }
    const vm::FxParam sound[] = {
        { "Höhen", "Hz", 1000, 16000, 50, 6000, "Höhenbegrenzung bei A4. Die übrigen Punkte der Tonhöhenkurve bleiben erhalten." },
        { "Schärfe", "%", 0, 100, 1, 65, "Stechende Piezo-Höhen je nach gespielter Saite absenken." },
        { "Tiefe Saiten", "dB", 0, 6, 0.1f, 2, "Präsenz der tiefen Saiten für eine deutlichere Ansprache anheben." },
        { "Formanten", "%", 0, 100, 1, 20, "Korpusresonanzen bei A4 bewahren. Gilt nur für die Harmoniestimmen." }
    };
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
    auto colour = getToggleState() ? brand::colour::emerald : brand::colour::secondary;
    g.setColour (hover ? colour.brighter() : colour);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 6, 6, 0, 0.64f, 5.64f, true);
    g.strokePath (arc, juce::PathStrokeType (1.6f));
    g.drawLine (c.x, c.y - 7, c.x, c.y, 1.8f);
}

void RackPanel::Knob::paint (juce::Graphics& g)
{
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

RackPanel::RackPanel (vm::Settings& live, const juce::File& folder, std::function<void()> save, std::function<void(int)> open)
    : e (live), changed (std::move (save)), more (std::move (open))
{
    setComponentID ("rack");
    presets = std::make_unique<FxPresets> (folder, e, [this] { changed(); select (1); });
    addAndMakeVisible (*presets);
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
            const auto ink = j % 2 == 0 ? colour::emerald : colour::problem;
            lane.setColour (juce::TextButton::buttonOnColourId, colour::display.interpolatedWith (ink, 0.23f));
            lane.setColour (juce::TextButton::textColourOnId, ink.brighter (0.36f));
            lane.setColour (juce::TextButton::textColourOffId, colour::secondary);
            lane.setEnabled (i > 0 || j < 2);
            lane.setButtonText (j == 0 ? "AS" : j == 1 ? "AH" : j == 2 ? "MS" : "MH");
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
    for (auto* b : { &details, &artifact, &reset }) addChildComponent (b);
    details.onClick = [this] { more (active == 0 ? 0 : 2); };
    artifact.onClick = [this] { more (1); };
    reset.onClick = [this] { e.harmonyLevelCurve = vm::curve::flat (0); changed(); };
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
        addChildComponent (strings[i]);
        strings[i].setRange (-24, 12, 0.1);
        strings[i].setDoubleClickReturnValue (true, 0);
        strings[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 52, 18);
        strings[i].onValueChange = [this, i]
        {
            auto& curve = e.harmonyLevelCurve;
            int k = point (curve, note (i));
            if (k >= 0) curve.y[k] = (float) strings[i].getValue();
            else more (0);
            changed();
        };
    }
}

RackPanel::~RackPanel() = default;
void RackPanel::select (int index)
{
    active = index;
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
    const float v = (float) knobs[i].getValue();
    if (active > 0)
    {
        auto s = vm::fx::slot (e, active-1);
        s.params[i] = v;
        vm::fx::setSlot (e, active-1, s);
    }
    else if (i == 1) e.piezoTame = v / 100;
    else if (i == 2) e.lowPresenceDb = v;
    else
    {
        auto& curve = i == 0 ? e.hiCutCurve : e.formantCurve;
        int k = point (curve, 69.0f);
        if (k >= 0) curve.y[k] = i == 0 ? v : v / 100;
        else more (0);
    }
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
        row.power.setTooltip (tr (i ? "Effekt ein- oder ausschalten. Der Mischwert bleibt erhalten." : "Klangformung und Harmoniestimmen gemeinsam ein- oder ausschalten."));
        const auto title = i == 0 ? tr ("Harmonizer") : tr (vm::fx::name (s.type));
        row.name.setButtonText (title);
        row.name.setTooltip (tr (i ? "Parameter rechts anzeigen. Erneut klicken, um den Effekt zu wechseln." : "Klang der Geige und der Harmoniestimmen einstellen."));
        bool assigned = i == 0 || s.type != Type::Empty;
        row.mix.setEnabled (assigned);
        row.mix.setValue (100*s.mix, quiet);
        row.mix.setTooltip (tr (i ? "Effektanteil von 0 bis 100 Prozent. Wert anklicken und eingeben oder den Regler ziehen."
                                : "Anteil der Solobearbeitung und der Harmoniestimmen. Der direkte Solo-Ausgang bleibt unverändert."));
        const bool states[] = { s.as, s.ah, s.ms, s.mh };
        const char* routes[] = { "Audio Solo", "Audio Harmonie", "MIDI Solo", "MIDI Harmonie" };
        for (int j = 0; j < 4; ++j)
        {
            auto& lane = row.route[j];
            lane.setEnabled (assigned && (i > 0 || j < 2));
            lane.setToggleState (assigned && states[j], quiet);
            lane.setTooltip (tr (routes[j]) + juce::String::fromUTF8 (" · ") +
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
    bool first = true;
    for (int i = 0; i < active - 1; ++i)
        if (vm::fx::slot (e, i).type == s.type) first = false;
    details.setVisible (main || (first && (s.type == Type::Hall || s.type == Type::Grains)));
    details.setButtonText (tr (main ? "Klangkurven …" : "Raum und Körner …"));
    details.setTooltip (tr (main ? "Alle Kurven über der Tonhöhe und den Eingangspegel des Harmonizers bearbeiten." : "Weitere Einstellungen für Hall und Körner öffnen."));
    artifact.setVisible (main);
    artifact.setButtonText (tr ("Krächzfilter …"));
    artifact.setTooltip (tr ("Bogengeräusche, kurze Kratzer und Rumpeln im Harmonizer dämpfen."));
    reset.setVisible (main);
    reset.setButtonText (tr ("Zurücksetzen"));
    reset.setTooltip (tr ("Die gesamte Saitenpegelkurve auf 0 dB setzen."));
    params = main ? 4 : vm::fx::paramCount (s.type);
    const float values[] = { vm::curve::hiCutAt (e.hiCutCurve, 69), 100*e.piezoTame, e.lowPresenceDb, 100*vm::curve::formantAt (e.formantCurve, 69) };
    for (int i = 0; i < 7; ++i)
    {
        strings[i].setVisible (main);
        if (main)
        {
            strings[i].setValue (vm::curve::levelDbAt (e.harmonyLevelCurve, note (i)), quiet);
            strings[i].setEnabled (note (i) >= (float) e.lowestNote);
            strings[i].setTooltip (tr ("Pegel dieser Saite im Geigenprofil. Wirkt auf Solo und Harmonie, der direkte Abgriff bleibt unverändert."));
        }
        auto& k = knobs[i];
        k.setVisible (i < params);
        names[i].setVisible (i < params);
        if (i >= params) continue;
        const auto& d = main ? sound[i] : vm::fx::param (s.type, i);
        const auto label = tr (d.name);
        names[i].setText (label, quiet);
        names[i].setTooltip (tr (d.tip));
        k.setName (label);
        k.setTooltip (tr (d.tip));
        if (std::abs (k.getMinimum()-d.min) > 1e-6 || std::abs (k.getMaximum()-d.max) > 1e-6 || std::abs (k.getInterval()-d.step) > 1e-6)
            k.setRange (d.min, d.max, d.step);
        k.setDoubleClickReturnValue (true, d.initial);
        k.setTextValueSuffix (juce::String (" ") + tr (d.unit));
        k.setValue (main ? values[i] : s.params[i], quiet);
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
    bottom = area.removeFromBottom (active == 0 ? 99 : 32);
    if (active == 0)
    {
        reset.setBounds (bottom.withTrimmedLeft (bottom.getWidth()-110).withTrimmedTop (8).withHeight (23));
        auto level = bottom.withTrimmedTop (51);
        const int sw = level.getWidth() / 7;
        for (auto& s : strings) s.setBounds (level.removeFromLeft (sw).reduced (2, 0));
        auto moreRow = area.removeFromBottom (39);
        details.setBounds (moreRow.removeFromLeft (143).withHeight (26));
        moreRow.removeFromLeft (8);
        artifact.setBounds (moreRow.removeFromLeft (137).withHeight (26));
    }
    else details.setBounds (bottom.withWidth (180).withHeight (25));
    int columns = juce::jlimit (1, 4, params);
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
    if (active == 0)
    {
        g.setColour (colour::hairline);
        g.fillRect (bottom.withHeight (1));
        g.setColour (colour::text);
        g.setFont (font (13.5f, true));
        g.drawText (tr ("Saitenpegel") + "  dB", bottom.withTrimmedTop (8).withHeight (23), juce::Justification::centredLeft);
        g.setFont (font (12));
        for (int i = 0; i < 7; ++i)
        {
            g.setColour (strings[i].isEnabled() ? colour::silver : colour::tertiary);
            g.drawText (i == 0 && lang::english() ? "Bb" : stringNames[i], strings[i].getBounds().translated (0, -17).withHeight (17), juce::Justification::centred);
        }
    }
    else
    {
        g.setColour (colour::silver);
        g.setFont (font (13));
        if (params == 0) g.drawText (tr ("Oben einen Effekt auswählen."), panel, juce::Justification::centred);
        else if (! details.isVisible())
            g.drawFittedText (tr (vm::fx::midiHint (vm::fx::slot (e, active-1).type)), bottom, juce::Justification::centredLeft, 2);
    }
}
