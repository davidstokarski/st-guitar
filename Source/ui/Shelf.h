#pragma once
#include "ViewBase.h"

namespace stg
{

/** What the pedals or the rack units stand on, scrolling: the board and the rack keep their size and the hardware its
    spacing; what doesn't fit is reached by scrolling along (the board side to side, the rack up and down) with the wheel, the
    trackpad or the bar beside it. Where there is more, the hardware fades out into what is behind it.

    As large as its view and in the same coordinates; the hardware is its children. It holds how far they are scrolled
    (`getPosition()`, pixels), the view places them by it. */
class Shelf : public juce::Component
{
public:
    enum class Axis { across, down };
    struct Layout
    {
        Axis axis = Axis::across;
        /** Between these (along the axis) the hardware shows; `band` is where it is the other way (all it may cover). */
        juce::Range<int> window, band;
        juce::Rectangle<int> bar;
        int ramp = 34;                              // over which the hardware fades at an end
        bool alwaysFades = false;                   // the ends fade whether or not there is more (they fade what it stands on, too)
    };
    /** `behind` draws the view behind the hardware, in the view's coordinates (what it fades into). */
    Shelf (Layout, std::function<void (juce::Graphics&)> behind);

    /** How far it can scroll (pixels; 0 = everything fits). Where it is glides back into that. */
    void setReach (float);
    float getReach() const noexcept { return reach; }
    float getPosition() const noexcept { return position.current; }
    /** Goes there: at once, or gliding. */
    void goTo (float, bool animate);
    /** Scrolls as little as it takes to show from..to (coordinates as if it were not scrolled). */
    void reveal (float from, float to);
    /** While something is held near an end (`at`: along the axis): scrolls that way. */
    void pull (float at, double dt);
    /** Once per frame; true when the position changed since the last one. */
    bool tick (double dt);

    /** A wheel over a control on the hardware: true (and scrolled) when it is meant for the shelf: along the board, or going on
        from a scroll that began beside the control. */
    bool takesWheel (const juce::MouseWheelDetails&);
    void scrollBy (const juce::MouseWheelDetails&);

    bool hitTest (int x, int y) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { scrollBy (w); }
    void paintOverChildren (juce::Graphics&) override;
    void resized() override { bar.setBounds (layout.bar); }

private:
    /** Where in the row it is; drag it. */
    struct Bar : public juce::Component
    {
        explicit Bar (Shelf& s) : shelf (s) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        juce::Rectangle<float> thumb() const;
        float along (juce::Point<float> p) const { return shelf.layout.axis == Axis::across ? p.x : p.y; }
        Shelf& shelf;
        float grab = 0.0f;
    };

    const Layout layout;
    const std::function<void (juce::Graphics&)> behind;
    Bar bar { *this };
    st::Animated position, barShown;
    float reach = 0.0f, last = 0.0f;
    double sinceWheel = 10.0;
    std::array<juce::Image, 2> ends;                    // what is behind, solid outside the window, clearing over the ramp
    float endScale = 0.0f;
    juce::Rectangle<int> endArea (int end) const;
    void renderEnds (float scale);
};

} // namespace stg
