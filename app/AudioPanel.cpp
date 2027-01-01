// Slot 1. Each curve has an independent, live editor and a non-destructive bypass.
#include "AudioPanel.h"
#include "Brand.h"
#include "CurveEditor.h"
#include "Language.h"
#include "Profiles.h"
#include "Theme.h"

#include <cmath>

using namespace brand;

namespace
{
    constexpr auto quiet = juce::dontSendNotification;
    using Settings = vm::Settings;
    using String = juce::String;
    using Rect = juce::Rectangle<int>;

    struct Text
    {
        const char* de;
        const char* en;
        String get() const { return String::fromUTF8 (lang::english() ? en : de); }
    };

    struct Control
    {
        Text name, tip;
        float Settings::*member;
        double low, high, step, initial;
        bool percent() const noexcept { return high > 99; }
    };
    constexpr Control controlsForSound[] {
        { { "Eingang · Trim", "Input trim" },
          { "Audio-Eingang der Akkorde. Wenn die rote Lampe leuchtet, Trim verringern. Die Erkennung bleibt unverändert.",
            "Input level for the audio chords. Lower the trim when the red light comes on. Tracking is unaffected." },
          &Settings::harmonyTrimDb, -24, 12, 0.5, 0 },
        { { "Akkordpegel", "Chord level" },
          { "Audio-Ausgang der Akkorde. Bei −60 dB bleiben die Stimmen stumm.",
            "Audio output level for the chords. At −60 dB the voices are muted." },
          &Settings::harmonyGainDb, -60, 6, 0.5, 0 },
        { { "Ensemble-Entkopplung", "Ensemble separation" },
          { "Audio-Stimmen leicht gegeneinander verzögern und verstimmen. So klingen sie wie mehrere Spieler.",
            "Slightly delay and detune the audio voices to create the sound of several players." },
          &Settings::ensemble, 0, 100, 1, 100 },
        { { "Stereo-Panorama", "Stereo spread" },
          { "Audio-Akkorde nach links und rechts verteilen. Bei 0 % bleiben alle Stimmen in der Mitte.",
            "Spread audio chords left and right. At 0% all voices are centred." },
          &Settings::stereoSpread, 0, 100, 1, 35 },
        { { "Vibrato-Kopplung", "Vibrato coupling" },
          { "Wie stark die Audio-Akkorde dem Vibrato und der Intonation deiner Geige folgen.",
            "How closely the audio chords follow the vibrato and intonation of your violin." },
          &Settings::vibratoCoupling, 0, 100, 1, 100 },
        { { "Tonhöhen-Glättung", "Pitch smoothing" },
          { "Die Tonhöhe der Audio-Akkorde bei unsicheren Ansätzen beruhigen. Hohe Werte glätten auch schnelle Verzierungen.",
            "Stabilise the pitch of audio chords on uncertain attacks. Higher settings also smooth quick ornaments." },
          &Settings::harmonyPitchSmoothing, 0, 100, 1, 0 },
        { { "Piezo-Schärfe mildern", "Tame piezo harshness" },
          { "Je nach erkannter Saite und Lage scharfe obere Mitten und Bogengeräusche im Audio dämpfen.",
            "Tame upper mids and bow noise in the audio signal according to the detected string and position." },
          &Settings::piezoTame, 0, 100, 1, 65 },
        { { "Präsenz tiefer Saiten", "Low-string presence" },
          { "Die tiefen Saiten im Audio hervorheben, damit der Ansatz bei schnellen Läufen klarer wird.",
            "Bring out low strings in the audio signal to clarify the attack in fast passages." },
          &Settings::lowPresenceDb, 0, 6, 0.1, 2 }
    };

    struct CurveSpec
    {
        Text shortName, title, tip;
        bool Settings::*enabled;
        vm::Curve Settings::*curve;
        vm::Curve (*standard)();
        float low, high;
    };
    constexpr CurveSpec specs[] {
        { { "Formanten", "Formants" }, { "Formantkorrektur", "Formant correction" },
          { "Korpusresonanzen in den verschobenen Akkordstimmen erhalten. Die Solostimme bleibt unverändert.",
            "Preserve body resonances in the pitch-shifted chord voices. The solo voice stays unchanged." },
          &Settings::formantEnabled, &Settings::formantCurve, vm::curve::defaultFormant,
          vm::curve::kFormantLow, vm::curve::kFormantHigh },
        { { "High-Cut", "High cut" }, { "High-Cut nach Tonhöhe", "High cut by pitch" },
          { "Hohe Frequenzen der bearbeiteten Solo- und Akkordstimmen abhängig von der Tonhöhe begrenzen.",
            "Roll off the highs of processed solo and chord voices according to pitch." },
          &Settings::hiCutEnabled, &Settings::hiCutCurve, vm::curve::defaultHiCut,
          vm::curve::kHiCutLowHz, vm::curve::kHiCutHighHz },
        { { "Pegel", "Level" }, { "Pegel je Saite", "Level per string" },
          { "Lautstärkeunterschiede zwischen den Saiten ausgleichen. Diese Kurve gehört zum Geigen-Preset.",
            "Balance the loudness of individual strings. This curve belongs to the violin profile." },
          &Settings::levelCurveEnabled, &Settings::harmonyLevelCurve, vm::curve::defaultLevel,
          vm::curve::kLevelLowDb, vm::curve::kLevelHighDb }
    };

    String stringName (int note)
    {
        if (note < 34 || note > 76 || (note - 34) % 7 != 0) return {};
        if (note == 34 && lang::english()) return String::fromUTF8 ("B♭");
        return String::charToString ("BFCGDAE"[(note - 34) / 7]);
    }

    String valueText (int index, float value)
    {
        if (index == 0) return String (juce::roundToInt (value * 100)) + " %";
        const double v = index == 1 ? value / 1000.0 : value;
        String number (v, std::abs (v - std::round (v)) < .001 ? 0 : 1);
        if (! lang::english()) number = number.replaceCharacter ('.', ',');
        return number + (index == 1 ? " kHz" : " dB");
    }

    class CurveWindow final : public juce::Component
    {
    public:
        CurveWindow (int which, bool enabled)
            : index (which), spec (specs[which]), graph (spec.title.get(), spec.low, spec.high, which == 1,
                  [which] (float value) { return valueText (which, value); })
        {
            addAndMakeVisible (graph);
            graph.setDefaultCurve (spec.standard(), Text { "Nur diese Kurve auf den Standard zurücksetzen.",
                                                          "Reset this curve to its default." }.get());
            graph.setTooltip (spec.tip.get() + " " + CurveEditor::mouseHelp());
            graph.onChange = [this] (const vm::Curve& c)
            {
                if (onChange) onChange (c);
                refreshLevels();
            };
            if (index == 2)
            {
                graph.setValueTicks ({ -24.0f, -12.0f, 0.0f, 12.0f });
                for (int i = 0; i < 7; ++i)
                {
                    auto& s = strings[i];
                    addChildComponent (s);
                    s.setRange (-24, 12, 0.1);
                    s.setDoubleClickReturnValue (true, 0);
                    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 22);
                    s.setTextValueSuffix (" dB");
                    s.onValueChange = [this, i] { setString (i); };
                }
            }
            const auto bypass = Text { "Kurve aus. Die Bearbeitung bleibt gespeichert.",
                                       "Curve bypassed. Edits are retained." }.get();
            note.setText (enabled ? spec.tip.get() : bypass, quiet);
            note.setTooltip (spec.tip.get());
            note.setFont (font (13));
            note.setColour (juce::Label::textColourId, enabled ? colour::silver : colour::problem);
            addAndMakeVisible (note);
            setSize (668, index == 2 ? 394 : 318);
        }

        void sync (const Settings& s, float pitch)
        {
            const auto& c = s.*spec.curve;
            if (graph.getCurve() != c) graph.setCurve (c);
            graph.setInstrument (s.lowestNote);
            graph.setPlayhead (pitch);
            if (index == 2)
            {
                refreshLevels();
                resized();
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 10);
            note.setBounds (r.removeFromBottom (38));
            if (index == 2)
            {
                auto row = r.removeFromBottom (76).withTrimmedTop (24);
                const int width = row.getWidth() / graph.stringCount();
                for (int i = 0; i < 7; ++i)
                {
                    const bool shown = i >= 7 - graph.stringCount();
                    strings[i].setVisible (shown);
                    if (shown) strings[i].setBounds (row.removeFromLeft (width).reduced (4, 0));
                }
            }
            graph.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (colour::silver);
            g.setFont (font (13, true));
            if (index == 2)
                for (int i = 0; i < 7; ++i)
                    if (strings[i].isVisible())
                        g.drawText (stringName (34 + 7*i), strings[i].getBounds().translated (0, -21).withHeight (20),
                                    juce::Justification::centred);
        }
        int index;
        const CurveSpec& spec;
        CurveEditor graph;
        std::function<void (const vm::Curve&)> onChange;

    private:
        juce::Slider strings[7];
        juce::Label note;
        juce::TooltipWindow tips { this, 600 };

        static int point (const vm::Curve& c, float x)
        {
            int k = 0;
            while (k < c.count && c.x[k] < x - vm::curve::kMinSpacing) ++k;
            return k;
        }

        void refreshLevels()
        {
            if (index != 2) return;
            const auto& c = graph.getCurve();
            for (int i = 0; i < 7; ++i)
            {
                const float x = 34.0f + 7.0f * (float) i;
                int k = point (c, x);
                const bool room = c.count < vm::Curve::kMaxPoints
                               || (k < c.count && std::abs (c.x[k] - x) <= vm::curve::kMinSpacing);
                strings[i].setEnabled (room);
                strings[i].setValue (vm::curve::levelDbAt (c, x), quiet);
                strings[i].setTooltip (room ? spec.tip.get() : Text { "Alle zwölf Punkte belegt. Zuerst einen Punkt löschen.",
                                                                     "All twelve points are in use. Delete a point first." }.get());
            }
        }

        void setString (int i)
        {
            auto c = graph.getCurve();
            const float x = 34.0f + 7.0f * (float) i;
            int k = point (c, x);
            if (k == c.count || std::abs (c.x[k] - x) > vm::curve::kMinSpacing)
            {
                if (c.count == vm::Curve::kMaxPoints) return;
                for (int j = c.count; j > k; --j) { c.x[j] = c.x[j-1]; c.y[j] = c.y[j-1]; }
                ++c.count;
                c.x[k] = x;
            }
            c.y[k] = (float) strings[i].getValue();
            graph.setCurve (c);
            graph.onChange (graph.getCurve());
        }
    };
}

AudioPanel::AudioPanel (Settings& settings, std::function<void()> save, std::function<void()> applyAll)
    : live (settings), changed (std::move (save))
{
    setComponentID ("harmonizerSound");
    static_assert (std::size (controlsForSound) == std::extent_v<decltype (controls)>);
    for (int i = 0; i < (int) std::size (controls); ++i)
    {
        const auto& d = controlsForSound[i];
        auto& control = controls[i];
        control.setRange (d.low, d.high, d.step);
        control.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 21);
        control.setTextValueSuffix (d.percent() ? " %" : " dB");
        control.setDoubleClickReturnValue (true, d.initial);
        control.onValueChange = [this, i]
        {
            const auto& field = controlsForSound[i];
            live.*field.member = (float) (controls[i].getValue() / (field.percent() ? 100.0 : 1.0));
            changed();
        };
        addAndMakeVisible (control);
        auto& label = labels[i];
        label.setFont (font (12.8f));
        label.setColour (juce::Label::textColourId, colour::silver);
        label.setBorderSize ({});
        addAndMakeVisible (label);
    }
    for (int i = 0; i < 3; ++i)
    {
        auto& b = bypass[i];
        setSwitchStyle (b, SwitchStyle::status);
        b.setComponentID ("curveEnabled" + String (i));
        b.setConnectedEdges (juce::Button::ConnectedOnLeft);
        b.onClick = [this, i]
        {
            auto& flag = live.*specs[i].enabled;
            flag = ! flag;
            changed();
        };
        curves[i].setComponentID ("curveEditor" + String (i));
        curves[i].setConnectedEdges (juce::Button::ConnectedOnRight);
        curves[i].onClick = [this, i] { showCurve (i); };
        addAndMakeVisible (b);
        addAndMakeVisible (curves[i]);
    }
    addAndMakeVisible (drop);
    setSwitchStyle (drop, SwitchStyle::status);
    drop.onClick = [this] { live.dropVoicing = ! live.dropVoicing; changed(); };
    addAndMakeVisible (estimate);
    estimate.setFont (font (12.2f));
    estimate.setJustificationType (juce::Justification::centred);
    estimate.setColour (juce::Label::textColourId, colour::silver);
    estimate.setBorderSize ({});
    addAndMakeVisible (apply);
    apply.onClick = std::move (applyAll);
    sync();
}

AudioPanel::~AudioPanel()
{
    if (dialog != nullptr) dialog->exitModalState (0);
}

std::unique_ptr<juce::Component> AudioPanel::makeEditor (int index)
{
    if (index < 0 || index >= 3) return {};
    auto content = std::make_unique<CurveWindow> (index, live.*specs[index].enabled);
    content->sync (live, lastPitch);
    content->onChange = [safe = juce::Component::SafePointer<AudioPanel> (this), index] (const vm::Curve& c)
    {
        if (! safe) return;
        safe->live.*specs[index].curve = c;
        safe->changed();
    };
    return content;
}

void AudioPanel::showCurve (int index)
{
    if (dialog != nullptr) { dialog->toFront (true); return; }
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (makeEditor (index).release());
    opts.dialogTitle = specs[index].title.get();
    opts.dialogBackgroundColour = colour::window;
    opts.componentToCentreAround = this;
    opts.useNativeTitleBar = true;
    opts.escapeKeyTriggersCloseButton = true;
    opts.resizable = false;
    dialog = opts.launchAsync();
}

void AudioPanel::sync()
{
    for (int i = 0; i < (int) std::size (controls); ++i)
    {
        const auto& d = controlsForSound[i];
        labels[i].setText (d.name.get(), quiet);
        labels[i].setTooltip (d.tip.get());
        controls[i].setName (d.name.get());
        controls[i].setTooltip (d.tip.get() + Text { " Doppelklick stellt den Standard wieder her.",
                                                    " Double-click to restore the default." }.get());
        controls[i].setValue ((live.*d.member) * (d.percent() ? 100.0 : 1.0), quiet);
    }
    const auto onOff = [] (bool enabled) { return enabled ? Text { "An", "On" }.get() : Text { "Aus", "Off" }.get(); };
    for (int i = 0; i < 3; ++i)
    {
        const bool enabled = live.*specs[i].enabled;
        const auto title = specs[i].title.get();
        curves[i].setButtonText (specs[i].shortName.get() + String::fromUTF8 (" …"));
        curves[i].setTooltip (title + Text { " bearbeiten. ", " editor. " }.get() + specs[i].tip.get());
        bypass[i].setTitle (title);
        bypass[i].setToggleState (enabled, quiet);
        bypass[i].setButtonText (onOff (enabled));
        bypass[i].setTooltip (title + Text { " ein- oder ausschalten. Alle Kurvenpunkte bleiben gespeichert.",
                                              " on or off. All curve points are retained." }.get());
    }
    drop.setToggleState (live.dropVoicing, quiet);
    drop.setButtonText ("Drop-Voicing " + onOff (live.dropVoicing));
    drop.setTooltip (Text { "Audio-Akkorde ab drei Tönen und A4. Die höchste Stimme eine Oktave nach unten verlegen. Smart Voicing hat seine eigenen Regeln.",
                            "For audio chords with at least three notes played from A4 up, move the top voice down an octave. Smart Voicing has its own rules." }.get());
    apply.setButtonText (Text { "Alle Presets …", "All presets …" }.get());
    apply.setTooltip (Text { "Nach Bestätigung Formantkurve, High-Cut-Kurve und Akkordpegel auf alle Sound-Presets übertragen.",
                             "Copy the formant curve, high-cut curve and chord level to all sound presets after confirmation." }.get());
    updateEstimate();
    if (dialog != nullptr)
        if (auto* w = dynamic_cast<CurveWindow*> (dialog->getContentComponent())) w->sync (live, lastPitch);
}

void AudioPanel::meters (float pitch, bool clipped, int openNote, int position, bool compared)
{
    lastPitch = pitch;
    if (dialog != nullptr)
        if (auto* w = dynamic_cast<CurveWindow*> (dialog->getContentComponent())) w->graph.setPlayhead (pitch);

    const auto now = juce::Time::getMillisecondCounter();
    if (clipped) clipAt = now;
    const bool lit = clipped || (clip && now - clipAt < 1500);
    if (lit != clip)
    {
        clip = lit;
        repaint (labels[0].getBounds());
    }
    if (lastNote == openNote && lastPosition == position && lastCompared == compared) return;
    lastNote = openNote;
    lastPosition = position;
    lastCompared = compared;
    if (isShowing()) updateEstimate();
}

void AudioPanel::updateEstimate()
{
    const auto name = stringName (lastNote);
    const auto position = lastPosition == 1 ? Text { "1. Lage", "1st position" } :
                          lastPosition == 3 ? Text { "3. Lage", "3rd position" } : Text { "hohe Lage", "high position" };
    estimate.setText (name.isEmpty() || lastPosition <= 0 ? Text { "Saite –", "String –" }.get()
                                                         : name + " / " + position.get(), quiet);
    estimate.setTooltip (lastCompared ? Text { "Saite und Lage aus dem Vergleich mit dem eingemessenen Klang.",
                                              "String and position estimated from the calibrated tone." }.get()
                                      : Text { "Saite und Lage für den Piezo-EQ, geschätzt aus der Tonhöhe und den letzten Tönen.",
                                              "String and position for the piezo EQ, estimated from pitch and recent notes." }.get());
}

void AudioPanel::resized()
{
    auto r = getLocalBounds();
    auto footer = r.removeFromBottom (31).withTrimmedTop (5);
    drop.setBounds (footer.removeFromLeft (135));
    apply.setBounds (footer.removeFromRight (126));
    estimate.setBounds (footer);
    auto top = r.removeFromTop (34).withTrimmedTop (4).withHeight (26);
    for (int i = 0; i < 3; ++i)
    {
        auto cell = top.removeFromLeft (top.getWidth() / (3-i));
        if (i != 2) cell.removeFromRight (7);
        bypass[i].setBounds (cell.removeFromRight (41));
        cell.removeFromRight (1);
        curves[i].setBounds (cell);
    }
    for (int row = 0; row < 4; ++row)
    {
        auto line = r.removeFromTop (r.getHeight() / (4-row));
        for (int col = 0; col < 2; ++col)
        {
            auto cell = col == 0 ? line.removeFromLeft (line.getWidth()/2).withTrimmedRight (10) : line.withTrimmedLeft (10);
            const int i = row*2+col;
            cell = cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (43, cell.getHeight()));
            labels[i].setBounds (cell.removeFromTop (18));
            controls[i].setBounds (cell.withHeight (juce::jmin (23, cell.getHeight())));
        }
    }
}

void AudioPanel::paint (juce::Graphics& g)
{
    auto area = labels[0].getBounds();
    g.setColour (clip ? colour::crimson : colour::hairline);
    g.fillEllipse ((float) area.getRight() - 12, (float) area.getCentreY() - 4, 8, 8);
}
