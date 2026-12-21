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

/** Multiplies the alpha of an image's rows between `y0` (full) and `y1` (gone) by a ramp, and clears the rows below. y in
    image pixels. */
void fadeRows (juce::Image&, float y0, float y1);
/** Multiplies every pixel by columns[x] * rows[y] (sizes of the image; 1 keeps, 0 clears). */
void mask (juce::Image&, const std::vector<float>& columns, const std::vector<float>& rows);

/** Something drawn once into an image and put down where it belongs each frame (blurred when `sigma` > 0): render(), then
    draw(). Give it an area of whole pixels and the pixel scale of the screen to put it down without resampling.
    Drawing an image at less than full opacity is many times slower than at full, so for an opacity below 1 (a glow that
    follows the level) it keeps a copy multiplied by the opacity, in steps of 1/48, and puts that down at full. */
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
    void clear() { image = {}; copy = {}; step = -1; }

private:
    mutable juce::Image copy;
    mutable int step = -1;
};

/** A drawing along lines across an area (the curve, its glow), kept as tiles of image that each cover only the rows the
    lines pass through in their columns: cheap to put down every frame, drawn again only when the lines change. */
struct Tiles
{
    struct Tile
    {
        juce::Image image;                       // what is put down: `width` wide (the margins cut off after `post`)
        juce::Rectangle<int> area;               // where it goes (component pixels)
        std::vector<std::vector<juce::Point<float>>> seen;   // the points of each line it was drawn from
    };
    std::vector<Tile> tiles;                     // one for each column of `width`; empty where nothing passes
    float scale = 1.0f;
    int width = 64, margin = 12;

    /** `lines`: points in component coordinates, sorted by x, at the same x each time. Each tile is `tileWidth` wide and is
        drawn `margin` beyond what the lines cover. `paint` draws a tile (component coordinates; `x0, x1` the columns it
        covers, margins included), `post` works on its image afterwards (blur, more lines, fades; `area` its place, margins
        included). A tile whose lines did not move since the last time is kept as it was. Returns the tiles drawn again. */
    int render (juce::Rectangle<int> bounds, float pixelScale, int tileWidth, int tileMargin,
                const std::vector<const std::vector<juce::Point<float>>*>& lines,
                const std::function<void (juce::Graphics&, float x0, float x1)>& paint,
                const std::function<void (juce::Image&, juce::Rectangle<int> area)>& post);
    void draw (juce::Graphics&, float opacity) const;
    void clear() { tiles.clear(); }

private:
    juce::Rectangle<int> lastBounds;
    size_t lastLines = 0;
};

/** The part of a line (points sorted by x) between x0 and x1, with one point more on each side. */
juce::Path section (const std::vector<juce::Point<float>>&, float x0, float x1);

} // namespace stg::eqart
