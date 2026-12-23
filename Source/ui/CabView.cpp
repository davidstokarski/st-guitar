#include "CabView.h"

namespace stg
{

namespace
{
    constexpr float defaultAngles[] = { 37.5f, 69.3f };        // where the pictures put the mics round their speakers
    const char* angleKey (int side) { return side == 0 ? "micAngleL" : "micAngleR"; }
}

namespace
{
    /** What a cab is like, under its name in the dock. */
    const char* voiceOf (CabModel c)
    {
        switch (c)
        {
            case CabModel::modern4x12: return "Full";
            case CabModel::reaper4x12: return "Focused";
            case CabModel::chime2x12: return "Bright";
            case CabModel::glass2x12: return "Smooth";
            case CabModel::brit4x12: return "Barking";
            case CabModel::count: break;
        }
        return "";
    }
}

//==============================================================================
/** A mic on the cab, to drag over the speakers. Bound to the side's position (typed by double-click, the wheel, the menu);
    a drag also sets the speaker. */
struct CabView::MicHandle : public st::ParameterControl
{
    MicHandle (CabView& o, int s)
        : st::ParameterControl (o.proc.param (ids::mic (s, "pos")), &o.proc.undoManager), owner (o), side (s),
          speaker (o.proc.param (ids::mic (s, "speaker")))
    {
        setTooltip (juce::String (s == 0 ? "Left" : "Right") + " mic: drag it over the speakers (how far from the middle sets the position)");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    CabView& owner;
    const int side;
    juce::RangedAudioParameter& speaker;
    juce::Path hit;
    bool hover = false, dragging = false;
    juce::Point<float> anchor, last;

    bool hitTest (int x, int y) override { return valueEntry.isOpen() || hit.contains ((float) x + 0.5f, (float) y + 0.5f); }
    void valueChanged() override {}
    void paint (juce::Graphics&) override {}

    juce::Point<float> inStack (const juce::MouseEvent& e) const
    {
        return e.getEventRelativeTo (&owner).position.transformedBy (owner.fromMockup().inverted());
    }
    void setSpeaker (int s)
    {
        speaker.setValueNotifyingHost (speaker.convertTo0to1 ((float) juce::jlimit (0, 3, s)));
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; owner.tick (0.0); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; owner.tick (0.0); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = false;
        if (e.mods.isPopupMenu())
        {
            const auto cab = owner.proc.readMic (side).cab;
            const int now = cabPlace (cab, juce::roundToInt (speaker.convertFrom0to1 (speaker.getValue())));
            showContextMenu ([this, now, cab] (juce::PopupMenu& m)
            {
                using Form = art::StackGeometry::Shape;
                const auto shape = owner.art.cabGeometry (side).shape;
                auto nameOf = [shape] (int i) -> juce::String
                {
                    if (shape == Form::low) return i % 2 == 0 ? "Left speaker" : "Right speaker";
                    if (shape != Form::tall) return i < 2 ? "Upper speaker" : "Lower speaker";
                    const char* names[] = { "Upper left speaker", "Upper right speaker", "Lower left speaker", "Lower right speaker" };
                    return names[i];
                };
                for (int i = 0; i < limits::numSpeakers; ++i)
                    if (cabHasSpeaker (cab, i)) m.addItem (nameOf (i), true, i == now, [safe = juce::Component::SafePointer<MicHandle> (this), i]
                    {
                        if (safe == nullptr) return;
                        safe->speaker.beginChangeGesture();
                        safe->setSpeaker (i);
                        safe->speaker.endChangeGesture();
                    });
                m.addSeparator();
            });
            return;
        }
        if (e.mods.isAltDown() || e.mods.isCommandDown())
        {
            speaker.beginChangeGesture();
            speaker.setValueNotifyingHost (speaker.getDefaultValue());
            speaker.endChangeGesture();
            resetToDefault();
            owner.setMicAngle (side, defaultAngles[side]);
            owner.tick (0.0);
            return;
        }
        dragging = true;
        anchor = owner.art.micAnchor (side);
        last = inStack (e);
        beginEdit();
        speaker.beginChangeGesture();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const auto p = inStack (e);
        anchor += (p - last) * (e.mods.isShiftDown() ? 0.125f : 1.0f);
        last = p;
        int s = 0;
        float pos = 0.0f, angle = 0.0f;
        owner.art.placeFor (side, anchor, s, pos, angle);
        // (past the rim the mic stays on it while the hand goes on, to the next speaker however far that is)
        setSpeaker (s);
        setNormalisedDuringEdit (param.convertTo0to1 (pos));
        if (pos > 0.002f) owner.setMicAngle (side, angle);
        owner.art.setTarget (side, s);
        owner.tick (0.0);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging)
        {
            endEdit();
            speaker.endChangeGesture();
            owner.art.setTarget (side, -1);
        }
        dragging = false;
        hover = contains (e.getPosition());
        owner.tick (0.0);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown()) return;
        openValueEntry (getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), 80), juce::jmin (getHeight(), 20)));
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX;
        if (std::abs (d) < 1.0e-4f) return;
        setNormalisedAsGesture (juce::jlimit (0.0f, 1.0f, param.getValue() + (d > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.002f : 0.02f)));
        owner.tick (0.0);
    }
};

/** The head: click it to open the Amp view. */
struct CabView::HeadLink : public juce::Component, public juce::SettableTooltipClient
{
    explicit HeadLink (CabView& o) : owner (o)
    {
        setTooltip ("The amp: click to open it");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    CabView& owner;
    juce::Path hit;
    bool hitTest (int x, int y) override { return hit.contains ((float) x + 0.5f, (float) y + 0.5f); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() && contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) owner.view.setView (View::amp);
    }
};

//==============================================================================
CabView::CabView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::cab)
{
    art.setAmp (proc.readSettings().amp);
    art.setCab (art::AmpArt::CabFace::of (proc.readMic (0).cab, proc.hasImpulseResponse (0)), art::AmpArt::CabFace::of (proc.readMic (1).cab, proc.hasImpulseResponse (1)));
    art::AmpArt::Options o;                                     // a little smaller than the pictures': the dock is under it
    o.floor = 903.0f;
    o.hw = 444.0f;
    art.build (o);
    for (int side = 0; side < 2; ++side)
    {
        panels[(size_t) side] = std::make_unique<MicPanel> (proc, view, side);
        addAndMakeVisible (*panels[(size_t) side]);
        const auto m = proc.readMic (side);
        micAlpha[(size_t) side].snap (! m.on ? 0.3f : proc.hasImpulseResponse (side) ? 0.45f : 1.0f);
    }
    head = std::make_unique<HeadLink> (*this);
    addAndMakeVisible (*head);
    for (int side = 0; side < 2; ++side)
    {
        handles[(size_t) side] = std::make_unique<MicHandle> (*this, side);
        addAndMakeVisible (*handles[(size_t) side]);
    }
    for (int i = 0; i < (int) CabModel::count; ++i)
    {
        const auto c = (CabModel) i;
        const auto name = juce::String (cabName (c)).replace ("x12", juce::String::charToString ((juce::juce_wchar) 0x00d7) + "12");
        auto spot = std::make_unique<HotSpot> (proc.param (ids::cab (0)), &proc.undoManager, HotSpot::Kind::select,
                                               name + ": click to play through this cab, right-click to put it on one side only");
        spot->selectValue = (float) i;
        spot->onSelect = [this, c] { chooseCab (c, true, true); };
        spot->onChosen = [this] { view.setCabs (proc.readMic (0).cab, true, true); };      // (Cmd-click: the first cab, on both)
        spot->extendContextMenu = [this, c] (juce::PopupMenu& m)
        {
            const std::pair<const char*, int> sides[] { { "Both sides", 3 }, { "Left side only", 1 }, { "Right side only", 2 } };
            const int now = (plays (0, c) ? 1 : 0) + (plays (1, c) ? 2 : 0);
            for (auto [text, which] : sides)
                m.addItem (text, true, now == which, [safe = juce::Component::SafePointer<CabView> (this), c, chosen = which]
                {
                    if (safe != nullptr) safe->chooseCab (c, (chosen & 1) != 0, (chosen & 2) != 0);
                });
            m.addSeparator();
        };
        dock.add (DockPicture::of (c), name, voiceOf (c), style::cabColour (c), std::move (spot));
    }
    addAndMakeVisible (dock);
    const auto a = proc.readSettings().amp;
    lamp.snap (a.power && ! a.standby ? 1.0f : 0.0f);
    tick (0.0);
}

CabView::~CabView() = default;

bool CabView::plays (int side, CabModel c) const { return ! proc.hasImpulseResponse (side) && proc.readMic (side).cab == c; }

/** One undo step. A side that plays an impulse response from a file keeps it when both are asked for and the other one has a
    cab; asked for alone, or with files on both, the cab takes the file's place. */
void CabView::chooseCab (CabModel c, bool leftSide, bool rightSide)
{
    const std::array<bool, 2> asked { leftSide, rightSide }, file { proc.hasImpulseResponse (0), proc.hasImpulseResponse (1) };
    const bool replace = ! (leftSide && rightSide) || (file[0] && file[1]);
    bool begun = false;
    auto begin = [&] { if (! begun) proc.undoManager.beginNewTransaction (juce::String ("Cab ") + cabName (c)); begun = true; };
    for (int side = 0; side < 2; ++side)
    {
        if (! asked[(size_t) side]) continue;
        if (file[(size_t) side] && replace) { begin(); proc.clearImpulseResponse (side, false); }
        if (proc.readMic (side).cab != c) begin();
    }
    view.setCabs (c, leftSide, rightSide);
    tick (0.0);
}

juce::Component& CabView::getMicHandle (int side) const noexcept { return *handles[(size_t) side]; }
juce::Component& CabView::getHead() const noexcept { return *head; }

float CabView::micAngle (int side) const
{
    return (float) (double) proc.uiState.getProperty (angleKey (side), (double) defaultAngles[side]);
}

void CabView::setMicAngle (int side, float degrees)
{
    proc.uiState.setProperty (angleKey (side), (double) degrees, nullptr);
}

juce::Point<float> CabView::micOnScreen (int side) const
{
    return art.micAnchor (side).transformedBy (fromMockup());
}

juce::Point<float> CabView::speakerOnScreen (int side, int speaker, float position, float angle) const
{
    const auto& g = art.cabGeometry (side);
    const auto c = g.speakers[(size_t) juce::jlimit (0, 3, speaker)];
    return art::polar (c.x, c.y, position * g.rim(), angle).transformedBy (fromMockup());
}

void CabView::resized()
{
    art.setTransform (fromMockup());
    for (int side = 0; side < 2; ++side)
        panels[(size_t) side]->setBounds (MicPanel::frameFor (side).transformedBy (fromMockup()).getSmallestIntegerContainer().expanded (1));
    placeHandles();
    dock.place (fromMockup());
}

/** The head and the mics, to click and drag, where they are drawn: another cab moves them. */
void CabView::placeHandles()
{
    auto outline = art.headOutline();
    outline.applyTransform (fromMockup());
    head->setBounds (outline.getBounds().getSmallestIntegerContainer());
    outline.applyTransform (juce::AffineTransform::translation ((float) -head->getX(), (float) -head->getY()));
    head->hit = outline;
    for (int side = 0; side < 2; ++side)
    {
        auto& h = *handles[(size_t) side];
        auto area = art.micHitArea (side);
        area.applyTransform (fromMockup());
        const auto b = area.getBounds().expanded (4.0f).getSmallestIntegerContainer();
        if (! h.dragging) h.setBounds (b);
        area.applyTransform (juce::AffineTransform::translation ((float) -h.getX(), (float) -h.getY()));
        h.hit = area;
    }
}

//==============================================================================
void CabView::tick (double dt)
{
    bool dirty = art.setAmp (proc.readSettings().amp);
    const auto a = proc.readSettings().amp;
    lamp.setTarget (a.power && ! a.standby ? 1.0f : 0.0f);
    dirty |= lamp.tick (dt, 9.0f);

    const std::array<MicParams, 2> m { proc.readMic (0), proc.readMic (1) };
    const std::array<bool, 2> ir { proc.hasImpulseResponse (0), proc.hasImpulseResponse (1) };
    const std::array<art::AmpArt::CabFace, 2> c { art::AmpArt::CabFace::of (m[0].cab, ir[0]), art::AmpArt::CabFace::of (m[1].cab, ir[1]) };
    bool moved = art.setCab (c[0], c[1]);                       // (another cab has its speakers elsewhere)
    for (int side = 0; side < 2; ++side)
    {
        const auto& h = *handles[(size_t) side];
        art::AmpArt::Mic mic;
        mic.model = m[(size_t) side].model;
        mic.speaker = m[(size_t) side].speaker;
        mic.position = m[(size_t) side].position;
        mic.angle = micAngle (side);
        mic.colour = c[(size_t) side].colour;
        mic.hot = (h.hover || h.dragging) && ! ir[(size_t) side];
        if (art.setMic (side, mic)) moved = true;
        auto& fade = micAlpha[(size_t) side];
        fade.setTarget (! m[(size_t) side].on ? 0.3f : ir[(size_t) side] ? 0.45f : 1.0f);
        dirty |= fade.tick (dt, 12.0f);
        handles[(size_t) side]->setInterceptsMouseClicks (! ir[(size_t) side], true);
    }
    if (moved)
    {
        placeHandles();
        dirty = true;
    }

    const auto& e = proc.getEngine();
    const float al = e.level (Part::amp);
    const std::array<float, 2> sl { m[0].on && ! ir[0] ? e.level (Part::cabLeft) : 0.0f, m[1].on && ! ir[1] ? e.level (Part::cabRight) : 0.0f };
    if (std::abs (al - ampLevel) > 0.005f || std::abs (sl[0] - sideLevels[0]) > 0.005f || std::abs (sl[1] - sideLevels[1]) > 0.005f
        || (al == 0.0f && ampLevel != 0.0f) || (sl[0] == 0.0f && sideLevels[0] != 0.0f) || (sl[1] == 0.0f && sideLevels[1] != 0.0f))
    {
        ampLevel = al;
        sideLevels = sl;
        dirty = true;
    }
    // which side has which cab: marked L and R while that isn't the same for both
    for (int i = 0; i < dock.size(); ++i)
    {
        const bool l = plays (0, (CabModel) i), r = plays (1, (CabModel) i);
        dock.setChosen (i, l || r, l && r ? "" : l ? "L" : r ? "R" : "");
    }
    if (dt > 0.0)
    {
        for (auto& p : panels) p->tick (dt);
        dock.tick (dt);
    }
    if (dirty) repaint();
}

void CabView::paint (juce::Graphics& g)
{
    art::AmpArt::Levels lv;
    lv.amp = ampLevel;
    lv.sides = sideLevels;
    lv.lamp = lamp.current;
    lv.micAlpha = { micAlpha[0].current, micAlpha[1].current };
    art.paint (g, lv);
}

} // namespace stg
