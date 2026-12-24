#pragma once
#include "Style.h"
#include "../art/Kit.h"

/** Small drawing helpers of the EQ view (picture 1F, mockup/gtr/eq.mjs): its line icons, smooth curves through samples,
    images made once and composited. */
namespace stg::eqart
{

/** The line icons of the pictures (mockup/lib.mjs `ic`), each in a 20 x 20 box. */
enum class Icon { power, dynamics, listen, left, right, split, close, pen, bars };
juce::Path iconPath (Icon);
/** An icon centred on `centre`, `size` = the width of its 20-unit box, stroked `width` wide (all in the units of `g`). */
void drawIcon (juce::Graphics&, Icon, juce::Point<float> centre, float size, juce::Colour, float width);

/** A smooth path through points (Catmull-Rom with tension 0.5, as `smooth` in the pictures' sources). */
juce::Path smooth (const std::vector<juce::Point<float>>&);
/** Straight segments through points. */
juce::Path polyline (const std::vector<juce::Point<float>>&);

/** An image at a part of its opacity. Drawing one at less than full opacity is many times slower than at full, so a glow that
    follows the level keeps a copy multiplied by it, in steps of 1/48, and that is put down at full. */
struct Faded
{
    /** The image itself at full opacity. `top`: another one as large that goes over it. */
    const juce::Image& of (const juce::Image&, float opacity, const juce::Image& top = {}, float topOpacity = 0.0f);
    void clear() { copy = {}; step = topStep = -1; }

private:
    juce::Image copy;
    int step = -1, topStep = -1;
};

/** Something drawn once into an image and put down where it belongs each frame (blurred when `sigma` > 0): render(), then
    draw(). Give it an area of whole pixels and the pixel scale of the screen to put it down without resampling. */
struct SoftLayer
{
    juce::Image image;
    juce::Rectangle<float> area;                 // in the units of the graphics it is drawn into
    float scale = 0.0f;                          // image pixels per unit
    /** Draws `paint` (in the units of `area`) into an image of `pixelsPerUnit`, then blurs it by `sigma` units. */
    void render (juce::Rectangle<float> area, float pixelsPerUnit, float sigma, const std::function<void (juce::Graphics&)>& paint);
    /** Takes an image drawn elsewhere. */
    void set (juce::Image, juce::Rectangle<float> area, float pixelsPerUnit);
    void draw (juce::Graphics&, float opacity) const;
    /** With another one of the same place over it, in one go. */
    void draw (juce::Graphics&, float opacity, const SoftLayer& over, float overOpacity) const;
    void clear() { image = {}; faded.clear(); }

private:
    mutable Faded faded;
};

/** A drawing along lines across an area (the curve with its glow), kept as tiles of image that each cover only the rows the
    lines pass through in their columns: cheap to put down every frame, drawn again only when the lines change. They have the
    screen's own pixels: a tile that must be resampled takes longer to put down than ten that need not. */
struct Tiles
{
    struct Tile
    {
        juce::Image image;                       // empty where nothing passes
        juce::Rectangle<int> area;               // where it goes
        std::vector<std::vector<juce::Point<float>>> seen;   // the points of each line it was drawn from
        mutable Faded faded;
    };
    std::vector<Tile> tiles;                     // one for each column of `width`
    float scale = 1.0f;                          // the screen's pixels to one of the component
    juce::Point<float> phase;                    // where the component's corner falls between two of them (raster::pixelPhase)
    int width = 96, margin = 24;

    /** Everything in the screen's pixels from the component's corner, `phase` included. `lines`: points sorted by x, at the
        same x each time. A tile covers the rows its lines pass (those `margin` beside it too, which may shine in) and `margin`
        above and below. `paint` writes one that is empty; `area` is its place. A tile whose lines did not move since the last
        time is kept as it was. Returns how many were drawn again. */
    int render (juce::Rectangle<int> bounds, float pixelScale, juce::Point<float> pixelPhase, int tileWidth, int tileMargin,
                const std::vector<const std::vector<juce::Point<float>>*>& lines,
                const std::function<void (juce::Image::BitmapData&, juce::Rectangle<int> area)>& paint);
    void draw (juce::Graphics&, float opacity) const;
    void clear() { tiles.clear(); }

private:
    juce::Rectangle<int> lastBounds;
    size_t lastLines = 0;
};

/** Lays one premultiplied image over another at a place in it, at an opacity per column and per row of the lower one. */
void layOver (juce::Image::BitmapData& to, const juce::Image::BitmapData& from, juce::Point<int> at, const std::vector<float>& across, const std::vector<float>& down);
/** Clears what lies outside of the round corners of a box (the image's pixels). */
void cutCorners (juce::Image::BitmapData&, juce::Rectangle<float> box, float radius);
/** Lays a small premultiplied image (a glow, soft anyway) over a larger one, smoothly between its pixels: pixel (x, y) of the
    larger one lies at `from` + (x, y) * `step` of the small one, whole numbers being its pixels' centres. `down`: opacity per row. */
void layEnlarged (juce::Image::BitmapData& to, const juce::Image::BitmapData& small, juce::Point<float> from, float step, const std::vector<float>& down);

} // namespace stg::eqart
