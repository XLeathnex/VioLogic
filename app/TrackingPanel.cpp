#include "TrackingPanel.h"
#include "Brand.h"
#include "Language.h"
#include "PerformanceView.h"
#include "Theme.h"

using namespace brand;
namespace
{
    constexpr auto quiet = juce::dontSendNotification;
    using S = vm::Settings;
    using Rect = juce::Rectangle<int>;
    struct Text { const char* de; const char* en; };
    juce::String tr (Text v) { return juce::String::fromUTF8 (lang::english() ? v.en : v.de); }
    struct Toggle { bool S::*field; Text title, tip; };
    const Toggle controls[] {
        { &S::preNotch, { "Brummfilter", "Hum filter" }, { "Entfernt Netzbrummen vor der Erkennung. Üblich sind 50 oder 60 Hz.", "Remove mains hum from detection, usually at 50 or 60 Hz." } },
        { &S::preHighPass, { "Hochpass", "High-pass" }, { "Dämpft tiefe Störgeräusche vor der Erkennung.", "Cut low-frequency noise before detection." } },
        { &S::preLowPass, { "Tiefpass", "Low-pass" }, { "Dämpft hohe Störgeräusche vor der Erkennung.", "Cut high-frequency noise before detection." } },
        { &S::artifactRumble, { "Rumpelsperre", "Rumble filter" }, { "Dämpft im Audio-Signal Griff- und Korpusgeräusche unterhalb der tiefsten Saite.", "Reduce handling and body noise below the lowest string in the audio signal." } },
        { &S::artifactGate, { "Krächzfilter", "Scratch filter" }, { "Dämpft raue und instabile Anteile vor der Tonverschiebung. Solo Dry bleibt unverändert.", "Reduce harsh and unstable components before pitch shifting. Solo Dry is unchanged." } },
        { &S::octaveAttackGuard, { "Anstreich-Schutz", "Bow attack guard" }, { "Wartet bei Oktavzweifeln am Tonanfang höchstens die eingestellte Zeit.", "Wait up to this time if the octave is ambiguous at note onset." } },
        { &S::octaveSustainGuard, { "Oktavsprung-Sperre", "Octave guard" }, { "Erst ein stabiler Oktavsprung innerhalb einer Note wird übernommen.", "Accept an octave change during a note only after it stays stable." } },
        { &S::jumpGuard, { "Sprungschutz", "Jump guard" }, { "Fängt unbeabsichtigte große Sprünge kurz nach dem Anstreichen ab.", "Suppress accidental wide jumps just after a bow attack." } },
        { &S::bleedSuppression, { "Leersaiten-Dämpfung", "Open-string damping" }, { "Blendet nachklingende Leersaiten aus der Erkennung aus. Die aktuelle Saite bleibt erhalten.", "Suppress ringing open strings in detection while keeping the current string." } }
    };
    struct Range { float S::*field; int S::*whole; double lo, hi, step, reset, scale; const char* unit; Text tip; };
    const Range values[] {
        { &S::preNotchHz, nullptr, 40,120,1,50,1," Hz", { "Frequenz des Netzbrummens in Hertz.", "Mains hum frequency in hertz." } },
        { &S::preNotchQ, nullptr, 2,40,.5,12,1,"", { "Güte Q. Je höher der Wert, desto schmaler der Filter.", "Higher Q narrows the notch." } },
        { &S::preHighHz, nullptr, 20,200,1,58,1," Hz", { "Grenzfrequenz des Hochpasses für die Erkennung.", "High-pass cut-off for pitch detection." } },
        { &S::preLowHz, nullptr, 1500,18000,50,9200,1," Hz", { "Grenzfrequenz des Tiefpasses für die Erkennung.", "Low-pass cut-off for pitch detection." } },
        { &S::artifactStrength, nullptr,0,100,1,75,100," %", { "Maximale Dämpfung rauer Anteile im Audio-Signal.", "Maximum reduction of rough components in the audio signal." } },
        { &S::artifactThreshold, nullptr,0,100,1,55,100," %", { "Bei hohen Werten greift der Krächzfilter früher ein.", "Higher values engage the scratch filter sooner." } },
        { &S::octaveAttackMs, nullptr,0,60,1,50,1," ms", { "Maximale Prüfzeit bei einem unsicheren Tonanfang.", "Maximum wait for an ambiguous onset." } },
        { &S::octaveSustainMs, nullptr,0,100,1,11,1," ms", { "So lange muss ein Oktavsprung stabil sein.", "An octave jump must remain stable for this long." } },
        { nullptr,&S::jumpIntervalSemis,5,24,1,7,1,"", { "Kleinster geschützter Sprung in Halbtönen.", "Minimum protected interval in semitones." } },
        { &S::jumpWindowMs, nullptr,10,200,1,80,1," ms", { "Zeitfenster für den Sprungschutz nach dem Tonbeginn.", "Jump guard window after note onset." } },
        { &S::jumpLockMs, nullptr,20,150,1,50,1," ms", { "Ein großer Sprung muss so lange bestehen bleiben.", "A wide jump must persist for this long." } },
        { &S::bridgeMs, nullptr,0,200,1,30,1," ms", { "Überbrückt kurze Lücken der Erkennung beim Bogenwechsel, solange der Pegel über Out bleibt.", "Bridge short tracking gaps on bow changes while above the Out threshold." } },
        { &S::bleedStrength, nullptr,0,100,1,75,100," %", { "Bestimmt, wie stark die vorherige Leersaite unterdrückt wird.", "Amount of suppression for the previous open string." } },
        { &S::bleedWindowMs, nullptr,100,2500,10,900,1," ms", { "Zeitraum für den Nachklang der Leersaite. Das Geigenprofil passt ihn je Saite an.", "Open-string decay time. The instrument profile adjusts it for each string." } }
    };
    constexpr int gutters = 18;
    Rect section (Rect all, int i)
    {
        const int stride = (all.getWidth() + gutters) / 4;
        return { i * stride, 0, stride - gutters, all.getHeight() };
    }
}

TrackingPanel::TrackingPanel (vm::Settings& settings, std::function<void()> changed)
    : s (settings), onChange (std::move (changed))
{
    static_assert (std::size (controls) == switchCount && std::size (values) == valueCount);
    for (int i = 0; i < switchCount; ++i)
    {
        auto& b = buttons[i];
        addAndMakeVisible (b);
        setSwitchStyle (b, SwitchStyle::status);
        b.setComponentID ("filter" + juce::String (i));
        b.onClick = [this,i] { auto& v = s.*controls[i].field; v = ! v; onChange(); };
    }
    for (int i = 0; i < valueCount; ++i)
    {
        auto& sl = sliders[i];
        addAndMakeVisible (sl);
        const auto& v = values[i];
        sl.setRange (v.lo, v.hi, v.step);
        sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, i == lowHz ? 78 : 65, 22);
        sl.setTextValueSuffix (v.unit);
        sl.setDoubleClickReturnValue (true, v.reset);
        sl.onValueChange = [this,i]
        {
            const auto& spec = values[i];
            const double n = sliders[i].getValue() / spec.scale;
            if (spec.whole) s.*spec.whole = juce::roundToInt (n);
            else s.*spec.field = (float) n;
            onChange();
        };
    }
    addAndMakeVisible (retrigger);
    for (int i = 1; i <= 3; ++i) retrigger.addItem (juce::String (i), i);
    retrigger.onChange = [this] { s.bleedRetrigger = juce::jlimit (0, 2, retrigger.getSelectedId()-1); onChange(); };
    for (auto* l : { &amount, &latency })
    {
        addAndMakeVisible (l);
        l->setFont (font (14.0f, true));
        l->setColour (juce::Label::textColourId, colour::silver);
        l->setJustificationType (juce::Justification::centredLeft);
    }
    sync();
}

void TrackingPanel::sync()
{
    for (int i = 0; i < switchCount; ++i)
    {
        auto& b = buttons[i];
        const bool on = s.*controls[i].field;
        b.setButtonText (tr (controls[i].title) + tr (on ? Text { "  ·  An", "  ·  On" } : Text { "  ·  Aus", "  ·  Off" }));
        b.setToggleState (on, quiet);
        b.setTooltip (tr (controls[i].tip));
    }
    for (int i = 0; i < valueCount; ++i)
    {
        const auto& v = values[i];
        sliders[i].setTooltip (tr (v.tip));
        sliders[i].setValue (v.scale * (v.whole ? double (s.*v.whole) : double (s.*v.field)), quiet);
    }
    retrigger.changeItemText (1, tr ({ "Niedrig", "Low" }));
    retrigger.changeItemText (2, tr ({ "Mittel", "Medium" }));
    retrigger.changeItemText (3, tr ({ "Hoch", "High" }));
    retrigger.setSelectedId (s.bleedRetrigger + 1, quiet);
    retrigger.setTooltip (tr ({ "Höher erkennt auch schwächere neue Striche auf der ausklingenden Leersaite.", "Higher sensitivity allows softer new strokes on a ringing open string." }));
    amount.setTooltip (tr ({ "Momentane Aktivität des Krächzfilters von 0 bis 100 Prozent.", "Current scratch filter activity from 0 to 100 percent." }));
    latency.setTooltip (tr ({ "Schätzung aus Tonhöhe, Ansprache, Analysefenster und Tonverschiebung. Mit Gerät einschließlich gemeldeter Treiberlatenz. Zusätzliche Wartezeiten bei unsicheren Tönen sind situationsabhängig.", "Estimate based on pitch, response, analysis window and pitch shift. Includes reported driver latency when available. Ambiguous notes can add a variable wait." }));
    showLatency();
    repaint();
}

void TrackingPanel::meters (float pitch, float reduction, juce::AudioIODevice* device)
{
    const int next = s.artifactGate ? juce::jlimit (0, 100, juce::roundToInt (100 * reduction)) : 0;
    const bool changed = activity != next;
    if (changed) { activity = next; repaint (section (getLocalBounds(),1).withY (224).withHeight (6)); }
    const double sr = device ? device->getCurrentSampleRate() : 48000.0;
    int a = device ? device->getInputLatencyInSamples() : -1;
    int b = device ? device->getOutputLatencyInSamples() : -1;
    if (! juce::approximatelyEqual (sr, rate) || ! juce::approximatelyEqual (lastPitch, pitch) || in != a || out != b || changed)
    {
        rate = sr; lastPitch = pitch; in = a; out = b;
        showLatency();
    }
}

void TrackingPanel::showLatency()
{
    const bool live = lastPitch > 0;
    const auto estimate = PerformanceView::dspLatency (s, live ? lastPitch : 69.0f, rate);
    const bool hw = in >= 0 && out >= 0 && rate > 1000;
    const double midi = estimate.detectionMs + (hw ? in * 1000.0 / rate : 0.0);
    const double audio = midi + (hw ? out * 1000.0 / rate : 0.0);
    auto ms = [] (double n) { auto v = juce::String (n,1); return lang::english() ? v : v.replaceCharacter ('.',','); };
    auto value = tr ({ "Theoretische Latenz", "Estimated latency" }) + "  ·  "
                 + (live ? tr ({ "live", "live" }) : juce::String ("A4")) + (hw ? tr ({ " inkl. Treiber", " incl. driver" }) : juce::String::fromUTF8 ("  ·  DSP"))
                 + "        MIDI   " + ms (midi) + " ms        " + tr ({ "Audio-Akkorde   ", "Audio chords   " }) + ms (audio + estimate.harmonizerMs);
    if (estimate.harmonizerMaxMs > estimate.harmonizerMs + 0.05f)
        value += juce::String::fromUTF8 ("–") + ms (audio + estimate.harmonizerMaxMs);
    latency.setText (value + " ms", quiet);
    amount.setText (tr ({ "Dämpfung   ", "Reduction   " }) + juce::String (s.artifactGate ? activity : 0) + " %", quiet);
}

void TrackingPanel::resized()
{
    const auto bounds = getLocalBounds();
    auto put = [&] (juce::Component& c, int col, int y, int indent=0)
    { c.setBounds (section (bounds,col).withY (y).withHeight (25).withTrimmedLeft (indent)); };
    put (buttons[hum],0,36); put (sliders[notchHz],0,64); put (sliders[quality],0,92,60);
    put (buttons[high],0,130); put (sliders[highHz],0,158);
    put (buttons[low],0,196); put (sliders[lowHz],0,224);
    put (buttons[rumble],1,36); put (buttons[scratch],1,74);
    put (sliders[strength],1,108,66); put (sliders[threshold],1,139,66);
    put (amount,1,195);
    put (buttons[attack],2,36); put (sliders[onset],2,63);
    put (buttons[octave],2,92); put (sliders[sustain],2,119);
    put (buttons[jump],2,148);
    put (sliders[interval],2,175,84); put (sliders[window],2,202,84);
    put (sliders[block],2,229,84);
    put (sliders[bridge],3,36,101);
    put (buttons[bleed],3,74); put (sliders[depth],3,108,98); put (sliders[decay],3,139,98);
    put (retrigger,3,174,98);
    latency.setBounds (bounds.withTrimmedTop (266).withHeight (34));
}

void TrackingPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    auto label = [&] (int col, int y, Text name, bool header=false)
    {
        auto r = section (bounds,col).withY (y).withHeight (25);
        g.setColour (header ? colour::text : colour::silver);
        g.setFont (font (header ? 14.5f : 13.0f, header));
        g.drawText (tr (name), r, juce::Justification::centredLeft);
    };
    label (0,2,{"Erkennung · Frequenzfilter","Detection · Frequency"},true);
    label (1,2,{"Audio · Störfilter","Audio · Noise filtering"},true);
    label (2,2,{"MIDI + Akkorde · Tracking","MIDI + chords · Tracking"},true);
    label (3,2,{"MIDI + Akkorde · Saiten","MIDI + chords · Strings"},true);
    label (0,92,{"Güte Q","Q"});
    label (1,108,{"Stärke","Strength"}); label (1,139,{"Schwelle","Threshold"});
    label (2,175,{"Intervall (HT)","Interval (st)"}); label (2,202,{"Fenster","Window"}); label (2,229,{"Sperrzeit","Lock time"});
    label (3,36,{"Überbrückung","Bridge"}); label (3,108,{"Stärke","Strength"});
    label (3,139,{"Abklingfenster","Decay window"}); label (3,174,{"Re-Trigger","Retrigger"});
    g.setColour (colour::hairline); g.fillRect (0,262,getWidth(),1);
    auto bar = section (bounds,1).withY (224).withHeight (6);
    g.setColour (colour::controlHi); g.fillRect (bar);
    g.setColour (colour::emerald); g.fillRect (bar.withWidth (s.artifactGate ? bar.getWidth()*activity/100 : 0));
}
