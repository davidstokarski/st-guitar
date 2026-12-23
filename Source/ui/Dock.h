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
    With the pointer on it, it opens to a larger one with the names under the pictures; the picture under the pointer lights up,
    and nothing moves while the pointer goes along it. It stays open while the pointer is on it, on a narrow margin round it, or
    in a menu opened from it, and closes `linger` after the pointer has gone; coming back before that keeps it open.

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
    /** Closed at once: its view is no longer shown. */
    void close();
    /** How far it is open (0..1, eased), and where things are now (this component's coordinates). */
    float getOpen() const noexcept;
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
    /** Seconds: on it before it opens (so that crossing it doesn't), opening, gone before it closes, closing. */
    static constexpr double intent = 0.05, opening = 0.24, linger = 0.65, closing = 0.32;

private:
    struct Placed { float x = 0.0f, width = 0.0f; };
    struct Arrangement
    {
        juce::Rectangle<float> strip;                           // pictures' units, as everything here
        float ground = 0.0f, scale = 1.0f;                      // what the pictures stand on, and their size
        std::vector<Placed> items;
    };
    std::vector<Item> items;
    Arrangement now;
    juce::AffineTransform toLocal;
    std::vector<st::Animated> lit;                              // each picture under the pointer
    float phase = 0.0f;                                         // 0 closed .. 1 open, steady in time (getOpen eases it)
    bool wanted = false, inside = false;
    double since = 0.0;                                         // seconds the pointer has been on it, or gone
    juce::Point<float> pointer, entered;                        // this component's coordinates
    int aimedAt = -1;                                           // what the pointer came in on
    double still = 0.0;                                         // seconds the pointer has rested

    Arrangement arrange (float open) const;
    juce::Rectangle<float> zone() const;
    int itemToPick (juce::Point<float>) const;
    void update();
    float tallest() const noexcept;
};

} // namespace stg
