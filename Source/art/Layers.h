#pragma once
#include "Contours.h"

/** The line art of ST Guitar's hardware, as the approved pictures draw it (`kit.out` in mockup/gtr/ui10.mjs, `hwKit.out` in
    hw.mjs): every line in a low tint of the part's colour (style::rest) with its own opacity, the same lines in the full
    colour at 0.55 x level, lit things (on, the value, the chosen one) in the colour mixed toward white over a blurred copy,
    soft halos round outlines, fills under the lines, more on top, text last.

    Build once per size (any coordinates: "art units", typically the pictures' own numbers), then paint every frame: the
    layers are drawn into images once per mapping and pixel scale, and painting only composites them with the level's
    opacity. Never rebuild per frame. Message thread (or a worker for building and render()). */
namespace stg::art
{

/** Window pixels per unit of the pictures' sources (1600 x 1018 frame drawn in a 1100 x 700 window). */
constexpr float kMockupUnit = 0.6875f;

/** A font as the pictures size text: `size` is the CSS font size (em), in art units. */
juce::Font font (float size, st::fonts::Weight = st::fonts::Weight::semibold, float tracking = 0.0f);

/** Gaussian-like blur (three box passes) of a premultiplied ARGB image, sigma in pixels. */
void blur (juce::Image&, float sigma);

/** One line of text with its baseline at y, anchored at x as SVG anchors it (left, horizontallyCentred or right), at
    fractional positions. */
void drawText (juce::Graphics&, const juce::String&, float x, float baseline, const juce::Font&, juce::Justification = juce::Justification::left);

class LineArt
{
public:
    LineArt() = default;
    explicit LineArt (juce::Colour c) : colour (c) {}

    /** The part's colour: of the colour layer, the glows and what is lit. Drops the images. */
    void setColour (juce::Colour);
    juce::Colour getColour() const noexcept { return colour; }
    /** Forgets everything added (and the images). */
    void clear();
    bool isEmpty() const noexcept { return ops.empty(); }

    // ---- building, in art units
    /** A line: in the colour's low tint at `opacity`, and the same in the full colour (shown at 0.55 x level). */
    void line (const juce::Path&, float opacity, float width = 1.0f);
    /** A glow in the colour round an outline, shown at level: `opacity` 0.26, 5 wide, blurred 8 for the pictures' halos. */
    void halo (const juce::Path&, float opacity = 0.26f, float width = 5.0f, float blurSigma = 8.0f);
    /** A fill under the lines. */
    void fill (const juce::Path&, juce::Colour, float opacity = 1.0f);
    void fill (const juce::Path&, const juce::ColourGradient&);
    /** A blurred fill under the lines (a shadow). */
    void shadow (const juce::Path&, juce::Colour, float blurSigma, juce::Point<float> offset = {});
    /** Something lit: the colour mixed toward white (0.18), over a blurred copy 3 wider. */
    void lit (const juce::Path&, float width = 1.6f);
    void litFill (const juce::Path&);
    /** Over the lines. */
    void top (const juce::Path&, juce::Colour, float opacity = 1.0f);
    void top (const juce::Path&, const juce::ColourGradient&);
    void topStroke (const juce::Path&, juce::Colour, float width);
    /** Text, last. `x, baseline` as SVG's text: anchored left, centre or right (Justification::left / horizontallyCentred / right). */
    void text (const juce::String&, float x, float baseline, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::left);

    /** Everything added, glows included, in art units. */
    juce::Rectangle<float> getBounds() const;

    // ---- showing
    /** How art units map to the component it is painted in (drops the images when it changes). */
    void setTransform (juce::AffineTransform);
    const juce::AffineTransform& getTransform() const noexcept { return transform; }
    /** The images cover at least this (art units; clear() forgets it): drawings with the same cover, one that holds the bounds of each,
        have images of the same size and can be laid into one (layInto). Drops the images when it changes. */
    void setCover (juce::Rectangle<float>);
    juce::Rectangle<float> getCover() const noexcept { return cover; }
    /** Draws the layers into images for a pixel scale, unless they are there already. paint() does this when needed. */
    void render (float pixelScale);
    bool isRenderedFor (float pixelScale) const noexcept;
    /** Composites: fills and the lines at rest, the colour layer at 0.55 x level (with the halos, which so read 0.26 x level), the lit
        layer at `lit`, then what is on top and the text. */
    void paint (juce::Graphics&, float level, float lit = 1.0f);
    /** Where there is something, at any level: 1 for each tile of the images (so many pixels wide and high) that isn't empty, row by row.
        Only after render(). */
    std::vector<juce::uint8> whereUsed (int tile) const;
    /** A drawing that is laid into a picture with others: with its colour once, or twice over each other. */
    struct Sheet { LineArt* drawing; bool twice = false; };
    /** A part of that picture (pixels) that is laid anew with one of them. */
    struct Part { int sheet; juce::Rectangle<int> area; };
    /** Lays what paint() shows of some drawings at a level (with all that is lit) into one picture that is as large as the images of each:
        part by part, the first drawing in place of what is there, the others over it. Only after render(). */
    static void layInto (juce::Image&, const std::vector<Sheet>&, float level, const std::vector<Part>& parts);
    /** An empty picture as large as the images. */
    juce::Image newImage() const;
    /** What the images cover (component pixels), their pixels per component pixel, and how often they have been rendered. */
    juce::Rectangle<int> getArea() const noexcept { return images.area; }
    float getImageScale() const noexcept { return images.scale; }
    juce::int64 getRenderings() const noexcept { return renderings; }
    /** Frees the images (they come back at the next paint). */
    void release();

    /** Shows the drawing only in part (fades at its ends, places cleared behind text): `paint` draws a mask into an empty
        image covering the drawing, in component coordinates through `toImage`; the drawing shows as much as the mask's
        alpha. Applied once when the images are rendered (setting it drops them). An empty function: no mask. */
    using Mask = std::function<void (juce::Image& mask, const juce::AffineTransform& toImage)>;
    void setMask (Mask);
    /** Bytes the images take. */
    size_t imageBytes() const noexcept;

private:
    enum class Layer { under, grey, glow, lit, top };
    struct Op
    {
        Layer layer = Layer::grey;
        enum class Kind { stroke, fill, gradient, text } kind = Kind::stroke;
        juce::Path path;
        juce::Colour paint;                       // explicit colour (fills, top, text); lines take theirs from the layer
        juce::ColourGradient gradient;
        float opacity = 1.0f, width = 1.0f, blur = 0.0f;
        juce::Point<float> offset;
        juce::String string;
        juce::Font typeface { juce::FontOptions() };
        juce::Justification justification { juce::Justification::left };
        float x = 0.0f, y = 0.0f;
    };
    std::vector<Op> ops;
    juce::Colour colour { juce::Colours::white };
    juce::AffineTransform transform;
    juce::Rectangle<float> cover;
    juce::int64 renderings = 0;
    Mask mask;

    struct Images
    {
        float scale = 0.0f;
        juce::Rectangle<int> area;                // component pixels the images cover
        juce::Image base, tinted, lit, over;        // the layers, kept only while something is lit at less than 1
        /** What shows at level 0 (base, lit, over) and what the colour adds over it (painted at the level): the four layers'
            result over any background, in two images. */
        juce::Image shown, added;
        juce::RectangleList<int> usedAdded;       // the parts of `added` (image pixels) with something in them (empty: all)
        bool layers = false;                      // the four layers are there
        /** `shown` with `added` at the last level painted. */
        juce::Image merged;
        int mergedLevel = -1;                     // 0..255
    } images;
    bool keepLayers = false;                      // paint has been asked for a lit amount below 1
    void combine();

    juce::Rectangle<float> opBounds (const Op&) const;
};

} // namespace stg::art
