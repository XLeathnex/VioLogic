#include "Language.h"
#include "CurveEditor.h"

#include "Brand.h"
#include "Profiles.h"
#include "Widgets.h"

#include <cmath>

using namespace brand;

namespace
{
    juce::String U (const char* utf8) { return lang::tr (juce::String::fromUTF8 (utf8)); }

    constexpr float kLow = vm::curve::kLowNote, kHigh = vm::curve::kHighNote;

    // The graph: value labels on the left, note names below, string names above.
    constexpr float kLabelW = 44.0f;
    constexpr float kAxisH = 22.0f;
    constexpr float kTopStrip = 18.0f;
    constexpr float kRightPad = 14.0f;
    constexpr int kButtonW = 72, kButtonH = 22;

    constexpr float kHitRadius = 9.0f;
    constexpr float kNodeRadius = 4.0f, kNodeRadiusHot = 5.5f;

    // Two points never come closer than this (in semitones): a little more than
    // curve::kMinSpacing, so sanitising never merges the point being dragged.
    constexpr float kGap = vm::curve::kMinSpacing + 0.05f;

    // The top of the range (E6). The open strings come from the instrument (setInstrument, 2.2).
    constexpr int kTopNote = 88;
    constexpr int kViewBelow = 2;   // semitones shown below the lowest string

    // Match the calibration and string-level controls on seven-string instruments.
    juce::String curveNote (int note)
    {
        if (note == 34) return lang::english() ? juce::String::fromUTF8 ("B♭1") : "B1";
        return noteName (note);
    }

    juce::Rectangle<float> circle (juce::Point<float> centre, float radius)
    {
        return juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre);
    }

    /** A note on the semitone grid between lo and hi; where no semitone fits,
        the nearest end. */
    float snapped (float note, float lo, float hi)
    {
        float n = std::round (note);
        if (n < lo)
            n = std::ceil (lo) <= hi ? std::ceil (lo) : lo;
        if (n > hi)
            n = std::floor (hi) >= lo ? std::floor (hi) : hi;
        return n;
    }
}

//==============================================================================
CurveEditor::CurveEditor (const juce::String& title, float yLow, float yHigh, bool logarithmic,
                          std::function<juce::String (float)> formatValue)
    : titleText (title),
      low (juce::jmin (yLow, yHigh)),
      high (juce::jmax (yLow, yHigh)),
      logScale (logarithmic && juce::jmin (yLow, yHigh) > 0.0f),
      format (std::move (formatValue))
{
    jassert (high > low);
    if (! (high > low))
        high = low + 1.0f;   // every mapping divides by the range

    if (! format)
        format = [] (float v) { return juce::String (v, 2); };

    // Until a standard is given, a broken curve becomes a flat line in the middle.
    fallback = vm::curve::flat (logScale ? std::sqrt (low * high) : 0.5f * (low + high));
    curve = fallback;

    setTitle (title);
    setWantsKeyboardFocus (false);
    setTooltip (mouseHelp());
    setInstrument (55);   // the four strings of a standard violin until the app says otherwise (2.2)

    standardButton.setWantsKeyboardFocus (false);
    standardButton.setButtonText (U ("Standard"));
    standardButton.onClick = [this] { restoreDefault(); };
    addChildComponent (standardButton);
}

juce::String CurveEditor::mouseHelp()
{
    return U ("Klick: Punkt setzen. Ziehen: verschieben (rastet auf Halbt\xc3\xb6nen ein). Doppelklick auf einen "
              "Punkt: l\xc3\xb6schen. Rechtsklick oder ctrl-Klick: Men\xc3\xbc mit L\xc3\xb6schen und Standard. "
              "Mindestens zwei, h\xc3\xb6" "chstens zw\xc3\xb6lf Punkte. Rote Linie: der gerade gespielte Ton.");
}

juce::String CurveEditor::getTooltip()
{
    return editing ? juce::String() : SettableTooltipClient::getTooltip();
}

vm::Curve CurveEditor::sanitise (const vm::Curve& c) const
{
    auto out = vm::curve::sanitised (c, low, high, fallback);

    // A single point (from an old or hand-edited preset) means that value
    // everywhere. A second one with the same value at the far end changes
    // nothing that is heard and gives the editor its two points.
    if (out.count == 1)
    {
        if (out.x[0] < 0.5f * (kLow + kHigh))
        {
            out.x[1] = kHigh;
            out.y[1] = out.y[0];
        }
        else
        {
            out.x[1] = out.x[0];
            out.y[1] = out.y[0];
            out.x[0] = kLow;
        }
        out.count = 2;
    }
    return out;
}

void CurveEditor::setCurve (const vm::Curve& c)
{
    curve = sanitise (c);
    curveGiven = true;
    if (hoverNode >= curve.count) hoverNode = -1;
    if (dragNode >= curve.count)  dragNode = -1;
    repaint();
}

void CurveEditor::setDefaultCurve (const vm::Curve& c, const juce::String& buttonTooltip)
{
    standard = sanitise (c);
    fallback = standard;
    hasStandard = true;
    if (! curveGiven)
        curve = standard;   // an editor that was never given a curve shows the standard
    standardButton.setTooltip (buttonTooltip);
    standardButton.setVisible (true);
    resized();
    repaint();
}

void CurveEditor::setPlayhead (float midiNote)
{
    const float next = std::isfinite (midiNote) && midiNote >= 0.0f ? midiNote : -1.0f;
    if (next < 0.0f && playhead < 0.0f)
        return;
    if (next >= 0.0f && playhead >= 0.0f && std::abs (next - playhead) < 0.02f)
        return;

    playhead = next;
    repaint();
}

//==============================================================================
juce::Rectangle<float> CurveEditor::graphArea() const
{
    return getLocalBounds().toFloat().withTrimmedTop ((float) kHeaderHeight);
}

juce::Rectangle<float> CurveEditor::plotArea() const
{
    return graphArea().withTrimmedLeft (kLabelW).withTrimmedRight (kRightPad)
                      .withTrimmedTop (kTopStrip).withTrimmedBottom (kAxisH);
}

float CurveEditor::xForNote (float note) const
{
    const auto plot = plotArea();
    return plot.getX() + (note - viewLow) / (viewHigh - viewLow) * plot.getWidth();
}

float CurveEditor::noteAtX (float x) const
{
    const auto plot = plotArea();
    return viewLow + (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()) * (viewHigh - viewLow);
}

//==============================================================================
// 2.2: the instrument's strings

void CurveEditor::setInstrument (int lowestNote)
{
    const int count = vm::stringsForLowestNote (lowestNote);
    const int lowest = vm::lowestNoteForStrings (count);
    if (count == strings && std::abs (viewLow - juce::jmax (kLow, (float) (lowest - kViewBelow))) < 1.0e-3f)
        return;

    strings = count;
    for (int i = 0; i < strings; ++i)
        openNotes[i] = lowest + 7 * i;   // in fifths, E5 on top
    viewLow = juce::jmax (kLow, (float) (lowest - kViewBelow));
    viewHigh = kHigh;
    hoverNode = dragNode = -1;
    repaint();
}

void CurveEditor::setValueTicks (std::vector<float> values)
{
    valueTicks = std::move (values);
    repaint();
}

bool CurveEditor::hasPointOn (int note) const noexcept
{
    for (int i = 0; i < curve.count; ++i)
        if (std::abs (curve.x[i] - (float) note) < 0.5f)
            return true;
    return false;
}

juce::Point<float> CurveEditor::anchorPosition (int note) const
{
    return { xForNote ((float) note), yForValue (vm::curve::value (curve, (float) note, logScale)) };
}

int CurveEditor::anchorAt (juce::Point<float> pos) const
{
    for (int i = 0; i < strings; ++i)
        if (! hasPointOn (openNotes[i]) && pos.getDistanceFrom (anchorPosition (openNotes[i])) <= kHitRadius)
            return openNotes[i];
    return -1;
}

float CurveEditor::yForValue (float value) const
{
    const auto plot = plotArea();
    const float v = juce::jlimit (low, high, value);
    const float norm = logScale ? std::log (v / low) / std::log (high / low)
                                : (v - low) / (high - low);
    return plot.getBottom() - norm * plot.getHeight();
}

float CurveEditor::valueAtY (float y) const
{
    const auto plot = plotArea();
    const float norm = juce::jlimit (0.0f, 1.0f, (plot.getBottom() - y) / juce::jmax (1.0f, plot.getHeight()));
    const float v = logScale ? low * std::pow (high / low, norm) : low + norm * (high - low);

    // Rounded to what the settings file and the presets store exactly (whole Hz,
    // thousandths of a share), so a saved curve reads back as the same curve.
    const float rounded = logScale ? std::round (v) : std::round (v * 1000.0f) / 1000.0f;
    return juce::jlimit (low, high, rounded);
}

juce::Point<float> CurveEditor::nodePosition (int index) const
{
    return { xForNote (curve.x[index]), yForValue (curve.y[index]) };
}

int CurveEditor::nodeAt (juce::Point<float> pos) const
{
    int best = -1;
    float bestDistance = kHitRadius;
    for (int i = 0; i < curve.count; ++i)
    {
        if (! shown (curve.x[i]))
            continue;   // 2.2: below the instrument's range
        const float d = pos.getDistanceFrom (nodePosition (i));
        if (d <= bestDistance)
        {
            best = i;
            bestDistance = d;
        }
    }
    return best;
}

juce::String CurveEditor::readout (float note, float value) const
{
    return curveNote (juce::roundToInt (note)) + U (" \xc2\xb7 ") + format (value);
}

//==============================================================================
int CurveEditor::addPoint (juce::Point<float> pos)
{
    const float note = std::round (juce::jlimit (viewLow, viewHigh, noteAtX (pos.x)));
    const float value = valueAtY (pos.y);

    // A note that has a point already: that point takes the new value, so a
    // click never puts two points on one note.
    for (int i = 0; i < curve.count; ++i)
        if (std::abs (curve.x[i] - note) < 0.5f)
        {
            curve.y[i] = value;
            return i;
        }

    if (curve.count >= vm::Curve::kMaxPoints)
        return -1;

    int at = 0;
    while (at < curve.count && curve.x[at] < note)
        ++at;
    for (int i = curve.count; i > at; --i)
    {
        curve.x[i] = curve.x[i - 1];
        curve.y[i] = curve.y[i - 1];
    }
    curve.x[at] = note;
    curve.y[at] = value;
    ++curve.count;
    return at;
}

void CurveEditor::movePoint (int index, juce::Point<float> pos)
{
    if (index < 0 || index >= curve.count)
        return;

    // A point stays between its neighbours, so the order (and which point is
    // being dragged) never changes under the mouse.
    // (2.2: and inside the range shown; a point made from an anchor keeps its string)
    const float lo = juce::jmax (index > 0 ? curve.x[index - 1] + kGap : kLow, viewLow);
    const float hi = index < curve.count - 1 ? curve.x[index + 1] - kGap : kHigh;

    const float note = lockedNote >= 0.0f ? curve.x[index]
                     : lo <= hi ? snapped (noteAtX (pos.x), lo, hi) : curve.x[index];
    const float value = valueAtY (pos.y);

    if (std::abs (note - curve.x[index]) < 1.0e-4f && std::abs (value - curve.y[index]) < 1.0e-6f * (1.0f + std::abs (value)))
        return;

    curve.x[index] = note;
    curve.y[index] = value;
    changed();
}

void CurveEditor::removePoint (int index)
{
    if (index < 0 || index >= curve.count || curve.count <= 2)
        return;

    for (int i = index; i < curve.count - 1; ++i)
    {
        curve.x[i] = curve.x[i + 1];
        curve.y[i] = curve.y[i + 1];
    }
    --curve.count;
    hoverNode = dragNode = -1;
    changed();
}

void CurveEditor::restoreDefault()
{
    if (! hasStandard)
        return;

    curve = standard;
    hoverNode = dragNode = -1;
    changed();
}

void CurveEditor::changed()
{
    curve = sanitise (curve);
    if (hoverNode >= curve.count) hoverNode = -1;
    if (dragNode >= curve.count)  dragNode = -1;
    repaint();

    if (onChange)
        onChange (curve);
}

void CurveEditor::showMenu (int node)
{
    if (node < 0 && ! hasStandard)
        return;

    juce::PopupMenu menu;
    if (node >= 0)
        menu.addItem (1, curve.count > 2 ? U ("Punkt l\xc3\xb6schen")
                                         : U ("Punkt l\xc3\xb6schen (zwei Punkte bleiben mindestens)"),
                      curve.count > 2);
    if (hasStandard)
        menu.addItem (2, U ("Standardkurve wiederherstellen"));

    juce::Component::SafePointer<CurveEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                        [safeThis, node] (int result)
                        {
                            if (safeThis == nullptr)
                                return;
                            if (result == 1)
                                safeThis->removePoint (node);
                            else if (result == 2)
                                safeThis->restoreDefault();
                        });
}

//==============================================================================
void CurveEditor::updateHover (juce::Point<float> pos)
{
    hoverPos = pos;
    hoverInside = isEnabled() && plotArea().expanded (kHitRadius).contains (pos);
    hoverNode = hoverInside ? nodeAt (pos) : -1;
    const bool onAnchor = hoverInside && hoverNode < 0 && anchorAt (pos) >= 0;   // 2.2
    setMouseCursor (hoverNode >= 0 || onAnchor ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void CurveEditor::mouseMove (const juce::MouseEvent& e)    { updateHover (e.position); }
void CurveEditor::mouseEnter (const juce::MouseEvent& e)   { updateHover (e.position); }

void CurveEditor::mouseExit (const juce::MouseEvent&)
{
    hoverInside = false;
    hoverNode = -1;
    editing = false;
    repaint();
}

// JUCE sends mouse events to a disabled component too (Slider and Button check
// for themselves), so every handler that edits checks isEnabled().
void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    editing = true;
    const auto pos = e.position;
    const int hit = nodeAt (pos);

    if (e.mods.isPopupMenu())
    {
        dragNode = -1;
        showMenu (hit);
        return;
    }

    // Clicks come in pairs: the odd ones are single clicks, the even ones end a
    // double-click. Only a double-click whose first click was already on a point
    // deletes; a double-click on free space just sets a point, like a single
    // click. (Counting in pairs keeps a quick third click from acting on what
    // the first one hit.)
    const bool firstOfPair = e.getNumberOfClicks() % 2 == 1;
    if (firstOfPair)
        pressedOnNode = hit >= 0;

    lockedNote = -1.0f;
    if (hit >= 0)
    {
        dragNode = hit;
        dragOffset = nodePosition (hit) - pos;   // the point does not jump to the pointer
        repaint();
        return;
    }

    // 2.2: an open string's anchor becomes its point, at the value the curve has there
    if (const int string = anchorAt (pos); string >= 0 && firstOfPair)
    {
        const auto at = anchorPosition (string);
        dragNode = addPoint (at);
        if (dragNode >= 0)
        {
            curve.x[dragNode] = (float) string;
            curve.y[dragNode] = valueAtY (at.y);
            lockedNote = (float) string;
            dragOffset = at - pos;
            changed();
            return;
        }
    }

    if (! firstOfPair || ! plotArea().expanded (kHitRadius).contains (pos))
        return;

    dragOffset = {};
    dragNode = addPoint (pos);
    if (dragNode >= 0)
        changed();
    else
        repaint();   // full: the readout says so
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    hoverPos = e.position;
    if (dragNode >= 0 && isEnabled())
        movePoint (dragNode, e.position + dragOffset);
}

void CurveEditor::mouseUp (const juce::MouseEvent& e)
{
    dragNode = -1;
    lockedNote = -1.0f;
    updateHover (e.position);
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu() || ! pressedOnNode || e.getNumberOfClicks() % 2 != 0)
        return;

    const int hit = nodeAt (e.position);
    if (hit >= 0)
        removePoint (hit);
    updateHover (e.position);
}

void CurveEditor::enablementChanged()
{
    hoverNode = dragNode = -1;
    hoverInside = false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void CurveEditor::resized()
{
    standardButton.setBounds (getWidth() - kButtonW, 0, kButtonW, kButtonH);
}

//==============================================================================
void CurveEditor::paint (juce::Graphics& g)
{
    const bool enabled = isEnabled();
    if (! enabled)
        g.beginTransparencyLayer (0.5f);

    const auto graph = graphArea();
    const auto plot = plotArea();

    // Header: the title on the left; while a tone is played, the value the
    // curve gives it on the right, next to the "Standard" button.
    const auto header = getLocalBounds().toFloat().withHeight ((float) kButtonH);
    float titleRight = header.getRight() - (hasStandard ? (float) kButtonW + 10.0f : 0.0f);
    if (playhead >= 0.0f)
    {
        const auto text = readout (playhead, vm::curve::value (curve, playhead, logScale));
        const auto f = font (12.5f);
        const float w = juce::GlyphArrangement::getStringWidth (f, text) + 2.0f;
        const auto area = juce::Rectangle<float> (titleRight - w, header.getY(), w, header.getHeight());

        g.setFont (f);
        g.setColour (colour::silver);
        g.drawText (text, area, juce::Justification::centredRight, false);
        g.setColour (colour::crimson);
        g.fillEllipse (circle ({ area.getX() - 6.0f, header.getCentreY() }, 3.0f));
        titleRight = area.getX() - 16.0f;
    }

    g.setFont (font (12.5f));
    g.setColour (colour::secondary);
    g.drawText (titleText, header.withRight (juce::jmax (header.getX(), titleRight)), juce::Justification::centredLeft, true);

    g.setColour (colour::display);
    g.fillRoundedRectangle (graph, kControlRadius);

    paintGrid (g, graph, plot);
    paintCurve (g, plot);

    // the pitch being played: a line through the graph and a dot where the curve is read
    if (playhead >= 0.0f)
    {
        const float x = std::round (xForNote (juce::jlimit (viewLow, viewHigh, playhead))) + 0.5f;
        const float y = yForValue (vm::curve::value (curve, playhead, logScale));
        g.setColour (colour::crimson);
        g.fillRect (x - 0.5f, plot.getY() - 4.0f, 1.0f, plot.getHeight() + 4.0f);
        g.setColour (colour::display);
        g.fillEllipse (circle ({ x, y }, 5.5f));
        g.setColour (colour::crimson);
        g.fillEllipse (circle ({ x, y }, 4.0f));
    }

    // 2.2: the anchors of the open strings without a point: hollow rings on the curve
    for (int i = 0; i < strings; ++i)
    {
        if (hasPointOn (openNotes[i]))
            continue;
        const auto p = anchorPosition (openNotes[i]);
        const bool hot = enabled && dragNode < 0 && hoverInside && hoverNode < 0 && anchorAt (hoverPos) == openNotes[i];
        g.setColour (colour::display);
        g.fillEllipse (circle (p, kNodeRadius + 1.5f));
        g.setColour (hot ? colour::crimson : colour::silver.withAlpha (0.8f));
        g.drawEllipse (circle (p, hot ? kNodeRadiusHot : kNodeRadius), 1.4f);
    }

    // the points: silver, crimson while under the mouse or dragged
    for (int i = 0; i < curve.count; ++i)
    {
        if (! shown (curve.x[i]))
            continue;   // 2.2: below the instrument's range
        const auto p = nodePosition (i);
        const bool hot = enabled && (i == dragNode || (dragNode < 0 && i == hoverNode));
        const float r = hot ? kNodeRadiusHot : kNodeRadius;
        g.setColour (colour::display);
        g.fillEllipse (circle (p, r + 1.5f));
        g.setColour (hot ? colour::crimson : colour::silver);
        g.fillEllipse (circle (p, r));
    }

    // The readout: the point being dragged or under the mouse, else where a
    // click would put a new one (drawn as a hollow ring).
    if (enabled)
    {
        if (dragNode >= 0 && dragNode < curve.count)
        {
            paintTag (g, graph, nodePosition (dragNode), readout (curve.x[dragNode], curve.y[dragNode]));
        }
        else if (hoverInside && hoverNode >= 0 && hoverNode < curve.count)
        {
            paintTag (g, graph, nodePosition (hoverNode), readout (curve.x[hoverNode], curve.y[hoverNode]));
        }
        else if (hoverInside && anchorAt (hoverPos) >= 0)
        {
            // 2.2: the anchor of an open string
            const int string = anchorAt (hoverPos);
            paintTag (g, graph, anchorPosition (string), readout ((float) string, vm::curve::value (curve, (float) string, logScale)));
        }
        else if (hoverInside)
        {
            const float note = std::round (juce::jlimit (viewLow, viewHigh, noteAtX (hoverPos.x)));
            const float value = valueAtY (hoverPos.y);
            const juce::Point<float> at (xForNote (note), yForValue (value));

            bool noteTaken = false;
            for (int i = 0; i < curve.count; ++i)
                noteTaken = noteTaken || std::abs (curve.x[i] - note) < 0.5f;

            if (curve.count >= vm::Curve::kMaxPoints && ! noteTaken)
            {
                paintTag (g, graph, at, U ("H\xc3\xb6" "chstens zw\xc3\xb6lf Punkte"));
            }
            else
            {
                g.setColour (colour::silver.withAlpha (0.55f));
                g.drawEllipse (circle (at, kNodeRadius), 1.2f);
                paintTag (g, graph, at, readout (note, value));
            }
        }
    }

    if (! enabled)
        g.endTransparencyLayer();
}

void CurveEditor::paintGrid (juce::Graphics& g, juce::Rectangle<float> graph, juce::Rectangle<float> plot) const
{
    const float bandTop = plot.getY() - kTopStrip + 3.0f;

    // The strings of the instrument (2.2: 4 to 7) as zones, every second one a shade lighter, named above the plot.
    for (int k = 0; k < strings; ++k)
    {
        const float x0 = xForNote ((float) openNotes[k]);
        const float x1 = xForNote ((float) (k < strings - 1 ? openNotes[k + 1] : kTopNote));

        if (k % 2 == (strings - 1) % 2)   // the E string's zone stays the dark one, as before
        {
            g.setColour (juce::Colours::white.withAlpha (0.022f));
            g.fillRect (juce::Rectangle<float> (x0, bandTop, x1 - x0, plot.getBottom() - bandTop));
        }

        const auto nameFont = font (10.5f);
        const auto letter = curveNote (openNotes[k]).trimCharactersAtEnd ("0123456789-");
        const auto full = letter + (lang::english() ? " string" : "-Saite");
        const auto name = juce::GlyphArrangement::getStringWidth (nameFont, full) + 6.0f < x1 - x0 ? full : letter;
        g.setFont (nameFont);
        g.setColour (colour::tertiary);
        g.drawText (name, juce::Rectangle<float> (x0, bandTop, x1 - x0, kTopStrip - 5.0f),
                    juce::Justification::centred, false);
    }

    // value grid: octaves for frequencies, quarters otherwise (2.2: or the given ticks)
    juce::Array<float> ticks;
    if (! valueTicks.empty())
    {
        for (const float v : valueTicks)
            ticks.add (v);
    }
    else if (logScale)
    {
        for (float v = low; v <= high * 1.001f; v *= 2.0f)
            ticks.add (v);
    }
    else
    {
        for (int i = 0; i <= 4; ++i)
            ticks.add (low + (high - low) * (float) i / 4.0f);
    }

    g.setFont (font (10.5f));
    for (const float v : ticks)
    {
        const float y = std::round (yForValue (v));
        g.setColour (colour::grid);
        g.fillRect (plot.getX(), y, plot.getWidth(), 1.0f);
        g.setColour (colour::silver);
        g.drawText (format (v), juce::Rectangle<float> (graph.getX(), y - 7.0f, kLabelW - 8.0f, 14.0f),
                    juce::Justification::centredRight, false);
    }

    // the string boundaries, and a small tick per semitone (where a point can sit)
    g.setColour (colour::separator);
    for (int k = 0; k < strings; ++k)
        if (openNotes[k] > (int) std::ceil (viewLow))   // the lowest string's line, where the view starts below it
            g.fillRect (std::round (xForNote ((float) openNotes[k])), bandTop, 1.0f, plot.getBottom() - bandTop);
    for (int n = (int) std::ceil (viewLow); n <= kTopNote; ++n)
    {
        bool open = n == kTopNote;
        for (int k = 0; k < strings; ++k)
            open = open || n == openNotes[k];
        const float h = open ? 5.0f : 3.0f;
        g.fillRect (std::round (xForNote ((float) n)), plot.getBottom() - h, 1.0f, h);
    }

    // note names of the open strings and the top
    g.setFont (font (10.5f));
    g.setColour (colour::silver);
    for (int k = 0; k <= strings; ++k)
    {
        const int n = k < strings ? openNotes[k] : kTopNote;
        g.drawText (curveNote (n), juce::Rectangle<float> (xForNote ((float) n) - 20.0f, plot.getBottom() + 6.0f, 40.0f, 14.0f),
                    juce::Justification::centred, false);
    }
}

void CurveEditor::paintCurve (juce::Graphics& g, juce::Rectangle<float> plot) const
{
    // Sampled every two pixels with the same function the harmonizer uses, so
    // what is drawn is what is heard.
    const int steps = juce::jmax (2, juce::roundToInt (plot.getWidth() * 0.5f));
    juce::Path line;
    for (int i = 0; i <= steps; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
        const float y = yForValue (vm::curve::value (curve, noteAtX (x), logScale));
        if (i == 0)
            line.startNewSubPath (x, y);
        else
            line.lineTo (x, y);
    }

    juce::Path fill (line);
    fill.lineTo (plot.getRight(), plot.getBottom());
    fill.lineTo (plot.getX(), plot.getBottom());
    fill.closeSubPath();

    g.setColour (colour::crimson.withAlpha (0.13f));
    g.fillPath (fill);
    g.setColour (colour::text);
    g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void CurveEditor::paintTag (juce::Graphics& g, juce::Rectangle<float> graph, juce::Point<float> at, const juce::String& text) const
{
    const auto f = font (11.5f);
    const float w = juce::GlyphArrangement::getStringWidth (f, text) + 14.0f, h = 18.0f;

    // above the point, or below it where there is no room
    float y = at.y - h - 9.0f;
    if (y < graph.getY() + 2.0f)
        y = at.y + 9.0f;
    const float x = juce::jmax (graph.getX() + 2.0f, juce::jmin (at.x - 0.5f * w, graph.getRight() - w - 2.0f));

    const juce::Rectangle<float> r (x, y, w, h);
    g.setColour (colour::control);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (colour::separator.brighter (0.2f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    g.setFont (f);
    g.setColour (colour::silver);
    g.drawText (text, r, juce::Justification::centred, false);
}
