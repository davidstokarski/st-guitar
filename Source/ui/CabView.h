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

    A wav or aiff file dragged over the view goes to the side it is over, which lights up and says so: dropped there, it takes
    the place of that side's cab and mic. A file that can't be read is told about in the same place for a while.

    At the foot, the dock with the cabs: a click puts one on both sides, a right-click on one of them; while the sides differ,
    L and R mark each side's. */
class CabView : public ViewBase, public juce::FileDragAndDropTarget
{
public:
    CabView (StGuitarProcessor&, ViewState&);
    ~CabView() override;
    void tick (double dt) override;
    void shown (bool now) override { if (! now) dock.close(); }
    void release() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override { fileDragMove (files, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override { dropAt (-1, {}); }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    /** The side a file is being dragged over, -1 while there is none. */
    int getDropSide() const noexcept { return dropSide; }
    /** What is said on a side, and how clearly it shows (0..1). */
    const juce::String& getNote (int side) const noexcept { return notes[(size_t) side].text; }
    float getNoteShown (int side) const noexcept { return notes[(size_t) side].shown.current; }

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

    /** Words over one half of the stack: where a dragged file will go (with the whole side lit), or what is wrong with it. */
    struct Note
    {
        juce::String text;
        bool lit = false;
        double left = 0.0;              // seconds it stays
        st::Animated shown;
    };
    std::array<Note, 2> notes;
    int dropSide = -1;
    void dropAt (int side, const juce::String& file);
    void report (int side, const juce::String& problem);
    juce::Rectangle<float> sideArea (int side) const;

    void placeHandles();
    bool plays (int side, CabModel) const;
};

} // namespace stg
