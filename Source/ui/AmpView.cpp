#include "AmpView.h"
#include "SpokenPart.h"
#include "AmpArtKit.h"

namespace stg
{

namespace
{
    using namespace art;

    /** What an amp is for, under its name in the dock. */
    const char* voiceOf (AmpModel m)
    {
        switch (m)
        {
            case AmpModel::tight: return "Rhythm";
            case AmpModel::reaper: return "Modern";
            case AmpModel::chime: return "Jangle";
            case AmpModel::glass: return "Clean";
            case AmpModel::brit: return "Crunch";
            case AmpModel::count: break;
        }
        return "";
    }

    /** What the names on a head stand on. */
    juce::Colour behindNames (AmpModel m)
    {
        return m == AmpModel::tight ? style::hardwareFace() : style::ampFace (m).brighter (m == AmpModel::glass ? 0.05f : 0.06f);
    }

    juce::String tipFor (const AmpArt::Control& c)
    {
        if (c.paramId == ids::chimeNormal) return "Normal: the volume of the fuller, darker channel; it plays together with Brilliant";
        if (c.paramId == ids::chimeBrilliant) return "Brilliant: the volume of the bright channel, and how hard it drives the amp";
        if (c.paramId == ids::chimeLow) return "Low: the Brilliant channel's bass";
        if (c.paramId == ids::chimeHigh) return "High: the Brilliant channel's treble";
        if (c.paramId == ids::chimeCut) return "Cut: takes the top off both channels in the power amp; 0 is open";
        if (c.paramId == ids::chimeVolume || c.paramId == ids::glassVolume) return "Volume: how loud the amp leaves, 6 dB a step; the sound stays the same";
        if (c.paramId == ids::glassGain) return "Gain: clean up to about the middle, breaking up from there";
        if (c.paramId == ids::glassBright) return "Bright: more top end, most at low gain";
        if (c.paramId == ids::glassLow) return "Low: the tone network's bass";
        if (c.paramId == ids::glassMid) return "Mid: scooped to the left, full to the right";
        if (c.paramId == ids::glassHigh) return "High: the tone network's treble";
        if (c.paramId == ids::glassReverb) return "Reverb: how much comes back from the amp's springs";
        if (c.paramId == ids::glassSpeed) return "Speed: how fast the tremolo turns";
        if (c.paramId == ids::glassDepth) return "Depth: how deep the tremolo goes; 0 is off";
        if (c.paramId == ids::britInput) return c.value < 0.5f ? "High input: the guitar into the full gain" : "Low input, one stage less: much cleaner and quieter, turn Master up";
        if (c.paramId == ids::britGain) return "Gain: how hard the preamp is driven; brighter the lower it is";
        if (c.paramId == ids::britLow) return "Low: the tone network's bass";
        if (c.paramId == ids::britMid) return "Mid: the tone network's middle, where the bark is";
        if (c.paramId == ids::britHigh) return "High: the tone network's treble";
        if (c.paramId == ids::britPresence) return "Presence: the power amp's top end";
        if (c.paramId == ids::britMaster) return "Master: how loud; above the middle the power tubes give in, too";
        if (c.paramId == ids::reaperDrive) return "Drive: cleanest at the left, then more and more dirt, then sustain; from about 4 up it hardly gets louder";
        if (c.paramId == ids::reaperLow) return "Low: 12 dB either way around 50 Hz, 5 is flat";
        if (c.paramId == ids::reaperMid) return "Mid: 12 dB either way around 670 Hz, 5 is flat";
        if (c.paramId == ids::reaperHigh) return "High: 12 dB either way around 4 kHz, 5 is flat";
        if (c.paramId == ids::reaperPresence) return "Presence: up to 12 dB either way at the top, 5 is flat";
        if (c.paramId == ids::reaperVolume) return "Volume: 6 dB a step";
        if (c.paramId == ids::ampInput) return c.value < 0.5f ? "High input: the guitar into the full gain" : "Low input: the guitar into 6 dB less gain";
        if (c.paramId == ids::ampGain) return "Gain: clean at the left, crunch in the middle, high gain to the right";
        if (c.paramId == ids::ampBright) return "Bright: more top end, most at low gain";
        if (c.paramId == ids::ampCrunch) return "Crunch: two stages less, looser and with less gain; clean up to about 4";
        if (c.paramId == ids::ampLow) return "Low: the tone stack's bass";
        if (c.paramId == ids::ampMid) return "Mid: the tone stack's middle";
        if (c.paramId == ids::ampHigh) return "High: the tone stack's treble";
        if (c.paramId == ids::ampPresence) return "Presence: the power amp's top end";
        if (c.paramId == ids::ampResonance) return "Resonance: the power amp's low end";
        if (c.paramId == ids::ampMaster) return "Master: the amp's volume";
        if (c.paramId == ids::ampStandby) return "Standby: up plays, down keeps the amp warm and silent";
        if (c.paramId == ids::ampPower) return "Power: up turns the amp on";
        return {};
    }
}

/** The button between the head and its cab: a chain, whole and lit while the two are linked, open while they are not. */
struct AmpView::Link : public juce::Component, public juce::SettableTooltipClient
{
    explicit Link (AmpView& o) : owner (o)
    {
        setTitle ("Cab linked to the amp");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    AmpView& owner;
    LineArt art;
    bool on = false, hover = false, built = false;
    juce::Colour colour;
    static constexpr float w = 136.0f, h = 32.0f, room = 14.0f;     // pictures' units; room round it for its glow

    void show (bool linked, juce::Colour c)
    {
        if (built && linked == on && c == colour) return;
        built = true;
        on = linked;
        colour = c;
        setTooltip (on ? "Linked: another amp brings its own cab. Click to keep this cab whatever the amp"
                       : "Not linked: the cab stays when the amp changes. Click to link them; the amp's own cab comes");
        art.clear();
        art.setColour (colour);
        const juce::Rectangle<float> box (room, room, w, h);
        lineBox (art, box, h * 0.5f, on);
        // two links of a chain: one through the other, or apart
        const float cx = box.getX() + 25.0f, cy = box.getCentreY(), apart = on ? 0.0f : 3.2f;
        for (int side = -1; side <= 1; side += 2)
        {
            juce::Path l;
            l.addRoundedRectangle (juce::Rectangle<float> (12.5f, 7.6f).withCentre ({ cx + (float) side * (4.3f + apart), cy }), 3.8f);
            l.applyTransform (juce::AffineTransform::rotation (-0.7f, cx, cy));
            if (on) art.lit (l, 1.4f); else art.line (l, 0.85f);
        }
        caption (art, box.getX() + 83.0f, cy + 4.0f, on ? "Cab linked" : "Link cab", on ? style::white() : style::text().interpolatedWith (style::textDim(), 0.3f), 11.0f);
        art.setTransform (juce::AffineTransform::scale (kMockupUnit));
        repaint();
    }
    bool hitTest (int x, int y) override { return getLocalBounds().toFloat().reduced (room * kMockupUnit).contains ((float) x + 0.5f, (float) y + 0.5f); }
    void paint (juce::Graphics& g) override { art.paint (g, hover ? 0.9f : 0.5f); }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && hitTest (e.x, e.y)) turn();
    }
    void turn()
    {
        owner.view.setCabLinked (! owner.view.cabLinked());
        owner.tick (0.0);
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return SpokenPart::toggle (*this, [this] { turn(); }, [this] { return owner.view.cabLinked(); });
    }
};

//==============================================================================
AmpView::AmpView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::amp)
{
    AmpArt::Options o;
    o.cutBelow = 530.0f;
    // LineArt strokes in pixels, so lines keep their width at this size as the picture's non-scaling strokes do; a little
    // wider than elsewhere, as the picture's lines read on the larger head
    o.lineScale = 1.3f;
    o.mics = false;
    o.headStays = true;
    shownAmp = proc.readSettings().amp;
    art.setAmp (shownAmp);
    art.setCab (AmpArt::CabFace::of (proc.readMic (0).cab, proc.hasImpulseResponse (0)), AmpArt::CabFace::of (proc.readMic (1).cab, proc.hasImpulseResponse (1)));
    art.build (o);
    shownOnce = true;
    lamp.snap (shownAmp.power && ! shownAmp.standby ? 1.0f : 0.0f);

    for (int m = 0; m < (int) AmpModel::count; ++m)
    for (auto& c : AmpArt::layout ((AmpModel) m, art.geometry()))
    {
        if (c.paramId.isEmpty()) continue;
        const auto kind = c.kind == AmpArt::Control::Kind::knob ? HotSpot::Kind::knob
                        : c.kind == AmpArt::Control::Kind::jack ? HotSpot::Kind::select
                        : HotSpot::Kind::toggle;
        controls.push_back (std::make_unique<HotSpot> (proc.param (c.paramId), &proc.undoManager, kind, tipFor (c)));
        places.push_back ({ (AmpModel) m, c });
        auto& h = *controls.back();
        h.selectValue = c.value;
        if (kind == HotSpot::Kind::select) h.setTitle (c.value < 0.5f ? "High input" : "Low input");
        h.onChange = [this] { repaint(); };
        h.onHover = [this, i = values.size()] (bool over) { values[i].over = over; };
        values.emplace_back();
        addChildComponent (h);
    }
    showControls();

    link = std::make_unique<Link> (*this);
    addAndMakeVisible (*link);
    for (int i = 0; i < (int) AmpModel::count; ++i)
    {
        const auto m = (AmpModel) i;
        auto spot = std::make_unique<HotSpot> (proc.param (ids::ampModel), &proc.undoManager, HotSpot::Kind::select, juce::String (ampName (m)) + ": click to play this amp");
        spot->setTitle (juce::String (ampName (m)) + " amp");
        spot->selectValue = (float) i;
        spot->onChosen = [this] { bringCab(); };
        dock.add (DockPicture::of (m), ampName (m), voiceOf (m), style::ampColour (m), std::move (spot));
        dock.setChosen (i, m == shownAmp.model);
    }
    addAndMakeVisible (dock);
    link->show (view.cabLinked(), style::ampColour (shownAmp.model));
}

AmpView::~AmpView() = default;

juce::AffineTransform AmpView::stackToView() const
{
    return juce::AffineTransform::translation (-800.0f, -231.0f).scaled (2.45f).translated (800.0f, 197.0f).followedBy (fromMockup());
}

juce::Component& AmpView::getLink() const noexcept { return *link; }

HotSpot* AmpView::getControl (const juce::String& paramId, float selectValue) const
{
    for (auto& c : controls)
        if (c->isVisible() && c->getParameter().getParameterID() == paramId && (selectValue < 0.0f || juce::approximatelyEqual (c->selectValue, selectValue)))
            return c.get();
    return nullptr;
}

/** Only the controls of the head that is there can be touched. */
void AmpView::showControls()
{
    for (size_t i = 0; i < controls.size(); ++i) controls[i]->setVisible (places[i].model == shownAmp.model);
}

void AmpView::resized()
{
    const auto t = stackToView();
    art.setTransform (t);
    // the cab under the head fades out over the dock
    art.setFadeDown (740.0f * kMockupUnit - (float) top, 896.0f * kMockupUnit - (float) top);
    const float scale = std::sqrt (std::abs (t.getDeterminant()));
    for (size_t i = 0; i < controls.size(); ++i)
    {
        const auto& c = places[i].control;
        auto& h = *controls[i];
        const auto centre = c.centre.transformedBy (t);
        const float r = c.radius * scale;
        const float w = juce::jmax (2.0f * r, h.getKind() == HotSpot::Kind::knob ? 64.0f : 2.0f * r);
        h.setBounds (juce::Rectangle<float> (w, juce::jmax (2.0f * r, h.getKind() == HotSpot::Kind::knob ? 2.0f * r + 4.0f : 2.0f * r)).withCentre (centre).getSmallestIntegerContainer());
        h.setHitCircle (centre - h.getPosition().toFloat(), r);
        h.entryArea = juce::Rectangle<int> (60, 20).withCentre ((centre - h.getPosition().toFloat()).roundToInt());
    }
    // the link sits on the cab's front, between the head and the grille
    const auto& s = art.geometry();
    const auto at = juce::Point<float> (s.cx, 0.5f * (s.cy0 + s.gyc)).transformedBy (t);
    link->setBounds (juce::Rectangle<float> ((Link::w + 2.0f * Link::room) * kMockupUnit, (Link::h + 2.0f * Link::room) * kMockupUnit).withCentre (at).getSmallestIntegerContainer());
    dock.place (fromMockup());
}

void AmpView::release()
{
    art.release();
    link->art.release();
}

/** While the two are linked, another head brings its own cab, in the same undo step. */
void AmpView::bringCab()
{
    const auto to = proc.readSettings().amp.model;
    if (to != shownAmp.model && view.cabLinked (shownAmp.model)) view.setCabs (matchingCab (to), true, true);
}

//==============================================================================
void AmpView::tick (double dt)
{
    const auto a = proc.readSettings().amp;
    if (! (a == shownAmp))
    {
        const bool model = a.model != shownAmp.model;
        shownAmp = a;
        art.setAmp (a);
        if (model)
        {
            showControls();
            for (int i = 0; i < dock.size(); ++i) dock.setChosen (i, i == (int) a.model);
        }
        repaint();
    }
    tickValues (dt);
    lamp.setTarget (a.power && ! a.standby ? 1.0f : 0.0f);
    if (lamp.tick (dt, 9.0f)) repaint();
    link->show (view.cabLinked(), style::ampColour (a.model));
    dock.tick (dt);

    const auto& e = proc.getEngine();
    const float al = e.level (Part::amp);
    const std::array<float, 2> sl { e.level (Part::cabLeft), e.level (Part::cabRight) };
    if (std::abs (al - ampLevel) > 0.005f || std::abs (sl[0] - sideLevels[0]) > 0.005f || std::abs (sl[1] - sideLevels[1]) > 0.005f
        || (al == 0.0f && ampLevel != 0.0f))
    {
        ampLevel = al;
        sideLevels = sl;
        repaint();
    }

    if (art.tick (dt, ampLevel > 0.01f)) repaint (art.flowArea());

    // the cab under the head (only its top shows)
    const auto ml = proc.readMic (0), mr = proc.readMic (1);
    if (art.setCab (AmpArt::CabFace::of (ml.cab, proc.hasImpulseResponse (0)), AmpArt::CabFace::of (mr.cab, proc.hasImpulseResponse (1)))) repaint();
}

void AmpView::paint (juce::Graphics& g)
{
    AmpArt::Levels lv;
    lv.amp = ampLevel;
    lv.sides = { proc.readMic (0).on ? sideLevels[0] : 0.0f, proc.readMic (1).on ? sideLevels[1] : 0.0f };
    lv.lamp = lamp.current;
    art.paint (g, lv);

    const juce::Graphics::ScopedSaveState s (g);
    g.addTransform (stackToView());
    for (size_t i = 0; i < values.size(); ++i)
        if (values[i].shown.current > 0.004f && controls[i]->isVisible()) paintValue (g, places[i].control, values[i]);
}

//==============================================================================
// A knob's value while the pointer is on it or it is being turned: its name gives way to it, where and how the head has its
// names (on Tight round the foot of the knob, on the others along the plate).

size_t AmpView::indexOf (const HotSpot& h) const
{
    size_t i = 0;
    while (i + 1 < controls.size() && controls[i].get() != &h) ++i;
    return i;
}

float AmpView::getValueShown (const HotSpot& h) const { return values[indexOf (h)].shown.current; }

juce::Rectangle<int> AmpView::getValueArea (const HotSpot& h) const
{
    const auto c = places[indexOf (h)].control.centre;
    return juce::Rectangle<float> (c.x - 25.0f, c.y + 1.0f, 50.0f, 27.0f).transformedBy (stackToView()).getSmallestIntegerContainer();
}

void AmpView::tickValues (double dt)
{
    for (size_t i = 0; i < values.size(); ++i)
    {
        auto& h = *controls[i];
        if (h.getKind() != HotSpot::Kind::knob) continue;
        auto& v = values[i];
        if (! h.isVisible()) { v.shown.snap (0.0f); v.over = false; continue; }
        v.shown.setTarget (v.over || h.isDragging() || h.isTurning() || h.isTyping() ? 1.0f : 0.0f);
        bool changed = v.shown.tick (dt, 16.0f);
        if (v.shown.target > 0.5f)
            if (auto text = h.valueText().replace ("-", juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))); text != v.text) { v.text = text; changed = true; }
        if (changed) repaint (getValueArea (h));
    }
}

void AmpView::paintValue (juce::Graphics& g, const AmpArt::Control& c, const Value& v) const
{
    const float shown = v.shown.current * v.shown.current * (3.0f - 2.0f * v.shown.current);
    const auto name = captionFont(), font = art::font (5.6f, st::fonts::Weight::semibold, 0.04f);
    const bool round = shownAmp.model == AmpModel::tight;
    const float wide = juce::jmax (juce::GlyphArrangement::getStringWidth (name, c.caption.toUpperCase()), juce::GlyphArrangement::getStringWidth (font, v.text));

    // the face over the name, with a soft edge, so that none shows whatever light lies on it
    constexpr float R = StackGeometry::knobRadius + 10.4f, middle = 1.7f;             // of the letters, over their foot
    juce::Path along;
    if (round)
    {
        const float half = juce::radiansToDegrees (0.5f * wide / R);
        along = arc (c.centre.x, c.centre.y, R - middle, 180.0f - half, 180.0f + half);
    }
    else along = segment (c.centre.x - 0.5f * wide, c.centre.y + plateBaseline - middle, c.centre.x + 0.5f * wide, c.centre.y + plateBaseline - middle);
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (behindNames (shownAmp.model).withAlpha (shown * (i == 3 ? 1.0f : 0.35f)));
        g.strokePath (along, juce::PathStrokeType (7.6f - 0.6f * (float) i, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (style::text().withAlpha (shown));
    if (round) g.fillPath (underText (c.centre.x, c.centre.y, R + 0.3f, v.text, font));
    else art::drawText (g, v.text, c.centre.x, c.centre.y + plateBaseline + 0.3f, font, juce::Justification::horizontallyCentred);
}

} // namespace stg
