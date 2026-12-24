#pragma once
#include "Layers.h"

namespace stg::art
{

/** Drawings that move a little without being drawn again: the pictures of a few LineArts are laid into one, and that is shown bent by a
    field that changes slowly. Only where there is something to see, and only what moves is bent. Message thread. */
class Drift
{
public:
    /** What moves how, in art units. All of it is asked once per size and may take its time; a new picture doesn't ask again. What moves
        along one axis only takes about half as long as what moves both ways, and what stands still next to nothing. */
    struct Wave
    {
        double period;                                                  // seconds; it runs to where the phase grows, below 0 the other way
        std::function<juce::Point<float> (juce::Point<float>)> reach;   // how far it takes what is at a point, across and down
        std::function<float (juce::Point<float>)> phase;                // where in the wave the point is (turns)
    };
    struct Motion
    {
        /** How freely what is at a point moves, across and down (0: not at all .. 1). */
        std::function<juce::Point<float> (juce::Point<float>)> loose;
        std::vector<Wave> waves;                                        // a point goes as far as they say together
    };
    void setMotion (Motion);

    /** Time passes; it gets going gently and glides to a stop, where it is, when it is not wanted any more. True when there is a new
        picture to show: some 30 times a second, which is plenty for something this slow, and never while it stands still. */
    bool tick (double dt, bool wanted);
    /** How long it has moved (seconds). */
    double getTime() const noexcept { return time; }

    /** Paints the drawings, the first at the bottom, at a level (as LineArt::paint does) and as far as they have moved: not at all without
        a motion. They have the same transform and the same cover (LineArt::setCover); empty ones are left out. */
    void paint (juce::Graphics&, std::vector<LineArt::Sheet>, float level);
    /** Frees the images (they come back at the next paint). */
    void release();
    size_t imageBytes() const noexcept;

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

    /** The grid the field is known at, over the images: a point every `cell` pixels. */
    int cell = 0, columns = 0, rows = 0;
    struct Swing { P sine, cosine; };             // what a wave adds: sine x cos (its angle at the time) - cosine x sin (the same)
    std::vector<Swing> swings;                    // image pixels; the points of the first wave, of the second ..
    std::vector<P> moved;                         // image pixels
    /** Cells side by side with something to see in them, now or when it has moved there: whether it moves, along which axis, and whether
        it could reach beyond the images. */
    enum class How { still, across, down, both, edge };
    struct Run { int row, from, to; How how; };
    std::vector<Run> runs;
    std::vector<LineArt::Part> drawn;             // where the drawings themselves are not empty
    /** Asks the motion all it has to say. How far each point can get, at most (image pixels). */
    std::vector<P> layGrid (const LineArt&);
    void findParts (const std::vector<LineArt::Sheet>&, const std::vector<P>& far);
    void bend();
};

} // namespace stg::art
