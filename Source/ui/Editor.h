#pragma once
#include "Bar.h"
#include "PedalsView.h"
#include "AmpView.h"
#include "CabView.h"
#include "EqView.h"
#include "EffectsView.h"
#include "TunerView.h"
#include "GatePanel.h"
#include "DoublerPanel.h"

/** ST Guitar's window (1100 x 700, scaled by the shell): the shell's header, the bar with the notch, the chosen view (an eased
    cross-fade when it changes), the footer. One FrameClock drives everything: the bar, the notch and the shown views tick
    from it. */
class StGuitarEditor : public st::EditorBase, private juce::ChangeListener
{
public:
    explicit StGuitarEditor (StGuitarProcessor&);
    ~StGuitarEditor() override;

    static constexpr int designWidth = 1100, designHeight = 700;
    static constexpr int footerTop = designHeight - stg::Footer::height;

    stg::ViewState& getViewState() noexcept { return view; }
    stg::Bar& getBar() noexcept { return bar; }
    stg::Footer& getFooter() noexcept { return footer; }
    stg::GatePanel& getGatePanel() noexcept { return gatePanel; }
    stg::DoublerPanel& getDoublerPanel() noexcept { return doublerPanel; }
    stg::InputPanel& getInputPanel() noexcept { return inputPanel; }
    stg::ViewBase& getViewComponent (stg::View v) noexcept { return *views[(size_t) v]; }
    using st::EditorBase::getContent;
    /** A click on a component of the window: one on what lies behind a panel of the bar closes it. */
    void clickedSomewhere (juce::Component&);
    /** Esc puts back what is being dragged, or closes the topmost thing that is open; when there is none, the key goes on to the
        host. */
    bool keyPressed (const juce::KeyPress&) override;

    /** Tests and recordings: stops the display clock; frames are then advanced with stepFrame (deterministic). */
    void driveFramesManually() { clock.reset(); }
    void stepFrame (double dt) { onFrame (dt); }
    /** Shows a view at once, without the cross-fade (tests). */
    void showViewNow (stg::View);
    /** Tests: how much the views are veiled now (0 = not; 1 = the shown view's section is off). */
    float getVeilAmount() const noexcept { return veil.isVisible() ? veil.amount : 0.0f; }
    /** Every ST plug-in in the session, by track (the header's multiview button). */
    void openMultiView();

private:
    StGuitarProcessor& proc;
    stg::ViewState view;
    std::array<std::unique_ptr<stg::ViewBase>, stg::kNumViews> views;
    std::array<st::Animated, stg::kNumViews> fades;
    stg::Bar bar;
    stg::Footer footer;
    /** Laid over the views where the shown view's section is off (the notch's double-click), eased; takes no clicks. */
    struct Veil : public juce::Component
    {
        Veil() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        float amount = 0.0f;
    } veil;
    std::array<st::Animated, stg::kNumViews> off;          // per view: its section is off (1) or plays (0)
    stg::TunerView tuner;                   // the footer's Tuner opens it
    stg::GatePanel gatePanel;               // a click on the bar's Gate opens it
    stg::DoublerPanel doublerPanel;         // and one on its Doubler this one
    stg::InputPanel inputPanel;             // open while the bar's "Set Input Level" listens
    /** Closes the bar's panels at a click on anything behind them (which still does what it does). */
    struct Outside : public juce::MouseListener
    {
        explicit Outside (StGuitarEditor& e) : editor (e) {}
        void mouseDown (const juce::MouseEvent& e) override { if (e.eventComponent != nullptr) editor.clickedSomewhere (*e.eventComponent); }
        StGuitarEditor& editor;
    } outside { *this };
    st::Animated dim;
    std::unique_ptr<st::FrameClock> clock;
    std::unique_ptr<st::MultiView> multiView;
    juce::Image backdrop;
    float backdropScale = 0.0f;

    void layout (juce::Rectangle<int> body) override;
    void paintBackground (juce::Graphics&, juce::Rectangle<int> area) override;
    void paintOverlay (juce::Graphics&, juce::Rectangle<int> area) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void onFrame (double dt);
    /** Closes the bar's panels but one: they hang over each other, so there is one at a time. */
    void closePanels (const stg::BarPanel* but = nullptr);
    /** Opens the gate's or the Doubler's panel, or closes it. It hangs over the tuner, which goes: nothing stays muted unseen. */
    void turnPanel (stg::BarPanel&);
    /** What Esc does, one thing at a time; false when there is nothing to do. */
    bool closeTopmost();
    bool tunerWasOpen = false;
    void applyFades();
    void updateVeil();

    /** The pictures of a view take 50 to 80 MB: one that nobody has looked at for a while lets go of them, and they are drawn
        again when the pointer comes to its icon, before the click. */
    struct Pictures { bool there = false; double unseen = 0.0; };
    std::array<Pictures, stg::kNumViews> pictures;
    double aiming = 0.0;                                   // seconds the pointer has been over an icon without its pictures
    void keepPictures (double dt);
    void drawAhead (int view);
    static constexpr double keptFor = 20.0, aims = 0.05;
};
