#pragma once
#include "PedalArt.h"
#include "AddPicker.h"

namespace stg
{

/** A dashed place to add something (a pedal to the board, an effect to the rack): a plus in a ring and its words. A click
    opens the pictures of what can be added (AddPicker). Drawn in the pictures' units. */
class AddPlace : public juce::Component, public juce::SettableTooltipClient
{
public:
    /** `wide`: the plus sits left of the words (the rack's); else above them (the board's). */
    AddPlace (const juce::String& text, const juce::String& tooltip, bool wide);
    /** The dashed box in the pictures' units, and how they map to the parent. */
    void place (juce::Rectangle<float> box, const juce::AffineTransform& toParent);
    juce::Rectangle<float> getBox() const noexcept { return box; }
    std::function<void()> onClick;
    void tick (double dt);

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent&) override { hover.setTarget (1.0f); }
    void mouseExit (const juce::MouseEvent&) override { hover.setTarget (0.0f); }
    void mouseUp (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    const juce::String text;
    const bool wide;
    juce::Rectangle<float> box;
    juce::AffineTransform mapping;           // pictures' units to local
    juce::Path dashes;
    st::Animated hover;
};

/** The pedal board (picture 1A): the board in grey lines (no glow) with a dark shadow under it, the pedals standing on it in
    a row, left to right in the order they play (`pedals` in the state), each in its colour and glowing with its level; the
    dashed place after the last one opens pictures of the others, two in a row, to add one at the end of the chain, the hint under the
    board says what to do. The board runs the whole width of the window and fades out at its edges, with whatever stands
    there. It keeps its size and the pedals their spacing: a row that is longer scrolls side to side on it (Shelf).

    Drag a pedal along the board to move it (the others make room, everything glides); right-click a pedal to take it off.
    Its footswitch, or a double-click on it, turns it on and off, its knobs are the pedal's parameters. */
class PedalsView : public ViewBase
{
public:
    PedalsView (StGuitarProcessor&, ViewState&);
    ~PedalsView() override;
    void tick (double dt) override;
    void shown (bool) override;
    bool closeTopmost() override;
    void release() override { board.release(); for (auto& u : pedals) u->release(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { shelf.scrollBy (w); }

    PedalUnit& getPedal (PedalId p) noexcept { return *pedals[(size_t) p]; }
    AddPlace& getAddPlace() noexcept { return addPlace; }
    /** The order on screen; while a pedal is dragged, the one it would be dropped into. */
    const BoardOrder& getShownOrder() const noexcept { return order; }

    // What the mouse does (and the tests): x is the pointer in this view's coordinates.
    void lift (PedalId, float x);
    void dragTo (float x);
    void drop();
    bool cancelDrag() override;
    bool isDragging() const noexcept { return lifted != PedalId::count; }
    /** The menu of a pedal (right-click). */
    juce::PopupMenu menuFor (PedalId);
    /** What the dashed place offers: what isn't there yet, in the order it is shown. */
    std::vector<PedalId> missing() const;
    AddPicker& getPicker() noexcept { return picker; }
    Shelf& getShelf() noexcept { return shelf; }
    void takeOff (PedalId);
    void add (PedalId);

    /** The pictures' geometry (their units): the board, the row of pedals and the place after them, the hint. */
    static constexpr float boardW = 1600.0f, boardY = 596.0f, boardH = 200.0f, boardZ = 24.0f;
    static constexpr float pedalTop = 300.0f, placeH = 400.0f, placeDrop = 52.0f, rowCentre = 800.0f, hintY = 902.0f;
    /** Between the pedals; the width of the place; how far in from the window's edges a row that scrolls begins and ends:
        where the fade is over. */
    static constexpr float gap = 50.0f, placeW = 230.0f, inset = 160.0f;

private:
    static constexpr int numPedals = (int) PedalId::count;
    art::LineArt board;
    Shelf shelf;                                            // holds the pedals and the place
    std::array<std::unique_ptr<PedalUnit>, (size_t) numPedals> pedals;
    std::array<st::Animated, (size_t) numPedals> glide, presence;
    std::array<float, (size_t) numPedals> lastLeft {};      // where a pedal was last (it fades out there when taken off)
    AddPlace addPlace;
    AddPicker picker;
    std::vector<AddPicker::Choice> choices();
    LiftShadow shadow;
    st::Animated placeGlide, placeWidth;
    BoardOrder order;
    PedalId lifted = PedalId::count;
    float liftX = 0.0f, liftGrab = 0.0f;                    // pictures' units, along the row (as if it were not scrolled)
    float pointer = 0.0f;                                   // where it is held (this view's x)
    bool placed = false;

    /** A row of pedals and the place after them (none once every pedal is on the board). */
    struct Row { float left = 0.0f, place = 0.0f, width = 0.0f; };
    static Row rowFor (const BoardOrder&) noexcept;
    /** The left edge of each pedal in an order (by kind), and the dashed place. */
    std::array<float, (size_t) numPedals> lefts (const BoardOrder&) const;
    juce::Range<float> placeFor (const BoardOrder&) const;
    void arrange (const BoardOrder&, bool animate);
    void layoutPedals();
    void buildBoard();
    static Shelf::Layout shelfLayout();
};

} // namespace stg
