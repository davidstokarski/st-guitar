#pragma once
#include "ViewBase.h"
#include "EqPanel.h"

namespace stg
{

/** The EQ (picture 1F): ST EQ's display and band controls in the plug-in's look, after the cab.

    The display is framed like the mic panels (a line, a fainter one inside, a soft halo in the EQ's red); a faint grid fades
    at its ends, the gain scale stands on the right with the range box (3, 6, 12 or 24 dB) over it, the frequencies along the
    foot, and the pen (EQ Sketch) and the analyser bottom left. The analyser of the output is drawn as lines under its edge,
    grey with a red copy that follows the level, fading at both ends. Each band is woven from thin lines from 0 dB up to its
    curve (a bell as scaled copies, a cut as a fan of the same slope at shifted corners); the chosen band is lit with a soft
    fill and its dynamic range is a dashed curve, the others are faint. The total curve glows and fades out at the floor;
    the handles are rings on it. The chosen band's panel (EqPanel) floats over the display at the band.

    Gestures as ST EQ / ST AG: drag a handle (frequency and gain; Shift = fine, Alt = one axis), the wheel = Q (Cmd: gain,
    Alt: dynamic range; cuts step their slope), double-click on the display adds a band there, double-click a handle types its
    values (Tab: the next one), Cmd-click a handle resets its gain, Alt-click turns it off or on, right-click a handle for its
    menu; drag the small arrow for the dynamic range; a click beside everything lets go of the band; Delete removes the
    chosen band, Escape lets go of it. The chosen band is ViewState's `eqBand`.

    Drawing: the frame, grid, scales and range box are one image (made once per size and range); each band's woven lines an
    image of its own (made again only when that band changes); the curve's glow a small blurred image; the analyser, the
    curve's line and the handles are drawn every frame. */
class EqView : public ViewBase, public juce::TooltipClient
{
public:
    EqView (StGuitarProcessor&, ViewState&);
    ~EqView() override;
    void tick (double dt) override;
    void shown (bool) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::String getTooltip() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** The picture's numbers (mockup/gtr/eq.mjs with y = 198, h = 752), in its 1600 x 1018 frame. */
    struct Geometry
    {
        static constexpr float x = 28.0f, y = 198.0f, w = 1544.0f, h = 752.0f, radius = 22.0f;
        static constexpr float axisLeft = 36.0f, axisRight = 1514.0f, lowHz = 17.0f, highHz = 23000.0f;
        static constexpr float zero = 450.0f, perRange = 196.0f, floor = 908.0f;
    };

    // In the view's own coordinates (for the panel, the tests and the snapshots)
    float xForHz (float hz) const noexcept;
    float hzForX (float x) const noexcept;
    float yForDb (float db) const noexcept;
    float dbForY (float y) const noexcept;
    /** The bright line at a frequency (dB) as it is drawn, and one band's own curve. */
    float curveDb (float hz) const noexcept;
    float bandCurveDb (int band, float hz) const noexcept;
    juce::Point<float> handle (int band) const noexcept;
    int bandAt (juce::Point<float>) const;
    /** The small arrow at the chosen band's dynamic range; outside of the view when there is none. */
    juce::Point<float> rangeMarker() const noexcept;
    juce::Rectangle<float> displayArea() const noexcept;
    juce::Rectangle<float> rangeBoxArea() const noexcept;
    juce::Rectangle<float> penArea() const noexcept;
    juce::Rectangle<float> analyserArea() const noexcept;

    /** Display range: the gain at the top of the scale (3, 6, 12 or 24 dB; kept in uiState "eqRange"). */
    float getRange() const noexcept { return range; }
    void setRange (float db);
    /** The analyser: off, what comes out of the EQ, what goes in, or both (kept in uiState "eqAnalyser"). */
    enum class Analyser { off, post, pre, both };
    Analyser getAnalyser() const;
    void setAnalyser (Analyser);
    /** EQ Sketch: draw the curve you want, bands are made to match. */
    void setSketching (bool);
    bool isSketching() const noexcept { return sketching; }

    EqPanel& getPanel() noexcept { return panel; }
    /** Opens the field for a band's value: 0 frequency, 1 gain, 2 Q, 3 dynamic range. */
    void typeValue (int band, int field = 0);
    juce::TextEditor* getEntry() const noexcept { return entry.get(); }
    /** For the tests: how many times band drawings were made, and the analyser's top line (the picture's units). */
    int bandDrawings() const noexcept { return drawings; }
    const std::vector<juce::Point<float>>& analyserLine() const noexcept { return analyserTop; }

private:
    using Samples = std::vector<float>;

    EqPanel panel;
    float range = 12.0f;
    juce::AffineTransform toLocal, toArt;            // the picture's units <-> the view's coordinates

    // ---- the curves: every 4 units across the display
    static constexpr float sampleStep = 4.0f;
    Samples xs, hz;
    struct Band
    {
        BandParams params;
        bool known = false;
        float dynamics = 0.0f;
        st::Animated presence, lit;                  // used and on (softly); on (1) or off (dim)
        Samples still, live, far;                    // without dynamics, right now, at the end of the range
        // its woven lines, drawn once per change: fill and lines; their red copy (shown at 0.55 x level)
        eqart::SoftLayer under, tint;
        BandParams drawnParams;
        bool drawn = false, drawnSelected = false;
        float drawnRange = 0.0f, drawnScale = 0.0f;
    };
    std::array<Band, limits::numBands> bands;
    std::array<Samples, 5> sums;
    std::array<bool, 5> sumShown {};
    int mainSum = 0;
    Samples main, still, far;
    int selected = -1;
    double sampleRate = 0.0;
    bool curvesChanged = true, eqEnabled = true;
    st::Animated eqOn, panelIn, panelX, areaIn;
    float level = 0.7f;
    int drawings = 0;

    int numSamples() const noexcept { return (int) xs.size(); }
    float sampleAt (const Samples&, float artX) const noexcept;
    bool updateCurves (double dt);
    void addUp();
    float artX (float hz) const noexcept;
    float artY (float db) const noexcept;
    juce::Point<float> handleArt (int band) const noexcept;
    float handleBottom (float artX) const noexcept;

    // ---- the analyser
    std::unique_ptr<st::SpectrumAnalyzer> post, pre;
    std::vector<juce::Point<float>> analyserTop, analyserPre;
    std::array<std::vector<juce::Point<float>>, 8> analyserLines;     // in component pixels, the frame being drawn
    std::array<juce::Image, 2> analyserEnds;
    juce::Image fillRamp;
    float fillRampAlpha = -1.0f;
    int analyserMode = 1;
    bool updateAnalyser (double dt);
    void heights (const st::SpectrumAnalyzer&, std::vector<juce::Point<float>>&) const;

    // ---- what is drawn once: the frame, grid and scales (back), the frame's red lines and halo (tint, put down along the
    // edges only), the labels; the curve's glow when the curve changes
    eqart::SoftLayer back, tint, gainLabels, footLabels, rangeLabel;
    std::array<eqart::SoftLayer, 4> tintStrips;
    float backScale = 0.0f, backRange = 0.0f;
    eqart::Tiles curveGlow, curveTiles;
    bool curveDirty = true;
    void renderBack (float scale);
    void renderCurve (float scale);
    void drawBand (int band, float scale);
    void paintAnalyser (juce::Graphics&);
    void paintCurve (juce::Graphics&, float scale);
    void paintHandles (juce::Graphics&);
    void paintIcons (juce::Graphics&);
    void paintReadout (juce::Graphics&);
    void paintSketch (juce::Graphics&);
    void paintHint (juce::Graphics&);

    // ---- the mouse
    enum class Drag { none, fresh, band, range, sketch };
    Drag drag = Drag::none;
    int hover = -1, dragged = -1, pendingToggle = -1;
    bool hoverRange = false, axisFree = true, axisX = true, axisY = true;
    enum class Spot { none, rangeBox, pen, analyser };
    Spot spot = Spot::none;
    Spot spotAt (juce::Point<float>) const;
    juce::Point<float> pressed, lastDrag;
    float movedX = 0.0f, movedDb = 0.0f;
    BandParams start;
    juce::RangedAudioParameter* held[3] {};
    void hold (int band, std::initializer_list<const char*> suffixes);
    void letGo();
    void setHeld (int band, const char* suffix, float plain);
    void beginBandDrag (int band, juce::Point<float>, bool newStep);
    void dragBand (const juce::MouseEvent&);
    void catchUp();
    void showRangeMenu();
    void showAnalyserMenu();
    void showDisplayMenu (juce::Point<float>);
    int wheelBand = -1;
    double wheelLeft = 0.0;
    void endWheel();

    // ---- EQ Sketch
    bool sketching = false;
    std::vector<juce::Point<float>> sketchPoints;    // the picture's units
    Samples sketchBase;
    juce::Array<int> sketchBands;
    double lastFit = 0.0;
    void refitSketch();
    void finishSketch();

    juce::String hintText;
    juce::Point<float> hintAt;
    double hintLeft = 0.0;
    st::Animated hintIn;
    void say (const juce::String&, juce::Point<float>);

    std::unique_ptr<juce::TextEditor> entry, retired;
    int entryBand = -1, entryField = 0;
    void commitEntry (bool apply, bool next);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqView)
};

} // namespace stg
