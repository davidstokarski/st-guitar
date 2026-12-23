#include "AmpView.h"

namespace stg
{

namespace
{
    using namespace art;

    /** What an amp is for, under its name in the row. */
    const char* voiceOf (AmpModel m)
    {
        switch (m)
        {
            case AmpModel::tight: return "Rhythm";
            case AmpModel::reaper: return "Modern";
            case AmpModel::chime: return "Jangle";
            case AmpModel::glass: return "Clean";
            case AmpModel::count: break;
        }
        return "";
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
        if (c.paramId == ids::reaperDrive) return "Drive: how hard the amp is driven; the loudness stays about the same";
        if (c.paramId == ids::reaperLow) return "Low: 12 dB either way around 50 Hz, 5 is flat";
        if (c.paramId == ids::reaperMid) return "Mid: 12 dB either way around 670 Hz, 5 is flat";
        if (c.paramId == ids::reaperHigh) return "High: 12 dB either way around 4 kHz, 5 is flat";
        if (c.paramId == ids::reaperPresence) return "Presence: up to 12 dB either way at the top, 5 is flat";
        if (c.paramId == ids::reaperVolume) return "Volume: 6 dB a step";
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
    juce::Path cutCorners (juce::Rectangle<float> r, float c)
    {
        juce::Path p;
        p.startNewSubPath (r.getX() + c, r.getY());
        p.lineTo (r.getRight() - c, r.getY());
        p.lineTo (r.getRight(), r.getY() + c);
        p.lineTo (r.getRight(), r.getBottom() - c);
        p.lineTo (r.getRight() - c, r.getBottom());
        p.lineTo (r.getX() + c, r.getBottom());
        p.lineTo (r.getX(), r.getBottom() - c);
        p.lineTo (r.getX(), r.getY() + c);
        p.closeSubPath();
        return p;
    }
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
        h.onChange = [this] { repaint(); };
        addChildComponent (h);
    }
    showControls();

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
    return juce::AffineTransform::translation (-800.0f, -231.0f).scaled (2.45f).translated (800.0f, 197.0f).followedBy (fromMockup());
}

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
    // the cab under the head fades out: shown to y 660, gone at 776
    art.setFadeDown (660.0f * kMockupUnit - (float) top, 776.0f * kMockupUnit - (float) top);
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
                                                           amps.back()->name + " (" + amps.back()->voice + "): click to load this amp and its cab"));
            ampSpots.back()->selectValue = (float) i;
            ampSpots.back()->onChosen = [this] { bringCab(); };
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
        const bool reaper = a.model == AmpModel::reaper, chime = a.model == AmpModel::chime, glass = a.model == AmpModel::glass;
        const auto outline = reaper ? cutCorners ({ x - w / 2, y, w, h }, 7.0f) : rr (x - w / 2, y, w, h, 6.0f);
        m.fill (outline, style::ampFace (a.model));
        m.line (outline, 1.0f);
        juce::Path handle;
        handle.startNewSubPath (x - 14.0f, y);
        if (reaper) { handle.lineTo (x - 10.0f, y - 5.5f); handle.lineTo (x + 10.0f, y - 5.5f); handle.lineTo (x + 14.0f, y); }
        else handle.cubicTo (x - 14.0f, y - 7.0f, x + 14.0f, y - 7.0f, x + 14.0f, y);
        m.line (handle, 1.0f);
        if (reaper)
        {
            m.line (cutCorners ({ x - w / 2 + 5.0f, y + 5.0f, w - 10.0f, 18.0f }, 3.0f), 0.5f);
            juce::Path blade;
            blade.startNewSubPath (x - 27.0f, y + 20.5f);
            blade.cubicTo (x - 18.0f, y + 11.0f, x + 4.0f, y + 6.0f, x + 22.0f, y + 8.0f);
            blade.lineTo (x + 23.0f, y + 12.0f);
            blade.cubicTo (x + 6.0f, y + 9.5f, x - 12.0f, y + 13.0f, x - 27.0f, y + 20.5f);
            blade.closeSubPath();
            m.line (blade, 0.9f);
            m.line (segment (x + 22.0f, y + 6.5f, x + 28.0f, y + 23.0f), 0.6f);
        }
        else if (chime)
        {
            // the lattice, and the bell in the middle of it
            const juce::Rectangle<float> win (x - w / 2 + 5.0f, y + 5.0f, w - 10.0f, 18.0f);
            m.line (art::roundedBox (win, 3.0f), 0.5f);
            for (int side = -1; side <= 1; side += 2)
                for (int j = 0; j < 14; ++j)
                {
                    const float x0 = win.getX() + 4.0f + (float) j * 6.5f, x1 = x0 + (float) side * 9.0f;
                    if (juce::jmin (x0, x1) < win.getX() + 1.0f || juce::jmax (x0, x1) > win.getRight() - 1.0f || std::abs (0.5f * (x0 + x1) - x) < 14.0f) continue;
                    m.line (segment (x0, win.getY() + 1.5f, x1, win.getBottom() - 1.5f), 0.4f);
                }
            juce::Path bell;
            bell.startNewSubPath (x - 7.0f, y + 19.5f);
            bell.cubicTo (x - 4.0f, y + 17.0f, x - 5.5f, y + 8.0f, x, y + 8.0f);
            bell.cubicTo (x + 5.5f, y + 8.0f, x + 4.0f, y + 17.0f, x + 7.0f, y + 19.5f);
            bell.closeSubPath();
            m.line (bell, 0.95f);
        }
        else if (glass)
        {
            // cut glass: facets from edge to edge
            const juce::Rectangle<float> win (x - w / 2 + 5.0f, y + 5.0f, w - 10.0f, 18.0f);
            m.line (art::roundedBox (win, 2.0f), 0.6f);
            const std::array<float, 9> up { 0.0f, 0.10f, 0.24f, 0.37f, 0.49f, 0.62f, 0.75f, 0.88f, 1.0f }, down { 0.05f, 0.17f, 0.30f, 0.44f, 0.56f, 0.68f, 0.82f, 0.95f, 1.0f };
            for (size_t j = 0; j + 1 < up.size(); ++j)
            {
                const float a0 = win.getX() + win.getWidth() * up[j], b0 = win.getX() + win.getWidth() * down[j], a1 = win.getX() + win.getWidth() * up[j + 1];
                m.line (segment (a0, win.getY(), b0, win.getBottom()), j % 3 == 1 ? 0.8f : 0.45f);
                m.line (segment (b0, win.getBottom(), a1, win.getY()), j % 3 == 2 ? 0.8f : 0.45f);
            }
        }
        else
        {
            m.line (rr (x - w / 2 + 5.0f, y + 5.0f, w - 10.0f, h - 10.0f, 3.0f), 0.5f);
            for (int j = 0; j < 3; ++j)
            {
                const float yy = y + 11.0f + (float) j * 5.0f;
                juce::Path q;
                q.startNewSubPath (x - w / 2 + 11.0f, yy);
                for (int t = 1; t <= 8; ++t)
                    q.quadraticTo (x - w / 2 + 11.0f + ((float) t - 0.5f) * 9.25f, yy + (t % 2 != 0 ? -1.6f : 1.6f), x - w / 2 + 11.0f + (float) t * 9.25f, yy);
                m.line (q, 0.45f);
            }
        }
        for (float dx = -30.0f; dx <= 30.0f; dx += 12.0f) m.line (circle (x + dx, y + h - (a.model == AmpModel::tight ? 9.5f : 8.5f), 2.2f), 1.0f);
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
            juce::PathStrokeType (5.0f).createStrokedPath (ring, outline);
            a.glow.shadow (ring, col.withAlpha (0.4f), 6.0f);
        }
        placeRow();
    }
}

/** Another head brings its own cab along, on each side that has the cab of the head before it. A cab chosen by hand stays.
    One undo step with the head. */
void AmpView::bringCab()
{
    const auto from = shownAmp.model, to = proc.readSettings().amp.model;
    if (from == to) return;
    for (int side = 0; side < limits::numSides; ++side)
    {
        if (proc.readMic (side).cab != matchingCab (from)) continue;
        auto& p = proc.param (ids::cab (side));
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.convertTo0to1 ((float) (int) matchingCab (to)));
        p.endChangeGesture();
    }
}

void AmpView::placeRow()
{
    const auto t = fromMockup();
    const int n = (int) amps.size();
    const int sel = (int) shownAmp.model;
    for (int i = 0; i < n; ++i)
    {
        const float middle = n > visible() ? (float) sel + scroll.current : 0.5f * (float) (n - 1);      // all of them, while they fit
        const float x = 800.0f + ((float) i - middle) * spacing;
        auto& a = *amps[(size_t) i];
        const auto shift = juce::AffineTransform::translation (x, 0.0f).followedBy (t);
        a.shift = shift;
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
            g.reduceClipRegion (a->art.getBounds().transformedBy (a->shift).expanded (2.0f).getSmallestIntegerContainer());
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
    if (! (a == shownAmp))
    {
        const bool model = a.model != shownAmp.model;
        shownAmp = a;
        art.setAmp (a);
        if (model) { showControls(); buildRow(); scroll.snap (0.0f); placeRow(); }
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
    paintRow (g);
}

} // namespace stg
