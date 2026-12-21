#pragma once
#include <st_shell/st_shell.h>

/** The swirling lines of ST Guitar's hardware: contour fields, as in the approved pictures (`contours`, `sdRR`, `sdC` in
    docs/design/mockup/gtr/amp3.mjs). Pure maths, any thread. */
namespace stg::art
{

/** Signed distance to a rounded rectangle: negative inside, 0 on the edge, positive outside. */
float sdRoundRect (float px, float py, juce::Rectangle<float> box, float radius) noexcept;
/** Signed distance to a circle. */
float sdCircle (float px, float py, juce::Point<float> centre, float radius) noexcept;
/** Smooth minimum of signed distances: -k log sum exp (-d / k). Features closer than about k melt into one shape. */
float smoothMin (const float* distances, int count, float k) noexcept;
inline float smoothMin (std::initializer_list<float> d, float k) noexcept { return smoothMin (d.begin(), (int) d.size(), k); }

/** A shape the lines flow round (a knob, a window, a block of text): a circle or a rounded box. */
struct Feature
{
    enum class Kind { circle, box } kind = Kind::circle;
    juce::Rectangle<float> area;                 // circle: its bounding square
    float radius = 0.0f;                         // box: the corner radius

    static Feature circle (juce::Point<float> c, float r) { return { Kind::circle, juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c), r }; }
    static Feature box (juce::Rectangle<float> b, float r) { return { Kind::box, b, r }; }
    float distance (float x, float y) const noexcept
    {
        return kind == Kind::circle ? sdCircle (x, y, area.getCentre(), radius) : sdRoundRect (x, y, area, radius);
    }
};

/** The distance to the nearest of a few features, melted together (smoothMin with `k`). */
float featureDistance (const std::vector<Feature>&, float x, float y, float k) noexcept;

using Field = std::function<float (float x, float y)>;

struct ContourLine
{
    int index = 1;                               // 1..count, from the outline inwards
    float level = 0.0f;                          // 0..1 (k / (count + 1)) ^ exponent
    juce::Path path;
};

struct ContourOptions
{
    int count = 9;                               // lines between the outline and the features
    float step = 2.5f;                           // grid step, in the units of the box
    float exponent = 1.0f;                       // > 1: lines closer together near the outline
    bool smooth = true;                          // quadratic curves through the points (false: straight segments, as the pictures' sources)
};

/** Lines of equal "how far from the outline in towards the features" inside `box`. `inside` is the signed distance to the
    outline (negative inside), `features` the signed distance to what the lines flow round (negative inside it). The field is
    a / (a + b) with a = -inside, b = features; a line at each level, cut by marching squares (saddles by the cell's mean),
    chained into paths, every second point kept. Deterministic: the same input gives the same paths. */
std::vector<ContourLine> contours (juce::Rectangle<float> box, const Field& inside, const Field& features, const ContourOptions& = {});

} // namespace stg::art
