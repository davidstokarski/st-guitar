#include "TunerView.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    constexpr float middle = 800.0f, noteBase = 494.0f, sideBase = 474.0f;
    constexpr float scaleHalf = 282.0f;                                       // half the scale: 50 cents
    const juce::Rectangle<float> strobeBox { 470.0f, 544.0f, 660.0f, 74.0f };
    constexpr float upperPitch = 33.0f, scaleBase = 648.0f;
    const juce::String referenceKey { "tunerReference" }, muteKey { "tunerMutes" };

    /** Where a deviation stands: wide in the middle, where the last cents are. */
    float markerX (float ct) noexcept { return middle + scaleHalf * std::asinh (juce::jlimit (-50.0f, 50.0f, ct) / 8.0f) / std::asinh (50.0f / 8.0f); }
    float soft (float x) noexcept { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }
}

juce::String TunerView::noteName (int midi)
{
    static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((midi % 12) + 12) % 12];
}

TunerView::TunerView (StGuitarProcessor& p) : proc (p)
{
    const auto area = panel().expanded (margin);
    mapping = juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (u);
    setSize ((int) std::ceil (area.getWidth() * u), (int) std::ceil (area.getHeight() * u));
    build();
    presence.snap (0.0f);
    setVisible (false);
    place();
    userSettingsChanged();
    muteKnob.snap (muting ? 1.0f : 0.0f);
    st::userSettings::addListener (this);

    const auto speak = [this] (size_t i, const char* title, Spot s, juce::Rectangle<float> at, auto make)
    {
        auto& v = voices[i];
        v.setTitle (title);
        v.help = tooltipOf (s);
        v.make = make;
        v.setInterceptsMouseClicks (false, false);
        v.setBounds (at.transformedBy (mapping).getSmallestIntegerContainer());
        addAndMakeVisible (v);
    };
    speak (0, "Reference Pitch", referenceText, lowerArea().getUnion (higherArea()), [this] (juce::Component& c)
    {
        return SpokenPart::list (c, { [] { return highestReference - lowestReference + 1; }, [this] { return reference - lowestReference; }, [this] (int i) { setReference (lowestReference + i); },
                                      [] (int i) { return juce::String (lowestReference + i) + " Hz"; } });
    });
    speak (1, "Mute", muteSwitch, muteArea(), [this] (juce::Component& c) { return SpokenPart::toggle (c, [this] { setMutes (! muting); }, [this] { return muting; }); });
    speak (2, "Close", closing, closeArea(), [this] (juce::Component& c) { return SpokenPart::button (c, [this] { close(); }); });
    speak (3, "Note", nothing, panel().withTrimmedTop (56.0f).withHeight (166.0f), [this] (juce::Component& c) { return SpokenPart::reading (c, [this] { return spokenNote(); }); });
    voices[3].help = "The string that rings, and how far it is from in tune";
}

TunerView::~TunerView() { st::userSettings::removeListener (this); }

void TunerView::userSettingsChanged()
{
    reference = juce::jlimit (lowestReference, highestReference, st::userSettings::getInt (referenceKey, usualReference));
    muting = st::userSettings::getBool (muteKey, true);
    proc.getEngine().tunerMutes.store (muting);
    repaint();
}

void TunerView::setReference (int hz)
{
    hz = juce::jlimit (lowestReference, highestReference, hz);
    if (hz != reference) st::userSettings::setInt (referenceKey, hz);         // userSettingsChanged follows
}

void TunerView::setMutes (bool m)
{
    if (m != muting) st::userSettings::setBool (muteKey, m);
}

//==============================================================================
void TunerView::build()
{
    auto& a = frame;
    a.clear();
    a.setColour (style::red());
    const auto b = panel();
    const auto box = art::roundedBox (b, 18.0f);
    a.shadow (box, style::shadow().withAlpha (0.55f), 16.0f, { 0.0f, 10.0f });
    a.fill (box, style::hardwareBox());
    a.halo (box);
    a.line (box, 0.85f);
    a.line (art::roundedBox (b.reduced (3.5f), 14.5f), 0.26f);
    a.text ("TUNER", b.getX() + 30.0f, b.getY() + 37.0f, hw::engraved (10.5f, 0.24f), style::ink (style::red(), 0.7f));

    // the strobe's window and the scale under it: 0, 5, 10, 20, 50
    a.fill (art::roundedBox (strobeBox, 9.0f), style::well().withAlpha (0.55f));
    a.line (art::roundedBox (strobeBox, 9.0f), 0.32f);
    for (int ct : { 1, 2, 3, 4, 5, 10, 15, 20, 30, 40, 50 })
        for (float side : { -1.0f, 1.0f })
        {
            const bool major = ct == 5 || ct == 10 || ct == 20 || ct == 50;
            const float x = markerX (side * (float) ct);
            a.line (art::segment (x, strobeBox.getBottom() + 5.0f, x, strobeBox.getBottom() + (major ? 13.0f : 9.0f)), major ? 0.7f : 0.34f);
            if (major) a.text (juce::String (ct), x, scaleBase, art::font (12.0f), style::textFaint(), juce::Justification::horizontallyCentred);
        }
    a.line (art::segment (middle, strobeBox.getBottom() + 5.0f, middle, strobeBox.getBottom() + 16.0f), 0.9f, 1.4f);
    a.text ("flat", strobeBox.getX(), scaleBase, art::font (11.5f, st::fonts::Weight::medium), style::textFaint());
    a.text ("sharp", strobeBox.getRight(), scaleBase, art::font (11.5f, st::fonts::Weight::medium), style::textFaint(), juce::Justification::right);

    // lines from the edge in to what it shows, as on the hardware
    const auto inner = b.reduced (7.0f);
    const std::vector<art::Feature> feats { art::Feature::box ({ 500.0f, 378.0f, 600.0f, 140.0f }, 40.0f),
                                            art::Feature::box ({ strobeBox.getX() - 6.0f, strobeBox.getY() - 6.0f, strobeBox.getWidth() + 12.0f, strobeBox.getHeight() + 46.0f }, 22.0f),
                                            art::Feature::box ({ b.getX() + 16.0f, b.getY() + 13.0f, b.getWidth() - 32.0f, 38.0f }, 14.0f) };
    art::field (a, b, [inner] (float x, float y) { return art::sdRoundRect (x, y, inner, 12.0f); }, feats, 6, 0.2f, 0.1f);
    a.setTransform (mapping);
    framePicture.set ([this] (juce::Graphics& g) { frame.paint (g, 0.7f); }, getLocalBounds().toFloat());
}

void TunerView::place()
{
    const auto area = panel().expanded (margin);
    const auto at = juce::Point<float> (area.getX() * u, area.getY() * u + (1.0f - presence.current) * 10.0f);
    setTopLeftPosition (juce::roundToInt (at.x), juce::roundToInt (at.y));
}

juce::String TunerView::noteText() const
{
    if (needle.note() < 0 || there.current < 0.04f) return {};
    return noteName (needle.note()) + juce::String (noteOctave (needle.note()));
}

juce::String TunerView::spokenNote() const
{
    const auto note = noteText();
    if (note.isEmpty()) return "No note";
    const int off = juce::roundToInt (getCents());
    return note + (isInTune() || off == 0 ? juce::String (", in tune") : ", " + juce::String (std::abs (off)) + (std::abs (off) == 1 ? " cent " : " cents ") + (off < 0 ? "flat" : "sharp"));
}

void TunerView::repaintPart (juce::Rectangle<float> r) { repaint (r.transformedBy (mapping).getSmallestIntegerContainer().expanded (1)); }

//==============================================================================
void TunerView::tick (double dt)
{
    const bool open = proc.getEngine().tunerOpen.load (std::memory_order_relaxed);
    if (open && ! isVisible()) { needle.clear(); there.snap (0.0f); tuned.snap (0.0f); centsText = hertzText = {}; }
    if (! open && entry.isOpen()) finishTyping();
    if ((sinceWheel += dt) > 0.001 * Wheel::endsAfterMs) { wheel.swipeEnded(); glided = 0.0f; }
    presence.setTarget (open ? 1.0f : 0.0f);
    if (presence.tick (dt, 14.0f) || open != isVisible())
    {
        setVisible (presence.current > 0.001f);
        setAlpha (presence.current);
        place();
    }
    if (! isVisible()) return;
    bool header = false;
    for (auto& h : hover) header = h.tick (dt, 18.0f) || header;
    muteKnob.setTarget (muting ? 1.0f : 0.0f);
    header = muteKnob.tick (dt, 18.0f) || header;
    if (header) repaintPart (panel().withHeight (60.0f));
    show (held > 0.0f ? Tuner::Reading { held, -20.0f } : proc.getEngine().tuner.read(), dt);
}

void TunerView::show (Tuner::Reading r, double dt)
{
    const int before = needle.note();
    needle.follow (r, (float) reference, dt);
    // the last note stays, dimmed, long enough to read it with the hand back on the peg; then it leaves quietly
    const float quiet = needle.silence();
    there.setTarget (needle.rings() || quiet < 0.25f ? 1.0f : quiet < 3.0f ? 0.42f : 0.0f);
    bool changed = there.tick (dt, needle.rings() ? 24.0f : 5.0f) || needle.note() != before;
    tuned.setTarget (needle.isInTune() ? 1.0f : 0.0f);
    changed = tuned.tick (dt, 12.0f) || changed;

    sinceText += dt;
    if (needle.rings() && (sinceText > 0.1 || needle.note() != before))
    {
        // tenths only near the middle, where they can be read; a zero has no sign
        const float ct = needle.cents(), rounded = std::abs (ct) < 9.95f ? 0.1f * std::round (10.0f * ct) : std::round (ct);
        const auto digits = juce::String (std::abs (rounded), std::abs (rounded) < 9.95f ? 1 : 0);
        const auto c = juce::exactlyEqual (rounded, 0.0f) ? "0.0" : (rounded > 0.0f ? "+" + digits : withMinus ("-" + digits));
        const auto h = juce::String (needle.hz(), needle.hz() < 1000.0f ? 2 : 1);
        if (c != centsText || h != hertzText) { centsText = c; hertzText = h; changed = true; sinceText = 0.0; }
    }

    // the strobe: a tenth of a line a second for each cent, so even half a cent is seen to creep; held back a little when far off
    if (needle.rings())
    {
        const double ct = needle.cents();
        strobe += dt * 0.12 * ct / (1.0 + std::abs (ct) / 60.0);
        repaintPart (strobeBox.expanded (4.0f, 14.0f));
    }
    if (changed || there.current > 0.01f) repaintPart (panel().withTrimmedTop (56.0f).withHeight (166.0f));
    if (changed) repaintPart (strobeBox.expanded (4.0f, 14.0f));
}

//==============================================================================
void TunerView::paintHeader (juce::Graphics& g) const
{
    const float base = panel().getY() + 37.0f;
    const auto red = style::red();
    const auto cross = [&] (juce::Rectangle<float> r, bool upright, bool level, float over)
    {
        const auto c = r.getCentre();
        juce::Path x;
        if (level)   { x.startNewSubPath (c.x - 5.0f, c.y); x.lineTo (c.x + 5.0f, c.y); }
        if (upright) { x.startNewSubPath (c.x, c.y - 5.0f); x.lineTo (c.x, c.y + 5.0f); }
        g.setColour (style::textFaint().interpolatedWith (style::text(), over));
        g.strokePath (x, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), mapping);
    };
    // the reference pitch between its two steps
    if (reference > lowestReference) cross (lowerArea(), false, true, hover[lower].current);
    if (reference < highestReference) cross (higherArea(), true, true, hover[higher].current);
    const auto at = juce::Point<float> (middle, base).transformedBy (mapping);
    g.setColour ((reference == usualReference ? style::textFaint() : style::text()).interpolatedWith (style::text(), hover[referenceText].current));
    art::drawText (g, "A4 = " + juce::String (reference) + " Hz", at.x, at.y, art::font (12.5f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);

    // Mute and its switch
    const auto m = muteArea();
    const auto pill = juce::Rectangle<float> (22.0f, 12.0f).withCentre ({ m.getRight() - 14.0f, m.getCentreY() }).transformedBy (mapping);
    const float k = muteKnob.current, r = pill.getHeight() * 0.5f, over = hover[muteSwitch].current;
    const auto text = juce::Point<float> (m.getRight() - 33.0f, base).transformedBy (mapping);
    g.setColour (style::textDim().interpolatedWith (style::text(), juce::jmax (over, 0.6f * k)));
    art::drawText (g, "Mute", text.x, text.y, art::font (12.5f * u, st::fonts::Weight::medium), juce::Justification::right);
    g.setColour (style::well().withAlpha (0.6f).interpolatedWith (red.withAlpha (0.3f), k));
    g.fillRoundedRectangle (pill, r);
    g.setColour (style::white().withAlpha (0.16f + 0.08f * over).interpolatedWith (style::hot (red, 0.1f).withAlpha (0.85f), k));
    g.drawRoundedRectangle (pill.reduced (0.3f), r - 0.3f, 0.7f * u);
    g.setColour (style::switchOffKnob().interpolatedWith (style::white(), k));
    g.fillEllipse (juce::Rectangle<float> (7.7f * u, 7.7f * u).withCentre ({ pill.getX() + (6.0f + 10.2f * k) * u, pill.getCentreY() }));

    // close
    const auto c = closeArea().reduced (8.5f);
    juce::Path x;
    x.startNewSubPath (c.getTopLeft());
    x.lineTo (c.getBottomRight());
    x.startNewSubPath (c.getTopRight());
    x.lineTo (c.getBottomLeft());
    g.setColour (style::textFaint().interpolatedWith (style::text(), hover[closing].current));
    g.strokePath (x, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), mapping);
}

void TunerView::paintStrobe (juce::Graphics& g) const
{
    const float shown = there.current, lit = tuned.current * shown;
    const auto accent = style::hot (style::red(), 0.15f).interpolatedWith (style::hot (style::inTune(), 0.2f), tuned.current);
    // near the note the lines light up, far off they stay dim (they only show which way)
    const float near = 1.0f - soft ((std::abs (needle.cents()) - 2.0f) / 30.0f);
    const auto row = [&] (float top, float bottom, float pitch, double run)
    {
        const float offset = (float) (run - std::floor (run)) * pitch, half = strobeBox.getWidth() * 0.5f - 10.0f;
        for (float x = middle - pitch * std::floor (half / pitch) - pitch + offset; x < middle + half; x += pitch)
        {
            const float away = std::abs (x - middle) / half;
            if (away >= 1.0f) continue;
            const float edge = soft ((1.0f - away) / 0.35f);
            const auto bar = juce::Rectangle<float> (x - 0.16f * pitch, top, 0.32f * pitch, bottom - top).transformedBy (mapping);
            g.setColour (style::lines().withAlpha (0.10f * edge).interpolatedWith (accent.withAlpha ((0.34f + 0.3f * near) * edge), shown));
            g.fillRoundedRectangle (bar, 1.2f);
        }
    };
    row (strobeBox.getY() + 9.0f, strobeBox.getY() + 40.0f, upperPitch, strobe);
    row (strobeBox.getY() + 46.0f, strobeBox.getBottom() - 9.0f, 0.5f * upperPitch, 2.0 * strobe);

    if (shown <= 0.01f) return;
    // the needle
    juce::Path m;
    const float x = markerX (needle.cents());
    m.startNewSubPath (x, strobeBox.getY() - 7.0f);
    m.lineTo (x, strobeBox.getBottom() + 8.0f);
    m.applyTransform (mapping);
    for (auto [w, al] : { std::pair<float, float> { 13.0f, 0.07f }, { 8.0f, 0.12f }, { 4.8f, 0.22f } })
    {
        g.setColour (accent.withAlpha ((al + 0.06f * lit) * shown));
        g.strokePath (m, juce::PathStrokeType (w * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (style::hot (accent, 0.45f).withAlpha (shown));
    g.strokePath (m, juce::PathStrokeType (2.6f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void TunerView::paint (juce::Graphics& g)
{
    framePicture.paint (g, 1.0f);
    paintHeader (g);
    paintStrobe (g);

    const float shown = there.current, green = tuned.current;
    const auto centre = juce::Point<float> (middle, noteBase).transformedBy (mapping);
    const auto side = [&] (float x) { return juce::Point<float> (x, sideBase).transformedBy (mapping); };
    if (needle.note() < 0 || shown <= 0.02f)
    {
        g.setColour (style::textFaint());
        art::drawText (g, "Play one string", centre.x, side (middle).y - 12.0f * u, art::font (17.0f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
        return;
    }

    // the note: its letter always in the same place, the sharp and the octave beside it
    const auto lit = style::hot (style::inTune(), 0.25f);
    const auto letterFont = art::font (124.0f * u, st::fonts::Weight::semibold), sharpFont = art::font (56.0f * u, st::fonts::Weight::semibold),
               octaveFont = art::font (32.0f * u, st::fonts::Weight::semibold);
    const auto name = noteName (needle.note());
    const auto letter = name.substring (0, 1);
    const float width = juce::GlyphArrangement::getStringWidth (letterFont, letter);
    if (green * shown > 0.002f)
    {
        const auto c = centre.translated (0.0f, -44.0f * u);
        const auto light = style::inTune();
        juce::ColourGradient halo (light.withAlpha (0.15f * green * shown), c, light.withAlpha (0.0f), c.translated (170.0f * u, 0.0f), true);
        halo.addColour (0.3, light.withAlpha (0.09f * green * shown));
        halo.addColour (0.55, light.withAlpha (0.035f * green * shown));
        halo.addColour (0.8, light.withAlpha (0.008f * green * shown));
        // flat enough to fade out between the header and the strobe
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (1.0f, 80.0f / 170.0f, c.x, c.y));
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (340.0f * u, 340.0f * u).withCentre (c));
    }
    const auto ink = style::text().interpolatedWith (lit, green).withMultipliedAlpha (shown);
    g.setColour (ink);
    art::drawText (g, letter, centre.x - 0.5f * width, centre.y, letterFont);
    if (name.length() > 1) art::drawText (g, "#", centre.x + 0.5f * width + 5.0f * u, centre.y - 50.0f * u, sharpFont);
    g.setColour (style::textDim().interpolatedWith (lit, green).withMultipliedAlpha (shown));
    art::drawText (g, juce::String (noteOctave (needle.note())), centre.x + 0.5f * width + 8.0f * u, centre.y, octaveFont);

    // its frequency on the left, how far off on the right
    const auto pair = [&] (float x, const juce::String& value, const juce::String& unit, juce::Colour c)
    {
        const auto vf = art::font (24.0f * u, st::fonts::Weight::semibold), uf = art::font (15.0f * u, st::fonts::Weight::medium);
        const float wv = juce::GlyphArrangement::getStringWidth (vf, value), wu = juce::GlyphArrangement::getStringWidth (uf, unit), gap = 5.0f * u;
        const auto at = side (x);
        g.setColour (c.withMultipliedAlpha (shown));
        art::drawText (g, value, at.x - 0.5f * (wv + gap + wu), at.y, vf);
        g.setColour (style::textFaint().withMultipliedAlpha (shown));
        art::drawText (g, unit, at.x - 0.5f * (wv + gap + wu) + wv + gap, at.y, uf);
    };
    pair (545.0f, hertzText, "Hz", style::textDim());
    pair (1055.0f, centsText, "ct", style::text().interpolatedWith (lit, green));

    // the way the string has to go: chevrons towards the note, one from 2 cents, two from 8, three from 20
    const float ct = needle.cents();
    for (int k = 0; k < 3; ++k)
        for (float dir : { -1.0f, 1.0f })
        {
            static constexpr float from[] { 2.0f, 8.0f, 20.0f };
            const float on = soft ((dir * ct - from[k]) / (0.35f * from[k]) + 0.5f) * shown * (1.0f - green);
            const float x = middle + dir * (104.0f + 17.0f * (float) k), y = noteBase - 42.0f;
            juce::Path v;
            v.startNewSubPath (x + dir * 5.0f, y - 11.0f);
            v.lineTo (x - dir * 5.0f, y);
            v.lineTo (x + dir * 5.0f, y + 11.0f);
            const auto stroke = juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (style::lines().withAlpha (0.13f * shown).interpolatedWith (style::hot (style::red(), 0.2f), on));
            g.strokePath (v, stroke, mapping);
        }
}

//==============================================================================
TunerView::Spot TunerView::spotAt (juce::Point<float> local) const noexcept
{
    const auto p = local.transformedBy (mapping.inverted());
    if (closeArea().contains (p)) return closing;
    if (muteArea().contains (p)) return muteSwitch;
    if (lowerArea().contains (p)) return reference > lowestReference ? lower : nothing;
    if (higherArea().contains (p)) return reference < highestReference ? higher : nothing;
    if (lowerArea().getUnion (higherArea()).contains (p)) return referenceText;
    return nothing;
}

bool TunerView::hitTest (int x, int y)
{
    return panel().contains (juce::Point<float> ((float) x, (float) y).transformedBy (mapping.inverted()));
}

void TunerView::mouseMove (const juce::MouseEvent& e)
{
    const auto over = spotAt (e.position);
    for (int i = 1; i < numSpots; ++i) hover[(size_t) i].setTarget (i == (int) over ? 1.0f : 0.0f);
    setMouseCursor (over == nothing || over == referenceText ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    setTooltip (tooltipOf (over));
}

juce::String TunerView::tooltipOf (Spot s)
{
    switch (s)
    {
        case muteSwitch: return "Mute: nothing comes out while the tuner is open. Off: you hear yourself while you tune";
        case lower: case higher: case referenceText: return "Reference pitch: what A4 is tuned to, 430 to 450 Hz";
        case closing: return "Closes the tuner";
        case nothing: case numSpots: default: return {};
    }
}

void TunerView::mouseExit (const juce::MouseEvent&) { for (auto& h : hover) h.setTarget (0.0f); }

void TunerView::mouseDown (const juce::MouseEvent& e)
{
    const auto on = spotAt (e.position);
    const bool pitch = on == lower || on == higher || on == referenceText;
    if (e.mods.isPopupMenu())
    {
        if (! pitch && on != muteSwitch) return;
        juce::PopupMenu menu;
        menu.addSectionHeader (pitch ? "Reference Pitch" : "Mute");
        if (pitch) menu.addItem ("Enter value...", [safe = juce::Component::SafePointer<TunerView> (this)] { if (safe != nullptr) safe->typeReference(); });
        menu.addItem ("Reset to default", [safe = juce::Component::SafePointer<TunerView> (this), pitch] { if (safe != nullptr) { if (pitch) safe->setReference (usualReference); else safe->setMutes (true); } });
        st::showMenu (menu, this, {}, true);
        return;
    }
    if ((pitch || on == muteSwitch) && (e.mods.isAltDown() || e.mods.isCommandDown()))
    {
        if (pitch) setReference (usualReference); else setMutes (true);
        return;
    }
    switch (on)
    {
        case closing:    close(); break;
        case muteSwitch: setMutes (! muting); break;
        case lower:      setReference (reference - 1); break;
        case higher:     setReference (reference + 1); break;
        case referenceText: case nothing: case numSpots: default: break;
    }
}

void TunerView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (spotAt (e.position) == referenceText && ! e.mods.isPopupMenu() && ! e.mods.isAltDown() && ! e.mods.isCommandDown()) typeReference();
}

void TunerView::typeReference()
{
    const auto shown = juce::String (reference) + " Hz";
    const auto area = juce::Rectangle<float>::leftTopRightBottom (lowerArea().getRight() + 6.0f, lowerArea().getY() + 1.0f, higherArea().getX() - 6.0f, lowerArea().getBottom() - 1.0f);
    openField (*this, entry, area.transformedBy (mapping).getSmallestIntegerContainer(), shown, [this] (const juce::String& text)
    {
        if (const int hz = juce::roundToInt (parseNumber (text)); hz > 0) setReference (hz);
    });
    outside.listen (true);
}

void TunerView::finishTyping()
{
    outside.listen (false);
    for (auto* c : getChildren())
        if (auto* field = dynamic_cast<juce::TextEditor*> (c); field != nullptr && field->onReturnKey != nullptr)
        {
            const auto take = field->onReturnKey;
            take();
            break;
        }
}

void TunerView::Outside::mouseDown (const juce::MouseEvent& e)
{
    for (auto* c = e.eventComponent; c != nullptr; c = c->getParentComponent())
        if (dynamic_cast<juce::TextEditor*> (c) != nullptr) return;          // into the field itself
    tuner.finishTyping();
}

void TunerView::Outside::listen (bool on)
{
    juce::Desktop::getInstance().removeGlobalMouseListener (this);
    if (on) juce::Desktop::getInstance().addGlobalMouseListener (this);
}

void TunerView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto on = spotAt (e.position);
    const bool pitch = on == lower || on == higher || on == referenceText;
    if (! pitch && on != muteSwitch) return;
    const auto move = wheel.read (w, e.mods);
    if (! move) return;
    sinceWheel = 0.0;
    if (! pitch)
    {
        if (const int s = wheel.step (move); s != 0) setMutes (s > 0);
        return;
    }
    glided += move.glide * (float) (highestReference - lowestReference);
    const int whole = (int) glided;
    glided -= (float) whole;
    setReference (reference + move.notch + whole);
}

void TunerView::close()
{
    proc.getEngine().tunerOpen.store (false);
    // the footer's Tuner shows whether it is open
    if (auto* parent = getParentComponent()) parent->repaint (0, ViewBase::bottom, parent->getWidth() / 4, parent->getHeight() - ViewBase::bottom);
}

} // namespace stg
