#pragma once
#include "RackArt.h"
#include "PedalsView.h"

namespace stg
{

/** The rack (picture 1G): two grey rails (lines only, no glow) with holes in line with the units' screws, the units on them
    top to bottom in the order they play (`rack` in the state), each in its colour and glowing with its level; the dashed
    place under the last one opens pictures of the units that are not in the rack, to add one, the hint under it says what to do.

    Drag a unit by its ears to move it (the others make room, everything glides); double-click it to turn it on or off,
    right-click it to take it out. The rack keeps its size: units that don't fit are reached by scrolling up and down (Shelf). */
class EffectsView : public ViewBase
{
public:
    EffectsView (StGuitarProcessor&, ViewState&);
    ~EffectsView() override;
    void tick (double dt) override;
    void shown (bool) override;
    bool closeTopmost() override;
    void release() override { rails.release(); for (auto& u : units) u->release(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { shelf.scrollBy (w); }

    RackUnit& getUnit (RackId r) noexcept { return *units[(size_t) r]; }
    AddPlace& getAddPlace() noexcept { return addPlace; }
    /** The order on screen; while a unit is dragged, the one it would be dropped into. */
    const RackOrder& getShownOrder() const noexcept { return order; }

    // What the mouse does (and the tests): y is the pointer in this view's coordinates.
    void lift (RackId, float y);
    void dragTo (float y);
    void drop();
    bool cancelDrag() override;
    bool isDragging() const noexcept { return lifted != RackId::count; }
    juce::PopupMenu menuFor (RackId);
    /** What the dashed place offers: what isn't there yet, in the order it is shown. */
    std::vector<RackId> missing() const;
    AddPicker& getPicker() noexcept { return picker; }
    Shelf& getShelf() noexcept { return shelf; }
    void takeOut (RackId);
    void add (RackId);

    /** The pictures' geometry (their units): the rack, its rails, where the first unit goes and the pitch of the units (a
        multiple of the holes' pitch, so screws and holes line up), the hint. */
    static constexpr float rackX = 300.0f, rackW = 1000.0f, railTop = 220.0f, railBottom = 866.0f, holePitch = 22.0f;
    static constexpr float firstTop = 236.0f, pitch = 176.0f, placeH = 64.0f, hintY = 930.0f;

private:
    static constexpr int numUnits = (int) RackId::count;
    art::LineArt rails;
    Shelf shelf;                                            // holds the units and the place
    std::array<std::unique_ptr<RackUnit>, (size_t) numUnits> units;
    std::array<st::Animated, (size_t) numUnits> glide, presence;
    std::array<float, (size_t) numUnits> lastTop {};
    AddPlace addPlace;
    AddPicker picker;
    std::vector<AddPicker::Choice> choices();
    LiftShadow shadow;
    st::Animated placeGlide;
    RackOrder order;
    RackId lifted = RackId::count;
    float liftY = 0.0f, liftGrab = 0.0f;                    // pictures' units, down the row (as if it were not scrolled)
    float pointer = 0.0f;                                   // where it is held (this view's y)
    bool placed = false;

    std::array<float, (size_t) numUnits> tops (const RackOrder&) const;
    float placeTop (const RackOrder& o) const { return firstTop + (float) o.size * pitch; }
    void arrange (const RackOrder&, bool animate);
    void layoutUnits();
    void buildRails();
    void paintHint (juce::Graphics&) const;
    static Shelf::Layout shelfLayout();
};

} // namespace stg
