#pragma once
#include "Layers.h"

namespace stg::art
{

/** Drawings that move a little without being drawn again: the pictures of a few LineArts are laid into one, and that is shown bent by a
    field that changes slowly. Message thread. */
class Drift
{
public:
    /** What moves how, in art units. */
    struct Motion
    {
        /** How freely what is at a point moves, across and down (0: not at all .. 1). Asked once per size: it may take its time. */
        std::function<juce::Point<float> (juce::Point<float>)> loose;
        /** How far that has gone at a time (seconds). Asked for every new picture, at a coarse grid of points. */
        std::function<juce::Point<float> (juce::Point<float>, double)> sway;
    };
    void setMotion (Motion);

    /** Time passes; it gets going gently and glides to a stop, where it is, when it is not wanted any more. True when there is a new
        picture to show: some 30 times a second, which is plenty for something this slow, and never while it stands still. */
    bool tick (double dt, bool wanted);
    /** How long it has moved (seconds). */
    double getTime() const noexcept { return time; }

    /** Paints the drawings, the first at the bottom, at a level (as LineArt::paint does) and as far as they have moved. They have the
        same transform and the same cover (LineArt::setCover). */
    void paint (juce::Graphics&, std::initializer_list<LineArt*>, float level);
    /** Frees the images (they come back at the next paint). */
    void release();
    size_t imageBytes() const noexcept;

    /** The part of a slow turn (0..1) that `seconds` is at. */
    static float turn (double seconds, double period) noexcept { const double t = seconds / period; return (float) (t - std::floor (t)); }

private:
    using P = juce::Point<float>;
    Motion motion;
    st::Animated speed;                           // 0: stands still .. 1
    double time = 0.0;                            // of the movement, at the picture that shows
    double ahead = 0.0, since = 0.0;              // what has passed since that one: of the movement, of the clock

    juce::Image lines, bent;                      // the drawings laid together; the same, bent
    int linesLevel = -1;                          // 0..255
    juce::int64 linesOf = -1;                     // which renderings of the drawings they show
    double bentAt = -1.0;

    /** The grid the field is asked at, over the images: a point every `cell` pixels. */
    int cell = 0, columns = 0, rows = 0;
    float unit = 1.0f;                            // image pixels per art unit
    std::vector<P> at, looseness, moved;          // art units; 0..1; image pixels
    void layGrid (const LineArt&);
    void bend();
};

} // namespace stg::art
