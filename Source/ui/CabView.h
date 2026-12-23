#pragma once
#include "ViewBase.h"
#include "AmpArt.h"
#include "MicPanel.h"
#include "Dock.h"

namespace stg
{

/** The cab and its mics (pictures 1C - 1E, `cabView` in docs/design/mockup/gtr/one13.mjs): the stack in the middle with
    each side's mic on its speaker (L / R tags), a mic panel either side (MicPanel.h) in its cab's colour. When the sides
    differ (another cab, or an impulse response on one side) the cab is split down the middle by a wavy line, each half
    its side's cab in its colour (1D). A side that is off is faded and does not glow, its mic on the cab fades too (1E).

    Drag a mic over the speakers: it snaps to the speaker it is over (its rim lights while dragging) and the distance
    from the speaker's middle sets the position (cap centre .. cone edge); Shift drags finely, double-click types the
    position, Cmd- or Alt-click puts it back, the wheel moves it in or out, right-click chooses the speaker. Click the head
    to open the Amp view.

    At the foot, the dock with the cabs: a click puts one on both sides, a right-click on one of them; while the sides differ,
    L and R mark each side's. */
class CabView : public ViewBase
{
public:
    CabView (StGuitarProcessor&, ViewState&);
    ~CabView() override;
    void tick (double dt) override;
    void shown (bool now) override { if (! now) dock.close(); }
    void paint (juce::Graphics&) override;
    void resized() override;

    const art::AmpArt& getArt() const noexcept { return art; }
    MicPanel& getPanel (int side) const noexcept { return *panels[(size_t) side]; }
    juce::Component& getMicHandle (int side) const noexcept;
    juce::Component& getHead() const noexcept;
    /** Where a side's mic aims (its capsule), in this view's coordinates. */
    juce::Point<float> micOnScreen (int side) const;
    /** A point on a speaker (0..3) of a side's cab at a position (0..1) and an angle round it, in this view's coordinates. */
    juce::Point<float> speakerOnScreen (int side, int speaker, float position, float angle) const;
    Dock& getDock() noexcept { return dock; }
    /** Puts a cab on the left side, the right side or both, as the dock does. */
    void chooseCab (CabModel, bool leftSide, bool rightSide);
    /** How faded each mic on the cab is (1 = not at all). */
    float getMicAlpha (int side) const noexcept { return micAlpha[(size_t) side].current; }
    /** The angle round its speaker a side's mic sits at (editor-only, kept in uiState). */
    float micAngle (int side) const;
    void setMicAngle (int side, float degrees);

private:
    struct MicHandle;
    struct HeadLink;

    art::AmpArt art;
    std::array<std::unique_ptr<MicPanel>, 2> panels;
    std::array<std::unique_ptr<MicHandle>, 2> handles;
    std::unique_ptr<HeadLink> head;
    float ampLevel = 0.0f;
    std::array<float, 2> sideLevels { 0.0f, 0.0f };
    std::array<st::Animated, 2> micAlpha;
    st::Animated lamp;

    Dock dock;

    void placeHandles();
    bool plays (int side, CabModel) const;
};

} // namespace stg
