#pragma once
#include "PedalKit.h"

namespace stg
{

/** What opens from a dashed place: pictures of what can be added, as they look on the board or in the rack, without names,
    in rows that scroll. The one under the pointer glows; a click adds it and closes the picker, Esc (closeIfOpen) or a click
    beside it just closes it.

    A child of its view, as large as the view (what lies beside the panel is where a click closes it). The pictures are taken
    of the view's own hardware each time it opens (so the knobs stand as they will), one per frame, easing in. */
class AddPicker : public juce::Component
{
public:
    struct Choice
    {
        Hardware* look = nullptr;
        juce::Rectangle<float> body;                // what to show of it: its body in art units (its glow lies outside)
        juce::String title, description;            // for screen readers; never drawn
        std::function<void()> pick;
    };
    struct Layout
    {
        int columns = 1;
        float size = 0.5f;                          // of the hardware as the view shows it
        int cellWidth = 100, cellHeight = 100, maxHeight = 480;
        juce::String nothingLeft;                   // said when there is nothing to add
    };

    explicit AddPicker (Layout);
    ~AddPicker() override;

    /** Opens at the place `from` (the view's coordinates): under it where there is room, else over it. */
    void open (std::vector<Choice>, juce::Rectangle<int> from);
    /** Other choices while it is open (undo, a preset). */
    void setChoices (std::vector<Choice>);
    void close();
    /** Whether there was something to close. */
    bool closeIfOpen() { const bool was = isOpened; if (was) close(); return was; }
    /** Closes at once (its view goes). */
    void dismiss();
    bool isOpen() const noexcept { return isOpened; }
    void tick (double dt);

    /** For the tests: the panel, and the pictures in it (`panel` coordinates within the scrolled content). */
    juce::Rectangle<int> getPanelBounds() const;
    int getNumChoices() const noexcept { return (int) items.size(); }
    juce::Component& getChoice (int i) noexcept;
    bool hasPicture (int i) const noexcept;
    juce::Viewport& getScroller() noexcept { return scroller; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { close(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}      // not what is behind it

private:
    class Item;
    /** The box: its frame, the scrolled pictures, which fade out where they go on beyond it. */
    struct Panel : public juce::Component
    {
        explicit Panel (AddPicker& p) : owner (p) {}
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        bool hitTest (int x, int y) override { return getLocalBounds().reduced (margin).contains (x, y); }
        void mouseDown (const juce::MouseEvent&) override {}
        AddPicker& owner;
        CachedPicture frame;
    };
    struct Scroller : public juce::Viewport
    {
        std::function<void()> onScroll;
        void visibleAreaChanged (const juce::Rectangle<int>&) override { if (onScroll) onScroll(); }
    };

    static constexpr int margin = 26, pad = 14, bar = 9;        // room for the shadow; inside the box; the scroll bar
    const Layout layout;
    Panel panel { *this };
    Scroller scroller;
    juce::Component content;
    std::vector<std::unique_ptr<Item>> items;
    juce::Rectangle<int> place;
    st::Animated presence;
    bool isOpened = false;
    float pixelScale = 0.0f;                                    // of the last paint; the pictures are taken for it

    void arrange();
    void choose (const Item&);
};

} // namespace stg
