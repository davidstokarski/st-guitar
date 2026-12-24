#pragma once
#include "../PluginProcessor.h"
#include "../art/Kit.h"
#include "Style.h"

namespace stg
{

/** A panel that hangs under a fader of the bar: its frame and shadow, easing in and out from under the fader. What is in it
    belongs to who derives from it. A child of the editor's content (window coordinates), which closes it at Esc. */
class BarPanel : public juce::Component
{
public:
    void setOpen (bool);
    void toggle() { setOpen (! open); }
    bool isOpen() const noexcept { return open; }
    float getPresence() const noexcept { return presence.current; }
    /** Once per frame. */
    void tick (double dt);

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override {}

protected:
    /** A line across the panel, `y` from its top. */
    struct Divider { float y, opacity; };
    /** `area`: the panel in the window (px). Who derives from it lays its parts out itself: the size never changes. */
    BarPanel (juce::Rectangle<float> area, std::vector<Divider>);
    /** It was just opened, or closed (it still fades out). */
    virtual void openChanged() {}
    /** Once per frame while it shows. */
    virtual void tickContent (double dt) = 0;
    static constexpr int margin = 26;                   // room for the shadow
    /** From the panel's top left to this component's coordinates. */
    static juce::Point<float> inside (float x, float y) noexcept { return { (float) margin + x, (float) margin + y }; }

private:
    const juce::Rectangle<float> area;
    const std::vector<Divider> dividers;
    st::Animated presence;
    bool open = false;
    juce::Image frame;                                  // the panel itself for one pixel scale
    float frameScale = 0.0f;

    void place();
    void renderFrame (float scale);
};

} // namespace stg
