#pragma once
#include "../art/Kit.h"
#include "../art/Drift.h"
#include "../dsp/Settings.h"

namespace stg::art
{

/** The numbers of the stack, the head standing on its cab (`stack` in docs/design/mockup/gtr/amp5.mjs), in the pictures' units.
    A 4x12 is about as tall as it is wide; a 2x12, its two speakers side by side, is as wide and a little over half as tall;
    next to a 4x12 it stands on its side, as tall as that and a little over half as wide. */
struct StackGeometry
{
    enum class Shape { tall, low, uprightLeft, uprightRight };     // a 4x12; a 2x12; a 2x12 on its side, on the left or the right
    Shape shape = Shape::tall;
    float cx = 800.0f, floor = 956.0f, hw = 480.0f;           // where it stands, how wide the head is
    float hh = 0, cw = 0, ch = 0, cabX = 0;                    // head height, cab width, height and middle
    float cx0 = 0, cy0 = 0, hx = 0, hy = 0, hb = 0;            // the cab's and the head's top left, the head's foot
    float fx0 = 0, fw = 0, gy0 = 0, py1 = 0, ky = 0;           // the head's front, its row of controls
    float gx = 0, gyc = 0, gw = 0, ghh = 0;                    // the cab's grille
    float speakerRadius = 0;
    std::array<juce::Point<float>, 4> speakers {};             // upper left, upper right, lower left, lower right; a 2x12
                                                               // has one to a column (upright: to a row), at both of its places
    static constexpr float topCab = 30.0f, topHead = 22.0f, knobRadius = 7.4f;

    static StackGeometry make (float cx, float floor, float hw, Shape);
    bool isUpright() const noexcept { return shape == Shape::uprightLeft || shape == Shape::uprightRight; }
    static bool isTwo (CabModel c) noexcept { return c == CabModel::chime2x12 || c == CabModel::glass2x12; }
    /** x of a control along the front (the pictures number them 0 .. 462). */
    float along (float v) const noexcept { return fx0 + fw * v / 462.0f; }
    /** The head with its top and handle; the cab with its top and feet. */
    juce::Rectangle<float> head() const;
    juce::Rectangle<float> cab() const;
    /** The basket's rim: a mic at position 1 sits on it. */
    float rim() const noexcept { return speakerRadius + 6.0f; }
};

/** The stack of pictures 1B - 1E: the head (its top with the handle, the front seen a little from above with lines that
    flow round its controls, the controls drawn in lines with engraved names) on its cab (top, corners, grille
    and speakers, each cab with its own front), the cable from the input over the cab's top down to the floor, and on the Cab view the two mics
    with their L / R tags. The cab can be split down the middle by a wavy line, each half its side's cab (1D).

    Built once per size (build()): the big drawings are LineArts rendered once and only composited afterwards. What moves
    (a knob's pointer, a switch, a lamp's light, the cable, a mic) lives in a small LineArt of its own, rebuilt only when its
    value changes. Everything glows with a level: the head with the amp's, each half of the cab and each mic with its side's.
    The lines on the head's front move a little while the amp plays (tick()): each head in its own way, the things among them stay
    where they are. */
class AmpArt
{
public:
    struct Options
    {
        float cx = 800.0f, floor = 956.0f, hw = 480.0f;       // pictures' units
        /** Line widths are multiplied by this (LineArt strokes in pixels: lines are as thin at any size already). */
        float lineScale = 1.0f;
        /** Nothing of the cab and the cable below this (pictures' units): the Amp view shows only the cab's top. */
        float cutBelow = 1.0e6f;
        bool mics = true;
        /** The head stays where it stands on a 4x12, whatever cab is under it (a lower one ends higher up); otherwise the
            cabs stand on the floor and the head on them. */
        bool headStays = false;
    };

    /** A control on the head's front, as the views bind it. */
    struct Control
    {
        enum class Kind { knob, toggle, jack, lamp, rocker } kind = Kind::knob;
        juce::String paramId;                                  // empty for the lamps
        juce::Point<float> centre;
        float radius = 8.0f;                                   // what can be hit (pictures' units)
        juce::String caption;
        float value = 0.0f;                                    // a jack: the input it is (plain value of amp_input)
        float size = 0.0f;                                     // a knob: the radius it is drawn with
    };

    /** One side's mic on the cab. */
    struct Mic
    {
        MicModel model = MicModel::dynamic57;
        int speaker = 0;
        float position = 0.22f;                                // 0 = the cap's centre .. 1 = the rim
        float angle = 37.0f;                                   // where round the speaker it is (degrees, clockwise from up)
        juce::Colour colour;                                   // its side's
        bool hot = false;                                      // under the mouse or dragged
        bool operator== (const Mic& o) const noexcept
        {
            return model == o.model && speaker == o.speaker && juce::approximatelyEqual (position, o.position)
                && juce::approximatelyEqual (angle, o.angle) && colour == o.colour && hot == o.hot;
        }
    };

    struct Levels
    {
        float amp = 0.0f;                                      // the head's glow
        std::array<float, 2> sides { 0.0f, 0.0f };             // the cab's halves and the mics
        float lamp = 1.0f;                                     // the lamps' light
        std::array<float, 2> micAlpha { 1.0f, 1.0f };          // a mic whose side is off fades
    };

    AmpArt();
    void build (const Options&);
    const Options& options() const noexcept { return opts; }
    /** The head, and the cabs under it as one. */
    const StackGeometry& geometry() const noexcept { return geo; }
    /** A side's cab. */
    const StackGeometry& cabGeometry (int side) const noexcept { return cabGeo[(size_t) side]; }
    const std::vector<Control>& controls() const noexcept { return panel; }
    /** What a model's front has on it, and where. */
    static std::vector<Control> layout (AmpModel, const StackGeometry&);
    /** What a knob shows (0..10) by its parameter. */
    static float knobValue (const AmpParams&, const juce::String& paramId) noexcept;
    /** Whether a toggle is on by its parameter. */
    static bool toggleValue (const AmpParams&, const juce::String& paramId) noexcept;

    /** What the head's controls show (rebuilds only the pieces that changed; true if any did). */
    bool setAmp (const AmpParams&);
    /** One side's cab: which drawing, in which colour. */
    struct CabFace
    {
        CabModel model = CabModel::modern4x12;
        juce::Colour colour;
        bool operator== (const CabFace&) const = default;
        /** As a mic's settings have it; an impulse response has no cab of its own and shows the plain one, grey. */
        static CabFace of (CabModel, bool impulseResponse);
    };
    /** The cab: whole, or split down the middle when its sides differ. A 2x12 next to a 4x12
        stands on its side; with two 2x12s the stack is lower, and the head moves. Returns true if that changed anything. */
    bool setCab (CabFace left, CabFace right);
    bool isSplit() const noexcept { return split; }
    /** True if that changed the mic. */
    bool setMic (int side, const Mic&);
    const Mic& getMic (int side) const noexcept { return mics[(size_t) side].state; }
    /** The speaker a dragged mic is over (its rim is lit), or -1. */
    void setTarget (int side, int speaker);

    /** From the pictures' units to the component. */
    void setTransform (const juce::AffineTransform&);
    const juce::AffineTransform& getTransform() const noexcept { return toView; }
    /** Fades the cab and the cable out downwards (component coordinates), as the Amp view does. from >= to: no fade. */
    void setFadeDown (float from, float to);

    void paint (juce::Graphics&, const Levels&);
    /** Time passes: the lines on the head's front move while it sounds. True when flowArea() is to be painted again. */
    bool tick (double dt, bool sounding) { return drift.tick (dt, sounding); }
    /** Where those lines are (component coordinates). */
    juce::Rectangle<int> flowArea() const { return flow.getCover().transformedBy (toView).getSmallestIntegerContainer(); }
    const Drift& getDrift() const noexcept { return drift; }

    // where things are (pictures' units)
    /** Where a side's mic aims (its capsule), the centre of its drawing, its tilt, and the place of its tag. */
    juce::Point<float> micAnchor (int side) const;
    juce::Point<float> micCentre (int side) const;
    static float micTilt (int side) noexcept { return side == 0 ? -55.0f : 0.0f; }
    juce::Point<float> tagCentre (int side) const;
    /** The mic's drawing and its tag, to hit. */
    juce::Path micHitArea (int side) const;
    /** The place on the cab (0..3) where a side's mic stands: a speaker its cab has, on its own half while the cab is split
        (an upright 2x12 is all on that half). */
    int standsAt (int side, int speaker) const noexcept;
    /** Speaker and position (0..1) for a point a side's capsule is dragged to, and the angle round the speaker. */
    void placeFor (int side, juce::Point<float> anchor, int& speaker, float& position, float& angle) const;
    /** The head's outline (with its top), to click. */
    juce::Path headOutline() const;

    /** How often the big drawings (head, cab, flow) were built: they are built per size and per switch, never per frame. */
    /** The colour of the head that is on the cab. */
    juce::Colour colour() const noexcept { return ampColour; }
    int bigBuilds() const noexcept { return bigBuildCount; }
    /** Frees every part's images (they come back at the next paint). */
    void release() { for (auto* a : all()) a->release(); drift.release(); }
    /** Bytes of the images of every part. */
    size_t imageBytes() const;

    static constexpr float micScale = 0.72f;

private:
    struct Piece
    {
        LineArt art;
        float key = -1.0e9f;                                   // what it shows
    };
    struct MicPiece
    {
        LineArt art, target;
        Mic state;
        int targetSpeaker = -1;
        bool built = false;
    };

    Options opts;
    StackGeometry geo;
    std::array<StackGeometry, 2> cabGeo;
    std::vector<Control> panel;
    juce::AffineTransform toView;
    float fadeFrom = 0.0f, fadeTo = 0.0f;
    juce::Colour ampColour;
    std::array<CabFace, 2> cabs;
    bool split = false, cabBuilt = false;
    AmpParams amp;
    bool ampBuilt = false;

    LineArt head, flow, tube, cabArt, cabArtRight, squiggle, cable;
    Drift drift;                                               // moves flow, and tube with it
    std::vector<Piece> pointers;                               // the knobs', in the order of `panel`
    std::array<Piece, 2> toggles, rockers;                     // Bright, Crunch (or Glass's Bright); Standby, Power
    std::array<LineArt, 2> lamps;
    std::array<MicPiece, 2> mics;
    int bigBuildCount = 0, cableInput = -1;
    float flowKey = -1.0f;

    std::vector<LineArt*> all();
    void layStack();
    void layPanel();
    void buildHead();
    void buildBody();                                          // the box with its top and handle, rounded corners
    void buildFlow();
    // the Reaper head (AmpArtReaper.cpp)
    static std::vector<Control> reaperLayout (const StackGeometry&);
    void buildReaperHead();
    void buildReaperFlow();
    void reaperPointer (LineArt&, const Control&, float value) const;
    void reaperRocker (LineArt&, const Control&, bool on) const;
    // the Chime head (AmpArtChime.cpp)
    static std::vector<Control> chimeLayout (const StackGeometry&);
    void buildChimeHead();
    void buildChimeFlow();
    void chimePointer (LineArt&, const Control&, float value) const;
    // the Glass head (AmpArtGlass.cpp)
    static std::vector<Control> glassLayout (const StackGeometry&);
    void buildGlassHead();
    void buildGlassFlow();
    void glassPointer (LineArt&, const Control&, float value) const;
    // the Storm head (AmpArtBrit.cpp)
    static std::vector<Control> britLayout (const StackGeometry&);
    void buildBritHead();
    void buildBritFlow();
    void britPointer (LineArt&, const Control&, float value) const;
    /** Which of its inputs the head on the cab uses (0 where there is only one). */
    static int inputOf (const AmpParams&) noexcept;
    void buildCab();
    // the cabs (AmpArtCab.cpp)
    void drawCab (LineArt&, int side) const;
    void buildCable();
    void buildMic (int side);
    void applyMasks();
    juce::Path splitRight() const;
    juce::Path wavyLine() const;
    float line (float w = 1.0f) const noexcept { return w * opts.lineScale; }
};

} // namespace stg::art
