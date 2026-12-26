#include "PedalKit.h"

namespace stg
{

namespace hw
{

void knob (art::LineArt& a, float x, float y, float r, float v)
{
    const float fy = y + r * 0.3f;
    for (int i = 0; i <= 10; ++i)
    {
        const float an = art::knobAngle ((float) i / 10.0f);
        const auto p0 = art::polar (x, y, r * 1.28f, an), p1 = art::polar (x, y, r * (i % 5 != 0 ? 1.42f : 1.54f), an);
        a.line (art::segment (p0.x, p0.y, p1.x, p1.y), i % 5 != 0 ? 0.3f : 0.55f);
    }
    a.line (art::arc (x, y, r, -90.0f, 90.0f), 0.55f);
    a.line (art::segment (x - r, y, x - r, fy), 0.55f);
    a.line (art::segment (x + r, y, x + r, fy), 0.55f);
    for (int an = -75; an <= 75; an += 10)
    {
        const auto p0 = art::polar (x, y, r, (float) an), p1 = art::polar (x, fy, r, (float) an);
        a.line (art::segment (p0.x, p0.y, p1.x, p1.y), 0.24f);
    }
    a.fill (art::circle (x, fy, r), style::hardwareFace());
    a.line (art::circle (x, fy, r), 0.95f);
    a.line (art::circle (x, fy, r * 0.74f), 0.42f);
    a.line (art::circle (x, fy, r * 0.5f), 0.26f);
    a.line (art::circle (x, fy, r * 0.27f), 0.18f);
    a.line (art::arc (x, fy, r * 0.87f, -70.0f, -15.0f), 0.6f);
    const float va = art::knobAngle (juce::jlimit (0.0f, 1.0f, v));
    const auto tip = art::polar (x, fy, r * 0.93f, va), from = art::polar (x, fy, r * 0.22f, va);
    a.line (art::segment (from.x, from.y, tip.x, tip.y), 0.95f);
}

juce::Rectangle<float> knobArea (float x, float y, float r)
{
    return juce::Rectangle<float> (3.2f * r, 3.2f * r).withCentre ({ x, y + 0.1f * r });
}

juce::Path textOutline (const juce::String& s, float x, float baseline, const juce::Font& f, juce::Justification j)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, x, baseline);
    if (! j.testFlags (juce::Justification::left))
    {
        const float w = juce::GlyphArrangement::getStringWidth (f, s);
        ga.moveRangeOfGlyphs (0, -1, j.testFlags (juce::Justification::right) ? -w : -w * 0.5f, 0.0f);
    }
    juce::Path p;
    ga.createPath (p);
    return p;
}

juce::Font engraved (float size, float tracking) { return art::font (size, st::fonts::Weight::semibold, tracking); }

juce::Font captionFont() { return art::font (captionSize, st::fonts::Weight::medium, 0.08f); }

float captionWidth (const juce::String& s) { return juce::GlyphArrangement::getStringWidth (captionFont(), upper (s)); }

art::Feature roundCaption (const juce::String& s, float x, float baseline)
{
    return art::Feature::box (juce::Rectangle<float> (captionWidth (s) + 8.0f, captionSize + 3.0f).withCentre ({ x, baseline - 0.36f * captionSize }), 7.0f);
}

juce::String upper (const juce::String& s) { return s.toUpperCase(); }

juce::Path dashed (const juce::Path& p, float dash, float gap, float width)
{
    juce::Path out;
    const float lengths[] = { dash, gap };
    juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::butt).createDashedStroke (out, p, lengths, 2);
    return out;
}

} // namespace hw

//==============================================================================
void CachedPicture::set (Draw d, juce::Rectangle<float> b, float blurSigma)
{
    draw = std::move (d);
    bounds = b;
    sigma = blurSigma;
    image = {};
}

void CachedPicture::setTransform (juce::AffineTransform t)
{
    if (t == transform) return;
    transform = t;
    image = {};
}

void CachedPicture::paint (juce::Graphics& g, float opacity)
{
    if (draw == nullptr || opacity <= 0.002f) return;
    const float s = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! image.isValid() || std::abs (s - scale) > 0.001f)
    {
        scale = s;
        const float unit = std::sqrt (std::abs (transform.getDeterminant()));
        area = bounds.expanded (sigma * 3.0f + 1.0f).transformedBy (transform).getSmallestIntegerContainer();
        if (area.isEmpty()) area = { 0, 0, 1, 1 };
        image = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) std::ceil ((float) area.getWidth() * s)), juce::jmax (1, (int) std::ceil ((float) area.getHeight() * s)), true);
        {
            juce::Graphics gi (image);
            gi.addTransform (transform.translated ((float) -area.getX(), (float) -area.getY()).scaled (s));
            draw (gi);
        }
        if (sigma > 0.0f) art::blur (image, sigma * unit * s);
    }
    g.setOpacity (juce::jmin (1.0f, opacity));
    g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / scale).translated ((float) area.getX(), (float) area.getY()));
    g.setOpacity (1.0f);
}

//==============================================================================
void InkText::clear() { lines.clear(); dirty = true; }
void InkText::setColour (juce::Colour c) { if (c != colour) { colour = c; dirty = true; } }

void InkText::add (const juce::String& t, float x, float baseline, const juce::Font& f, juce::Justification j)
{
    lines.push_back ({ t, x, baseline, f, j });
    dirty = true;
}

void InkText::setTransform (juce::AffineTransform t)
{
    grey.setTransform (t);
    tint.setTransform (t);
}

void InkText::build()
{
    dirty = false;
    if (lines.empty()) { grey.clear(); tint.clear(); return; }
    juce::Rectangle<float> all;
    for (auto& l : lines)
    {
        const float w = juce::GlyphArrangement::getStringWidth (l.font, l.text), h = l.font.getHeight();
        const float left = l.just.testFlags (juce::Justification::horizontallyCentred) ? l.x - w * 0.5f : l.just.testFlags (juce::Justification::right) ? l.x - w : l.x;
        const juce::Rectangle<float> r (left - 2.0f, l.baseline - h, w + 4.0f, h * 1.5f);
        all = all.isEmpty() ? r : all.getUnion (r);
    }
    auto drawAll = [this] (juce::Colour c)
    {
        return [this, c] (juce::Graphics& g)
        {
            g.setColour (c);
            for (auto& l : lines) art::drawText (g, l.text, l.x, l.baseline, l.font, l.just);
        };
    };
    grey.set (drawAll (style::ink (colour, 0.0f)), all);
    tint.set (drawAll (colour), all);
}

void InkText::paint (juce::Graphics& g, float level, float opacity)
{
    if (dirty) build();
    grey.paint (g, opacity);
    tint.paint (g, opacity * style::inkGrowth * juce::jlimit (0.0f, 1.0f, level));
}

//==============================================================================
void LevelComposite::paint (juce::Graphics& g, juce::Rectangle<int> a, float level, const Draw& draw)
{
    const float s = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (a.isEmpty()) return;
    if (std::abs (s - scale) > 0.001f || a != area)
    {
        scale = s;
        area = a;
        const int w = juce::jmax (1, (int) std::ceil ((float) a.getWidth() * s)), h = juce::jmax (1, (int) std::ceil ((float) a.getHeight() * s));
        auto render = [&] (float l)
        {
            juce::Image image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
            juce::Graphics gi (image);
            gi.addTransform (juce::AffineTransform::translation ((float) -a.getX(), (float) -a.getY()).scaled (s));
            draw (gi, l);
            return image;
        };
        zero = render (0.0f);
        one = render (1.0f);
        mixed = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        mixedAt = -1;
    }
    const int at = juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * 256.0f);
    if (at != mixedAt)
    {
        mixedAt = at;
        const juce::Image::BitmapData z (zero, juce::Image::BitmapData::readOnly), o (one, juce::Image::BitmapData::readOnly),
                                      m (mixed, juce::Image::BitmapData::writeOnly);
        const int n = m.width * m.pixelStride;
        for (int y = 0; y < m.height; ++y)
        {
            const auto* p0 = z.getLinePointer (y);
            const auto* p1 = o.getLinePointer (y);
            auto* d = m.getLinePointer (y);
            // premultiplied pixels mixed between two premultiplied pixels stay valid
            for (int i = 0; i < n; ++i)
                d[i] = (juce::uint8) (p0[i] + ((((int) p1[i] - (int) p0[i]) * at) >> 8));
        }
    }
    g.drawImageTransformed (mixed, juce::AffineTransform::scale (1.0f / scale).translated ((float) a.getX(), (float) a.getY()));
}

//==============================================================================
void paintLampLight (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour colour, float amount, float level)
{
    if (amount <= 0.002f) return;
    juce::ColourGradient light (style::hot (colour, 0.35f).withAlpha (juce::jlimit (0.0f, 1.0f, (0.55f + 0.35f * level) * amount)), c,
                                colour.withAlpha (0.0f), c.translated (r * 5.0f, 0.0f), true);
    light.addColour (0.3, colour.withAlpha (0.35f * amount));
    g.setGradientFill (light);
    g.fillEllipse (juce::Rectangle<float> (r * 10.0f, r * 10.0f).withCentre (c));
    g.setColour (style::hot (colour, 0.5f).withMultipliedAlpha (amount));
    g.fillEllipse (juce::Rectangle<float> (r * 1.1f, r * 1.1f).withCentre (c));
}

//==============================================================================
HardwareControl::HardwareControl (Hardware& h, juce::RangedAudioParameter& p, juce::UndoManager* um, Kind k, juce::Rectangle<float> area, const juce::String& tip)
    : ParameterControl (p, um), owner (h), kind (k), artArea (area)
{
    setTooltip (tip);
    setMouseCursor (k == Kind::knob ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
    entryArea = area;
}

void HardwareControl::place()
{
    setBounds (artArea.transformedBy (owner.toLocal()).getSmallestIntegerContainer());
    art.setTransform (owner.toLocal().translated ((float) -getX(), (float) -getY()));
}

void HardwareControl::rebuild()
{
    art.clear();
    art.setColour (owner.getColour());
    if (drawValue != nullptr) drawValue (art, normValue);
    repaint();
}

void HardwareControl::valueChanged()
{
    rebuild();
    owner.repaint (getBounds());
}

juce::Point<float> HardwareControl::toArt (juce::Point<float> local) const
{
    return local.translated ((float) getX(), (float) getY()).transformedBy (owner.toLocal().inverted());
}

void HardwareControl::paint (juce::Graphics& g)
{
    art.paint (g, owner.glow(), 0.35f + 0.65f * owner.isOn());
    if (showsValue && (isMouseOverOrDragging() || dragging || valueEntry.isOpen()))
    {
        // the value instead of the caption while it is touched
        const auto toHere = owner.toLocal().translated ((float) -getX(), (float) -getY());
        const auto at = valueAt.transformedBy (toHere);
        const float u = std::sqrt (std::abs (toHere.getDeterminant()));
        const auto f = art::font (valueSize * u, st::fonts::Weight::semibold);
        const auto text = withMinus (param.getText (normValue, 32));
        const auto box = valueBox (text).transformedBy (toHere);
        g.setColour (style::hardwareFace());
        g.fillRoundedRectangle (box, box.getHeight() * 0.5f);
        g.setColour (style::lines().withAlpha (0.22f));
        g.drawRoundedRectangle (box.reduced (0.5f), box.getHeight() * 0.5f - 0.5f, 1.0f);
        g.setColour (style::text());
        art::drawText (g, text, at.x, at.y, f, juce::Justification::horizontallyCentred);
    }
}

void HardwareControl::showValueAt (juce::Point<float> artBaseline, float size, float coverWidth)
{
    showsValue = true;
    valueAt = artBaseline;
    valueSize = size;
    valueCover = coverWidth;
    entryArea = juce::Rectangle<float> (64.0f, 16.0f).withCentre ({ artBaseline.x, artBaseline.y - 0.36f * size });
    // (measuring takes long: texts that differ only in their digits count as one, written with the widest digit)
    constexpr int values = 24;
    juce::StringArray shapes;
    for (int i = 0; i <= values; ++i) shapes.addIfNotAlreadyThere (withMinus (param.getText ((float) i / (float) values, 32)).replaceCharacters ("012356789", "444444444"));
    for (const auto& s : shapes) artArea = artArea.getUnion (valueBox (s));
}

juce::Rectangle<float> HardwareControl::valueBox (const juce::String& text) const
{
    if (! showsValue) return {};
    // wide enough to cover the caption under it
    const float w = juce::jmax (juce::GlyphArrangement::getStringWidth (art::font (valueSize, st::fonts::Weight::semibold), text) + 12.0f, valueCover + 8.0f);
    return juce::Rectangle<float> (w, 1.6f * valueSize).withCentre ({ valueAt.x, valueAt.y - 0.36f * valueSize });
}

juce::Component& HardwareControl::fieldHost() { return owner; }

void HardwareControl::mouseEnter (const juce::MouseEvent&) { repaint(); }
void HardwareControl::mouseExit (const juce::MouseEvent&)  { repaint(); }

void HardwareControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    switch (kind)
    {
        case Kind::toggle: flip(); break;
        case Kind::choice:
            if (choiceAt != nullptr)
                if (const int i = choiceAt (toArt (e.position)); i >= 0) setNormalisedAsGesture (param.convertTo0to1 ((float) i));
            break;
        case Kind::knob:
            dragging = true;
            position = normValue;
            last = e.position;
            beginEdit();
            break;
    }
}

void HardwareControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto d = e.position - last;
    last = e.position;
    const float move = (d.x - d.y) / 180.0f;
    position = juce::jlimit (0.0f, 1.0f, position + move / (e.mods.isShiftDown() ? 8.0f : 1.0f));
    setNormalisedDuringEdit (position);
}

void HardwareControl::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    endEdit();
    repaint();
}

void HardwareControl::mouseDoubleClick (const juce::MouseEvent& e)
{
    // (what is chosen by clicking it in the picture has been chosen by the press before)
    if (kind == Kind::toggle || choiceAt != nullptr || e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown()) return;
    const auto area = entryArea.transformedBy (owner.toLocal()).getSmallestIntegerContainer();
    openValueEntry (area.withSizeKeepingCentre (juce::jmax (area.getWidth(), 64), juce::jmax (area.getHeight(), 20)).constrainedWithin (owner.getLocalBounds()) - getPosition());
}

void HardwareControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (auto* shelf = findParentComponentOfClass<Shelf>(); shelf != nullptr && shelf->takesWheel (w)) return;
    switch (kind)
    {
        case Kind::toggle: wheelFlips (e, w); break;
        case Kind::choice: wheelSteps (e, w); break;
        case Kind::knob:   wheelTurns (e, w); break;
    }
}

//==============================================================================
Hardware::Hardware (StGuitarProcessor& p, juce::Colour c, Part pt) : proc (p), colour (c), part (pt)
{
    body.setColour (c);
    ink.setColour (c);
    setInterceptsMouseClicks (true, true);
    setPaintingIsUnclipped (false);
}

Hardware::~Hardware() = default;

void Hardware::setSwitch (const juce::String& id)
{
    switchId = id;
    switchValue = proc.apvts.getRawParameterValue (id);
    onAmount.snap (switchedOn() ? 1.0f : 0.0f);
    shownOn = onAmount.current;
}

bool Hardware::switchedOn() const { return switchValue == nullptr || switchValue->load (std::memory_order_relaxed) >= 0.5f; }

void Hardware::flipSwitch()
{
    if (auto* c = findControl (switchId)) c->flip();
}

void Hardware::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown() && ! e.mods.isPopupMenu()) flipSwitch();
}

HardwareControl& Hardware::addControl (const juce::String& id, HardwareControl::Kind k, juce::Rectangle<float> area, const juce::String& tip)
{
    controls.push_back (std::make_unique<HardwareControl> (*this, proc.param (id), &proc.undoManager, k, area, tip));
    addAndMakeVisible (*controls.back());
    return *controls.back();
}

HardwareControl* Hardware::findControl (const juce::String& id) const
{
    HardwareControl* found = nullptr;
    for (auto& c : controls)
        if (c->getParameter().getParameterID() == id && (found == nullptr || ! found->isVisible())) found = c.get();
    return found;
}

void Hardware::finish()
{
    artBounds = body.getBounds();
    for (auto& c : controls) artBounds = artBounds.getUnion (c->getArtArea());
    artBounds = artBounds.expanded (2.0f);
    constexpr float u = art::kMockupUnit;
    mapping = juce::AffineTransform::translation (-artBounds.getX(), -artBounds.getY()).scaled (u);
    setSize ((int) std::ceil (artBounds.getWidth() * u), (int) std::ceil (artBounds.getHeight() * u));
    body.setTransform (mapping);
    ink.setTransform (mapping);
    composite.invalidate();
    for (auto& c : controls) { c->place(); c->rebuild(); }
}

void Hardware::tick (double dt)
{
    onAmount.setTarget (switchedOn() ? 1.0f : 0.0f);
    onAmount.tick (dt, 14.0f);
    const float glowNow = proc.getEngine().level (part) * onAmount.current;
    if (std::abs (glowNow - shownGlow) <= 0.003f && ! isUnlike (onAmount, shownOn, 0.002f)) return;
    shownGlow = glowNow;
    shownOn = onAmount.current;
    repaint();
}

void Hardware::paint (juce::Graphics& g)
{
    const float lit = 0.35f + 0.65f * shownOn;
    if (juce::exactlyEqual (shownOn, onAmount.target))
    {
        // the switch rests: one image for any level
        if (! juce::exactlyEqual (lit, compositeLit)) { composite.invalidate(); compositeLit = lit; }
        composite.paint (g, getLocalBounds(), shownGlow, [this, lit] (juce::Graphics& gi, float l)
        {
            body.paint (gi, l, lit);
            ink.paint (gi, l);
        });
    }
    else
    {
        body.paint (g, shownGlow, lit);
        ink.paint (g, shownGlow);
    }
    paintLive (g);
}

void Hardware::release()
{
    body.release();
    ink.release();
    composite.release();
    for (auto& c : controls) c->release();
}

juce::Image Hardware::takePicture (float scale, float pictureLevel)
{
    tick (1.0);                                     // its readouts and lamps as they are now (it may not have been shown yet)
    const auto was = std::pair (shownGlow, shownOn);
    const auto switchWas = onAmount;
    shownGlow = pictureLevel;
    shownOn = 1.0f;
    onAmount.snap (1.0f);
    // thin lines stay even in a small picture: drawn at twice its size, then averaged
    const float fine = scale < 1.0f ? 2.0f : 1.0f;
    auto picture = createComponentSnapshot (getLocalBounds(), false, scale * fine);
    if (fine > 1.0f) picture = picture.rescaled (juce::jmax (1, picture.getWidth() / 2), juce::jmax (1, picture.getHeight() / 2), juce::Graphics::mediumResamplingQuality);
    std::tie (shownGlow, shownOn) = was;
    onAmount = switchWas;
    return picture;
}

//==============================================================================
LiftShadow::LiftShadow()
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
}

void LiftShadow::follow (Hardware& h, juce::Rectangle<float> artBody, bool lifted)
{
    if (lifted && target != &h)
    {
        target = &h;
        amount.snap (0.0f);
    }
    if (target != &h) return;
    amount.setTarget (lifted ? 1.0f : 0.0f);
    const auto b = artBody.transformedBy (h.toLocal()).translated ((float) h.getX(), (float) h.getY()).getSmallestIntegerContainer();
    const int spread = 30;
    setBounds (b.expanded (spread).translated (0, 6));
    body = b.translated (-getX(), -getY());
    if (lifted && ! isVisible())
    {
        setVisible (true);
        toBehind (&h);
    }
}

bool LiftShadow::tick (double dt)
{
    if (target == nullptr) return false;
    amount.tick (dt, 12.0f);
    if (amount.current < 0.002f && amount.target <= 0.0f) { setVisible (false); target = nullptr; return false; }
    if (std::abs (amount.current - painted) > 0.01f) repaint();
    return true;
}

void LiftShadow::paint (juce::Graphics& g)
{
    painted = amount.current;
    juce::DropShadow (style::shadow().withMultipliedAlpha (0.7f * amount.current), 32, { 0, 6 }).drawForRectangle (g, body.expanded (6));
}

} // namespace stg
