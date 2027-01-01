#include "Language.h"
#include "Widgets.h"

#include "Brand.h"
#include "Chord.h"
#include "SilentReason.h"
#include "Theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>

using namespace brand;

namespace
{
    juce::String text (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    constexpr float kPad = 24.0f;

    // The graphs on the right, from the top down: pitch, a small gap, loudness, time marks.
    // The pitch and loudness heights come from layout::graphSplit (75 / 25).
    constexpr float kGraphTop = (float) layout::kGraphTop, kGraphBottom = (float) layout::kGraphBottom;
    constexpr float kLabelWidth = 30.0f;
    constexpr float kLevelGap = (float) layout::kLevelGap, kTimeRowHeight = (float) layout::kTimeRowHeight;

    // The loudness scale of the standard view, the same as the input meter's.
    constexpr float kLowDb = -72.0f, kHighDb = 0.0f;

    // The emblem behind the grid: there, but never in the way of the lines.
    constexpr float kWatermarkOpacity = 0.08f;

    static_assert ((float) LiveDisplay::kFrames > layout::kTimeSteps[layout::kZoomSteps - 1].seconds * (float) LiveDisplay::kFramesPerSecond,
                   "the history must hold the longest zoom step");

    // The zoom strip in the top left corner of the pitch graph:
    // [- | Zeit | +] 6 [- | Hoehe | +] 6 [Standard], 232 px.
    constexpr int kStripInset = 6, kStripHeight = 22, kSignWidth = 22, kTimeLabelWidth = 32, kHeightLabelWidth = 36,
                  kGroupGap = 6, kResetWidth = 64;
    constexpr int kStripWidth = 4 * kSignWidth + kTimeLabelWidth + kHeightLabelWidth + 2 * kGroupGap + kResetWidth;
    static_assert (kStripWidth == 232, "the zoom strip of the design");

    const juce::String& minus()
    {
        static const juce::String m = text ("\xe2\x88\x92");
        return m;
    }

    /** 1.5 -> "1,5", 6.0 -> "6". */
    juce::String decimal (float value)
    {
        const float tenths = std::round (value * 10.0f);
        if (std::abs (tenths - 10.0f * std::round (value)) < 0.5f)
            return juce::String (juce::roundToInt (value));
        return juce::String (tenths / 10.0f, 1).replaceCharacter ('.', lang::english() ? '.' : ',');
    }

    /** A level as the controls show it: one decimal, decimal comma, the real minus sign. */
    juce::String decibels (float db)
    {
        const auto digits = juce::String (std::abs (db), 1).replaceCharacter ('.', lang::english() ? '.' : ',');
        return (db < -0.05f ? minus() : juce::String()) + digits + " dB";
    }

    bool isNatural (int pitchClass)
    {
        return pitchClass != 1 && pitchClass != 3 && pitchClass != 6 && pitchClass != 8 && pitchClass != 10;
    }

    /** The pitch to show for a live frame: the detected one while there is one,
        otherwise (a note that only rings on) the pitch being sent. */
    float measuredPitch (const LiveFrame& f)
    {
        return f.heard ? f.pitch : f.outputPitch;
    }

    /** A line through the points with the corners rounded off: quadratic curves
        from one midpoint to the next, so 30 points a second read as a played line.
        With `join` it continues the current sub-path instead of starting one. */
    void addSmooth (juce::Path& p, const std::vector<juce::Point<float>>& points, bool join = false)
    {
        if (join)
            p.lineTo (points.front());
        else
            p.startNewSubPath (points.front());

        for (size_t i = 1; i + 1 < points.size(); ++i)
            p.quadraticTo (points[i], (points[i] + points[i + 1]) * 0.5f);
        p.lineTo (points.back());
    }

    const char* const kDisplayTip =
        "Live-Anzeige: links die gespielte Note, rechts Tonh\xc3\xb6he und Lautst\xc3\xa4rke der letzten Sekunden. "
        "Ganz rechts ist jetzt.";

    const char* const kNoteTip =
        "Die gespielte Note: orange, solange MIDI gesendet wird, gr\xc3\xbcn, solange nur der Audio-Harmonizer "
        "spielt, grau, wenn sie nur geh\xc3\xb6rt wird. Rechts daneben, solange Harmonien klingen, der Akkord, den "
        "alle klingenden T\xc3\xb6ne zusammen bilden, und darunter seine einzelnen T\xc3\xb6ne. Darunter die "
        "Stimmung von \xe2\x88\x92" "50 bis +50 Cent und die Frequenz oder, eingeblendet, die Intonationsanzeige (dann ist "
        "die Note ihr Zielton), ganz unten, was gerade hinausgeht.";

    // spec 6, verbatim: over the pitch graph and over the loudness lane, then the part's own text
    const char* const kAnalysisTip =
        "Oben (75 %) siehst du den Tonh\xc3\xb6henverlauf, unten (25 %) die synchronisierte Lautst\xc3\xa4rke-Waveform "
        "inklusive Schwellenwert-Linien. Zoome Zeit (X-Achse) und Tonh\xc3\xb6he/Pegel (Y-Achse) unabh\xc3\xa4ngig voneinander.";

    const char* const kPitchTip =
        "Tonh\xc3\xb6henverlauf als Notenrolle, ganz rechts ist jetzt. Die wei\xc3\x9f" "e Linie ist die erkannte "
        "Tonh\xc3\xb6he mit ihrem Vibrato, immer im Vordergrund. Der Hintergrund zeigt, was hinausgeht: orange, "
        "solange MIDI gesendet wird, gr\xc3\xbcn, solange der Audio-Harmonizer spielt (beides zugleich: oben orange, "
        "unten gr\xc3\xbcn), rot, wo der Pegel \xc3\xbc" "ber der In-Schwelle liegt, aber nichts erklingt; dort steht, "
        "wenn Platz ist, der Grund (kein Ton, Sprung, Tonart, unsicher). In Pausen unter der "
        "In-Schwelle bleibt er neutral. Orange Balken: die MIDI-Noten, kr\xc3\xa4" "ftig die Hauptnote mit ihrem Namen "
        "(mit Double-String zwei Balken), heller die Harmonien auf dem Harmonie-Kanal. Gr\xc3\xbcne Balken: die "
        "Stimmen des Audio-Harmonizers. Ein grauer Balken ist die erkannte Note, solange die MIDI-Hauptstimme nicht "
        "sendet. Gestrichelte Balken zeigen, wo der Sprungschutz (\xe2\x80\x9eSprung\xe2\x80\x9c) oder die "
        "Glissando-Sperre (\xe2\x80\x9eGliss\xe2\x80\x9c) etwas zur\xc3\xbc" "ckgehalten hat.";

    // {range}: the dB range of the lane at the current zoom ("von -72 bis 0 dB")
    const char* const kLevelTip =
        "Lautst\xc3\xa4rkeverlauf im selben Zeitraster wie die Tonh\xc3\xb6he dar\xc3\xbc" "ber, {range}: Bogenansatz, "
        "Crescendo und Decrescendo direkt unter den gespielten T\xc3\xb6nen. Orange, solange MIDI gesendet wird, "
        "gr\xc3\xbcn, solange nur der Audio-Harmonizer spielt; der Hintergrund wie oben. Die obere Linie (In) ist "
        "die Einschalt-Schwelle: dar\xc3\xbc" "ber kann ein Ton beginnen. Die gestrichelte (Out) ist die "
        "Ausschalt-Schwelle: darunter endet er. Beide folgen den Reglern. Die Punkte zeigen, wo die Ausgabe beginnt "
        "(farbig) und wo sie endet (silbern). Die feinen senkrechten Striche zeigen, wie weit der Pegel zwischen "
        "zwei Bildern schwankt \xe2\x80\x93 so sind auch kurze Einbr\xc3\xbc" "che beim Bogenwechsel zu sehen.";

    const char* const kTimeAxisTip =
        "Zoom der X-Achse (Zeit): wie viele Sekunden Tonh\xc3\xb6he und Lautst\xc3\xa4rke gemeinsam zeigen, von 1,5 bis 24 s. "
        "Kurz, um Bogenwechsel und schnelle L\xc3\xa4ufe zu pr\xc3\xbc" "fen; lang f\xc3\xbcr ganze Phrasen.";

    const char* const kHeightAxisTip =
        "Zoom der Y-Achse (Tonh\xc3\xb6he/Pegel): wie viele Halbt\xc3\xb6ne die Tonh\xc3\xb6he zeigt, von 5 bis 36. In den "
        "zwei engsten Stufen zeigt auch die Lautst\xc3\xa4rke nur den Bereich um die In- und Out-Schwelle, damit "
        "Bogenwechsel und Schwellen genau zu sehen sind.";

    // 2.3: over both graphs while the master switch is off
    const char* const kFrozenTip =
        "Erkennung aus: Der Verlauf steht still. Mit den Scrollbalken, dem Mausrad oder durch Ziehen mit der Maus "
        "lassen sich die letzten 10 Minuten durchsehen, waagrecht die Zeit, senkrecht die Tonh\xc3\xb6he; der Zoom "
        "bleibt aktiv. Eine gestrichelte senkrechte Linie markiert einen Sprung in der Zeit: Dort war die Erkennung "
        "aus oder das Fenster nicht sichtbar (minimiert). Mit der "
        "Erkennung an l\xc3\xa4uft die Anzeige wieder live.";

    // 2.3: the scroll range of the frozen pitch axis: C0 to C9
    constexpr float kLowestNote = 12.0f, kHighestNote = 120.0f;

    /** 2.3: a time mark: "1,5 s" under a minute, "5:12" or "5:12,5" beyond. */
    juce::String clockTime (float seconds)
    {
        if (seconds < 59.95f)
            return decimal (seconds) + " s";
        const int tenths = juce::roundToInt (seconds * 10.0f);
        const int rest = tenths % 600;
        auto t = juce::String (tenths / 600) + ":" + juce::String (rest / 10).paddedLeft ('0', 2);
        if (rest % 10 != 0)
            t << "," << juce::String (rest % 10);
        return t;
    }

    /** "-72" with the real minus sign, whole dB, no unit. */
    juce::String wholeDecibels (float db)
    {
        const int v = juce::roundToInt (db);
        return (v < 0 ? minus() : juce::String()) + juce::String (std::abs (v));
    }
}

juce::Colour playedNoteColour (const LiveFrame& f)
{
    if (f.active && f.midiOut)
        return colour::orange;
    return f.audioOut ? colour::emerald : colour::secondary;
}

//==============================================================================
FrameHistory::FrameHistory (int capacity) : ring ((size_t) juce::jmax (1, capacity))
{
}

void FrameHistory::push (const LiveFrame& f)
{
    head = (head + 1) % capacity();
    ring[(size_t) head] = f;
    count = juce::jmin (capacity(), count + 1);
}

void FrameHistory::clear() noexcept
{
    head = 0;
    count = 0;
}

const LiveFrame& FrameHistory::at (int age) const noexcept
{
    static const LiveFrame empty {};
    if (age < 0 || age >= count)
        return empty;
    return ring[(size_t) ((head - age + capacity()) % capacity())];
}

//==============================================================================
juce::String noteName (int midiNote)
{
    static const char* names[] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F",
                                   "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    return text (names[((midiNote % 12) + 12) % 12]) + juce::String (midiNote / 12 - 1);
}

std::vector<int> soundingNotes (const LiveFrame& f)
{
    std::vector<int> notes;
    if (! f.enabled)
        return notes;

    const auto add = [&notes] (int n)
    {
        if (n >= 0 && n <= 127 && std::find (notes.begin(), notes.end(), n) == notes.end())
            notes.push_back (n);
    };
    if (f.active)
    {
        add (f.note);
        add (f.note2);
    }
    add (f.frozenNote);
    for (int i = 0; i < juce::jmin (f.triadCount, vm::scale::kMaxVoices); ++i)
        add (f.triad[i]);
    for (int i = 0; i < juce::jmin (f.audioVoiceCount, vm::scale::kMaxVoices); ++i)
        add (juce::roundToInt (f.audioVoice[i]));
    std::sort (notes.begin(), notes.end());
    return notes;
}

juce::String chordName (const std::vector<int>& notes, int keyTonic)
{
    uint16_t pitchClasses = 0;
    for (const int n : notes)
        pitchClasses |= vm::chord::pcBit (n);
    if (notes.empty() || vm::chord::count (pitchClasses) < 2)
        return {};

    const int tonic = ((keyTonic % 12) + 12) % 12;
    const auto c = vm::chord::recognise (pitchClasses, notes.front() % 12, vm::chord::collection (tonic), vm::chord::Chord());
    return c.valid() ? juce::String::fromUTF8 (vm::chord::symbol (c, vm::chord::usesFlats (tonic)).c_str()) : juce::String();
}

juce::String noteList (const std::vector<int>& notes)
{
    juce::StringArray names;
    for (const int n : notes)
        names.add (noteName (n));
    return names.joinIntoString (text (" \xc2\xb7 "));
}

//==============================================================================
ButtonRow::~ButtonRow()
{
    for (auto& b : items)
        if (b != nullptr)
            b->removeListener (this);
}

void ButtonRow::add (juce::Button& b)
{
    items.push_back (&b);
    b.addListener (this);
    addAndMakeVisible (b);
}

void ButtonRow::resized()
{
    const int n = (int) items.size();
    if (n == 0)
        return;

    std::vector<float> wanted;
    float total = 0.0f;
    for (auto& b : items)
    {
        wanted.push_back (b != nullptr ? juce::GlyphArrangement::getStringWidth (font (13.0f), b->getButtonText()) : 0.0f);
        total += wanted.back();
    }

    const float spare = juce::jmax (0.0f, (float) getWidth() - total) / (float) n;
    float x = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float right = i == n - 1 ? (float) getWidth() : x + wanted[(size_t) i] + spare;
        if (auto* b = items[(size_t) i].getComponent())
            b->setBounds (juce::roundToInt (x), 0, juce::roundToInt (right) - juce::roundToInt (x), getHeight());
        x = right;
    }
}

void ButtonRow::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const int n = (int) items.size();
    const auto isOn = [this, n] (int i) { return i >= 0 && i < n && items[(size_t) i] != nullptr && items[(size_t) i]->getToggleState(); };
    const bool enabled = n == 0 || items.front() == nullptr || items.front()->isEnabled();
    const float alpha = enabled ? 1.0f : 0.5f;
    const SwitchStyle style = switchStyle (*this);

    g.setColour (colour::control.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, kControlRadius);

    for (int i = 0; i < n; ++i)
    {
        auto* b = items[(size_t) i].getComponent();
        if (b == nullptr)
            continue;

        const auto area = b->getBounds().toFloat();
        const auto plate = area.reduced (2.0f);

        if (isOn (i))
        {
            // An on/off switch says its state in colour: the first segment is OFF, the last ON.
            auto plateColour = colour::selected;
            if (style != SwitchStyle::plain && n == 2)
                plateColour = i == 1 ? colour::emeraldDim : (style == SwitchStyle::status ? colour::crimsonDim : colour::selected);
            g.setColour (plateColour.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (plate, kControlRadius - 1.5f);
        }
        else if (enabled && (b->isOver() || b->isDown()))
        {
            g.setColour (juce::Colours::white.withAlpha (b->isDown() ? 0.07f : 0.04f));
            g.fillRoundedRectangle (plate, kControlRadius - 1.5f);
        }

        // a hairline only between two segments that are both not chosen
        if (i < n - 1 && ! isOn (i) && ! isOn (i + 1))
        {
            g.setColour (colour::window.withAlpha (0.8f * alpha));
            g.fillRect (area.getRight() - 0.5f, r.getY() + 6.0f, 1.0f, r.getHeight() - 12.0f);
        }
    }
}

//==============================================================================
LiveDisplay::AxisLabel::AxisLabel (const juce::String& text) : label (text)
{
    setInterceptsMouseClicks (true, false);   // for its tooltip; a click does nothing
}

void LiveDisplay::AxisLabel::paint (juce::Graphics& g)
{
    // the middle of a connected group: a flat plate between its two buttons
    const auto r = getLocalBounds().toFloat();
    g.setColour (colour::control);
    g.fillRect (r);
    g.setColour (colour::window.withAlpha (0.8f));
    g.fillRect (r.getRight() - 1.0f, r.getY() + 5.0f, 1.0f, r.getHeight() - 10.0f);
    g.setColour (colour::silver.withAlpha (0.6f));
    g.setFont (font (11.0f));
    g.drawText (lang::tr (label), r, juce::Justification::centred, false);
}

//==============================================================================
LiveDisplay::LiveDisplay()
    : timeLabel ("Zeit"),
      heightLabel (juce::String::fromUTF8 ("H\xc3\xb6he"))
{
    setOpaque (true);
    setTooltip (text (kDisplayTip));

    // The zoom strip: two connected groups [- | Zeit | +] and [- | Hoehe | +], then "Standard".
    for (auto* b : { &timeOutButton, &heightOutButton })
    {
        b->setButtonText (minus());
        b->setConnectedEdges (juce::Button::ConnectedOnRight);
    }
    for (auto* b : { &timeInButton, &heightInButton })
    {
        b->setButtonText ("+");
        b->setConnectedEdges (juce::Button::ConnectedOnLeft);
    }
    zoomResetButton.setButtonText ("Standard");

    for (auto* b : { &timeOutButton, &timeInButton, &heightOutButton, &heightInButton, &zoomResetButton })
    {
        // The space bar belongs to the master switch, so these never take the keyboard.
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }

    timeLabel.setTooltip (text (kTimeAxisTip));
    heightLabel.setTooltip (text (kHeightAxisTip));
    addAndMakeVisible (timeLabel);
    addAndMakeVisible (heightLabel);

    // Out = a longer time or a wider pitch span (the next step), in = the step before.
    timeOutButton.onClick   = [this] { zoomClicked (zoomX + 1, zoomY); };
    timeInButton.onClick    = [this] { zoomClicked (zoomX - 1, zoomY); };
    heightOutButton.onClick = [this] { zoomClicked (zoomX, zoomY + 1); };
    heightInButton.onClick  = [this] { zoomClicked (zoomX, zoomY - 1); };
    zoomResetButton.onClick = [this] { zoomClicked (layout::kStandardZoom, layout::kStandardZoom); };

    // 2.3: the scroll bars of the frozen graph (time below the time marks, pitch right of the graph)
    for (auto* bar : { &timeScroll, &pitchScroll })
    {
        bar->setAutoHide (false);
        bar->setWantsKeyboardFocus (false);
        bar->setMouseClickGrabsKeyboardFocus (false);
        bar->addListener (this);
        addChildComponent (*bar);
    }
    applyZoom (layout::kStandardZoom, layout::kStandardZoom);
}

void LiveDisplay::push (const LiveFrame& f, float a4Hz, float gateDb, float gateOffDb)
{
    const auto& before = current;
    const bool changed = f.enabled != before.enabled || f.triadCount != before.triadCount || f.held != before.held
                      || f.frozenNote != before.frozenNote || f.harmonyFrozen != before.harmonyFrozen
                      || std::strncmp (f.chord, before.chord, sizeof (f.chord)) != 0;

    current = f;
    current.chord[sizeof (f.chord) - 1] = 0;   // always terminated, whatever the sender wrote
    a4 = a4Hz;

    const bool thresholdsMoved = ! juce::exactlyEqual (gateDb, gateIn) || ! juce::exactlyEqual (gateOffDb, gateOut);
    gateIn = gateDb;
    gateOut = gateOffDb;
    if (thresholdsMoved && zoomY != layout::kStandardZoom)
        applyZoom (zoomX, zoomY);   // the loudness window and its tooltip follow the thresholds

    // 2.3: with the master switch off the graph stands still: nothing is stored, nothing scrolls,
    // and only a change of the note part (or of the In/Out lines) repaints
    if (! f.enabled)
    {
        setFrozen (true);
        if (changed || thresholdsMoved)
            repaint();
        return;
    }
    setFrozen (false);
    frames.push (current);
    ++pushed;
    while (! breaks.empty() && pushed - breaks.front() > (long long) kHistoryFrames)
        breaks.erase (breaks.begin());

    // Something to show: a pitch, a note, or a level the loudness curve lifts off its floor for.
    const bool live = f.active || f.heard;
    const bool audible = f.levelDb > kLowDb + 0.5f;
    idleFrames = live || audible || changed ? 0 : juce::jmin (kFrames + 1, idleFrames + 1);

    if (live)
    {
        // What is played; while a note only rings on (held, bridged, released) the
        // detector has no pitch (0), so what is sent stands in for it.
        const float target = measuredPitch (f);

        // Follow the playing calmly. A leap to near the edge or beyond is caught up
        // with fast, so it never leaves a narrow view for long - but only once it
        // has lasted a few frames, so a one-frame octave error does not shake the grid.
        const float room = spanSemitones() * 0.5f - 1.0f;
        outsideFrames = std::abs (target - centre) > room ? outsideFrames + 1 : 0;
        centre += (target - centre) * (outsideFrames >= 3 ? 0.35f : 0.06f);
        shownCents += ((target - std::round (target)) * 100.0f - shownCents) * 0.45f;
    }
    else
    {
        outsideFrames = 0;
    }

    // Once everything has scrolled out of the view there is nothing left to move;
    // the last repaint after that shows the empty graph with its hint.
    if (idleFrames <= spanFrames() + 1 || thresholdsMoved)
        repaint();
}

int LiveDisplay::spanFrames() const
{
    return juce::roundToInt (layout::kTimeSteps[zoomX].seconds * (float) kFramesPerSecond);
}

float LiveDisplay::spanSemitones() const
{
    return layout::kHeightSteps[zoomY].semitones;
}

layout::LevelWindow LiveDisplay::levelWindow() const
{
    return layout::levelWindow (layout::kHeightSteps[zoomY].levelSpanDb, gateIn, juce::jmin (gateIn, gateOut));
}

void LiveDisplay::setZoom (int timeStep, int heightStep)
{
    applyZoom (timeStep, heightStep);
}

void LiveDisplay::zoomClicked (int timeStep, int heightStep)
{
    applyZoom (timeStep, heightStep);
    if (onZoom)
        onZoom (zoomX, zoomY);
}

void LiveDisplay::applyZoom (int timeStep, int heightStep)
{
    zoomX = juce::jlimit (0, layout::kZoomSteps - 1, timeStep);
    zoomY = juce::jlimit (0, layout::kZoomSteps - 1, heightStep);
    constexpr int last = layout::kZoomSteps - 1;

    const auto seconds = [] (int step) { return decimal (layout::kTimeSteps[step].seconds) + " s"; };
    const auto semitones = [] (int step) { return juce::String (juce::roundToInt (layout::kHeightSteps[step].semitones)); };

    timeOutButton.setTooltip (zoomX < last
                                ? text ("Zeit herauszoomen auf ") + seconds (zoomX + 1) + text (": mehr \xc3\x9c" "berblick f\xc3\xbcr lange Phrasen.")
                                : text ("Weiter geht es nicht heraus: ") + seconds (last) + ".");
    timeInButton.setTooltip (zoomX > 0
                               ? text ("Zeit hineinzoomen auf ") + seconds (zoomX - 1) + text (": f\xc3\xbcr schnelle L\xc3\xa4ufe und Bogenwechsel.")
                               : text ("N\xc3\xa4her geht es nicht heran: ") + seconds (0) + ".");
    heightOutButton.setTooltip (zoomY < last
                                  ? text ("H\xc3\xb6he herauszoomen auf ") + semitones (zoomY + 1)
                                      + text (" Halbt\xc3\xb6ne: weite Spr\xc3\xbc" "nge und Lagenwechsel im Blick.")
                                  : text ("Weiter geht es nicht heraus: ") + semitones (last) + text (" Halbt\xc3\xb6ne."));
    if (zoomY > 0)
    {
        const int next = zoomY - 1;
        juce::String level;
        if (layout::kHeightSteps[next].levelSpanDb < 72.0f)
        {
            const auto w = layout::levelWindow (layout::kHeightSteps[next].levelSpanDb, gateIn, juce::jmin (gateIn, gateOut));
            level = " und " + juce::String (juce::roundToInt (w.top - w.bottom)) + " dB Pegel um die Schwellen";
        }
        heightInButton.setTooltip (text ("H\xc3\xb6he hineinzoomen auf ") + semitones (next) + text (" Halbt\xc3\xb6ne") + level
                                   + ": Intonation und Vibrato im Detail.");
    }
    else
    {
        heightInButton.setTooltip (text ("N\xc3\xa4her geht es nicht heran: ") + semitones (0) + text (" Halbt\xc3\xb6ne."));
    }
    zoomResetButton.setTooltip (text ("Zur\xc3\xbc" "ck zur Standardansicht: ") + seconds (layout::kStandardZoom) + ", "
                                + semitones (layout::kStandardZoom) + text (" Halbt\xc3\xb6ne, Pegel ") + minus() + text ("72 bis 0 dB."));

    timeOutButton.setEnabled (zoomX < last);
    timeInButton.setEnabled (zoomX > 0);
    heightOutButton.setEnabled (zoomY < last);
    heightInButton.setEnabled (zoomY > 0);
    zoomResetButton.setEnabled (zoomX != layout::kStandardZoom || zoomY != layout::kStandardZoom);
    if (frozen)
        scrollTo (viewAge, centre);   // 2.3: the frozen view keeps its right edge and its middle
    repaint();
}

//==============================================================================
// 2.3: the frozen graph

void LiveDisplay::markGap()
{
    if (pushed > 0 && (breaks.empty() || breaks.back() != pushed))
        breaks.push_back (pushed);
}

void LiveDisplay::setFrozen (bool on)
{
    if (on == frozen)
        return;

    frozen = on;
    dragging = false;
    if (on)
    {
        liveCentre = centre;
    }
    else
    {
        centre = liveCentre;
        markGap();   // the next frame follows a stop
    }
    viewAge = 0;
    timeScroll.setVisible (on);
    pitchScroll.setVisible (on);
    updateScrollBars();
    repaint();
}

int LiveDisplay::maxViewAge() const
{
    // back until the oldest stored frame stands at the left edge
    return juce::jmax (0, frames.size() - 1 - spanFrames());
}

void LiveDisplay::scrollTo (int age, float pitchCentre)
{
    const float half = spanSemitones() * 0.5f;
    const int newAge = juce::jlimit (0, maxViewAge(), age);
    const float newCentre = juce::jlimit (kLowestNote + half, kHighestNote - half, pitchCentre);
    const bool moved = newAge != viewAge || ! juce::exactlyEqual (newCentre, centre);
    viewAge = newAge;
    centre = newCentre;
    updateScrollBars();
    if (moved)
        repaint();
}

void LiveDisplay::updateScrollBars()
{
    if (! frozen)
        return;

    // time: the whole history from the oldest frame (0) to the newest; the thumb is the view
    const int span = spanFrames();
    const double length = (double) (maxViewAge() + span);
    timeScroll.setRangeLimits (0.0, length, juce::dontSendNotification);
    timeScroll.setCurrentRange (length - (double) span - (double) viewAge, (double) span, juce::dontSendNotification);
    timeScroll.setSingleStepSize ((double) span / 20.0);

    // pitch: top down from the highest note, the thumb as high as the Y zoom's span
    const float semitones = spanSemitones();
    pitchScroll.setRangeLimits (0.0, (double) (kHighestNote - kLowestNote), juce::dontSendNotification);
    pitchScroll.setCurrentRange ((double) (kHighestNote - (centre + semitones * 0.5f)), (double) semitones, juce::dontSendNotification);
    pitchScroll.setSingleStepSize (0.5);
}

void LiveDisplay::scrollBarMoved (juce::ScrollBar* bar, double newRangeStart)
{
    if (! frozen)
        return;
    if (bar == &timeScroll)
        scrollTo (juce::roundToInt (timeScroll.getMaximumRangeLimit() - newRangeStart) - spanFrames(), centre);
    else if (bar == &pitchScroll)
        scrollTo (viewAge, kHighestNote - (float) newRangeStart - spanSemitones() * 0.5f);
}

void LiveDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! frozen)
    {
        Component::mouseWheelMove (e, wheel);   // the parent's, as before
        return;
    }

    // sideways (or with Shift) through time, up and down through the pitch
    float dx = wheel.deltaX, dy = wheel.deltaY;
    if (e.mods.isShiftDown() && std::abs (dx) < std::abs (dy))
        std::swap (dx, dy);
    const float shift = dx * (float) spanFrames() * 0.5f;
    const int step = shift > 0.0f ? juce::jmax (1, juce::roundToInt (shift)) : (shift < 0.0f ? juce::jmin (-1, juce::roundToInt (shift)) : 0);
    scrollTo (viewAge + step, centre + dy * spanSemitones() * 0.5f);
}

void LiveDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto l = layout();
    dragging = frozen && (l.pitch.contains (e.position) || l.level.contains (e.position));
    dragAge = viewAge;
    dragCentre = centre;
}

int LiveDisplay::silentFrameAt (const Layout& l, juce::Point<float> p) const
{
    if (! l.pitch.contains (p) && ! l.level.contains (p))
        return -1;
    const int span = spanFrames();
    const int age = juce::jlimit (0, span, juce::roundToInt ((l.pitch.getRight() - p.x)
                       * (float) span / juce::jmax (1.0f, l.pitch.getWidth())));
    const auto& f = frameAt (age);
    return f.midiOut || f.audioOut || f.silentWhy == vm::Silent::none ? -1 : age;
}

void LiveDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int age = silentFrameAt (layout(), e.position);
    if (age != hoverReasonAge)
    {
        hoverReasonAge = age;
        repaint();
    }
}

void LiveDisplay::mouseExit (const juce::MouseEvent&)
{
    if (hoverReasonAge >= 0)
    {
        hoverReasonAge = -1;
        repaint();
    }
}

void LiveDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || ! frozen)
        return;

    // the picture follows the mouse: to the right shows older frames, down shows higher notes
    const auto l = layout();
    const auto d = e.getOffsetFromDragStart().toFloat();
    scrollTo (dragAge + juce::roundToInt (d.x / juce::jmax (1.0f, l.pitch.getWidth()) * (float) spanFrames()),
              dragCentre + d.y / juce::jmax (1.0f, l.pitch.getHeight()) * spanSemitones());
}

LiveDisplay::Layout LiveDisplay::layout() const
{
    Layout l;
    auto area = getLocalBounds().toFloat();
    l.note = area.removeFromLeft ((float) kNoteWidth).reduced (15.0f, 6.0f);

    // pitch 75 %, loudness 25 % of what is left for the two graphs
    const auto split = layout::graphSplit (getHeight());
    auto r = area.reduced (kPad, 0.0f).withTrimmedLeft (8.0f).withTrimmedTop (kGraphTop).withTrimmedBottom (kGraphBottom);
    l.labels = r.removeFromLeft (kLabelWidth);
    l.timeRow = r.removeFromBottom (kTimeRowHeight);
    l.level = r.removeFromBottom ((float) split.level);
    r.removeFromBottom (kLevelGap);
    l.pitch = r.withHeight (juce::jmax (0.0f, juce::jmin (r.getHeight(), (float) split.pitch)));
    return l;
}

juce::Rectangle<int> LiveDisplay::overlayArea() const
{
    // Top left of the pitch graph, under the zoom strip: over the older part of the
    // history. The right edge is "now", where the player looks; nothing may cover it.
    constexpr float kWidth = 120.0f, kHeight = 140.0f, kGap = 6.0f;
    const auto plot = layout().pitch;
    const float top = plot.getY() + (float) (kStripInset + kStripHeight) + kGap;
    const float height = juce::jmax (0.0f, juce::jmin (kHeight, plot.getBottom() - (float) kStripInset - top));
    const float width = juce::jmax (0.0f, juce::jmin (kWidth, plot.getWidth() * 0.4f));
    return juce::Rectangle<float> (plot.getX() + (float) kStripInset, top, width, height).toNearestInt();
}

juce::Rectangle<int> LiveDisplay::tuningArea() const
{
    // 2.4: from under the note (its baseline is 74 px down, paintNote) to above "what goes out"
    const auto note = layout().note;
    return juce::Rectangle<float> (note.getX(), note.getY() + 74.0f + 10.0f, note.getWidth(), 60.0f).toNearestInt();
}

void LiveDisplay::resized()
{
    const auto plot = layout().pitch.toNearestInt();
    auto strip = juce::Rectangle<int> (plot.getX() + kStripInset, plot.getY() + kStripInset, kStripWidth, kStripHeight);
    timeOutButton.setBounds (strip.removeFromLeft (kSignWidth));
    timeLabel.setBounds (strip.removeFromLeft (kTimeLabelWidth));
    timeInButton.setBounds (strip.removeFromLeft (kSignWidth));
    strip.removeFromLeft (kGroupGap);
    heightOutButton.setBounds (strip.removeFromLeft (kSignWidth));
    heightLabel.setBounds (strip.removeFromLeft (kHeightLabelWidth));
    heightInButton.setBounds (strip.removeFromLeft (kSignWidth));
    strip.removeFromLeft (kGroupGap);
    zoomResetButton.setBounds (strip);

    // 2.3: under the time marks and in the padding right of the pitch graph, outside both graphs
    const auto l = layout();
    timeScroll.setBounds (juce::Rectangle<float> (l.pitch.getX(), l.timeRow.getBottom() + 2.0f, l.pitch.getWidth(), 10.0f).toNearestInt());
    pitchScroll.setBounds (juce::Rectangle<float> (l.pitch.getRight() + 6.0f, l.pitch.getY(), 10.0f, l.pitch.getHeight()).toNearestInt());
    updateScrollBars();
}

juce::String LiveDisplay::getTooltip()
{
    // One explanation for each part, so the tip says what is under the mouse. Over both graphs
    // the spec's text comes first, the part's own after a blank line.
    const auto l = layout();
    const auto p = getMouseXYRelative().toFloat();
    const float split = l.pitch.getBottom() + kLevelGap * 0.5f;

    // 2.3: while frozen, how to move through it comes first
    const auto intro = frozen ? text (kFrozenTip) + "\n\n" + text (kAnalysisTip) : text (kAnalysisTip);

    if (p.x < (float) kNoteWidth)
        return text (kNoteTip);
    if (const int age = silentFrameAt (l, p); age >= 0)
        return text (vm::silentReason (frameAt (age).silentWhy).detail);
    if (p.x >= l.labels.getX() && p.y < split)
        return intro + "\n\n" + text (kPitchTip);
    if (p.x >= l.labels.getX() && p.y < l.level.getBottom())
    {
        const auto w = levelWindow();
        const auto range = "von " + wholeDecibels (w.bottom) + " bis " + wholeDecibels (w.top) + " dB";
        return intro + "\n\n" + text (kLevelTip).replace ("{range}", range);
    }
    return SettableTooltipClient::getTooltip();
}

void LiveDisplay::paint (juce::Graphics& g)
{
    g.fillAll (colour::display);
    const auto l = layout();

    g.setColour (colour::hairline);
    g.fillRect ((float) kNoteWidth, kPad, 1.0f, (float) getHeight() - 2.0f * kPad);

    paintNote (g, l.note);
    paintWatermark (g, l.pitch);
    paintBands (g, l);   // 2.3
    paintTimeGrid (g, l);
    paintPitch (g, l);
    paintLevel (g, l);
    paintSilentReasons (g, l);

    // 2.3: a quiet track under each scroll bar of the frozen graph (the theme draws only the thumb)
    if (frozen)
    {
        g.setColour (colour::control);
        for (auto* bar : { &timeScroll, &pitchScroll })
            g.fillRoundedRectangle (bar->getBounds().toFloat(), 4.0f);
    }
}

void LiveDisplay::paintNote (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto& f = current;   // 2.3: also while the graph stands still
    const bool live = f.active || f.heard;
    int shown = f.active ? f.note : (f.heard ? juce::roundToInt (f.pitch) : -1);
    if (const auto tune = vm::Intonation::unpack (f.tune); f.tuneShown && f.enabled && tune.active)
        shown = tune.note;   // 2.4: the intonation display's target, which its cents refer to

    // the note, large: 2.3: orange while MIDI goes out, emerald while only the audio harmonizer
    // plays, grey while it is only heard
    const float baseline = r.getY() + 74.0f;
    float noteRight = r.getX();   // 2.2: the chord goes right of it
    if (! f.enabled)
    {
        g.setColour (colour::tertiary);
        g.setFont (font (68.0f).withExtraKerningFactor (-0.02f));
        g.drawSingleLineText ("Aus", juce::roundToInt (r.getX()) - 3, juce::roundToInt (baseline));
    }
    else if (shown >= 0)
    {
        const auto name = noteName (shown);
        const auto letter = name.dropLastCharacters (shown >= 12 ? 1 : 2);
        const auto octave = name.substring (letter.length());
        const auto big = font (68.0f).withExtraKerningFactor (-0.02f);
        const auto small = font (24.0f);
        const float wBig = juce::GlyphArrangement::getStringWidth (big, letter);

        g.setColour (playedNoteColour (f));   // 2.3
        g.setFont (big);
        g.drawSingleLineText (letter, juce::roundToInt (r.getX()) - 3, juce::roundToInt (baseline));
        g.setFont (small);
        g.drawSingleLineText (octave, juce::roundToInt (r.getX() + wBig + 1.0f), juce::roundToInt (baseline));
        noteRight = r.getX() + wBig + 1.0f + juce::GlyphArrangement::getStringWidth (small, octave);

        // 2.3: Double-String: the second note sent, beside the first ("+ D4"), so a double stop is seen at once
        if (f.active && f.note2 >= 0 && f.note2 != shown)
        {
            const auto second = font (36.0f);
            const auto text2 = "+ " + noteName (f.note2);
            g.setColour (colour::crimson);
            g.setFont (second);
            g.drawSingleLineText (text2, juce::roundToInt (noteRight + 10.0f), juce::roundToInt (baseline));
            noteRight += 10.0f + juce::GlyphArrangement::getStringWidth (second, text2);
        }
    }

    // 2.2: the chord all sounding notes form, large, with its notes under it
    const bool harmonySounds = f.enabled && (f.triadCount > 0 || f.audioVoiceCount > 0);
    if (harmonySounds)
        paintChord (g, juce::Rectangle<float> (noteRight + 14.0f, r.getY(), r.getRight() - noteRight - 14.0f, baseline - r.getY() + 6.0f), f);

    // tuning: a plain scale from -50 to +50 cent, the ticks in silver
    const float y = baseline + 34.0f;
    const auto scale = juce::Rectangle<float> (r.getX(), y, r.getWidth(), 1.0f);
    g.setColour (colour::separator.brighter (0.35f));
    g.fillRect (scale);
    for (int t = -2; t <= 2; ++t)
    {
        const float x = scale.getX() + scale.getWidth() * (0.5f + (float) t * 0.25f);
        const float h = t == 0 ? 10.0f : 5.0f;
        g.setColour (t == 0 ? colour::silver : colour::silver.withAlpha (0.6f));
        g.fillRect (x - 0.5f, y - h, 1.0f, h);
    }

    if (live && f.enabled)
    {
        const float cents = juce::jlimit (-50.0f, 50.0f, shownCents);
        const float x = scale.getX() + scale.getWidth() * (0.5f + cents / 100.0f);
        g.setColour (playedNoteColour (f));   // 2.3
        g.fillRect (x - 1.0f, y - 12.0f, 2.0f, 16.0f);
    }

    // the measured values under the scale
    const auto row = juce::Rectangle<float> (r.getX(), y + 12.0f, r.getWidth(), 18.0f);
    g.setFont (font (13.0f));
    if (! f.enabled)
    {
        g.setColour (colour::tertiary);
        g.drawText (text ("Es wird nichts gesendet"), row, juce::Justification::centredLeft);
    }
    else if (live)
    {
        const int c = juce::roundToInt (juce::jlimit (-50.0f, 50.0f, shownCents));
        const auto centsText = (c > 0 ? juce::String ("+") : (c < 0 ? minus() : juce::String())) + juce::String (std::abs (c)) + " ct";
        const float hz = a4 * std::pow (2.0f, (measuredPitch (f) - 69.0f) / 12.0f);
        g.setColour (colour::silver);
        g.drawText (centsText, row, juce::Justification::centredLeft);
        g.drawText (juce::String (hz, 1).replaceCharacter ('.', lang::english() ? '.' : ',') + " Hz", row, juce::Justification::centredRight);
    }
    else
    {
        g.setColour (colour::tertiary);
        g.drawText (text ("Kein Ton"), row, juce::Justification::centredLeft);
    }

    // what goes out; the master switch sits below these two lines
    if (! f.enabled)
        return;

    auto out = juce::Rectangle<float> (r.getX(), row.getBottom() + 7.0f, r.getWidth(), 17.0f);
    g.setFont (font (12.5f));
    g.setColour (f.active || f.frozenNote >= 0 ? colour::secondary : colour::tertiary);
    g.drawText (f.frozenNote >= 0 ? text ("Solo eingefroren: ") + noteName (f.frozenNote)
                : ! f.active      ? text ("Keine MIDI-Note")
                : f.note2 >= 0    ? text ("MIDI-Noten ") + juce::String (f.note) + " + " + juce::String (f.note2)   // 2.2: double-string
                                  : text ("MIDI-Note ") + juce::String (f.note) + (f.held ? text (", gehalten") : juce::String()),
                out, juce::Justification::centredLeft);

    if (harmonySounds)
    {
        // 2.2: the notes are in the chord display above; here what the harmony follows
        int length = 0;
        while (length < (int) sizeof (f.chord) && f.chord[length] != 0)
            ++length;
        const auto symbol = juce::String::fromUTF8 (f.chord, length);
        juce::String line = text (f.harmonyFrozen ? "Harmonie eingefroren" : "Harmonie");
        if (symbol.isNotEmpty())
            line << text (" \xc2\xb7 Akkord extern ") << symbol;
        if (f.audioVoiceCount > 0)
            line << text (" \xc2\xb7 Audio");
        g.setColour (colour::secondary);
        g.drawText (line, out.translated (0.0f, 17.0f), juce::Justification::centredLeft, true);
    }
    else if (f.triadCount > 0)
    {
        // with external chords the chord symbol: "Harmonie Am7: A4 C5 E5"
        int length = 0;
        while (length < (int) sizeof (f.chord) && f.chord[length] != 0)
            ++length;
        const auto symbol = juce::String::fromUTF8 (f.chord, length);
        juce::String line;
        if (symbol.isEmpty())
            line = text (f.harmonyFrozen ? "Harmonie eingefroren:" : "Harmonie");
        else
            line = f.harmonyFrozen ? text ("Harmonie eingefroren (") + symbol + "):" : text ("Harmonie ") + symbol + ":";
        for (int i = 0; i < juce::jmin (f.triadCount, vm::scale::kMaxVoices); ++i)
            line << " " << noteName (f.triad[i]);
        g.setColour (colour::secondary);
        g.drawText (line, out.translated (0.0f, 17.0f), juce::Justification::centredLeft, true);
    }
}

void LiveDisplay::paintChord (juce::Graphics& g, juce::Rectangle<float> free, const LiveFrame& f)
{
    // Right-aligned beside the note: the name as large as fits (34 down to 20 px), the notes under it
    // on the note's baseline (14 down to 10 px). Nothing is drawn where it would not fit.
    if (free.getWidth() < 40.0f)
        return;

    const auto notes = soundingNotes (f);
    const auto name = chordName (notes, f.keyTonic);
    const auto list = noteList (notes);

    const auto fitted = [&free] (const juce::String& s, float largest, float smallest, bool bold)
    {
        for (float size = largest; size >= smallest; size -= 1.0f)
            if (juce::GlyphArrangement::getStringWidth (font (size, bold), s) <= free.getWidth())
                return size;
        return 0.0f;
    };

    const float baseline = free.getBottom() - 6.0f;
    if (const float size = fitted (list, 14.0f, 10.0f, false); size > 0.0f)
    {
        g.setColour (colour::silver);
        g.setFont (font (size));
        g.drawText (list, free.withTop (baseline - 16.0f).withHeight (20.0f), juce::Justification::centredRight, false);
    }

    const auto shownName = name.isNotEmpty() ? name : text ("\xe2\x80\x93");
    if (const float size = fitted (shownName, 34.0f, 20.0f, true); size > 0.0f)
    {
        g.setColour (name.isNotEmpty() ? colour::text : colour::tertiary);
        g.setFont (font (size, true));
        g.drawText (shownName, free.withTop (baseline - 22.0f - size * 1.25f).withHeight (size * 1.25f),
                    juce::Justification::centredRight, false);
    }
}

void LiveDisplay::paintWatermark (juce::Graphics& g, juce::Rectangle<float> plot)
{
    // The emblem in the middle of the pitch graph, faint and a touch redder than
    // the logo. Drawn into an image once per size and screen scale, so each frame
    // only copies it.
    const float side = std::round (juce::jmin (plot.getWidth(), plot.getHeight()) * 0.9f);
    const auto centred = plot.withSizeKeepingCentre (side, side);
    const auto area = centred.withPosition (std::round (centred.getX()), std::round (centred.getY()));   // whole pixels, no blur
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());

    if (area != watermarkArea || ! juce::approximatelyEqual (scale, watermarkScale))
    {
        watermarkArea = area;
        watermarkScale = scale;
        watermark = {};

        const auto logo = brand::emblem();
        const int pixels = juce::roundToInt (side * scale);
        if (logo.isValid() && pixels > 0)
        {
            juce::Image image (juce::Image::ARGB, pixels, pixels, true);
            {
                juce::Graphics ig (image);
                const auto all = juce::Rectangle<float> ((float) pixels, (float) pixels);
                brand::drawEmblem (ig, all, 1.0f);
                ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                ig.setColour (colour::crimson.withAlpha (0.3f));
                ig.drawImage (logo, all, juce::RectanglePlacement::centred, true);
            }
            image.multiplyAllAlphas (kWatermarkOpacity);
            watermark = image;
        }
    }

    if (watermark.isValid())
        g.drawImage (watermark, area);
}

void LiveDisplay::paintTimeGrid (juce::Graphics& g, const Layout& l)
{
    // One time grid for both graphs, with the marks below; they follow the zoom and (2.3) the scroll
    // position of the frozen graph, counted from its newest frame ("Stopp").
    const auto& z = layout::kTimeSteps[zoomX];
    const auto& plot = l.pitch;
    const float offset = (float) viewAge / (float) kFramesPerSecond;   // seconds from the newest frame to the right edge
    const int first = (int) std::ceil (offset / z.tickSeconds - 0.001f);
    const int last = (int) std::floor ((offset + z.seconds) / z.tickSeconds + 0.001f);

    g.setFont (font (11.0f));
    for (int k = first; k <= last; ++k)
    {
        const float seconds = (float) k * z.tickSeconds;
        const float x = plot.getRight() - (seconds - offset) / z.seconds * plot.getWidth();

        if (x < plot.getRight() - 1.0f && x > plot.getX() + 1.0f)
        {
            g.setColour (colour::grid);
            g.fillRect (std::round (x), plot.getY(), 1.0f, plot.getHeight());
            g.fillRect (std::round (x), l.level.getY(), 1.0f, l.level.getHeight());
        }

        const auto row = l.timeRow.withTrimmedTop (3.0f);
        const auto name = k == 0 ? text (frozen ? "Stopp" : "jetzt") : minus() + clockTime (seconds);
        g.setColour (colour::silver.withAlpha (k == 0 ? 0.9f : 0.6f));
        if (x > plot.getRight() - 30.0f)
            g.drawText (name, row.withLeft (x - 60.0f).withRight (x), juce::Justification::centredRight);
        else if (x < plot.getX() + 30.0f)
            g.drawText (name, row.withLeft (x).withWidth (60.0f), juce::Justification::centredLeft);
        else
            g.drawText (name, row.withLeft (x - 30.0f).withWidth (60.0f), juce::Justification::centred);
    }
}

void LiveDisplay::paintBands (juce::Graphics& g, const Layout& l)
{
    // 2.3: behind both graphs, frame by frame, what goes out: orange where MIDI is sent, emerald where
    // the audio harmonizer plays (both at once: orange in the upper half, emerald in the lower), crimson
    // where the level is above In and an output is wanted, yet nothing sounds (Engine::fillOutputMeter).
    // Pauses stay neutral. Only the frames in view are read.
    const auto plot = l.pitch;
    const int frameSpan = spanFrames();
    const auto xAt = [plot, frameSpan] (float age) { return plot.getRight() - age / (float) frameSpan * plot.getWidth(); };
    const auto stateAt = [this] (int age)
    {
        const auto& f = frameAt (age);
        const int out = (f.midiOut ? 1 : 0) | (f.audioOut ? 2 : 0);
        return out != 0 ? out : (f.silentWhy != vm::Silent::none ? 8 + (int) f.silentWhy : 0);
    };

    constexpr float kBandAlpha = 0.16f, kRedAlpha = 0.2f;
    for (int age = 0; age <= frameSpan;)
    {
        const int state = stateAt (age);
        int end = age;
        while (end + 1 <= frameSpan && stateAt (end + 1) == state)
            ++end;

        const float x0 = juce::jmax (plot.getX(), xAt ((float) end + 0.5f));
        const float x1 = juce::jmin (plot.getRight(), xAt ((float) age - 0.5f));
        if (state != 0 && x1 > x0)
        {
            for (const auto& lane : { plot, l.level })
            {
                const juce::Rectangle<float> column (x0, lane.getY(), x1 - x0, lane.getHeight());
                if (state == 3)
                {
                    auto upper = column;
                    const auto lower = upper.removeFromBottom (column.getHeight() * 0.5f);
                    g.setColour (colour::orange.withAlpha (kBandAlpha));
                    g.fillRect (upper);
                    g.setColour (colour::emerald.withAlpha (kBandAlpha));
                    g.fillRect (lower);
                }
                else
                {
                    g.setColour (state == 1 ? colour::orange.withAlpha (kBandAlpha)
                                 : state == 2 ? colour::emerald.withAlpha (kBandAlpha)
                                              : colour::crimson.withAlpha (kRedAlpha));
                    g.fillRect (column);
                }
            }
        }
        age = end + 1;
    }

    // where the master switch was off in between or the window was minimised (2.3): the time jumps
    // there, a dashed line marks it
    const float dashes[] = { 3.0f, 3.0f };
    g.setColour (colour::silver.withAlpha (0.45f));
    for (const auto first : breaks)
    {
        const float age = (float) (pushed - 1 - first - viewAge) + 0.5f;   // between it and the frame before
        if (age < 0.0f || age > (float) frameSpan)
            continue;
        const float x = std::round (xAt (age)) + 0.5f;
        for (const auto& lane : { plot, l.level })
            g.drawDashedLine ({ x, lane.getY(), x, lane.getBottom() }, dashes, (int) std::size (dashes), 1.0f);
    }
}

void LiveDisplay::paintSilentReasons (juce::Graphics& g, const Layout& l)
{
    // 3.0: the two lanes share one time axis. Anchor each plate to its
    // interval even if the band is shorter than the text. In a dense run
    // keep the tick and show that frame's reason on either lane on hover.
    const auto plot = l.pitch;
    if (plot.getWidth() < 1.0f || plot.getHeight() < 16.0f)
        return;
    const int frameSpan = spanFrames();
    const auto xAt = [plot, frameSpan] (float age) { return plot.getRight() - age / (float) frameSpan * plot.getWidth(); };
    const auto reasonAt = [this] (int age)
    {
        const auto& f = frameAt (age);
        return f.midiOut || f.audioOut ? vm::Silent::none : f.silentWhy;
    };

    const auto labelFont = font (11.0f, true);
    g.setFont (labelFont);
    float leftEdge[] = { plot.getRight(), plot.getRight() };
    const int lanes = plot.getHeight() >= 90.0f ? 2 : 1;
    const auto ink = colour::crimson.interpolatedWith (colour::text, 0.6f);
    for (int start = 0; start <= frameSpan;)
    {
        const auto why = reasonAt (start);
        int end = start;
        while (end + 1 <= frameSpan && reasonAt (end + 1) == why)
            ++end;
        const float x0 = juce::jmax (plot.getX(), xAt ((float) end + 0.5f));
        const float x1 = juce::jmin (plot.getRight(), xAt ((float) start - 0.5f));
        start = end + 1;
        if (why == vm::Silent::none)
            continue;

        const auto label = text (vm::silentReason (why).label);
        const float w = juce::jmin (plot.getWidth(), juce::GlyphArrangement::getStringWidth (labelFont, label) + 10.0f);
        const float mid = (x0 + x1) * 0.5f;
        const float x = juce::jlimit (plot.getX(), plot.getRight() - w, mid - w * 0.5f);
        g.setColour (ink);
        g.fillRect (mid - 1.0f, plot.getBottom() - 4.0f, 2.0f, 4.0f);
        for (int row = 0; row < lanes; ++row)
        {
            if (x + w > leftEdge[row] + 0.01f)
                continue;
            leftEdge[row] = x - 2.0f;
            const auto plate = juce::Rectangle<float> (x, plot.getBottom() - 18.0f - 15.0f * (float) row, w, 14.0f);
            g.setColour (colour::display.withAlpha (0.96f));
            g.fillRoundedRectangle (plate, 3.0f);
            g.setColour (ink);
            g.drawText (label, plate, juce::Justification::centred, false);
            break;
        }
    }
    if (isMouseOver() && plot.getHeight() >= 72.0f)
    {
        const int focus = silentFrameAt (l, getMouseXYRelative().toFloat());
        if (focus < 0)
            return;
        const auto detail = text (vm::silentReason (reasonAt (focus)).detail);
        const float w = juce::jmin (plot.getWidth(), juce::GlyphArrangement::getStringWidth (labelFont, detail) + 16.0f);
        const float x = juce::jlimit (plot.getX(), plot.getRight() - w, xAt ((float) focus) - w * 0.5f);
        const auto box = juce::Rectangle<float> (x, plot.getBottom() - 65.0f, w, 30.0f);
        g.setColour (colour::display.withAlpha (0.96f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (ink);
        g.drawFittedText (detail, box.reduced (4.0f, 1.0f).toNearestInt(), juce::Justification::centred, 2);
    }
}

void LiveDisplay::paintPitch (juce::Graphics& g, const Layout& l)
{
    const auto plot = l.pitch;
    const float span = spanSemitones();
    const float top = centre + span * 0.5f;
    const int frameSpan = spanFrames();
    const float rowH = plot.getHeight() / span;
    const auto yFor = [plot, top, span] (float pitch) { return plot.getY() + (top - pitch) / span * plot.getHeight(); };
    const auto xFor = [plot, frameSpan] (int age) { return plot.getRight() - (float) age / (float) frameSpan * plot.getWidth(); };

    // Which rows get a name: all naturals as standard, also the sharps close up,
    // and further out only C, E, G and then C, G, so the names never collide.
    const auto named = [rowH] (int pc)
    {
        if (rowH >= 20.0f) return true;
        if (rowH >= 11.0f) return isNatural (pc);
        if (rowH >= 6.5f)  return pc == 0 || pc == 4 || pc == 7;
        return pc == 0 || pc == 7;
    };

    // semitone lines, C a little brighter; the note names in silver
    {
        juce::Graphics::ScopedSaveState state (g);
        // the names may reach a little left of their column (a sharp makes them wider); there is room before the hairline
        const float labelsLeft = l.labels.getX() - 8.0f;
        g.reduceClipRegion (juce::Rectangle<float> (labelsLeft, plot.getY() - 7.0f,
                                                    plot.getRight() - labelsLeft, plot.getHeight() + 14.0f).toNearestInt());
        g.setFont (font (11.0f));
        for (int n = (int) std::floor (top - span) - 1; n <= (int) std::ceil (top) + 1; ++n)
        {
            const float y = yFor ((float) n);
            if (y < plot.getY() - 1.0f || y > plot.getBottom() + 1.0f)
                continue;

            // far out, the sharps' lines would only add noise
            const int pc = ((n % 12) + 12) % 12;
            if (rowH < 6.5f && ! isNatural (pc))
                continue;

            g.setColour (pc == 0 ? colour::separator.brighter (0.15f) : colour::grid);
            g.fillRect (plot.getX(), std::round (y), plot.getWidth(), 1.0f);

            if (named (pc) && y < plot.getBottom() - 3.0f)
            {
                g.setColour (colour::silver.withAlpha (pc == 0 ? 1.0f : (isNatural (pc) ? 0.6f : 0.4f)));
                g.drawText (noteName (n), juce::Rectangle<float> (labelsLeft, y - 7.0f, kLabelWidth, 14.0f),
                            juce::Justification::centredRight, false);
            }
        }
    }

    // the curves may reach a few pixels past "now", so the live dot is whole (2.3: not while frozen,
    // the pitch scroll bar is there)
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (plot.withTrimmedRight (frozen ? 0.0f : -7.0f).toNearestInt());

    // 2.2, a piano roll; 2.3 colours: the harmony voices (orange: MIDI on the harmony channel, emerald:
    // the audio harmonizer), the main note(s) as orange bars with their names while they go out as
    // MIDI, dashed ghost bars where the jump guard or the glissando lock held something back, and over
    // it all, always on top, the detected pitch as a white line.
    paintVoices (g, l, false);
    paintMainNotes (g, l);
    paintVoices (g, l, true);   // the strips on a main note's row go over its bar
    paintGhosts (g, l);

    // 2.3: the frozen graph says so, top right, where "now" would be
    if (frozen)
    {
        const auto label = text ("Angehalten \xc2\xb7 Erkennung aus");
        const auto labelFont = font (11.0f, true);
        const float w = juce::GlyphArrangement::getStringWidth (labelFont, label) + 14.0f;
        const auto box = juce::Rectangle<float> (plot.getRight() - w - 6.0f, plot.getY() + 6.0f, w, 18.0f);
        g.setColour (colour::display.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (colour::silver);
        g.setFont (labelFont);
        g.drawText (label, box, juce::Justification::centred, false);
    }

    juce::Path raw;
    for (int which = 0; which < 2; ++which)
    {
        std::vector<juce::Point<float>> points;
        points.reserve ((size_t) frameSpan + 2);
        const auto flush = [&]
        {
            if (points.size() > 1)
                addSmooth (raw, points);
            points.clear();
        };
        for (int age = frameSpan; age >= 0; --age)
        {
            const auto& f = frameAt (age);
            const float p = which == 0 ? f.pitch : (f.note2 >= 0 ? f.pitch2 : 0.0f);
            if (! f.heard || p <= 0.0f)
            {
                flush();
                continue;
            }
            points.push_back ({ xFor (age), yFor (p) });
        }
        flush();
    }
    // 2.3: white, always, on a dark edge, so it reads over every band and bar
    const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::curved;
    const juce::PathStrokeType::EndCapStyle cap = juce::PathStrokeType::rounded;
    g.setColour (colour::display.withAlpha (0.7f));
    g.strokePath (raw, juce::PathStrokeType (3.6f, joint, cap));
    g.setColour (colour::text);
    g.strokePath (raw, juce::PathStrokeType (1.5f, joint, cap));

    // the live end of the line: a white dot, its halo in the colour of what goes out
    const auto& now = frameAt (0);
    if (now.heard && ! frozen)
    {
        const juce::Point<float> pt (xFor (0), yFor (now.pitch));
        if (now.midiOut || now.audioOut)
        {
            g.setColour ((now.midiOut ? colour::orange : colour::emerald).withAlpha (0.35f));
            g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (pt));
        }
        g.setColour (colour::text);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (pt));
    }

    // nothing left in the view (push() repaints once more when the last trace has gone)
    if (idleFrames > frameSpan && ! frozen)
    {
        // The grid is wiped from under the words and the watermark put back, so
        // no line runs through the text and the emblem stays whole.
        const auto hint = text ("Gespielte T\xc3\xb6ne und gesendete MIDI-Noten der letzten ") + decimal (layout::kTimeSteps[zoomX].seconds)
                        + text (" Sekunden");
        const auto hintFont = font (13.0f);
        const auto box = plot.withSizeKeepingCentre (juce::GlyphArrangement::getStringWidth (hintFont, hint) + 16.0f, 20.0f)
                             .toNearestInt();
        {
            juce::Graphics::ScopedSaveState hintState (g);
            g.reduceClipRegion (box);
            g.fillAll (colour::display);
            if (watermark.isValid())
                g.drawImage (watermark, watermarkArea);
        }
        g.setColour (colour::tertiary);
        g.setFont (hintFont);
        g.drawText (hint, box, juce::Justification::centred, false);
    }
}

void LiveDisplay::paintVoices (juce::Graphics& g, const Layout& l, bool onMainRows)
{
    // 2.2: the harmony voices as bars, one row per note. 2.3 colours: orange where the harmony channel
    // plays it (MIDI, lighter than the main note), emerald where the audio harmonizer does, the upper
    // half orange and the lower half emerald where both do. On the row of a main note they are a strip
    // along the lower edge of its bar, set off by a dark hairline; those are drawn in the second pass
    // (onMainRows), after the main bars.
    const auto plot = l.pitch;
    const float span = spanSemitones();
    const float top = centre + span * 0.5f;
    const int frameSpan = spanFrames();
    const float rowH = plot.getHeight() / span;
    const float barH = juce::jlimit (4.0f, 16.0f, rowH * 0.72f);
    const auto yFor = [plot, top, span] (float pitch) { return plot.getY() + (top - pitch) / span * plot.getHeight(); };
    const auto xFor = [plot, frameSpan] (int age) { return plot.getRight() - (float) age / (float) frameSpan * plot.getWidth(); };

    // per frame: the notes of each kind as a 128-bit set
    struct Sets { uint64_t midi[2] = {}, audio[2] = {}, main[2] = {}; };
    std::vector<Sets> sets ((size_t) frameSpan + 1);
    bool any = false;
    const auto put = [] (uint64_t* set, int n)
    {
        if (n >= 0 && n < 128)
            set[n >> 6] |= uint64_t (1) << (n & 63);
    };
    for (int age = 0; age <= frameSpan; ++age)
    {
        const auto& f = frameAt (age);
        auto& s = sets[(size_t) age];
        for (int i = 0; i < juce::jmin (f.triadCount, vm::scale::kMaxVoices); ++i)
            put (s.midi, f.triad[i]);
        for (int i = 0; i < juce::jmin (f.audioVoiceCount, vm::scale::kMaxVoices); ++i)
            put (s.audio, juce::roundToInt (f.audioVoice[i]));
        if (f.active)
        {
            put (s.main, f.note);
            put (s.main, f.note2);
        }
        any = any || f.triadCount > 0 || f.audioVoiceCount > 0;
    }
    if (! any)
        return;

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (plot.toNearestInt());
    const auto has = [] (const uint64_t* set, int n) { return ((set[n >> 6] >> (n & 63)) & 1) != 0; };
    const auto harmonyOrange = colour::orange.withAlpha (0.55f);   // 2.3: MIDI harmony, lighter than the main note

    for (int n = juce::jmax (0, (int) std::floor (top - span) - 1); n <= juce::jmin (127, (int) std::ceil (top) + 1); ++n)
    {
        const float y = yFor ((float) n);
        if (y < plot.getY() - barH || y > plot.getBottom() + barH)
            continue;

        // 1 = MIDI, 2 = audio, 4 = on a main note's row
        const auto stateAt = [&] (int age)
        {
            const auto& s = sets[(size_t) age];
            int v = (has (s.midi, n) ? 1 : 0) | (has (s.audio, n) ? 2 : 0);
            if (v != 0 && has (s.main, n))
                v |= 4;
            return v;
        };

        for (int age = 0; age <= frameSpan;)
        {
            const int v = stateAt (age);
            if (v == 0)
            {
                ++age;
                continue;
            }
            int end = age;
            while (end + 1 <= frameSpan && stateAt (end + 1) == v)
                ++end;
            if (((v & 4) != 0) != onMainRows)
            {
                age = end + 1;
                continue;
            }

            const float x0 = xFor (end), x1 = xFor (age);
            const auto bar = juce::Rectangle<float> (x0, y - barH * 0.5f, juce::jmax (2.0f, x1 - x0), barH);
            const bool midi = (v & 1) != 0, audio = (v & 2) != 0;
            if ((v & 4) != 0)
            {
                // under the main bar: a strip at its lower edge, orange over emerald where both play
                auto strip = bar.withTop (bar.getBottom() - juce::jmin (4.0f, barH * 0.4f));
                g.setColour (colour::display);
                g.fillRect (strip.withHeight (1.0f).translated (0.0f, -1.0f));
                if (midi && audio)
                {
                    g.setColour (harmonyOrange);
                    g.fillRect (strip.removeFromTop (strip.getHeight() * 0.5f));
                    g.setColour (colour::emerald);
                    g.fillRect (strip);
                }
                else
                {
                    g.setColour (midi ? harmonyOrange : colour::emerald);
                    g.fillRect (strip);
                }
            }
            else if (midi && audio)
            {
                auto upper = bar;
                const auto lower = upper.removeFromBottom (barH * 0.5f);
                g.setColour (harmonyOrange);
                g.fillRect (upper);
                g.setColour (colour::emerald.withAlpha (0.85f));
                g.fillRect (lower);
            }
            else
            {
                g.setColour (midi ? harmonyOrange : colour::emerald.withAlpha (0.85f));
                g.fillRect (bar);
            }
            age = end + 1;
        }
    }
}

void LiveDisplay::paintMainNotes (juce::Graphics& g, const Layout& l)
{
    // 2.2: the note(s) of the main voice as strong bars; where a bar begins inside the view, its name
    // ("A4") at its start. With double-string a second bar for the second note. 2.3: orange while they
    // go out as MIDI ("MIDI-Hauptstimme"), a dim grey bar while they are only tracked.
    const auto plot = l.pitch;
    const float span = spanSemitones();
    const float top = centre + span * 0.5f;
    const int frameSpan = spanFrames();
    const float rowH = plot.getHeight() / span;
    const float barH = juce::jlimit (4.0f, 16.0f, rowH * 0.72f);
    const auto yFor = [plot, top, span] (float pitch) { return plot.getY() + (top - pitch) / span * plot.getHeight(); };
    const auto xFor = [plot, frameSpan] (int age) { return plot.getRight() - (float) age / (float) frameSpan * plot.getWidth(); };

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (plot.toNearestInt());
    const auto labelFont = font (juce::jlimit (9.0f, 11.0f, barH - 2.0f), true);

    for (int which = 0; which < 2; ++which)
    {
        // 2.3: the note and whether it goes out, as note * 2 + out, -1 for none
        const auto noteAt = [this, which] (int age)
        {
            const auto& f = frameAt (age);
            const int n = f.active ? (which == 0 ? f.note : f.note2) : -1;
            return n >= 0 ? n * 2 + (f.mainOut ? 1 : 0) : -1;
        };

        for (int age = 0; age <= frameSpan;)
        {
            const int key = noteAt (age);
            if (key < 0)
            {
                ++age;
                continue;
            }
            int end = age;
            while (end + 1 <= frameSpan && noteAt (end + 1) == key)
                ++end;

            const int note = key >> 1;
            const bool out = (key & 1) != 0;
            const float x0 = xFor (end), x1 = xFor (age);
            const float y = yFor ((float) note);
            const auto bar = juce::Rectangle<float> (x0, y - barH * 0.5f, juce::jmax (2.0f, x1 - x0), barH);
            const auto fill = out ? colour::orange.withAlpha (0.9f) : colour::silver.withAlpha (0.45f);
            g.setColour (fill);
            g.fillRect (bar);

            // the note-on is inside the view (and not only where the bar changes colour): a bright edge and the name
            const int before = noteAt (end + 1);
            if (end < frameSpan && (before < 0 || (before >> 1) != note))
            {
                g.setColour (out ? colour::orange.brighter (0.6f) : colour::silver);   // white is the pitch's alone
                g.fillRect (bar.withWidth (2.0f));

                // 2.3: always above the bar, in its colour: inside it the white pitch line would cross it
                const auto name = noteName (note);
                const float w = juce::GlyphArrangement::getStringWidth (labelFont, name);
                g.setFont (labelFont);
                g.setColour (out ? colour::orange.brighter (0.25f) : colour::silver);
                g.drawText (name, juce::Rectangle<float> (bar.getX(), bar.getY() - 13.0f, w + 4.0f, 12.0f),
                            juce::Justification::centredLeft, false);
            }
            age = end + 1;
        }
    }
}

void LiveDisplay::paintGhosts (juce::Graphics& g, const Layout& l)
{
    // 2.2: where the jump guard kept a leap back ("Sprung") or the glissando lock kept the harmony
    // ("Gliss"): a dashed, empty bar on the note the pitch went to, the word at the start of each run.
    const auto plot = l.pitch;
    const float span = spanSemitones();
    const float top = centre + span * 0.5f;
    const int frameSpan = spanFrames();
    const float rowH = plot.getHeight() / span;
    const float barH = juce::jlimit (4.0f, 16.0f, rowH * 0.72f) + 4.0f;
    const auto yFor = [plot, top, span] (float pitch) { return plot.getY() + (top - pitch) / span * plot.getHeight(); };
    const auto xFor = [plot, frameSpan] (int age) { return plot.getRight() - (float) age / (float) frameSpan * plot.getWidth(); };

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (plot.toNearestInt());
    g.setFont (font (10.5f, true));
    const float dashes[] = { 4.0f, 3.0f };

    for (int kind = 0; kind < 2; ++kind)
    {
        const auto rowAt = [this, kind] (int age)
        {
            const auto& f = frameAt (age);
            const bool held = kind == 0 ? f.jumpBlocked : f.glissHeld;
            return held && f.heard && f.pitch > 0.0f ? juce::roundToInt (f.pitch) : -1;
        };

        for (int age = 0; age <= frameSpan;)
        {
            if (rowAt (age) < 0)
            {
                ++age;
                continue;
            }

            // one run of the flag; within it a segment per note the pitch was on
            int runEnd = age;
            while (runEnd + 1 <= frameSpan && rowAt (runEnd + 1) >= 0)
                ++runEnd;

            juce::Rectangle<float> all;   // the run's segments together
            for (int a = age; a <= runEnd;)
            {
                const int row = rowAt (a);
                int end = a;
                while (end + 1 <= runEnd && rowAt (end + 1) == row)
                    ++end;
                const float x0 = xFor (end), x1 = xFor (a);
                const auto box = juce::Rectangle<float> (x0, yFor ((float) row) - barH * 0.5f, juce::jmax (4.0f, x1 - x0), barH);
                juce::Path outline, dashed;
                outline.addRectangle (box.reduced (0.5f));
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, (int) std::size (dashes));
                g.setColour (colour::silver.withAlpha (0.07f));
                g.fillRect (box);
                g.setColour (colour::silver.withAlpha (0.8f));
                g.fillPath (dashed);
                all = all.isEmpty() ? box : all.getUnion (box);
                a = end + 1;
            }

            // the word under the run at its start (above it at the bottom of the graph), on a dark
            // backing so it stays readable over bars; the note names sit above the bars
            const auto word = kind == 0 ? text ("Sprung") : juce::String ("Gliss");
            const float y = all.getBottom() + 14.0f <= plot.getBottom() ? all.getBottom() + 1.0f : all.getY() - 13.0f;
            const auto label = juce::Rectangle<float> (all.getX(), y, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), word) + 6.0f, 12.0f);
            g.setColour (colour::display.withAlpha (0.8f));
            g.fillRect (label);
            g.setColour (colour::silver);
            g.drawText (word, label.withTrimmedLeft (3.0f), juce::Justification::centredLeft, false);
            age = runEnd + 1;
        }
    }
}

void LiveDisplay::paintLevel (juce::Graphics& g, const Layout& l)
{
    const auto lane = l.level;
    const int frameSpan = spanFrames();
    const float base = lane.getBottom();

    // -72 .. 0 dB in the standard view; zoomed, a narrower window around the two thresholds
    const auto window = levelWindow();
    const float lowDb = window.bottom, highDb = window.top;
    const auto yFor = [lane, lowDb, highDb] (float db)
    {
        return lane.getY() + (highDb - juce::jlimit (lowDb, highDb, db)) / (highDb - lowDb) * lane.getHeight();
    };
    const auto xFor = [lane, frameSpan] (int age) { return lane.getRight() - (float) age / (float) frameSpan * lane.getWidth(); };

    // dB lines with their marks in the label column, as close as there is room for; the floor is a hairline
    g.setFont (font (10.0f));
    const int step = layout::levelMarkStep (highDb - lowDb, juce::roundToInt (lane.getHeight()));
    for (int db = (int) std::floor (highDb / (float) step) * step; (float) db > lowDb + 0.5f * (float) step; db -= step)
    {
        const float y = std::round (yFor ((float) db));
        g.setColour (colour::grid);
        g.fillRect (lane.getX(), y, lane.getWidth(), 1.0f);
        g.setColour (colour::silver.withAlpha (0.5f));
        g.drawText (db < 0 ? minus() + juce::String (-db) : juce::String ("0"),
                    juce::Rectangle<float> (l.labels.getX(), y - 6.0f, kLabelWidth - 8.0f, 12.0f),
                    juce::Justification::centredRight);
    }
    g.setColour (colour::separator);
    g.fillRect (lane.getX(), std::round (base) - 1.0f, lane.getWidth(), 1.0f);

    // The level history in three colours (2.3): orange while MIDI goes out, emerald while only the
    // audio harmonizer plays, silver otherwise. Each run is a line and a faint area down to the floor;
    // where the colour changes, the new run starts at the last point of the old one.
    const juce::Colour runColour[3] = { colour::silver, colour::orange, colour::emerald };
    const auto runOf = [] (const LiveFrame& f) { return f.midiOut ? 1 : (f.audioOut ? 2 : 0); };
    juce::Path line[3], area[3];
    std::vector<std::pair<juce::Point<float>, int>> edges;   // where the output starts (its colour) or ends (0)
    std::vector<juce::Point<float>> points;
    points.reserve ((size_t) frameSpan + 2);
    int run = -1;
    const auto flush = [&]
    {
        if (run >= 0 && points.size() > 1)
        {
            addSmooth (line[run], points);
            area[run].startNewSubPath (points.front().x, base);
            addSmooth (area[run], points, true);
            area[run].lineTo (points.back().x, base);
            area[run].closeSubPath();
        }
        points.clear();
    };

    for (int age = frameSpan; age >= 0; --age)
    {
        const auto& f = frameAt (age);
        const int c = runOf (f);
        const juce::Point<float> pt (xFor (age), yFor (f.levelDb));

        if (c != run && run >= 0)
        {
            const auto last = points.back();
            if (c == 0 || run == 0)   // the output starts or ends (not where it changes colour)
                edges.push_back ({ c != 0 ? pt : last, c });
            flush();
            points.push_back (last);
        }
        run = c;
        points.push_back (pt);
    }
    flush();

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (lane.expanded (0.0f, 2.0f).withTrimmedRight (frozen ? 0.0f : -7.0f).toNearestInt());

    // How far the level moved between two frames (a bow change dips for 20 to 80 ms, less
    // than a frame): a 1-px line from the lowest to the highest level, under the curve.
    for (int age = frameSpan; age >= 0; --age)
    {
        const auto& f = frameAt (age);
        const float low = juce::jmin (f.levelMinDb, f.levelMaxDb), high = juce::jmax (f.levelMinDb, f.levelMaxDb);
        if (high - low < 2.0f || high <= lowDb)
            continue;
        const float y0 = yFor (high), y1 = yFor (low);
        const int c = runOf (f);
        g.setColour (runColour[c].withAlpha (c != 0 ? 0.25f : 0.18f));
        g.fillRect (juce::Rectangle<float> (std::round (xFor (age)) - 0.5f, y0, 1.0f, juce::jmax (1.0f, y1 - y0)));
    }

    g.setColour (colour::silver.withAlpha (0.05f));
    g.fillPath (area[0]);
    for (int c = 1; c < 3; ++c)
    {
        g.setColour (runColour[c].withAlpha (0.12f));
        g.fillPath (area[c]);
    }

    // the thresholds: the In line solid, the Out line dashed, as the meter's tall and short marks
    const float inDb = gateIn, outDb = juce::jmin (gateIn, gateOut);
    const float yIn = std::round (yFor (inDb)), yOut = std::round (yFor (outDb));
    g.setColour (colour::silver.withAlpha (0.75f));
    g.fillRect (lane.getX(), yIn, lane.getWidth(), 1.0f);
    const float dashes[] = { 4.0f, 3.0f };
    g.setColour (colour::silver.withAlpha (0.55f));
    g.drawDashedLine ({ lane.getX(), yOut + 0.5f, lane.getRight(), yOut + 0.5f }, dashes, (int) std::size (dashes), 1.0f);

    const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::curved;
    const juce::PathStrokeType::EndCapStyle cap = juce::PathStrokeType::rounded;
    g.setColour (colour::silver.withAlpha (0.55f));
    g.strokePath (line[0], juce::PathStrokeType (1.2f, joint, cap));
    for (int c = 1; c < 3; ++c)
    {
        g.setColour (runColour[c]);
        g.strokePath (line[c], juce::PathStrokeType (1.5f, joint, cap));
    }

    // where the output started (in its colour) and ended (silver), right on the curve
    for (const auto& [pt, c] : edges)
    {
        g.setColour (runColour[c]);
        g.fillEllipse (juce::Rectangle<float> (4.5f, 4.5f).withCentre (pt));
    }

    // the live end (2.3: not while the graph stands still)
    const auto& now = frameAt (0);
    if (now.levelDb > lowDb + 0.5f && ! frozen)
    {
        const juce::Point<float> pt (xFor (0), yFor (now.levelDb));
        const int c = runOf (now);
        if (c != 0)
        {
            g.setColour (runColour[c].withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (pt));
        }
        g.setColour (runColour[c]);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (pt));
    }

    // Names and values of the two lines, at the left where the oldest data is.
    // The In label sits above its line, the Out label below its own and to the
    // right of the first, so the two never cover each other.
    const auto labelFont = font (10.5f);
    const auto label = [&g, &labelFont, lane] (const juce::String& name, float db, float x, float lineY, bool above)
    {
        const auto value = decibels (db);
        const float wName = juce::GlyphArrangement::getStringWidth (labelFont, name);
        const float wValue = juce::GlyphArrangement::getStringWidth (labelFont, value);
        constexpr float h = 12.0f;

        float y = above ? lineY - h - 1.0f : lineY + 2.0f;
        if (y < lane.getY())
            y = lineY + 2.0f;
        if (y + h > lane.getBottom())
            y = lineY - h - 1.0f;

        const auto box = juce::Rectangle<float> (x, y, wName + 4.0f + wValue + 1.0f, h);
        g.setColour (colour::display.withAlpha (0.85f));
        g.fillRect (box.expanded (3.0f, 0.0f));
        g.setFont (labelFont);
        g.setColour (colour::secondary);
        g.drawText (name, box.withWidth (wName + 1.0f), juce::Justification::centredLeft, false);
        g.setColour (colour::silver);
        g.drawText (value, box.withTrimmedLeft (wName + 4.0f), juce::Justification::centredLeft, false);
        return box.getRight();
    };

    const float afterIn = label ("In", inDb, lane.getX() + 6.0f, yIn, true);
    label ("Out", outDb, afterIn + 12.0f, yOut, false);
}

//==============================================================================
void LevelMeter::update (float levelDb, float gateDb, float gateOffDb, bool clipped)
{
    const float next = juce::jmax (levelDb, shown - 1.5f); // quick up, slower down
    if (std::abs (next - shown) < 0.05f && juce::exactlyEqual (gateDb, gate) && juce::exactlyEqual (gateOffDb, gateOff)
        && clipped == clip)
        return;
    shown = next;
    gate = gateDb;
    gateOff = gateOffDb;
    clip = clipped;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    constexpr float low = kLowDb, high = kHighDb;
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 4.0f);
    auto toX = [&] (float db) { return r.getX() + juce::jlimit (0.0f, 1.0f, (db - low) / (high - low)) * r.getWidth(); };

    g.setColour (colour::control.brighter (0.12f));
    g.fillRoundedRectangle (r, 2.0f);

    const float x = toX (shown);
    if (x > r.getX() + 0.5f)
    {
        // silver below the In threshold, crimson where a note can start, amber when clipping
        g.setColour (clip ? colour::problem : (shown >= gate ? colour::crimson : colour::silver));
        g.fillRoundedRectangle (r.withRight (x), 2.0f);
    }

    // the two thresholds: a note may start above the tall mark and ends below the short one
    const float gx = std::round (toX (gate)), ox = std::round (toX (juce::jmin (gate, gateOff)));
    if (ox < gx)
    {
        g.setColour (colour::silver);
        g.fillRect (ox - 0.5f, (float) getHeight() * 0.5f - 4.0f, 1.0f, 8.0f);
    }
    g.setColour (colour::text);
    g.fillRect (gx - 0.5f, (float) getHeight() * 0.5f - 6.0f, 1.0f, 12.0f);
}

//==============================================================================
IconButton::IconButton (const juce::String& name) : juce::Button (name)
{
    // The space bar belongs to the master switch.
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void IconButton::setIcon (Icon i)
{
    if (i == shown)
        return;
    shown = i;
    repaint();
}

void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    // the plate of a TextButton
    getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), highlighted, down);

    // Four corner arrows: pointing out of the square to go fullscreen, into it to come back.
    const auto r = getLocalBounds().toFloat();
    const float half = std::floor (juce::jmin (r.getWidth(), r.getHeight()) * 0.5f - 6.0f);
    if (half < 3.0f)
        return;

    const auto c = r.getCentre();

    // 2.2, the performance view: a gauge (an arc with its needle) over a short base line
    if (shown == Icon::performance)
    {
        juce::Path gauge;
        const auto centre = c.translated (0.0f, half * 0.45f);
        gauge.addCentredArc (centre.x, centre.y, half, half, 0.0f, -juce::MathConstants<float>::halfPi * 1.15f,
                             juce::MathConstants<float>::halfPi * 1.15f, true);
        gauge.startNewSubPath (centre);
        gauge.lineTo (centre.x + half * 0.55f, centre.y - half * 0.62f);
        gauge.startNewSubPath (c.x - half, centre.y + half * 0.45f);
        gauge.lineTo (c.x + half, centre.y + half * 0.45f);
        g.setColour (colour::silver.withMultipliedAlpha (isEnabled() ? (highlighted ? 1.0f : 0.85f) : 0.4f));
        g.strokePath (gauge, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (3.5f, 3.5f).withCentre (centre));
        return;
    }

    const float head = juce::jmax (2.5f, half * 0.55f);
    const bool out = shown == Icon::enterFullscreen;

    juce::Path p;
    for (const float dx : { -1.0f, 1.0f })
        for (const float dy : { -1.0f, 1.0f })
        {
            const juce::Point<float> corner (c.x + dx * half, c.y + dy * half);
            const juce::Point<float> inner (c.x + dx * half * 0.3f, c.y + dy * half * 0.3f);
            // the shaft along the diagonal, the head (an L) at the end it points to
            const auto tip = out ? corner : inner;
            const float back = out ? -1.0f : 1.0f;   // from the tip towards the shaft
            p.startNewSubPath (out ? inner : corner);
            p.lineTo (tip);
            p.startNewSubPath (tip.x + back * dx * head, tip.y);
            p.lineTo (tip);
            p.lineTo (tip.x, tip.y + back * dy * head);
        }

    g.setColour (colour::silver.withMultipliedAlpha (isEnabled() ? (highlighted ? 1.0f : 0.85f) : 0.4f));
    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
