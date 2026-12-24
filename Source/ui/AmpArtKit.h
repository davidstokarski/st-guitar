#pragma once
#include "AmpArt.h"
#include "Style.h"

/** What the heads' and cabs' drawings share; for the newer heads a window over a plate with the controls, and the pieces on that plate that look the
    same on all of them. */
namespace stg::art
{

/** The front's two parts: the window, and under it the plate with the controls. */
struct HeadFront
{
    juce::Rectangle<float> window, plate;
    explicit HeadFront (const StackGeometry& s)
    {
        const float split = s.ky - 21.0f;
        window = { s.fx0, s.gy0, s.fw, split - 3.5f - s.gy0 };
        plate = { s.fx0, split, s.fw, s.py1 + 3.5f - split };
    }
};

/** What of a path lies above `yMax` (flattened finely). A closed outline cut open at the bottom stays one piece, so it still
    fills as the shape's top part. */
juce::Path cutBelow (const juce::Path&, float yMax);
/** The top of a box seen from a little above: its front edge is the front's top edge, its back edge further up and a touch
    narrower, a few lines across it. Returns its outline to fill. */
juce::Path topFace (LineArt&, float x, float y, float w, float depth, float inset, float lineWidth, float yMax);

inline juce::Path between (juce::Point<float> a, juce::Point<float> b) { return segment (a.x, a.y, b.x, b.y); }

/** The parts of a run of points that `shown` keeps. */
template <typename PointAt, typename Shown>
juce::Path keptLine (int steps, PointAt&& at, Shown&& shown)
{
    juce::Path p;
    bool drawing = false;
    for (int i = 0; i <= steps; ++i)
    {
        const juce::Point<float> q = at ((float) i / (float) steps);
        const bool in = shown (q);
        if (in) { if (drawing) p.lineTo (q); else p.startNewSubPath (q); }
        drawing = in;
    }
    return p;
}

/** The marks round a knob: 0 .. 10, longer at the ends and the middle. */
inline void knobScale (LineArt& a, juce::Point<float> c, float r, float lw)
{
    for (int i = 0; i <= 10; ++i)
    {
        const float an = knobAngle ((float) i / 10.0f);
        a.line (between (polar (c.x, c.y, r + 3.4f, an), polar (c.x, c.y, r + (i % 5 == 0 ? 6.0f : 4.7f), an)), i % 5 == 0 ? 0.6f : 0.32f, lw);
    }
}

inline void jackSocket (LineArt& a, juce::Point<float> c, float lw)
{
    const float x = c.x, y = c.y, fy = y + 1.8f;
    a.line (hexagon (x, y, 7.0f), 0.6f, lw);
    a.line (circle (x, fy, 4.4f), 0.85f, lw);
    a.line (circle (x, fy, 2.6f), 0.5f, lw);
    a.line (circle (x, fy, 1.2f), 0.3f, lw);
}

/** The names on the heads. */
inline juce::Font captionFont() { return font (4.7f, st::fonts::Weight::medium, 0.1f); }
/** Letters engraved round the bottom of a control at radius R, standing towards its middle (centred under it). */
juce::Path underText (float x, float y, float R, const juce::String&, const juce::Font&);
/** The line under the controls on a plate that the names stand on. */
constexpr float plateBaseline = 20.6f;

/** The names on the plate, all on one line; a jack's above it, the cable hangs below. */
inline void plateCaptions (LineArt& a, const std::vector<AmpArt::Control>& panel, juce::Colour ink)
{
    for (auto& c : panel)
        if (c.caption.isNotEmpty())
            a.text (c.caption.toUpperCase(), c.centre.x, c.centre.y + (c.kind == AmpArt::Control::Kind::jack ? -10.0f : plateBaseline),
                    captionFont(), ink, juce::Justification::horizontallyCentred);
}

inline void lampLight (LineArt& a, juce::Point<float> c, float r, juce::Colour colour)
{
    a.setColour (colour);
    const auto bright = style::hot (colour, 0.25f);
    juce::ColourGradient light (bright.withAlpha (0.85f), c.x, c.y, bright.withAlpha (0.0f), c.x + r, c.y, true);
    light.addColour (0.35, bright.withAlpha (0.32f));
    a.top (circle (c.x, c.y, r), light);
}

} // namespace stg::art
