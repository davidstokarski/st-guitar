#pragma once
#include "Bar.h"
#include "PedalsView.h"
#include "AmpView.h"
#include "CabView.h"
#include "EqView.h"
#include "EffectsView.h"
#include "TunerView.h"
#include "GatePanel.h"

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
    stg::ViewBase& getViewComponent (stg::View v) noexcept { return *views[(size_t) v]; }
    using st::EditorBase::getContent;
    /** A click on a component of the window: one on what lies behind the gate's panel closes it. */
    void clickedSomewhere (juce::Component&);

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
    /** Closes the gate's panel at a click on anything behind it (which still does what it does). */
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
    void applyFades();
    void updateVeil();
};
