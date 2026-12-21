#include "AmpView.h"

namespace stg
{

namespace
{
    using namespace art;

    bool same (const AmpParams& a, const AmpParams& b) noexcept
    {
        return a.model == b.model && a.power == b.power && a.standby == b.standby && a.input == b.input && a.bright == b.bright
            && a.crunch == b.crunch && juce::approximatelyEqual (a.gain, b.gain) && juce::approximatelyEqual (a.low, b.low)
            && juce::approximatelyEqual (a.mid, b.mid) && juce::approximatelyEqual (a.high, b.high)
            && juce::approximatelyEqual (a.presence, b.presence) && juce::approximatelyEqual (a.resonance, b.resonance)
            && juce::approximatelyEqual (a.master, b.master);
    }

    /** What an amp is for, under its name in the row. */
    const char* voiceOf (AmpModel m)
    {
        switch (m)
        {
            case AmpModel::tight: return "Rhythm";
            case AmpModel::count: break;
        }
        return "";
    }

    juce::String tipFor (const AmpArt::Control& c)
    {
        if (c.paramId == ids::ampInput) return c.value < 0.5f ? "High input: the guitar into the full gain" : "Low input: the guitar into 6 dB less gain";
        if (c.paramId == ids::ampGain) return "Gain: how hard the preamp is driven";
        if (c.paramId == ids::ampBright) return "Bright: more top end, most at low gain";
        if (c.paramId == ids::ampCrunch) return "Crunch: a harder, tighter clip";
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

    juce::Path rr (float x, float y, float w, float h, float r) { return roundedBox ({ x, y, w, h }, r); }
}

/** A chevron at an end of the row of amps (only while there are more than fit). */
struct AmpView::Arrow : public juce::Component, public juce::SettableTooltipClient
{
    std::function<void()> onClick;
    bool pointsRight = false;
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }
    void paint (juce::Graphics& g) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float s = 9.0f * kMockupUnit, d = pointsRight ? 4.0f * kMockupUnit : -4.0f * kMockupUnit;
        juce::Path p;
        p.startNewSubPath (c.x - d, c.y - s);
        p.lineTo (c.x + d, c.y);
        p.lineTo (c.x - d, c.y + s);
        g.setColour (isMouseOver() ? style::text() : style::textFooter());
        g.strokePath (p, juce::PathStrokeType (1.8f * kMockupUnit, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
};

//==============================================================================
AmpView::AmpView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::amp)
{
    AmpArt::Options o;
    o.cutBelow = 512.0f;
    // LineArt strokes in pixels, so lines keep their width at this size as the picture's non-scaling strokes do; a little
    // wider than elsewhere, as the picture's lines read on the larger head
    o.lineScale = 1.3f;
    o.mics = false;
    shownAmp = proc.readSettings().amp;
    art.setAmp (shownAmp);
    art.build (o);
    shownOnce = true;
    lamp.snap (shownAmp.power && ! shownAmp.standby ? 1.0f : 0.0f);

    for (auto& c : art.controls())
    {
        if (c.paramId.isEmpty()) continue;
        const auto kind = c.kind == AmpArt::Control::Kind::knob ? HotSpot::Kind::knob
                        : c.kind == AmpArt::Control::Kind::jack ? HotSpot::Kind::select
                        : HotSpot::Kind::toggle;
        controls.push_back (std::make_unique<HotSpot> (proc.param (c.paramId), &proc.undoManager, kind, tipFor (c)));
        auto& h = *controls.back();
        h.selectValue = c.value;
        h.onChange = [this] { repaint(); };
        addAndMakeVisible (h);
    }

    left = std::make_unique<Arrow>();
    right = std::make_unique<Arrow>();
    right->pointsRight = true;
    left->onClick = [this] { scrollRow (-1); };
    right->onClick = [this] { scrollRow (1); };
    left->setTooltip ("More amps");
    right->setTooltip ("More amps");
    addChildComponent (*left);
    addChildComponent (*right);
    buildRow();
}

AmpView::~AmpView() = default;

juce::AffineTransform AmpView::stackToView() const
{
    return juce::AffineTransform::translation (-800.0f, -231.0f).scaled (1.86f).translated (800.0f, 236.0f).followedBy (fromMockup());
}

HotSpot* AmpView::getControl (const juce::String& paramId, float selectValue) const
{
    for (auto& c : controls)
        if (c->getParameter().getParameterID() == paramId && (selectValue < 0.0f || juce::approximatelyEqual (c->selectValue, selectValue)))
            return c.get();
    return nullptr;
}

void AmpView::resized()
{
    const auto t = stackToView();
    art.setTransform (t);
    // the cab under the head fades out: shown to the picture's y 586, gone at 756
    art.setFadeDown (586.0f * kMockupUnit - (float) top, 755.84f * kMockupUnit - (float) top);
    const float scale = std::sqrt (std::abs (t.getDeterminant()));
    size_t i = 0;
    for (auto& c : art.controls())
    {
        if (c.paramId.isEmpty()) continue;
        auto& h = *controls[i++];
        const auto centre = c.centre.transformedBy (t);
        const float r = c.radius * scale;
        const float w = juce::jmax (2.0f * r, h.getKind() == HotSpot::Kind::knob ? 64.0f : 2.0f * r);
        h.setBounds (juce::Rectangle<float> (w, juce::jmax (2.0f * r, h.getKind() == HotSpot::Kind::knob ? 2.0f * r + 4.0f : 2.0f * r)).withCentre (centre).getSmallestIntegerContainer());
        h.setHitCircle (centre - h.getPosition().toFloat(), r);
        h.entryArea = juce::Rectangle<int> (60, 20).withCentre ((centre - h.getPosition().toFloat()).roundToInt());
    }
    placeRow();
}

//==============================================================================
void AmpView::buildRow()
{
    const auto chosen = shownAmp.model;
    for (int i = 0; i < (int) AmpModel::count; ++i)
    {
        if ((int) amps.size() <= i)
        {
            auto a = std::make_unique<Amp>();
            a->model = (AmpModel) i;
            a->name = ampName (a->model);
            a->voice = voiceOf (a->model);
            amps.push_back (std::move (a));
            ampSpots.push_back (std::make_unique<HotSpot> (proc.param (ids::ampModel), &proc.undoManager, HotSpot::Kind::select,
                                                           amps.back()->name + " (" + amps.back()->voice + "): click to load this amp"));
            ampSpots.back()->selectValue = (float) i;
            ampSpots.back()->setMouseCursor (juce::MouseCursor::PointingHandCursor);
            addAndMakeVisible (*ampSpots.back());
        }
        auto& a = *amps[(size_t) i];
        const bool sel = a.model == chosen;
        if (sel == a.selected && ! a.art.isEmpty()) continue;
        a.selected = sel;
        const auto col = style::ampColour (a.model), ink = sel ? style::hot (col, 0.15f) : col;
        // the mini amp, drawn round x = 0 (the row moves it)
        auto& m = a.art;
        m.clear();
        m.setColour (ink);
        constexpr float w = 96.0f, h = 40.0f, x = 0.0f, y = rowY - 6.0f;
        m.fill (rr (x - w / 2, y, w, h, 6.0f), style::hardwareFace());
        m.line (rr (x - w / 2, y, w, h, 6.0f), 1.0f);
        m.line (rr (x - w / 2 + 5.0f, y + 5.0f, w - 10.0f, h - 10.0f, 3.0f), 0.5f);
        juce::Path handle;
        handle.startNewSubPath (x - 14.0f, y);
        handle.cubicTo (x - 14.0f, y - 7.0f, x + 14.0f, y - 7.0f, x + 14.0f, y);
        m.line (handle, 1.0f);
        for (int j = 0; j < 3; ++j)
        {
            const float yy = y + 11.0f + (float) j * 5.0f;
            juce::Path q;
            q.startNewSubPath (x - w / 2 + 11.0f, yy);
            for (int t = 1; t <= 8; ++t)
                q.quadraticTo (x - w / 2 + 11.0f + ((float) t - 0.5f) * 9.25f, yy + (t % 2 != 0 ? -1.6f : 1.6f), x - w / 2 + 11.0f + (float) t * 9.25f, yy);
            m.line (q, 0.45f);
        }
        for (float dx = -30.0f; dx <= 30.0f; dx += 12.0f) m.line (circle (x + dx, y + h - 9.5f, 2.2f), 1.0f);
        m.text (a.name, x, rowY + 62.0f, font (14.5f), sel ? style::text() : style::textFooter(), juce::Justification::horizontallyCentred);
        m.text (a.voice, x, rowY + 81.0f, font (12.0f, st::fonts::Weight::medium), sel ? style::textDim() : style::textFaint(), juce::Justification::horizontallyCentred);
        // the chosen one glows
        a.glow.clear();
        a.glow.setColour (col);
        if (sel)
        {
            juce::Path e;
            e.addEllipse (x - 84.0f, rowY + 42.0f - 52.0f, 168.0f, 104.0f);
            a.glow.shadow (e, col.withAlpha (0.16f), 14.0f);
            juce::Path ring;
            juce::PathStrokeType (5.0f).createStrokedPath (ring, rr (x - 48.0f, rowY - 6.0f, 96.0f, 40.0f, 6.0f));
            a.glow.shadow (ring, col.withAlpha (0.4f), 6.0f);
        }
        placeRow();
    }
}

void AmpView::placeRow()
{
    const auto t = fromMockup();
    const int n = (int) amps.size();
    const int sel = (int) shownAmp.model;
    for (int i = 0; i < n; ++i)
    {
        const float x = 800.0f + ((float) (i - sel) - scroll.current) * spacing;
        auto& a = *amps[(size_t) i];
        const auto shift = juce::AffineTransform::translation (x, 0.0f).followedBy (t);
        a.art.setTransform (shift);
        a.glow.setTransform (shift);
        ampSpots[(size_t) i]->setBounds (juce::Rectangle<float> (x - 60.0f, rowY - 14.0f, 120.0f, 104.0f).transformedBy (t).getSmallestIntegerContainer());
        ampSpots[(size_t) i]->setVisible (x > 250.0f && x < 1350.0f);
    }
    const bool more = n > visible();
    left->setVisible (more);
    right->setVisible (more);
    left->setBounds (juce::Rectangle<float> (204.0f, rowY - 4.0f, 30.0f, 38.0f).transformedBy (t).getSmallestIntegerContainer());
    right->setBounds (juce::Rectangle<float> (1366.0f, rowY - 4.0f, 30.0f, 38.0f).transformedBy (t).getSmallestIntegerContainer());
}

void AmpView::scrollRow (int by)
{
    const int n = (int) amps.size(), sel = (int) shownAmp.model;
    if (n <= visible()) { scroll.setTarget (0.0f); return; }
    // the offset (in amps) of the row's middle from the chosen one, kept so the row's ends stay inside
    const float lo = (float) -sel + (float) (visible() - 1) * 0.5f - 0.5f, hi = (float) (n - 1 - sel) - (float) (visible() - 1) * 0.5f + 0.5f;
    scroll.setTarget (juce::jlimit (juce::jmin (lo, hi), juce::jmax (lo, hi), scroll.target + (float) by));
}

void AmpView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto row = juce::Rectangle<float> (250.0f, rowY - 40.0f, 1100.0f, 170.0f).transformedBy (fromMockup());
    if (! row.contains (e.position) || (int) amps.size() <= visible()) return;
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : w.deltaY;
    if (std::abs (d) > 0.01f) scrollRow (d > 0 ? -1 : 1);
}

void AmpView::paintRow (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (juce::Rectangle<float> (250.0f, rowY - 40.0f, 1100.0f, 170.0f).transformedBy (fromMockup()).getSmallestIntegerContainer());
    for (auto& a : amps)
    {
        a->glow.paint (g, 0.0f);
        if (a->selected) a->art.paint (g, 0.6f / 0.55f);
        else
        {
            juce::Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (a->art.getBounds().transformedBy (fromMockup().translated (0.0f, 0.0f)).expanded (400.0f, 4.0f).getSmallestIntegerContainer());
            g.beginTransparencyLayer (0.62f);
            a->art.paint (g, 0.6f / 0.55f);
            g.endTransparencyLayer();
        }
    }
}

//==============================================================================
void AmpView::tick (double dt)
{
    const auto a = proc.readSettings().amp;
    if (! same (a, shownAmp))
    {
        const bool model = a.model != shownAmp.model;
        shownAmp = a;
        art.setAmp (a);
        if (model) { buildRow(); scroll.snap (0.0f); placeRow(); }
        repaint();
    }
    lamp.setTarget (a.power && ! a.standby ? 1.0f : 0.0f);
    if (lamp.tick (dt, 9.0f)) repaint();
    if (scroll.tick (dt, 10.0f)) { placeRow(); repaint(); }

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

    // the cab under the head: each side's colour (only the top shows)
    const auto ml = proc.readMic (0), mr = proc.readMic (1);
    const auto cl = style::sideColour (ml.cab, proc.hasImpulseResponse (0)), cr = style::sideColour (mr.cab, proc.hasImpulseResponse (1));
    if (art.setCab (cl, cr, cl != cr)) repaint();
}

void AmpView::paint (juce::Graphics& g)
{
    AmpArt::Levels lv;
    lv.amp = ampLevel;
    lv.sides = { proc.readMic (0).on ? sideLevels[0] : 0.0f, proc.readMic (1).on ? sideLevels[1] : 0.0f };
    lv.lamp = lamp.current;
    art.paint (g, lv);
    paintRow (g);
}

} // namespace stg
