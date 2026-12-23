#include "RackArt.h"

namespace stg
{

namespace
{
    struct KnobSpec { const juce::String* id; const char* caption; const char* tooltip; };

    std::vector<KnobSpec> knobsOf (RackId r)
    {
        switch (r)
        {
            case RackId::comp:
                return { { &ids::compThresh, "Threshold", "Threshold: the level above which the compressor works" },
                         { &ids::compRatio, "Ratio", "Ratio: how hard it holds back what goes over the threshold" },
                         { &ids::compAttack, "Attack", "Attack: how fast it takes hold" },
                         { &ids::compRelease, "Release", "Release: how fast it lets go" },
                         { &ids::compMakeup, "Makeup", "Makeup: gain after the compressor" },
                         { &ids::compMix, "Mix", "Mix: how much of the compressed sound is heard (to the right: all of it)" } };
            case RackId::delay:
                return { { &ids::delayTime, "Time", "Time: of the repeats (with Sync on: the note at the host's tempo)" },
                         { &ids::delayFeedback, "Feedback", "Feedback: how many repeats" },
                         { &ids::delayTone, "Tone", "Tone: darker repeats to the left, brighter to the right" },
                         { &ids::delayMix, "Mix", "Mix: how loud the repeats are" } };
            case RackId::reverb:
            case RackId::count:
            default:
                return { { &ids::reverbPre, "Pre-delay", "Pre-delay: time before the room answers" },
                         { &ids::reverbSize, "Size", "Size: of the space" },
                         { &ids::reverbDecay, "Decay", "Decay: how long it rings" },
                         { &ids::reverbDamp, "Damping", "Damping: how soon the highs die away" },
                         { &ids::reverbMix, "Mix", "Mix: how loud the space is" } };
        }
    }

    const char* onTooltip (RackId r)
    {
        switch (r)
        {
            case RackId::comp:  return "On: turns the Compressor on or off";
            case RackId::delay: return "On: turns the Delay on or off";
            case RackId::reverb: case RackId::count: default: return "On: turns the Reverb on or off";
        }
    }

    /** A line down the ear's edge that fades at both ends. */
    void earLine (art::LineArt& a, float x, float y0, float y1)
    {
        const auto c = style::rest (a.getColour());
        juce::ColourGradient g (c.withAlpha (0.0f), x, y0, c.withAlpha (0.0f), x, y1, false);
        g.addColour (0.2, c.withAlpha (0.35f));
        g.addColour (0.8, c.withAlpha (0.35f));
        juce::Path p;
        p.addRectangle (x - 0.5f, y0, 1.0f, y1 - y0);
        a.top (p, g);
    }
}

float RackUnit::needleAngle (float db) noexcept
{
    const float d = juce::jmax (0.0f, -db);
    return juce::jlimit (-48.0f, 48.0f, d <= 5.0f ? 38.0f * (1.0f - d / 5.0f) : -38.0f * (d - 5.0f) / 15.0f);
}

RackUnit::RackUnit (StGuitarProcessor& p, RackId id) : Hardware (p, style::rackColour (id), rackPart (id)), unit (id)
{
    setSwitch (rackSwitch (id));
    needle.snap (needleAngle (0.0f));
    build();
}

void RackUnit::build()
{
    const float w = width, h = height, fx0 = ear, fw = w - 2.0f * ear, cy = h * 0.5f;
    auto& a = body;
    a.clear();
    ink.clear();
    auto engrave = [this] (float x, float y, const juce::String& t, float size, float tracking = 0.16f, juce::Justification j = juce::Justification::horizontallyCentred)
    {
        ink.add (hw::upper (t), x, y, hw::engraved (size, tracking), j);
    };

    const auto panel = art::roundedBox ({ 0.0f, 0.0f, w, h }, 8.0f);
    art::body (a, panel);
    a.line (panel, 0.95f);
    a.line (art::roundedBox ({ 3.5f, 3.5f, w - 7.0f, h - 7.0f }, 5.0f), 0.3f);
    earLine (a, fx0, 6.0f, h - 6.0f);
    earLine (a, w - ear, 6.0f, h - 6.0f);
    for (float x : { ear * 0.5f, w - ear * 0.5f })
    {
        art::screw (a, x, 24.0f);
        art::screw (a, x, h - 24.0f);
        art::grip (a, x, cy);
    }

    // name and power
    engrave (fx0 + 26.0f, 30.0f, rackName (unit), 10.5f, 0.24f, juce::Justification::left);
    const auto lamp = lampAt();
    art::led (a, lamp.x, lamp.y, false, 4.5f);
    engrave (lamp.x, cy + 36.0f, "On", 8.0f);
    addControl (rackSwitch (unit), HardwareControl::Kind::toggle, { lamp.x - 22.0f, lamp.y - 22.0f, 44.0f, 58.0f }, onTooltip (unit));
    std::vector<art::Feature> feats { art::Feature::box ({ fx0 + 10.0f, 12.0f, 200.0f, 26.0f }, 12.0f), art::Feature::circle (lamp, 22.0f) };

    // the window: a meter, a readout or a choice
    const auto wb = window();
    const float wx = wb.getX(), wy = wb.getY(), ww = wb.getWidth(), wh = wb.getHeight();
    feats.push_back (art::Feature::box (wb.expanded (8.0f), 16.0f));
    a.fill (art::roundedBox (wb, 10.0f), style::well());
    a.line (art::roundedBox (wb, 10.0f), 0.75f);
    a.line (art::roundedBox (wb.reduced (3.0f), 7.5f), 0.22f);
    if (unit == RackId::comp)
    {
        // a needle meter of the gain reduction (the needle is drawn live)
        const float px = wx + ww * 0.5f, py = wy + wh + 26.0f, R = wh + 4.0f;
        for (int i = 0; i <= 10; ++i)
        {
            const float an = -48.0f + 9.6f * (float) i;
            const auto p0 = art::polar (px, py, R - 12.0f, an), p1 = art::polar (px, py, R - (i % 5 != 0 ? 18.0f : 22.0f), an);
            if (i >= 7) a.lit (art::segment (p0.x, p0.y, p1.x, p1.y), 1.3f);
            else a.line (art::segment (p0.x, p0.y, p1.x, p1.y), i % 5 != 0 ? 0.4f : 0.7f);
        }
        a.line (art::arc (px, py, R - 12.0f, -48.0f, 48.0f), 0.4f);
        engrave (px, wy + wh - 10.0f, "Gain reduction", 7.0f, 0.18f);
        for (auto [s, an] : { std::pair<const char*, float> { "\xe2\x88\x92" "20", -38.0f }, { "\xe2\x88\x92" "5", 0.0f }, { "0", 38.0f } })
        {
            const auto t = art::polar (px, py, R - 30.0f, an);
            a.text (juce::String::fromUTF8 (s), t.x, t.y + 3.0f, art::font (8.0f), style::textFaint(), juce::Justification::horizontallyCentred);
        }
    }
    else if (unit == RackId::reverb)
    {
        // the kind of space: three lamps (their light is drawn live)
        for (int i = 0; i < 3; ++i)
        {
            const float lx = wx + 30.0f + (float) i * 60.0f, ly = wy + wh * 0.5f - 6.0f;
            a.line (art::circle (lx, ly, 5.0f), 0.7f);
            engrave (lx, ly + 24.0f, reverbTypeNames[i], 8.0f, 0.14f);
        }
        auto& c = addControl (ids::reverbType, HardwareControl::Kind::choice, wb, "The kind of space: click Room, Hall or Plate");
        c.choiceAt = [wx, ww] (juce::Point<float> p) { return juce::jlimit (0, 2, (int) std::floor ((p.x - wx) / (ww / 3.0f))); };
    }

    // knobs and switches
    const auto knobs = knobsOf (unit);
    const float k0 = ear + 330.0f, dk = unit == RackId::comp ? 96.0f : 104.0f, ky = cy + 2.0f;
    auto knobAt = [&] (const juce::String& id, float x, const KnobSpec& k)
    {
        const float capY = ky + 42.0f;
        auto area = juce::Rectangle<float> (2.9f * 19.0f, 2.9f * 19.0f).withCentre ({ x, ky - 6.0f + 1.9f });
        const float capW = juce::GlyphArrangement::getStringWidth (hw::engraved (8.5f), hw::upper (k.caption));
        area = area.getUnion ({ x - juce::jmax (30.0f, capW * 0.5f + 8.0f), capY - 12.0f, juce::jmax (60.0f, capW + 16.0f), 17.0f });
        auto& c = addControl (id, HardwareControl::Kind::knob, area, k.tooltip);
        c.drawValue = [x, ky] (art::LineArt& la, float v) { hw::knob (la, x, ky - 6.0f, 19.0f, v); };
        c.showValueAt ({ x, capY }, 8.5f, capW);
        c.entryArea = { x - 32.0f, capY - 12.0f, 64.0f, 16.0f };
        return &c;
    };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const float x = k0 + (float) i * dk;
        engrave (x, ky + 42.0f, knobs[i].caption, 8.5f);
        auto* c = knobAt (*knobs[i].id, x, knobs[i]);
        feats.push_back (art::Feature::circle ({ x, ky }, 34.0f));
        if (unit == RackId::delay && i == 0)
        {
            // Time: the time, or the note while Sync is on (two controls in one place)
            timeKnob = c;
            noteKnob = knobAt (ids::delayNote, x, { &ids::delayNote, "Time", "Time: the note of the repeats at the host's tempo (Sync is on)" });
        }
    }
    if (unit == RackId::delay)
    {
        const std::pair<const juce::String*, const char*> minis[] = { { &ids::delaySync, "Sync" }, { &ids::delayPingPong, "Ping-pong" } };
        const char* tips[] = { "Sync: the time follows the host's tempo as a note", "Ping-pong: the repeats go from side to side" };
        for (int i = 0; i < 2; ++i)
        {
            const float x = k0 + (float) knobs.size() * dk + (float) i * 64.0f - 10.0f;
            engrave (x, ky + 42.0f, minis[i].second, 8.5f);
            auto& c = addControl (*minis[i].first, HardwareControl::Kind::toggle, { x - 24.0f, ky - 24.0f, 48.0f, 70.0f }, tips[i]);
            c.drawValue = [x, ky] (art::LineArt& la, float v) { art::miniToggle (la, x, ky - 4.0f, v >= 0.5f); };
            feats.push_back (art::Feature::circle ({ x, ky }, 24.0f));
        }
    }

    // behind it all, lines from the edge in to the controls
    const juce::Rectangle<float> inner (fx0 + 6.0f, 6.0f, fw - 12.0f, h - 12.0f);
    art::field (a, { fx0, 0.0f, fw, h }, [inner] (float x, float y) { return art::sdRoundRect (x, y, inner, 4.0f); }, feats, 6, 0.22f, 0.12f);

    finish();
    noteInk.setColour (colour);
    noteInk.setTransform (toLocal());
    timeGlow.setTransform (toLocal());
    timeText.setTransform (toLocal());
    for (size_t i = 0; i < choice.size(); ++i)
        choice[i].snap (unit == RackId::reverb && (int) i == juce::roundToInt (proc.param (ids::reverbType).convertFrom0to1 (proc.param (ids::reverbType).getValue())) ? 1.0f : 0.0f);
    if (unit == RackId::delay)
    {
        const auto [t, n] = readout();
        setReadout (t, n);
    }
}

std::pair<juce::String, juce::String> RackUnit::readout() const
{
    const auto s = proc.readSettings();
    const bool sync = proc.param (ids::delaySync).getValue() >= 0.5f;
    const auto time = juce::String (juce::roundToInt (s.delay.seconds * 1000.0f));
    if (! sync) return { time, "Not synced" };
    auto& note = proc.param (ids::delayNote);
    return { time, note.getText (note.getValue(), 32) + juce::String::fromUTF8 (" \xc2\xb7 Synced") };
}

void RackUnit::setReadout (const juce::String& time, const juce::String& note)
{
    if (time == shownTime && note == shownNote) return;
    shownTime = time;
    shownNote = note;
    const auto wb = window();
    const float cx = wb.getCentreX(), base = wb.getY() + wb.getHeight() * 0.5f + 8.0f;
    const auto big = art::font (30.0f, st::fonts::Weight::semibold, 0.02f), small = art::font (14.0f, st::fonts::Weight::semibold);
    const float wBig = juce::GlyphArrangement::getStringWidth (big, time), wSmall = juce::GlyphArrangement::getStringWidth (small, "ms");
    const float left = cx - (wBig + 4.0f + wSmall) * 0.5f;
    const auto digits = hw::textOutline (time, left, base, big, juce::Justification::left);
    const auto unitText = hw::textOutline ("ms", left + wBig + 4.0f, base, small, juce::Justification::left);
    const auto c = colour;
    timeGlow.set ([digits, unitText, c] (juce::Graphics& g)
    {
        g.setColour (c.withAlpha (0.55f));
        g.fillPath (digits);
        g.fillPath (unitText);
    }, digits.getBounds().getUnion (unitText.getBounds()), 3.0f);
    timeText.set ([digits, unitText, c] (juce::Graphics& g)
    {
        g.setColour (style::hot (c, 0.45f));
        g.fillPath (digits);
        g.setColour (style::hot (c, 0.2f));
        g.fillPath (unitText);
    }, digits.getBounds().getUnion (unitText.getBounds()));
    noteInk.clear();
    noteInk.add (hw::upper (note), cx, wb.getBottom() - 12.0f, hw::engraved (7.0f, 0.16f));
    repaint (windowInLocal());
}

juce::Rectangle<int> RackUnit::windowInLocal() const
{
    return window().transformedBy (toLocal()).expanded (2.0f).getSmallestIntegerContainer();
}

void RackUnit::tick (double dt)
{
    Hardware::tick (dt);
    if (unit == RackId::comp)
    {
        const float target = needleAngle (switchedOn() ? proc.getEngine().comp.getGainReductionDb() : 0.0f);
        needle.setTarget (target);
        needle.tick (dt, target < needle.current ? 30.0f : 9.0f);
        if (std::abs (needle.current - paintedNeedle) > 0.05f) repaint (windowInLocal());
    }
    else if (unit == RackId::delay)
    {
        const bool sync = proc.param (ids::delaySync).getValue() >= 0.5f;
        if (timeKnob != nullptr && timeKnob->isVisible() == sync) { timeKnob->setVisible (! sync); noteKnob->setVisible (sync); }
        const auto [t, n] = readout();
        setReadout (t, n);
    }
    else if (unit == RackId::reverb)
    {
        auto& type = proc.param (ids::reverbType);
        const int now = juce::roundToInt (type.convertFrom0to1 (type.getValue()));
        bool moves = false;
        for (size_t i = 0; i < choice.size(); ++i)
        {
            choice[i].setTarget ((int) i == now ? 1.0f : 0.0f);
            moves = choice[i].tick (dt, 16.0f) || moves;
        }
        if (moves) repaint (windowInLocal());
    }
}

void RackUnit::paintLive (juce::Graphics& g)
{
    const auto m = toLocal();
    const float u = std::sqrt (std::abs (m.getDeterminant())), lv = glow(), on = onAmount.current;
    paintLampLight (g, lampAt().transformedBy (m), 4.5f * u, colour, on, lv);

    // the window's light, from its foot
    const auto wb = window();
    juce::Path inside = art::roundedBox (wb.reduced (1.0f), 9.0f);
    inside.applyTransform (m);
    const juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (inside);
    const auto foot = juce::Point<float> (wb.getCentreX(), wb.getBottom()).transformedBy (m);
    if (lv > 0.002f)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.34f * lv), foot, colour.withAlpha (0.0f), foot.translated (wb.getWidth() * 0.62f * u, 0.0f), true));
        g.fillRect (inside.getBounds());
    }
    const float bright = 0.3f + 0.7f * on;
    if (unit == RackId::comp)
    {
        const float px = wb.getCentreX(), py = wb.getBottom() + 26.0f, R = wb.getHeight() + 4.0f;
        paintedNeedle = needle.current;
        const auto from = juce::Point<float> (px, py).transformedBy (m), to = art::polar (px, py, R - 8.0f, paintedNeedle).transformedBy (m);
        juce::Path n;
        n.startNewSubPath (from);
        n.lineTo (to);
        const juce::PathStrokeType::EndCapStyle round = juce::PathStrokeType::rounded;
        for (auto [wd, al] : { std::pair<float, float> { 10.0f, 0.06f }, { 7.0f, 0.1f }, { 4.4f, 0.18f } })
        {
            g.setColour (colour.withAlpha (al * bright));
            g.strokePath (n, juce::PathStrokeType (wd * u, juce::PathStrokeType::curved, round));
        }
        g.setColour (style::hot (colour, 0.3f).withMultipliedAlpha (bright));
        g.strokePath (n, juce::PathStrokeType (1.4f * u, juce::PathStrokeType::curved, round));
    }
    else if (unit == RackId::delay)
    {
        timeGlow.paint (g, bright);
        timeText.paint (g, bright);
        noteInk.paint (g, lv);
    }
    else if (unit == RackId::reverb)
    {
        for (size_t i = 0; i < choice.size(); ++i)
        {
            const float k = choice[i].current * bright;
            if (k <= 0.002f) continue;
            const auto c = juce::Point<float> (wb.getX() + 30.0f + (float) i * 60.0f, wb.getCentreY() - 6.0f).transformedBy (m);
            juce::ColourGradient light (colour.withAlpha (0.34f * k), c, colour.withAlpha (0.0f), c.translated (25.0f * u, 0.0f), true);
            light.addColour (0.5, colour.withAlpha (0.26f * k));
            light.addColour (0.75, colour.withAlpha (0.1f * k));
            g.setGradientFill (light);
            g.fillEllipse (juce::Rectangle<float> (50.0f * u, 50.0f * u).withCentre (c));
            g.setColour (style::hot (colour, 0.5f).withMultipliedAlpha (k));
            g.fillEllipse (juce::Rectangle<float> (7.2f * u, 7.2f * u).withCentre (c));
        }
    }
}

bool RackUnit::isOnEar (juce::Point<float> local) const
{
    const auto p = local.transformedBy (toLocal().inverted());
    return p.y >= 0.0f && p.y <= height && (p.x < ear || p.x > width - ear);
}

juce::String RackUnit::getTooltip()
{
    const auto at = getMouseXYRelative().toFloat();
    if (isOnEar (at)) return juce::String (rackName (unit)) + ": drag it by its ears to change the order; double-click to turn it on or off; right-click to take it out of the rack";
    if (window().contains (at.transformedBy (toLocal().inverted())))
    {
        if (unit == RackId::comp) return "Gain reduction: how much the compressor takes away right now";
        if (unit == RackId::delay) return "The time of the repeats, and their note while Sync is on";
    }
    return {};
}

bool RackUnit::hitTest (int x, int y)
{
    const auto p = juce::Point<float> ((float) x, (float) y).transformedBy (toLocal().inverted());
    return juce::Rectangle<float> (0.0f, 0.0f, width, height).contains (p);
}

void RackUnit::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (isOnEar (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void RackUnit::mouseDown (const juce::MouseEvent& e)
{
    pressed = false;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
    pressed = isOnEar (e.position);
}

void RackUnit::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed || getParentComponent() == nullptr) return;
    const float y = e.getEventRelativeTo (getParentComponent()).position.y;
    if (! lifted)
    {
        if (std::abs (e.getDistanceFromDragStartY()) < 4) return;
        if (onLift) onLift (y - (float) e.getDistanceFromDragStartY());
    }
    if (onDrag) onDrag (y);
}

void RackUnit::mouseUp (const juce::MouseEvent&)
{
    if (! pressed) return;
    pressed = false;
    if (lifted && onDrop) onDrop();
}

} // namespace stg
