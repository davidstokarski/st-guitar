#pragma once
#include "AmpControls.h"
#include "Style.h"
#include "../art/Kit.h"

namespace stg
{

/** A small line drawing for the dock, round x = 0, standing on y = 0, in the pictures' units at full size. It is stroked at
    whatever size the dock has it, so its lines stay thin while it grows. */
struct DockPicture
{
    struct Line { juce::Path path; float opacity = 1.0f, width = 1.0f; };
    std::vector<Line> lines;
    juce::Path outline;                                         // filled with `face`, under the lines
    juce::Colour face;
    juce::Point<float> size;
    void line (const juce::Path& p, float opacity, float width = 1.0f) { lines.push_back ({ p, opacity, width }); }

    static DockPicture of (AmpModel);
    static DockPicture of (CabModel);
};

/** The dock at the foot of the Amp and the Cab view: a slim strip with a small picture of everything there is to choose from.
    With the pointer on it, it grows, the names come up under the pictures, and those near the pointer swell, the one under it
    the most, while the row makes room to both sides so that what is under the pointer stays there. It shrinks again a moment
    after the pointer has gone.

    A click picks. What is picked is lit over a dot in its colour, or over a mark of its own (the Cab view's L and R while its
    sides have different cabs). A child of its view, over everything else there; what lies beside the strip stays clickable. */
class Dock : public juce::Component, public juce::TooltipClient
{
public:
    Dock();
    ~Dock() override;

    struct Item
    {
        DockPicture picture;
        juce::String name, voice;
        juce::Colour colour;
        std::unique_ptr<HotSpot> spot;                          // what a click, a right-click and a Cmd-click on it do
        bool chosen = false;
        juce::String mark;
    };
    HotSpot& add (DockPicture, const juce::String& name, const juce::String& voice, juce::Colour, std::unique_ptr<HotSpot>);
    void setChosen (int item, bool chosen, const juce::String& mark = {});
    /** From the pictures' units to the view. */
    void place (const juce::AffineTransform& mockupToView);
    void tick (double dt);

    int size() const noexcept { return (int) items.size(); }
    HotSpot& getSpot (int i) const noexcept { return *items[(size_t) i].spot; }
    const Item& getItem (int i) const noexcept { return items[(size_t) i]; }
    /** How far it is open (0..1, eased), and where things are now (this component's coordinates). */
    float getOpen() const noexcept { return open.current; }
    juce::Rectangle<float> getStrip() const { return now.strip.transformedBy (toLocal); }
    juce::Rectangle<float> getPictureBounds (int item) const;
    /** The item at a point, or -1. */
    int itemAt (juce::Point<float>) const;

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}      // not what is behind it
    juce::String getTooltip() override;

    /** The strip's foot and its height at rest (pictures' units), for the views to keep clear. */
    static constexpr float foot = 963.0f, restHeight = 50.0f;

private:
    struct Placed { float x = 0.0f, width = 0.0f, scale = 1.0f; };
    struct Arrangement
    {
        juce::Rectangle<float> strip;                           // pictures' units, as everything here
        float ground = 0.0f;                                    // what the pictures stand on
        std::vector<Placed> items;
    };
    std::vector<Item> items;
    Arrangement now;
    juce::AffineTransform toLocal;
    st::Animated open, near;                                    // the strip's growth, and how much the pointer swells what it is near
    juce::Point<float> pointer;                                 // this component's coordinates
    bool inside = false;
    double away = 1.0;                                          // seconds since the pointer left

    Arrangement arrange() const;
    void update();
    float tallest() const noexcept;
};

} // namespace stg
