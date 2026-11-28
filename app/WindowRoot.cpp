// The main window's content (see WindowRoot.h).
#include "WindowRoot.h"

#include "Brand.h"
#include "CameraPanel.h"

namespace
{
    bool samePlan (const layout::Plan& a, const layout::Plan& b) noexcept
    {
        return a.fullscreen == b.fullscreen && juce::exactlyEqual (a.scale, b.scale) && juce::exactlyEqual (a.offsetX, b.offsetX)
            && juce::exactlyEqual (a.offsetY, b.offsetY) && a.width == b.width && a.height == b.height && a.dock == b.dock
            && a.paged == b.paged && a.mainWidth == b.mainWidth && a.displayHeight == b.displayHeight
            && a.dockHeight == b.dockHeight && juce::exactlyEqual (a.panelScale, b.panelScale) && a.panelScrolls == b.panelScrolls;
    }
}

WindowRoot::WindowRoot (const MainComponent::Options& options) : view (options)
{
    // The view takes the keyboard (Space is the master switch), never this.
    setWantsKeyboardFocus (false);
    setOpaque (true);
    addAndMakeVisible (view);
    setSize (layout::kWidth, layout::kHeight);
}

bool WindowRoot::isFullScreenNow() const
{
    if (forced)
        return true;
    if (auto* window = findParentComponentOfClass<juce::ResizableWindow>())
        return window->isFullScreen();
    return false;
}

void WindowRoot::setForcedFullscreen (bool on)
{
    if (forced == on)
        return;
    forced = on;
    resized();
}

void WindowRoot::resized()
{
    // On a change of state the view decides the dock and moves the camera panel first; the
    // plan then knows whether there is a dock.
    const bool full = isFullScreenNow();
    view.prepareFullscreen (full);

    auto plan = full ? layout::fullscreen (getWidth(), getHeight(), view.wantsDock(), CameraPanel::kHeight)
                     : layout::windowed();

    // 2.1.1: the window is resizable (only so that macOS's own fullscreen applies) and can be made
    // larger by hand; the view then keeps its size in the middle.
    if (! full)
    {
        plan.offsetX = (float) juce::jmax (0, (getWidth() - plan.width) / 2);
        plan.offsetY = (float) juce::jmax (0, (getHeight() - plan.height) / 2);
    }
    const bool changed = ! samePlan (plan, view.currentPlan());
    view.setPlan (plan);

    // Scaled about the top left corner, then moved by the remainder of less than a logical pixel.
    view.setTransform (juce::AffineTransform::scale (plan.scale).translated (plan.offsetX, plan.offsetY));

    // The logical size; the view lays itself out from the plan. A new plan at the same size
    // (the dock shown or hidden on the same screen) needs a layout of its own.
    const juce::Rectangle<int> bounds (0, 0, plan.width, plan.height);
    if (view.getBounds() == bounds)
    {
        if (changed)
            view.resized();
    }
    else
    {
        view.setBounds (bounds);
    }

    if (changed)
    {
        view.repaint();
        if (view.isShowing())
            view.grabKeyboardFocus();   // so Space stays the master switch
    }
}

void WindowRoot::paint (juce::Graphics& g)
{
    g.fillAll (brand::colour::window);
}
