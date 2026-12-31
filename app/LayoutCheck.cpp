// "ViolinMIDI --layout-check" (see LayoutCheck.h).
#include "LayoutCheck.h"

#include "AudioPanel.h"
#include "AutoScalePanel.h"   // 2.4
#include "CalibrationSession.h"
#include "CalibrationWizard.h"
#include "CameraPanel.h"
#include "FreezeBadge.h"
#include "IntonationView.h"   // 2.4
#include "PadHud.h"
#include "PerformanceView.h"
#include "PresetBar.h"
#include "ProfileBar.h"
#include "SettingsStore.h"
#include "SplashOverlay.h"
#include "Theme.h"
#include "TrackingPanel.h"
#include "VoicingPanel.h"
#include "Widgets.h"
#include "WindowLayout.h"
#include "WindowRoot.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace layoutcheck
{

namespace
{
    // MainComponent's column geometry (ui.md 2.1): name 16 + 6 + control 24 + 12, a title of 18 + 12 above.
    constexpr int kTitleRoom = 18 + 12;
    constexpr int kMaxItems = 5;
    constexpr int kMinColumnWidth = 178;
    constexpr int kBrandRight = 24 + 132 + 16;      // the painted emblem and word mark in the header
    constexpr int kNoteWidth = LiveDisplay::kNoteWidth;
    constexpr int kPlotLeft = kNoteWidth + 24 + 8 + 30;   // LiveDisplay: padding, gap, the label column
    constexpr int kPlotRightPad = 24;
    constexpr int kMinControlSize = 16;

    /** The widest texts a value label must take (ui.md 9.2). */
    const char* const kWidestValues[] = { "\xe2\x88\x92" "50,0 dB", "1,50 s", "440,0 Hz", "F\xe2\x99\xaf" "m7\xe2\x99\xad" "5",
                                          "kein MIDI", "getrennt" };

    struct Configuration
    {
        juce::String name;
        bool fullscreen = false;
        int width = layout::kWidth, height = layout::kHeight;
        bool dock = false;
        int page = 0;
        bool externalChords = false;
    };

    /** One main view (its options are fixed at construction) laid out on one screen after the other,
        as when the window moves between displays: the window, then fullscreen on the common Mac
        screens, then the window again. */
    struct Session
    {
        bool externalChords = false, dock = false;
        int page = 0;
        std::vector<Configuration> steps;
        bool autoScale = false;   // 2.4: Harmonie-Quelle Auto-Scale
    };

    std::vector<Session> sessions()
    {
        const std::pair<int, int> screens[] = { { 1280, 800 }, { 1440, 900 }, { 1512, 950 }, { 1728, 1085 }, { 1920, 1080 }, { 2560, 1440 } };
        std::vector<Session> list;

        for (const int sourceIndex : { 0, 1, 2 })   // 2.4: + Auto-Scale (without the dock: the same column as the others)
        {
            const bool chords = sourceIndex == 1;
            const juce::String source = chords ? ", external chords" : (sourceIndex == 2 ? ", auto-scale" : ", fixed key");
            const auto window = [&] (const juce::String& name) { return Configuration { name + source, false, layout::kWidth, layout::kHeight, false, 0, chords }; };

            // without the dock; with the dock on page 1 (and all six columns where they fit); on page 2
            for (int kind = 0; kind < (sourceIndex == 2 ? 1 : 3); ++kind)
            {
                Session session { chords, kind > 0, kind == 2 ? 1 : 0, {} };
                session.autoScale = sourceIndex == 2;
                if (! session.dock)
                    session.steps.push_back (window ("window"));

                for (const auto& [w, h] : screens)
                {
                    const bool paged = layout::fullscreen (w, h, session.dock, CameraPanel::kHeight).paged;
                    if (session.page > 0 && ! paged)
                        continue;   // a second page only where the columns are paged
                    juce::String name = "fullscreen " + juce::String (w) + "x" + juce::String (h) + (session.dock ? " with dock" : "");
                    if (paged)
                        name << ", page " << (session.page + 1);
                    session.steps.push_back ({ name + source, true, w, h, session.dock, session.page, chords });
                }

                session.steps.push_back (window (session.dock ? "window after fullscreen with dock" : "window after fullscreen"));
                list.push_back (session);
            }
        }
        return list;
    }

    juce::String rectText (juce::Rectangle<int> r)
    {
        return juce::String (r.getX()) + "," + juce::String (r.getY()) + " " + juce::String (r.getWidth()) + "x" + juce::String (r.getHeight());
    }

    /** A name a developer finds the component by. */
    juce::String describe (const juce::Component& c)
    {
        juce::String what;
        if (auto* b = dynamic_cast<const juce::TextButton*> (&c))         what = "button \"" + b->getButtonText() + "\"";
        else if (auto* l = dynamic_cast<const juce::Label*> (&c))         what = "label \"" + l->getText() + "\"";
        else if (dynamic_cast<const IconButton*> (&c) != nullptr)         what = "icon button";
        else if (auto* box = dynamic_cast<const juce::ComboBox*> (&c))    what = "box \"" + box->getText() + "\"";
        else if (dynamic_cast<const juce::Slider*> (&c) != nullptr)       what = "slider";
        else if (auto* row = dynamic_cast<const ButtonRow*> (&c))
        {
            what = "segments";
            for (auto* child : row->getChildren())
                if (auto* tb = dynamic_cast<const juce::TextButton*> (child))
                {
                    what << " \"" << tb->getButtonText() << "\"";
                    break;
                }
        }
        else if (dynamic_cast<const LiveDisplay*> (&c) != nullptr)        what = "live display";
        else if (dynamic_cast<const CameraPanel*> (&c) != nullptr)        what = "camera panel";
        else if (dynamic_cast<const AudioPanel*> (&c) != nullptr)         what = "harmonizer window";
        else if (dynamic_cast<const CalibrationWizard*> (&c) != nullptr)  what = "calibration wizard";
        else if (dynamic_cast<const PresetBar*> (&c) != nullptr)          what = "preset bar";
        else if (dynamic_cast<const ProfileBar*> (&c) != nullptr)         what = "profile bar";
        else if (dynamic_cast<const LevelMeter*> (&c) != nullptr)         what = "level meter";
        else if (dynamic_cast<const FreezeBadge*> (&c) != nullptr)        what = "freeze badge";
        else if (dynamic_cast<const PadHud*> (&c) != nullptr)             what = "pad display";
        else if (dynamic_cast<const SplitRow*> (&c) != nullptr)           what = "split row";
        else if (dynamic_cast<const SwapRow*> (&c) != nullptr)            what = "swap row";
        else if (dynamic_cast<const IntonationMeter*> (&c) != nullptr)    what = "intonation display";   // 2.4
        else                                                              what = c.getName().isNotEmpty() ? "\"" + c.getName() + "\"" : "component";

        if (auto* parent = c.getParentComponent(); parent != nullptr && dynamic_cast<const MainComponent*> (parent) == nullptr)
            what << " in " << describe (*parent);
        return what + " at " + rectText (c.getBoundsInParent());
    }

    /** The controls whose overlap is a fault wherever they sit (ui.md 9.2). */
    bool isControl (const juce::Component& c)
    {
        return dynamic_cast<const juce::Button*> (&c) != nullptr || dynamic_cast<const juce::ComboBox*> (&c) != nullptr
            || dynamic_cast<const juce::Slider*> (&c) != nullptr || dynamic_cast<const juce::Label*> (&c) != nullptr
            || dynamic_cast<const ButtonRow*> (&c) != nullptr || dynamic_cast<const SplitRow*> (&c) != nullptr
            || dynamic_cast<const SwapRow*> (&c) != nullptr || dynamic_cast<const LevelMeter*> (&c) != nullptr
            || dynamic_cast<const ProfileBar*> (&c) != nullptr || dynamic_cast<const PresetBar*> (&c) != nullptr;
    }

    /** Not part of the layout: the start animation, the tooltip window, callouts. */
    bool isSkipped (const juce::Component& c)
    {
        return dynamic_cast<const SplashOverlay*> (&c) != nullptr || dynamic_cast<const juce::TooltipWindow*> (&c) != nullptr
            || dynamic_cast<const juce::CallOutBox*> (&c) != nullptr;
    }

    bool overlaps (juce::Rectangle<int> a, juce::Rectangle<int> b)
    {
        return a.getIntersection (b).getWidth() > 0 && a.getIntersection (b).getHeight() > 0;
    }

    float textWidth (const juce::Font& f, const juce::String& text)
    {
        return juce::GlyphArrangement::getStringWidth (f, text);
    }

    //==========================================================================
    /** The rules for any part of the interface: 1 (inside the parent), 2 (no overlaps), 3 (text fits). */
    class TreeRules
    {
    public:
        TreeRules (const juce::String& configurationName, juce::Array<Problem>& out, const juce::Component* valuesIn)
            : configuration (configurationName), problems (out), valueParent (valuesIn) {}

        /** Everything below `parent`; `depth` 0 = the top, whose overlaps the caller checks itself
            (pass 1 to check them here). */
        void checkTree (juce::Component& parent, int depth)
        {
            if (dynamic_cast<juce::Viewport*> (&parent) != nullptr)
                return;   // its content is larger than it on purpose

            std::vector<juce::Component*> shown;
            for (auto* child : parent.getChildren())
                if (child->isVisible() && ! isSkipped (*child))
                    shown.push_back (child);

            const auto area = parent.getLocalBounds();
            for (auto* child : shown)
            {
                const auto r = child->getBoundsInParent();
                const int slack = child->isTransformed() ? 1 : 0;   // the bounds of a scaled child are rounded outwards
                if (! area.expanded (slack).contains (r))
                    fail (describe (*child) + " reaches outside its parent (" + rectText (area) + ")");
            }

            // The top level has its own rules (overlays on the display, the dock).
            if (depth > 0)
                for (size_t i = 0; i < shown.size(); ++i)
                    for (size_t j = i + 1; j < shown.size(); ++j)
                        if (isControl (*shown[i]) && isControl (*shown[j]) && overlaps (shown[i]->getBoundsInParent(), shown[j]->getBoundsInParent()))
                            fail (describe (*shown[i]) + " overlaps " + describe (*shown[j]));

            for (auto* child : shown)
            {
                // a control squeezed to a sliver (a band too low, a row too narrow) cannot be used
                if (isControl (*child) && dynamic_cast<juce::Label*> (child) == nullptr
                    && (child->getHeight() < kMinControlSize || child->getWidth() < kMinControlSize))
                    fail (describe (*child) + " is too small to use");
                checkText (*child);
                checkTree (*child, depth + 1);
            }
        }

        // 3: the text of a label or a button fits. JUCE squeezes a text that is too wide (down to 0.7 of
        // its width) and cuts it beyond that; both are faults.
        void textProblem (const juce::Component& c, float needed, float room)
        {
            if (needed <= room + 0.5f)
                return;
            fail ("the text of " + describe (c) + (needed * 0.7f <= room ? " is squeezed" : " is cut") + ": it needs "
                  + juce::String (needed, 1) + " px, there are " + juce::String (room, 1));
        }

        void checkText (juce::Component& c)
        {
            if (auto* label = dynamic_cast<juce::Label*> (&c))
            {
                if (dynamic_cast<juce::ComboBox*> (label->getParentComponent()) != nullptr)
                    return;   // a box's own text is cut with an ellipsis by design

                const auto f = label->getLookAndFeel().getLabelFont (*label);
                const auto border = label->getBorderSize();
                const float room = (float) (label->getWidth() - border.getLeftAndRight());
                if ((float) (label->getHeight() - border.getTopAndBottom()) >= 2.0f * f.getHeight())
                    return;   // several lines

                if (label->getText().isNotEmpty())
                {
                    textProblem (c, textWidth (f, label->getText()), room);
                    if ((float) (label->getHeight() - border.getTopAndBottom()) < 0.9f * f.getHeight())
                        fail ("the text of " + describe (c) + " is cut: the label is lower than its font");
                }

                // a value next to a name must take the widest values
                if (label->getParentComponent() == valueParent && label->getJustificationType().testFlags (juce::Justification::right))
                    for (const char* value : kWidestValues)
                    {
                        const auto text = juce::String::fromUTF8 (value);
                        if (textWidth (f, text) > room + 0.5f)
                            fail ("the value \"" + text + "\" does not fit " + describe (c));
                    }
                return;
            }

            if (auto* button = dynamic_cast<juce::TextButton*> (&c))
            {
                if (button->getButtonText().isEmpty())
                    return;

                // the room JUCE's drawButtonText leaves between its two indents
                const auto f = button->getLookAndFeel().getTextButtonFont (*button, button->getHeight());
                const int corner = juce::jmin (button->getWidth(), button->getHeight()) / 2;
                const int fontIndent = juce::roundToInt (f.getHeight() * 0.6f);
                const bool segment = dynamic_cast<const ButtonRow*> (button->getParentComponent()) != nullptr;   // Theme's own indent
                const int left = segment ? Theme::kSegmentTextIndent : juce::jmin (fontIndent, 2 + corner / (button->isConnectedOnLeft() ? 4 : 2));
                const int right = segment ? Theme::kSegmentTextIndent : juce::jmin (fontIndent, 2 + corner / (button->isConnectedOnRight() ? 4 : 2));
                float room = (float) (button->getWidth() - left - right);

                // a status dot sits at the left (Theme): the centred text keeps clear of it
                if (button->getProperties().contains ("viologicStatusDot"))
                    room = juce::jmin (room, (float) button->getWidth() - 2.0f * 20.0f);

                textProblem (c, textWidth (f, button->getButtonText()), room);
            }
        }

    protected:
        void fail (const juce::String& text)
        {
            problems.add ({ configuration, text });
        }

        juce::String configuration;
        juce::Array<Problem>& problems;
        const juce::Component* valueParent;   // value labels (right-aligned) of this parent must take the widest values
    };

    class Checker : private TreeRules
    {
    public:
        Checker (const Configuration& c, WindowRoot& r, juce::Array<Problem>& out)
            : TreeRules (c.name, out, &r.main()), config (c), root (r), view (r.main()), plan (r.main().currentPlan()) {}

        void run()
        {
            checkPlan();
            checkTree (view, 0);
            checkTopLevel();
            checkDisplay();
            checkColumns();
            checkDock();
            checkPerformance();
        }

    private:
        //======================================================================
        // The plan WindowRoot computed and how the view is placed with it.
        void checkPlan()
        {
            const auto expected = config.fullscreen ? layout::fullscreen (config.width, config.height, view.wantsDock(), CameraPanel::kHeight)
                                                    : layout::windowed();
            if (plan.fullscreen != config.fullscreen)
                fail (config.fullscreen ? "the plan is not a fullscreen plan" : "the window has a fullscreen plan");
            if (plan.width != expected.width || plan.height != expected.height || ! juce::approximatelyEqual (plan.scale, expected.scale)
                || plan.dock != expected.dock || plan.paged != expected.paged)
                fail ("the view's plan (" + juce::String (plan.width) + "x" + juce::String (plan.height) + " at "
                      + juce::String (plan.scale, 3) + ") is not the one for this screen (" + juce::String (expected.width) + "x"
                      + juce::String (expected.height) + " at " + juce::String (expected.scale, 3) + ")");
            if (config.fullscreen && config.dock && ! plan.dock)
                fail ("the camera panel was asked for (dock) but the plan has no dock");
            if (! config.fullscreen && plan.dock)
                fail ("the window has a dock; it exists only in fullscreen");
            if (view.getBounds() != juce::Rectangle<int> (0, 0, plan.width, plan.height))
                fail ("the view is " + rectText (view.getBounds()) + ", not the plan's logical size");
            if (config.fullscreen && plan.scale < 1.0f)
                fail ("everything is drawn smaller than in the window (scale " + juce::String (plan.scale, 3) + ")");

            const auto t = view.getTransform();
            if (std::abs (t.mat00 - plan.scale) > 1.0e-3f || std::abs (t.mat11 - plan.scale) > 1.0e-3f
                || std::abs (t.mat02 - plan.offsetX) > 1.0e-2f || std::abs (t.mat12 - plan.offsetY) > 1.0e-2f
                || std::abs (t.mat01) > 1.0e-6f || std::abs (t.mat10) > 1.0e-6f)
                fail ("the view's transform is not the plan's scale and offset");
            if (! root.getTransform().isIdentity())
                fail ("the window's content itself is transformed");

            const auto shown = view.getBoundsInParent();
            if (! root.getLocalBounds().expanded (1).contains (shown))
                fail ("the scaled view (" + rectText (shown) + ") does not fit the screen " + rectText (root.getLocalBounds()));
        }

        //======================================================================
        // The parts of the main view: header, display and its overlays, columns, status line, dock.
        void checkTopLevel()
        {
            const int statusTop = plan.height - layout::kStatusHeight;
            const auto* display = findDisplay();
            const auto displayArea = display != nullptr ? display->getBounds() : juce::Rectangle<int>();

            // (the docked camera panel has the rules of the dock)
            std::vector<juce::Component*> shown;
            for (auto* child : view.getChildren())
                if (child->isVisible() && ! isSkipped (*child) && ! isDockedPanel (*child))
                    shown.push_back (child);

            for (auto* c : shown)
            {
                if (c == display)
                    continue;
                const auto r = c->getBoundsInParent();

                // header: right of the painted brand, inside the 44 px
                if (r.getY() < layout::kHeaderHeight)
                {
                    if (r.getBottom() > layout::kHeaderHeight)
                        fail (describe (*c) + " reaches out of the header");
                    if (r.getX() < kBrandRight)
                        fail (describe (*c) + " covers the emblem and the word mark");
                }

                // status line: inside its 40 px
                if (r.getBottom() > statusTop && r.getY() < statusTop)
                    fail (describe (*c) + " lies across the status line");

                // On the display only its overlays: the switches under the note, the pad display and the freeze badge
                // over the pitch graph, 2.4: the intonation display under the note.
                if (display != nullptr && overlaps (r, displayArea))
                {
                    const bool badge = dynamic_cast<FreezeBadge*> (c) != nullptr, hud = dynamic_cast<PadHud*> (c) != nullptr;
                    const bool noteSwitch = dynamic_cast<juce::Button*> (c) != nullptr && r.getRight() <= displayArea.getX() + kNoteWidth;
                    const bool tune = dynamic_cast<IntonationMeter*> (c) != nullptr && r.getRight() <= displayArea.getX() + kNoteWidth;
                    if (! (badge || hud || noteSwitch || tune))
                        fail (describe (*c) + " lies on the live display");
                    else if (! displayArea.contains (r))
                        fail (describe (*c) + " is an overlay of the display but reaches out of it");
                }
            }

            // overlays and everything else: no two on top of each other
            for (size_t i = 0; i < shown.size(); ++i)
                for (size_t j = i + 1; j < shown.size(); ++j)
                {
                    if (shown[i] == display || shown[j] == display)
                        continue;
                    if (overlaps (shown[i]->getBoundsInParent(), shown[j]->getBoundsInParent()))
                        fail (describe (*shown[i]) + " overlaps " + describe (*shown[j]));
                }
        }

        // 2.2: the performance view, shown over this configuration: the same rules inside it, and it
        // covers the display and the columns, never the header, the status line or a docked panel.
        void checkPerformance()
        {
            PerformanceView* performance = nullptr;
            for (auto* child : view.getChildren())
                if (auto* p = dynamic_cast<PerformanceView*> (child))
                    performance = p;
            if (performance == nullptr)
            {
                fail ("there is no performance view");
                return;
            }

            const auto r = performance->getBounds();
            if (r.getY() != layout::kHeaderHeight || r.getBottom() != plan.height - layout::kStatusHeight)
                fail ("the performance view (" + rectText (r) + ") does not cover exactly the room between header and status line");
            for (auto* child : view.getChildren())
                if (child->isVisible() && isDockedPanel (*child) && overlaps (child->getBoundsInParent(), r))
                    fail ("the performance view covers the docked camera panel");

            const bool wasVisible = performance->isVisible();
            performance->setVisible (true);
            checkTree (*performance, 1);
            // 2.4: its intonation display, shown or not (off it lies over the note's detail line)
            const auto& tune = performance->intonation();
            if (! tune.isVisible() || tune.getWidth() < IntonationMeter::kMinWidth
                || tune.getHeight() < (tune.isShown() ? IntonationMeter::kMinHeight : 20))
                fail ("the intonation display of the performance view is " + rectText (tune.getBounds()) + ", too small or hidden");
            performance->setVisible (wasVisible);
        }

        static bool isDockedPanel (const juce::Component& c)
        {
            if (dynamic_cast<const CameraPanel*> (&c) != nullptr)
                return true;
            auto* viewport = dynamic_cast<const juce::Viewport*> (&c);
            return viewport != nullptr && dynamic_cast<CameraPanel*> (viewport->getViewedComponent()) != nullptr;
        }

        LiveDisplay* findDisplay() const
        {
            for (auto* child : view.getChildren())
                if (auto* d = dynamic_cast<LiveDisplay*> (child))
                    return d;
            return nullptr;
        }

        // 5: the display, its 75 / 25 split, the zoom strip and the overlay area.
        void checkDisplay()
        {
            auto* display = findDisplay();
            if (display == nullptr || ! display->isVisible())
            {
                fail ("there is no live display");
                return;
            }

            const auto d = display->getBounds();
            if (d.getHeight() < layout::kDisplayHeight)
                fail ("the display is " + juce::String (d.getHeight()) + " px high, less than the window's 300");
            if (d.getHeight() != plan.displayHeight)
                fail ("the display is " + juce::String (d.getHeight()) + " px high, the plan says " + juce::String (plan.displayHeight));
            if (d.getY() != layout::kHeaderHeight || d.getX() != 0 || d.getWidth() != plan.mainWidth)
                fail ("the display " + rectText (d) + " does not span the main part below the header (width " + juce::String (plan.mainWidth) + ")");

            const auto split = layout::graphSplit (d.getHeight());
            if (split.graph <= 0 || std::abs ((float) split.pitch - 0.75f * (float) split.graph) > 1.0f || split.pitch + split.level != split.graph)
                fail ("the graphs are not split 75 / 25 (" + juce::String (split.pitch) + " / " + juce::String (split.level) + ")");

            // the pitch plot in the display's coordinates
            const juce::Rectangle<int> plot (kPlotLeft, layout::kGraphTop, d.getWidth() - kPlotRightPad - kPlotLeft, split.pitch);
            if (plot.getWidth() < 300)
                fail ("the pitch graph is only " + juce::String (plot.getWidth()) + " px wide");

            juce::Rectangle<int> strip;
            for (auto* child : display->getChildren())
                if (child->isVisible() && dynamic_cast<const juce::ScrollBar*> (child) == nullptr)   // 2.3: the frozen graph's scroll bars sit outside the plot
                    strip = strip.isEmpty() ? child->getBounds() : strip.getUnion (child->getBounds());
            if (strip.isEmpty())
                fail ("the zoom strip is missing");
            else
            {
                if (! plot.contains (strip))
                    fail ("the zoom strip " + rectText (strip) + " is not inside the pitch graph " + rectText (plot));
                if (strip.getRight() > plot.getX() + plot.getWidth() * 2 / 3)
                    fail ("the zoom strip reaches into the right third of the pitch graph, where \"now\" is");
            }

            checkIntonation (*display);   // 2.4

            const auto overlay = display->overlayArea();
            if (! overlay.isEmpty())
            {
                if (! plot.contains (overlay))
                    fail ("the overlay area " + rectText (overlay) + " is not inside the pitch graph");
                if (! strip.isEmpty() && overlay.getY() < strip.getBottom())
                    fail ("the overlay area " + rectText (overlay) + " is not below the zoom strip");
            }

            // the overlays, checked also while hidden: they appear while playing
            const auto plotInView = plot.translated (d.getX(), d.getY());
            const auto stripInView = strip.translated (d.getX(), d.getY());
            juce::Rectangle<int> hudArea;
            for (auto* child : view.getChildren())
            {
                if (auto* hud = dynamic_cast<PadHud*> (child))
                {
                    const auto area = hud->getBounds();
                    if (! area.isEmpty() && ! overlay.translated (d.getX(), d.getY()).contains (area))
                        fail (describe (*hud) + " is not in the display's overlay area");
                    if (hud->isVisible())   // the camera runs: the freeze badge must keep clear of it
                        hudArea = area;
                }
            }
            for (auto* child : view.getChildren())
            {
                if (auto* badge = dynamic_cast<FreezeBadge*> (child))
                {
                    const auto b = badge->getBounds();
                    if (! plotInView.contains (b))
                        fail (describe (*badge) + " is not over the pitch graph");
                    if (overlaps (b, stripInView))
                        fail (describe (*badge) + " covers the zoom strip");
                    if (overlaps (b, hudArea))
                        fail (describe (*badge) + " covers the pad display");
                    if (b.getRight() > plotInView.getX() + plotInView.getWidth() * 2 / 3)
                        fail (describe (*badge) + " reaches into the right third of the pitch graph");
                }
            }
        }

        // 2.4: the intonation display lies exactly on the display's tuning band (under the note, above what
        // goes out and the switches; the pairwise check above keeps it off them), at a usable size.
        void checkIntonation (const LiveDisplay& display)
        {
            const IntonationMeter* meter = nullptr;
            for (auto* child : view.getChildren())
                if (auto* m = dynamic_cast<IntonationMeter*> (child))
                    meter = m;
            if (meter == nullptr || ! meter->isVisible())
            {
                fail ("there is no intonation display on the live display");
                return;
            }
            const auto band = display.tuningArea().translated (display.getX(), display.getY());
            if (meter->getBounds() != band)
                fail (describe (*meter) + " is not on the display's tuning band " + rectText (band));
            if (band.getY() < display.getY() + 24 + 74 || band.getRight() > display.getX() + kNoteWidth)
                fail ("the tuning band " + rectText (band) + " covers the note or reaches out of the note's part");
            if (meter->getWidth() < IntonationMeter::kMinWidth || meter->getHeight() < IntonationMeter::kMinHeight)
                fail (describe (*meter) + " is smaller than " + juce::String (IntonationMeter::kMinWidth) + "x"
                      + juce::String (IntonationMeter::kMinHeight));
        }

        // 4: the columns below the display - items of a name with its control right under it.
        void checkColumns()
        {
            const int top = findDisplay() != nullptr ? findDisplay()->getBottom() : layout::kHeaderHeight;
            const int statusTop = plan.height - layout::kStatusHeight;

            std::vector<juce::Component*> band;
            for (auto* child : view.getChildren())
                if (child->isVisible() && ! isSkipped (*child) && dynamic_cast<CameraPanel*> (child) == nullptr)
                {
                    const auto r = child->getBounds();
                    if (r.getY() >= top && r.getBottom() <= statusTop && r.getX() < plan.mainWidth)
                        band.push_back (child);
                }

            struct ColumnItems { std::vector<juce::Component*> controls; int left = 0, right = 0, top = 1 << 30, bottom = 0; };
            std::map<int, ColumnItems> columns;   // by the left edge of the names
            std::vector<juce::Component*> used;

            for (auto* c : band)
            {
                auto* name = dynamic_cast<juce::Label*> (c);
                if (name == nullptr || name->getJustificationType().testFlags (juce::Justification::right))
                    continue;
                const auto n = name->getBounds();
                for (auto* control : band)
                {
                    if (control == c || dynamic_cast<juce::Label*> (control) != nullptr)
                        continue;
                    const auto r = control->getBounds();
                    if (std::abs (r.getX() - n.getX()) <= 1 && r.getY() >= n.getBottom() && r.getY() <= n.getBottom() + 10)
                    {
                        auto& column = columns[n.getX()];
                        column.controls.push_back (control);
                        column.left = n.getX();
                        column.right = juce::jmax (column.right, r.getRight());
                        column.top = juce::jmin (column.top, n.getY());
                        column.bottom = juce::jmax (column.bottom, r.getBottom());
                        used.push_back (c);
                        used.push_back (control);
                        // its value, at the right of the name line
                        for (auto* value : band)
                            if (auto* v = dynamic_cast<juce::Label*> (value); v != nullptr && v != name
                                && v->getJustificationType().testFlags (juce::Justification::right) && v->getY() == n.getY())
                                used.push_back (value);
                        break;
                    }
                }
            }

            const int expected = plan.paged ? 3 : 6;
            if ((int) columns.size() != expected)
                fail (juce::String ((int) columns.size()) + " columns are shown, " + juce::String (expected) + " expected");

            for (const auto& [x, column] : columns)
            {
                const auto which = "the column at x " + juce::String (x);
                if ((int) column.controls.size() > kMaxItems)
                    fail (which + " has " + juce::String ((int) column.controls.size()) + " items, at most 5 fit");
                if (column.right - column.left < kMinColumnWidth)
                    fail (which + " is " + juce::String (column.right - column.left) + " px wide, less than 178");
                if (column.bottom > statusTop)
                    fail (which + " reaches into the status line");

                // room for the painted title above the first item
                int above = top;
                for (auto* c : band)
                    if (std::find (used.begin(), used.end(), c) == used.end())
                    {
                        const auto r = c->getBounds();
                        if (r.getBottom() <= column.top && r.getRight() > column.left && r.getX() < column.right)
                            above = juce::jmax (above, r.getBottom());
                    }
                if (column.top - above < kTitleRoom)
                    fail (which + ": no room for its title above the first item (" + juce::String (column.top - above) + " px)");
            }

            // Anything else in the band: only the page switch of the paged columns, above them.
            int others = 0;
            for (auto* c : band)
                if (std::find (used.begin(), used.end(), c) == used.end())
                {
                    ++others;
                    if (! plan.paged)
                        fail (describe (*c) + " is in the columns but belongs to no item");
                    else if (dynamic_cast<ButtonRow*> (c) == nullptr)
                        fail (describe (*c) + " is in the paged columns but is not the page switch");
                }
            if (plan.paged && others != 1)
                fail ("the paged columns have " + juce::String (others) + " page switches, one expected");
        }

        // 6: the docked camera panel lies in the dock, and nothing else does.
        void checkDock()
        {
            CameraPanel* panel = nullptr;
            juce::Component* holder = nullptr;   // the panel, or the viewport it scrolls in
            for (auto* child : view.getChildren())
            {
                if (auto* p = dynamic_cast<CameraPanel*> (child))
                {
                    panel = p;
                    holder = p;
                }
                else if (auto* viewport = dynamic_cast<juce::Viewport*> (child))
                {
                    if (auto* p2 = dynamic_cast<CameraPanel*> (viewport->getViewedComponent()))
                    {
                        panel = p2;
                        holder = viewport;
                    }
                }
            }

            if (! plan.dock)
            {
                if (holder != nullptr && holder->isVisible())
                    fail ("the camera panel is shown in the main window without a dock");
                return;
            }

            const juce::Rectangle<int> dock (plan.mainWidth + layout::kDockRule, layout::kHeaderHeight, layout::kDockWidth, plan.dockHeight);
            if (dock.getRight() != plan.width || dock.getBottom() != plan.height - layout::kStatusHeight)
                fail ("the dock " + rectText (dock) + " does not end at the right edge and the status line");

            if (holder == nullptr || ! holder->isVisible())
            {
                fail ("the dock is empty: no visible camera panel");
            }
            else
            {
                const auto r = holder->getBoundsInParent();
                if (! dock.expanded (1).contains (r))
                    fail (describe (*holder) + " is not inside the dock " + rectText (dock));
                if (panel->isDocked() != true)
                    fail ("the docked camera panel does not know it is docked");
            }

            for (auto* child : view.getChildren())
                if (child != holder && child->isVisible() && ! isSkipped (*child) && overlaps (child->getBoundsInParent(), dock))
                    fail (describe (*child) + " lies in the dock");
        }

        const Configuration& config;
        WindowRoot& root;
        MainComponent& view;
        const layout::Plan plan;
    };

    /** The harmonizer window (2.1: 760 x 642 with the routing band) in the states its band can have. */
    void checkHarmonizerWindow (juce::Array<Problem>& problems)
    {
        const auto text = [] (const char* utf8) { return juce::String::fromUTF8 (utf8); };

        AudioPanel::Values values;
        values.on = true;
        values.dryKill = true;
        AudioPanel panel (values, text ("Vorschau ohne Audio."));
        if (panel.getWidth() != AudioPanel::kWidth || panel.getHeight() != AudioPanel::kHeight)
            problems.add ({ "harmonizer window", "the window is " + rectText (panel.getBounds()) + ", not 760 x 642" });
        TreeRules ("harmonizer window, preview without audio", problems, nullptr).checkTree (panel, 1);

        values.effects.artifactGate = values.effects.hallEnabled = values.effects.crazyGrains = true;
        panel.setValues (values);
        panel.showPage (AudioPanel::Page::hall);
        TreeRules ("harmonizer window, Hall / Crazy-Grains", problems, nullptr).checkTree (panel, 1);
        panel.showPage (AudioPanel::Page::filter);
        panel.setArtifactReduction (0.75f);
        TreeRules ("harmonizer window, artifact filter", problems, nullptr).checkTree (panel, 1);
        panel.showPage (AudioPanel::Page::sound);

        AudioPanel::Output routed;
        routed.devices = { text ("MacBook Pro-Lautsprecher"), text ("BlackHole 2ch"), text ("Scarlett 18i20 USB (zweites Ger\xc3\xa4t im Rack)") };
        routed.systemDefault = routed.devices[0];
        routed.chosen = routed.devices[2];
        routed.pairs = { "Out 1/2", "Out 3/4", "Out 5/6", "Out 7/8", "Out 9 (mono)" };
        routed.pairDetails = { text ("Monitor L \xc2\xb7 Monitor R"), text ("Line 3 \xc2\xb7 Line 4"), juce::String(), juce::String(), juce::String() };
        routed.pair = 4;
        routed.inputDevice = text ("Fireface UCX II (23456789) \xc2\xb7 Eing\xc3\xa4nge 1\xe2\x80\x93" "8");
        routed.outputDevice = routed.chosen;
        routed.clocksDiffer = true;
        panel.setOutput (routed);
        TreeRules ("harmonizer window, an interface on Out 9 with the clock hint", problems, nullptr).checkTree (panel, 1);

        // BlackHole overrides dry playback only for the current route.
        auto blackHole = routed;
        blackHole.chosen = blackHole.outputDevice = "BlackHole 2ch";
        blackHole.wetRequired = true;
        values.dryKill = false;
        panel.setOutput (blackHole);
        panel.setValues (values);
        auto* wet = panel.findChildWithID ("wetOnly");
        auto* on = wet ? dynamic_cast<juce::Button*> (wet->findChildWithID ("wetOn")) : nullptr;
        if (! on || wet->isEnabled() || ! on->getToggleState() || panel.values().dryKill)
            problems.add ({ "BlackHole", "wet only must be locked on without modifying the saved preference" });
        panel.setOutput (routed);
        if (! on || ! wet->isEnabled() || on->getToggleState())
            problems.add ({ "BlackHole", "regular output must restore the original wet-only switch" });

        auto missing = routed;
        missing.chosen = text ("BlackHole 16ch");
        missing.chosenMissing = true;
        missing.pairs.clear();
        missing.pairDetails.clear();
        missing.pair = 1;
        missing.outputDevice.clear();
        missing.clocksDiffer = false;
        panel.setOutput (missing);
        TreeRules ("harmonizer window, the chosen device not connected", problems, nullptr).checkTree (panel, 1);

        values.on = false;
        panel.setValues (values);
        panel.setOutput ({});
        TreeRules ("harmonizer window, off, Automatisch", problems, nullptr).checkTree (panel, 1);
    }

    /** Only the getters: the canned pages of the calibration wizard ask nothing else (showDemo). */
    class DemoCalibrationHost final : public CalibrationHost
    {
    public:
        explicit DemoCalibrationHost (int calibrationMode) : mode (calibrationMode) {}

        const vm::Settings& savedEngine() const override   { return engine; }
        float savedDeadZone() const override                { return 0.06f; }
        bool  cameraDelivering() const override             { return true; }
        juce::String profileName() const override          { return juce::String::fromUTF8 ("Meine Geige mit dem langen Namen (B\xc3\xbchne)"); }
        int   presetSlot() const override                   { return 12; }
        juce::String presetLabel() const override          { return juce::String::fromUTF8 ("012 \xe2\x80\x93 Irish Dorisch Pad mit Ensemble"); }
        AudioHost& audio() override                         { return host; }
        juce::String audioDescription() const override
        {
            return juce::String::fromUTF8 ("Fireface UCX II (23456789) \xc2\xb7 Eingang 1 \xc2\xb7 48 kHz \xc2\xb7 128 Samples \xe2\x86\x92 Fireface UCX II (23456789)");
        }
        int   calibrationMode() const override              { return mode; }
        void  setCalibrationMode (int) override             {}
        juce::String lastCalibration() const override      { return {}; }
        void  setLastCalibration (const juce::String&) override {}
        void  setCalibrating (bool) override                {}
        void  showDraft (const vm::calib::DetectionValues&, const vm::calib::SoundValues&) override {}
        void  endDraft() override                           {}
        void  commitDraft() override                        {}
        bool  saveDetection (const vm::calib::DetectionValues&) override   { return false; }
        bool  saveSound (const vm::calib::SoundValues&) override           { return false; }
        bool  applySoundToAllPresets (const vm::calib::SoundValues&, int, PresetUndo&) override   { return false; }
        bool  undoPresets (const PresetUndo&) override      { return false; }

    private:
        int mode = 0;
        vm::Settings engine;
        AudioHost host;
    };

    /** The calibration wizard (2.1, 760 x 560): the intro, a step and the result, as
        --show-calibration, -step and -result show them, in both modes. */
    void checkCalibrationWizard (juce::Array<Problem>& problems)
    {
        const char* const pages[] = { "intro", "step", "result" };
        for (int mode = 0; mode < 2; ++mode)
            for (int page = 0; page < 3; ++page)
            {
                DemoCalibrationHost host (mode);
                CalibrationSession session (host);
                CalibrationWizard wizard (session);
                session.showDemo ((CalibrationSession::Demo) page);
                if (wizard.getWidth() != CalibrationWizard::kWidth || wizard.getHeight() != CalibrationWizard::kHeight)
                    problems.add ({ "calibration wizard", "the window is " + rectText (wizard.getBounds()) + ", not 760 x 560" });
                const auto name = juce::String ("calibration wizard, ") + (mode == 1 ? "Profimodus, " : "Normalmodus, ") + pages[page];
                TreeRules (name, problems, nullptr).checkTree (wizard, 1);
            }
    }

    void checkPerformanceControls (juce::Array<Problem>& problems)
    {
        TrackingPanel::Values values;
        values.bleedOn = values.jumpOn = true;
        values.freezeGraceMs = 300;
        TrackingPanel tracking (values);
        TreeRules ("tracking filters with Step tolerance", problems, nullptr).checkTree (tracking, 1);

        vm::Settings settings;
        settings.smartVoicing = settings.smartDynamics = true;
        settings.smartRole = vm::SmartRole::Automatic;
        SmartVoicingPanel voicing (settings);
        TreeRules ("smart voicing", problems, nullptr).checkTree (voicing, 1);
        settings.smartChord = vm::SmartChord::Power;
        voicing.setValues (settings);
        TreeRules ("power chord", problems, nullptr).checkTree (voicing, 1);
    }

    /** 2.4: the callout of Auto-Scale, with the longest key name, locked and not. */
    void checkAutoScalePanel (juce::Array<Problem>& problems)
    {
        for (const bool locked : { false, true })
        {
            AutoScalePanel::Values values;
            values.lock = locked;
            AutoScalePanel panel (values);
            if (panel.getWidth() != AutoScalePanel::kWidth || panel.getHeight() != AutoScalePanel::kHeight)
                problems.add ({ "auto-scale callout", "the callout is " + rectText (panel.getBounds()) + ", not 380 x 330" });
            AutoScalePanel::Live live;
            live.root = 8;   // g-sharp: the longest names
            live.mode = 7;
            live.confidence = 0.99f;
            live.locked = locked;
            panel.setLive (live);
            TreeRules (locked ? "auto-scale callout, locked" : "auto-scale callout", problems, nullptr).checkTree (panel, 1);
        }
    }

    /** A settings file in the folder that starts the view with this harmony source. */
    void writeSettings (const juce::File& folder, bool externalChords, bool autoScale)
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "ViolinMIDI";
        options.filenameSuffix = "settings";
        juce::PropertiesFile file (folder.getChildFile ("ViolinMIDI.settings"), options);
        SettingsStore store (file);
        auto s = store.load();
        s.engine.harmonySource = externalChords ? vm::HarmonySource::ExternalChords
                               : (autoScale ? vm::HarmonySource::AutoScale : vm::HarmonySource::FixedKey);   // 2.4
        store.save (s);
        store.flush();
    }
}

juce::Array<Problem> run()
{
    juce::Array<Problem> problems;

    for (const auto& session : sessions())
    {
        // settings and presets of their own; the user's files are never touched
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getNonexistentChildFile ("ViolinMIDI-layout-check", {}, false);
        if (! folder.createDirectory())
        {
            problems.add ({ session.steps.front().name, "could not create the folder " + folder.getFullPathName() });
            continue;
        }
        writeSettings (folder, session.externalChords, session.autoScale);

        {
            MainComponent::Options options;
            options.openAudio = false;
            options.settingsFolder = folder;
            options.dock = session.dock;
            options.page = session.page;

            WindowRoot root (options);
            for (const auto& config : session.steps)
            {
                if (config.fullscreen)
                {
                    root.setSize (config.width, config.height);
                    root.setForcedFullscreen (true);
                }
                else
                {
                    root.setForcedFullscreen (false);
                    root.setSize (layout::kWidth, layout::kHeight);
                }
                Checker (config, root, problems).run();
            }
        }

        folder.deleteRecursively();
    }

    checkHarmonizerWindow (problems);
    checkPerformanceControls (problems);
    checkCalibrationWizard (problems);
    checkAutoScalePanel (problems);   // 2.4
    return problems;
}

} // namespace layoutcheck
