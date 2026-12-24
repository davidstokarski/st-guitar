#include "AddPicker.h"

namespace stg
{

//==============================================================================
/** One picture: at rest, and glowing while the pointer is on it. */
class AddPicker::Item : public juce::Component
{
public:
    Item (AddPicker& p, Choice c) : choice (std::move (c)), owner (p)
    {
        setTitle (choice.title);
        setDescription (choice.description);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
            juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { owner.choose (*this); }));
    }

    bool hasPicture() const noexcept { return quiet.isValid(); }
    void dropPicture() { quiet = glowing = {}; shown.snap (0.0f); }
    void takePicture (float scale)
    {
        quiet = choice.look->takePicture (scale, 0.22f);
        glowing = choice.look->takePicture (scale, 1.0f);
        shown.setTarget (1.0f);
        repaint();
    }
    void tick (double dt)
    {
        const bool eases = shown.tick (dt, 14.0f);
        if (hover.tick (dt, 16.0f) || eases) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (! hasPicture()) return;
        // the body in the middle of the cell, the glow round it
        const float s = owner.layout.size;
        const auto body = choice.body.transformedBy (choice.look->toLocal());
        // pixel on pixel, so that the lines stay as sharp as they were drawn
        const float px = owner.pixelScale;
        const auto at = getLocalBounds().toFloat().getCentre() - body.getCentre() * s;
        const auto toCell = juce::AffineTransform::scale (1.0f / px).translated (std::round (at.x * px) / px, std::round (at.y * px) / px);
        g.setOpacity (shown.current);
        g.drawImageTransformed (quiet, toCell);
        if (hover.current <= 0.002f) return;
        g.setOpacity (shown.current * hover.current);
        g.drawImageTransformed (glowing, toCell);
    }

    void mouseEnter (const juce::MouseEvent&) override { hover.setTarget (1.0f); }
    void mouseExit (const juce::MouseEvent&) override { hover.setTarget (0.0f); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && getLocalBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) owner.choose (*this);
    }

    const Choice choice;

private:
    AddPicker& owner;
    juce::Image quiet, glowing;
    st::Animated shown, hover;
};

//==============================================================================
AddPicker::AddPicker (Layout l) : layout (std::move (l))
{
    setVisible (false);
    addAndMakeVisible (panel);
    panel.addAndMakeVisible (scroller);
    content.setInterceptsMouseClicks (false, true);
    scroller.setViewedComponent (&content, false);
    scroller.setScrollBarsShown (true, false);
    scroller.setScrollBarThickness (bar);
    scroller.setWantsKeyboardFocus (false);                     // the arrow keys are the host's
    scroller.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, style::lines().withAlpha (0.35f));
    scroller.onScroll = [this] { panel.repaint(); };
}

AddPicker::~AddPicker() { scroller.setViewedComponent (nullptr, false); }

void AddPicker::open (std::vector<Choice> choices, juce::Rectangle<int> from)
{
    place = from;
    setChoices (std::move (choices));
    scroller.setViewPosition (0, 0);
    isOpened = true;
    presence.setTarget (1.0f);
    toFront (false);
}

void AddPicker::setChoices (std::vector<Choice> choices)
{
    items.clear();
    for (auto& c : choices)
    {
        items.push_back (std::make_unique<Item> (*this, std::move (c)));
        content.addAndMakeVisible (*items.back());
    }
    arrange();
}

void AddPicker::close()
{
    isOpened = false;
    presence.setTarget (0.0f);
}

void AddPicker::dismiss()
{
    close();
    presence.snap (0.0f);
    setVisible (false);
    items.clear();
}

void AddPicker::choose (const Item& item)
{
    if (! isOpened) return;
    close();
    if (const auto pick = item.choice.pick) pick();
}

juce::Component& AddPicker::getChoice (int i) noexcept { return *items[(size_t) i]; }
bool AddPicker::hasPicture (int i) const noexcept { return items[(size_t) i]->hasPicture(); }
juce::Rectangle<int> AddPicker::getPanelBounds() const { return panel.getBounds().reduced (margin); }

void AddPicker::arrange()
{
    const int n = (int) items.size(), rows = (n + layout.columns - 1) / layout.columns;
    const int width = n == 0 ? 250 : layout.columns * layout.cellWidth + 2 * pad;
    const int full = n == 0 ? 42 : rows * layout.cellHeight + 2 * pad, height = juce::jmin (full, layout.maxHeight);
    for (int i = 0; i < n; ++i)
        items[(size_t) i]->setBounds ((i % layout.columns) * layout.cellWidth, pad + (i / layout.columns) * layout.cellHeight, layout.cellWidth, layout.cellHeight);

    // under the place, else above it, else over it (as the message that nothing is left always is); always inside the view,
    // clear of the bar
    const int least = ViewBase::freeTop - ViewBase::top + 6, most = ViewBase::bottom - ViewBase::top - 12 - height;
    int y = place.getBottom() + 8;
    if (y > most) y = place.getY() - 8 - height;
    if (n == 0 || y < least) y = juce::jlimit (least, juce::jmax (least, most), place.getCentreY() - height / 2);
    const int x = juce::jlimit (12, juce::jmax (12, getWidth() - 12 - width), place.getCentreX() - width / 2);
    panel.setBounds (juce::Rectangle<int> (x, y, width, height).expanded (margin));
    scroller.setBounds (margin + pad, margin + 2, width - pad - 4, height - 4);
    content.setSize (scroller.getWidth() - bar, full - 4);
    panel.repaint();

    const auto box = juce::Rectangle<int> (margin, margin, width, height).toFloat();
    panel.frame.set ([box] (juce::Graphics& g)
    {
        st::paint::softShadow (g, box.translated (0.0f, 6.0f), 13.0f, 16.0f, 0.62f);
        g.setColour (style::hardwareBox());
        g.fillRoundedRectangle (box, 13.0f);
        g.setColour (style::lines().withAlpha (0.3f));
        g.drawRoundedRectangle (box.reduced (0.5f), 12.5f, 1.0f);
        g.setColour (style::lines().withAlpha (0.1f));
        g.drawRoundedRectangle (box.reduced (3.0f), 10.0f, 0.7f);
    }, box.expanded ((float) margin - 1.0f));
}

void AddPicker::tick (double dt)
{
    const bool eases = presence.tick (dt, 18.0f);
    if (eases || isVisible() != (presence.current > 0.001f))
    {
        setVisible (presence.current > 0.001f);
        setInterceptsMouseClicks (isOpened, isOpened);
        panel.setAlpha (presence.current);
        panel.setTransform (juce::AffineTransform::translation (0.0f, -9.0f * (1.0f - presence.current)));
    }
    if (! isVisible())
    {
        items.clear();
        return;
    }
    // one picture a frame, from the first
    if (isOpened && pixelScale > 0.0f)
        for (auto& item : items)
            if (! item->hasPicture()) { item->takePicture (pixelScale * layout.size); break; }
    for (auto& item : items) item->tick (dt);
}

void AddPicker::paint (juce::Graphics& g)
{
    // the pictures are taken for the pixels they are shown in
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (scale - pixelScale) < 0.01f) return;
    pixelScale = scale;
    for (auto& item : items) item->dropPicture();
}

void AddPicker::Panel::paint (juce::Graphics& g)
{
    frame.paint (g, 1.0f);
    if (! owner.items.empty()) return;
    const auto at = getLocalBounds().toFloat().getCentre();
    g.setColour (style::textDim());
    art::drawText (g, owner.layout.nothingLeft, at.x, at.y + 4.0f, art::font (13.0f), juce::Justification::horizontallyCentred);
}

void AddPicker::Panel::paintOverChildren (juce::Graphics& g)
{
    // where there is more, the pictures fade out towards the edge
    const auto box = owner.scroller.getBounds().toFloat();
    const auto view = owner.scroller.getViewArea();
    const float above = (float) view.getY(), below = (float) (owner.content.getHeight() - view.getBottom());
    constexpr float reach = 34.0f;
    const juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (art::roundedBox (getLocalBounds().toFloat().reduced ((float) margin + 1.0f), 12.0f));
    auto fade = [&g, w = box.getWidth() - (float) bar] (float x, float edge, float inner, float amount)
    {
        if (amount <= 0.0f) return;
        const auto c = style::hardwareBox();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (juce::jmin (1.0f, amount / 20.0f)), 0.0f, edge, c.withAlpha (0.0f), 0.0f, inner, false));
        g.fillRect (juce::Rectangle<float> (x, juce::jmin (edge, inner), w, std::abs (inner - edge)));
    };
    fade (box.getX(), box.getY(), box.getY() + reach, above);
    fade (box.getX(), box.getBottom(), box.getBottom() - reach, below);
}

} // namespace stg
