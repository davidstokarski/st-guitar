#include "GatePanel.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    constexpr float scaleRoom = 30.0f;                  // right of the plot, for the dB numbers
    constexpr float plotTop = 12.0f, plotFoot = 6.0f;   // of the levels' height
    constexpr float handleW = 42.0f, handleH = 15.0f, handleIn = 34.0f;

    juce::String decibels (float db) { return withMinus (juce::String (std::abs (db) < 0.05f ? 0.0f : db, 1)) + " dB"; }
}

//==============================================================================
GateReadout::GateReadout (StGuitarProcessor& p) : proc (p), live (p.getEngine().gate.history) {}

void GateReadout::tick (double dt)
{
    live.update (dt, 0.12f);
    const bool on = proc.param (ids::gateOn).getValue() >= 0.5f;
    const float threshold = proc.apvts.getRawParameterValue (ids::gateThreshold)->load (std::memory_order_relaxed);
    const bool lampOn = on && live.detDb >= threshold;
    lamp.setTarget (lampOn ? 1.0f : 0.0f);
    lamp.tick (dt, lampOn ? 60.0f : 14.0f);
    light = std::round (lamp.current * 50.0f) / 50.0f;
    reductionDb = on ? live.grDb : 0.0f;

    // "Playing" comes with the light and stays across the short gaps between two notes
    const bool heard = lamp.current > 0.5f;
    sincePlaying = heard ? 0.0 : sincePlaying + dt;
    sinceSwitch += dt;
    if (const bool wanted = heard || (playing && sincePlaying < 0.12); wanted != playing && sinceSwitch >= 0.3)
    {
        playing = wanted;
        sinceSwitch = 0.0;
    }
    const bool removing = reductionDb < -0.05f;
    sinceAnything = playing || removing ? 0.0 : sinceAnything + dt;
    idle = ! on || sinceAnything > 0.25;

    // the number changes 12 times a second at most, so it can be read
    sinceNumber += dt;
    if (sinceNumber >= 1.0 / 12.0)
        if (const auto now = decibels (removing ? reductionDb : 0.0f); now != number) { number = now; sinceNumber = 0.0; }
}

//==============================================================================
GateLevels::GateLevels (StGuitarProcessor& p)
    : ParameterControl (p.param (ids::gateThreshold), &p.undoManager), proc (p), reader (p.getEngine().gate.history, 4096, 600.0f)
{
    setTooltip (juce::String ("White goes on to the pedals, red is the noise that is taken away. Drag the line just above the noise, below your quietest note. "
                              "Double-click it to type a value, ") + st::platform::kCmdKey + "-click resets it.");
    threshold.snap (param.convertFrom0to1 (param.getValue()));
    on.snap (p.param (ids::gateOn).getValue() >= 0.5f ? 1.0f : 0.0f);
}

float GateLevels::plotWidth() const { return (float) getWidth() - scaleRoom; }

float GateLevels::dbToY (float db) const
{
    return plotTop - juce::jlimit (-rangeDb, 0.0f, db) * ((float) getHeight() - plotTop - plotFoot) / rangeDb;
}

juce::Rectangle<float> GateLevels::handleBounds() const
{
    return juce::Rectangle<float> (handleW, handleH).withCentre ({ plotWidth() - handleIn, dbToY (threshold.current) });
}

bool GateLevels::hits (juce::Point<float> p) const { return p.x >= 0.0f && p.x < plotWidth() && std::abs (p.y - dbToY (threshold.current)) < 9.0f; }

void GateLevels::tick (double dt)
{
    // the display scrolls while anything that can be seen is on it: silence looks the same wherever it stands
    if (const int came = reader.update(); came > 0)
        if (const auto peak = reader.peakOfNewest (came); juce::jmax (peak.inDb, peak.outDb) > -rangeDb) lastHeard = reader.end();
    const double before = scroll.getPosition();
    const bool scrolls = std::abs (scroll.update (dt, reader.end(), reader.getFrameRate()) - before) > 1.0e-3;
    bool dirty = scrolls && (double) (reader.end() - lastHeard) < ((double) seconds + 0.5) * reader.getFrameRate();
    const float set = param.convertFrom0to1 (normValue);
    threshold.setTarget (set);
    if (dragging) threshold.snap (set);
    dirty |= ! juce::approximatelyEqual (threshold.current, threshold.target);
    threshold.tick (dt, 22.0f);
    const float floor = proc.getEngine().gate.getNoiseFloorDb();
    if (floor > -119.0f && std::abs (floor - floorDb) > 0.05f)
    {
        floorDb = floorDb < -119.0f ? floor : floorDb + (floor - floorDb) * juce::jmin (1.0f, 8.0f * (float) dt);
        dirty = true;
    }
    noiseShown.setTarget (floor > -rangeDb ? 1.0f : 0.0f);
    dirty |= noiseShown.tick (dt, 10.0f);
    lit.setTarget (hover || dragging ? 1.0f : 0.0f);
    dirty |= lit.tick (dt, 18.0f);
    on.setTarget (proc.param (ids::gateOn).getValue() >= 0.5f ? 1.0f : 0.0f);
    dirty |= on.tick (dt, 14.0f);
    if (dirty) repaint();
}

juce::ColourGradient GateLevels::across (juce::Colour c) const
{
    const float w = plotWidth();
    juce::ColourGradient fade (c.withAlpha (0.0f), 0.0f, 0.0f, c.withAlpha (0.0f), w, 0.0f, false);
    fade.addColour (0.07, c);
    fade.addColour (0.97, c);
    return fade;
}

void GateLevels::paint (juce::Graphics& g)
{
    const float w = plotWidth(), h = (float) getHeight(), y = dbToY (threshold.current);
    LevelRaster::Layout l;
    l.area = { 0.0f, 0.0f, w, h };
    l.zeroY = plotTop;
    l.pxPerDb = (h - plotTop - plotFoot) / rangeDb;
    l.rangeDb = rangeDb;
    l.fadeFrom = plotTop + 0.76f * (h - plotTop - plotFoot);
    l.waterY = y;
    l.leftFade = 0.07f * w;
    l.rightFade = 0.03f * w;
    l.unit = u;
    l.outputThreads = 3;
    l.waterThreads = 6;
    l.noiseThreads = 3;
    l.gridStepDb = 24.0f;
    l.noise = style::red();
    raster.set (reader, scroll.getPosition(), juce::jmax (0.05, (double) seconds * reader.getFrameRate() / (double) w), l);
    raster.draw (g, *this);

    g.setColour (style::textFaint());
    const auto small = art::font (11.5f * u, st::fonts::Weight::medium);
    for (float db = -24.0f; db > -rangeDb; db -= 24.0f)
        art::drawText (g, withMinus (juce::String ((int) db)), (float) getWidth() - 4.0f, dbToY (db) + 3.0f, small, juce::Justification::right);

    // what the gate has learned the noise to be
    if (const float shown = noiseShown.current; shown > 0.01f)
    {
        const float fy = dbToY (floorDb);
        juce::Path dots;
        for (float x = 0.05f * w; x < 0.97f * w; x += 4.0f) dots.addEllipse (x - 0.7f, fy - 0.7f, 1.4f, 1.4f);
        g.setColour (style::red().withAlpha (0.6f * shown));
        g.fillPath (dots);
        // its name under the line; over it when the threshold runs there or it would leave the display
        const bool above = std::abs (y - (fy + 9.0f)) < 9.0f || fy + 16.0f > h;
        const auto font = art::font (12.0f * u);
        const auto text = "Noise " + decibels (floorDb);
        const float ty = above ? fy - 5.0f : fy + 12.0f, tw = juce::GlyphArrangement::getStringWidth (font, text);
        g.setColour (style::hardwareBox().withAlpha (0.8f * shown));
        g.fillRoundedRectangle (14.0f, ty - 9.5f, tw + 12.0f, 13.0f, 5.0f);
        g.setColour (style::hot (style::red(), 0.35f).withAlpha (shown));
        art::drawText (g, text, 20.0f, ty, font);
    }

    // the threshold: a line across, its handle, its value
    const auto ink = style::grey().interpolatedWith (style::hot (style::red(), 0.55f), on.current);
    const float thick = 1.0f + 0.4f * lit.current;
    g.setGradientFill (across (ink.withAlpha (0.8f + 0.2f * lit.current)));
    g.fillRect (juce::Rectangle<float> (0.0f, y - 0.5f * thick, w, thick));
    const auto box = handleBounds();
    g.setColour (style::hardwareBox());
    g.fillRoundedRectangle (box, 7.5f);
    g.setColour (ink.withAlpha (0.16f + 0.14f * lit.current));
    g.fillRoundedRectangle (box, 7.5f);
    g.setColour (ink);
    g.drawRoundedRectangle (box.reduced (0.6f), 6.9f, 1.2f);
    if (valueEntry.isOpen()) return;
    g.setColour (style::text());
    art::drawText (g, withMinus (juce::String (threshold.current, 1)), box.getCentreX(), box.getCentreY() + 3.0f, art::font (12.0f * u), juce::Justification::horizontallyCentred);
}

void GateLevels::mouseMove (const juce::MouseEvent& e)
{
    if (wheelTurn.isResting (e)) return;
    hover = hits (e.position);
    setMouseCursor (hover ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void GateLevels::mouseExit (const juce::MouseEvent&) { hover = false; }

void GateLevels::mouseDown (const juce::MouseEvent& e)
{
    if (! hits (e.position)) return;
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    dragging = true;
    held = param.convertFrom0to1 (normValue);
    lastY = e.position.y;
    beginEdit();
}

void GateLevels::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float dbPerPixel = rangeDb / ((float) getHeight() - plotTop - plotFoot) * (e.mods.isShiftDown() ? st::feel::fine : 1.0f);
    const auto& range = param.getNormalisableRange();
    held = juce::jlimit (range.start, range.end, held - (e.position.y - lastY) * dbPerPixel);
    lastY = e.position.y;
    setNormalisedDuringEdit (param.convertTo0to1 (held));
}

void GateLevels::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    endEdit();
}

void GateLevels::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isCommandDown() || e.mods.isAltDown() || ! hits (e.position)) return;
    openValueEntry (handleBounds().withSizeKeepingCentre (62.0f, 20.0f).toNearestInt());
}

void GateLevels::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelStays = (wheelTurn.goesOn (e) && wheelStays) || hits (e.position);      // the line leaves the pointer behind as it is turned
    if (wheelStays) wheelTurns (e, w);
}

//==============================================================================
GateResponse::GateResponse (StGuitarProcessor& p, const GateReadout& r) : proc (p), live (r)
{
    setTooltip ("How much each part of the spectrum is turned down right now. A ringing note keeps the range it needs.");
}

void GateResponse::tick (double dt)
{
    const float ease = 1.0f - std::exp (-22.0f * (float) dt);
    bool dirty = false;
    for (int i = 0; i < numPoints; ++i)
    {
        const float hz = minHz * std::pow (maxHz / minHz, (float) i / (float) (numPoints - 1));
        const float db = live.idle ? 0.0f : proc.getEngine().gate.getResponseDb (hz);     // in silence the stages rest closed: nothing to show
        const float target = db > floorDb ? db : floorDb - (depthDb + floorDb) * std::tanh ((floorDb - db) / (depthDb + floorDb));
        auto& s = shown[(size_t) i];
        if (std::abs (target - s) > 0.02f) { s += (target - s) * ease; dirty = true; }
    }
    if (dirty) repaint();
}

void GateResponse::paint (juce::Graphics& g)
{
    const auto a = getLocalBounds().toFloat().withTrimmedRight (24.0f).withTrimmedBottom (14.0f).withTrimmedTop (4.0f).withTrimmedLeft (2.0f);
    const auto font = art::font (10.5f * u, st::fonts::Weight::medium);
    for (float hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const float x = a.getX() + a.getWidth() * std::log (hz / minHz) / std::log (maxHz / minHz);
        g.setColour (style::lines().withAlpha (0.1f));
        g.fillRect (juce::Rectangle<float> (x - 0.35f, a.getY(), 0.7f, a.getHeight()));
        g.setColour (style::textFaint());
        art::drawText (g, hz >= 1000.0f ? juce::String ((int) hz / 1000) + "k" : juce::String ((int) hz), x, a.getBottom() + 11.0f, font, juce::Justification::horizontallyCentred);
    }
    for (float db : { 0.0f, -30.0f, -60.0f })
        art::drawText (g, withMinus (juce::String ((int) db)), a.getRight() + 22.0f, a.getY() - a.getHeight() * db / depthDb + 3.0f, font, juce::Justification::right);
    st::paint::fadedLine (g, a.getTopLeft(), a.getTopRight(), style::lines().withAlpha (0.22f), 0.7f, 0.07f);
    st::paint::fadedLine (g, { a.getX(), a.getY() + a.getHeight() * 30.0f / depthDb }, { a.getRight(), a.getY() + a.getHeight() * 30.0f / depthDb }, style::lines().withAlpha (0.09f), 0.7f, 0.07f);

    const float depth = juce::jlimit (0.0f, 1.0f, -0.5f * *std::min_element (shown.begin(), shown.end()));
    if (depth <= 0.01f) return;
    auto trace = [&] (float part)
    {
        juce::Path p;
        for (int i = 0; i < numPoints; ++i)
        {
            const juce::Point<float> at (a.getX() + a.getWidth() * (float) i / (float) (numPoints - 1), a.getY() - shown[(size_t) i] * part * a.getHeight() / depthDb);
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        return p;
    };
    auto ink = [&] (float alpha)
    {
        const auto c = style::red();
        juce::ColourGradient fade (c.withAlpha (0.0f), a.getX(), 0.0f, c.withAlpha (0.0f), a.getRight(), 0.0f, false);
        fade.addColour (0.06, c.withAlpha (alpha));
        fade.addColour (0.94, c.withAlpha (alpha));
        g.setGradientFill (fade);
    };
    const auto line = trace (1.0f);
    auto fill = line;
    fill.lineTo (a.getTopRight());
    fill.lineTo (a.getTopLeft());
    fill.closeSubPath();
    ink (0.2f * depth);
    g.fillPath (fill);
    ink (0.3f * depth);
    for (float part : { 0.33f, 0.66f }) g.strokePath (trace (part), juce::PathStrokeType (0.7f, juce::PathStrokeType::curved));
    ink (depth);
    g.strokePath (line, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
}

//==============================================================================
LineKnob::LineKnob (StGuitarProcessor& p, const juce::String& id, const juce::String& text, const juce::String& tooltip)
    : ParameterControl (p.param (id), &p.undoManager), caption (text)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void LineKnob::place (juce::Point<float> middle)
{
    // the art's origin is the knob's middle
    const float w = 104.0f * u, above = radius * 1.6f * u, below = (radius * 1.3f + 44.0f) * u;
    setBounds (juce::Rectangle<float> (middle.x - 0.5f * w, middle.y - above, w, above + below).getSmallestIntegerContainer());
    art.setTransform (juce::AffineTransform::scale (u).translated (middle.x - (float) getX(), middle.y - (float) getY()));
    rebuild();
}

void LineKnob::rebuild()
{
    art.clear();
    art.setColour (style::red());
    const float bottom = art::ampKnob (art, 0.0f, 0.0f, radius, normValue);
    const auto text = withMinus (param.getText (normValue, 32));
    if (! valueEntry.isOpen())
    {
        const bool unit = text.containsChar (' ');                      // "15.0 ms", but "100%"
        art::valueText (art, 0.0f, bottom + 20.0f, unit ? text.upToLastOccurrenceOf (" ", false, false) : text, unit ? text.fromLastOccurrenceOf (" ", false, false) : juce::String(), 14.5f);
    }
    art::caption (art, 0.0f, bottom + 38.5f, caption, style::ink (style::red(), 0.7f), 12.5f, juce::Justification::horizontallyCentred, 0.1f);
}

void LineKnob::paint (juce::Graphics& g) { art.paint (g, 0.7f); }
void LineKnob::childBoundsChanged (juce::Component*) { rebuild(); repaint(); }

void LineKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    beginDrag (e);
}

void LineKnob::mouseDrag (const juce::MouseEvent& e) { moveDrag (e); }
void LineKnob::mouseUp (const juce::MouseEvent& e) { endDrag (e); }

void LineKnob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown()) return;
    openValueEntry (juce::Rectangle<int> (62, 18).withCentre ({ getWidth() / 2, juce::roundToInt ((float) getHeight() - 26.0f * u) }));
    rebuild();
    repaint();
}

void LineKnob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelTurns (e, w);
}

//==============================================================================
TextSwitch::TextSwitch (StGuitarProcessor& p, const juce::String& id, const juce::String& t, const juce::String& tooltip)
    : ParameterControl (p.param (id), &p.undoManager), text (t)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void TextSwitch::paint (juce::Graphics& g)
{
    const bool on = normValue >= 0.5f;
    const auto font = art::font (13.5f * u);
    const float right = (float) getWidth() - 6.0f, y = 0.5f * (float) getHeight();
    if (on)
    {
        g.setColour (style::red());
        g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre ({ right - juce::GlyphArrangement::getStringWidth (font, text) - 8.0f, y - 0.2f }));
    }
    g.setColour (on ? style::hot (style::red(), 0.45f) : isMouseOver() ? style::text() : style::textDim());
    art::drawText (g, text, right, y + 3.3f, font, juce::Justification::right);
}

void TextSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (gestureActive) return;
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    hold();
}

void TextSwitch::mouseUp (const juce::MouseEvent& e)
{
    const bool held = juce::Time::getMillisecondCounterHiRes() - pressedAt > 350.0;        // (the shell's switches, too)
    release (! held && (getLocalBounds().contains (e.getPosition()) ? ! wasOn : wasOn));
}

void TextSwitch::hold()
{
    wasOn = normValue >= 0.5f;
    pressedAt = juce::Time::getMillisecondCounterHiRes();
    beginEdit();                                            // one gesture from press to release
    setNormalisedDuringEdit (1.0f);
    st::StateUndoManager::writePastOf (undo, param);
}

/** Ends a press. Only a click that has changed something is a step of the history. */
void TextSwitch::release (bool on)
{
    if (! gestureActive) return;
    setNormalisedDuringEdit (on ? 1.0f : 0.0f);
    st::StateUndoManager::writePastOf (undo, param, on != wasOn ? std::optional<float> (wasOn ? 1.0f : 0.0f) : std::nullopt);
    endEdit();
    if (on != wasOn) undo->setCurrentTransactionName (text + (on ? " on" : " off"));
}

namespace
{
    float nearestSeconds (float s) noexcept { return s < 3.0f ? 2.0f : s < 6.0f ? 4.0f : s < 12.0f ? 8.0f : 16.0f; }
    float keptSeconds (StGuitarProcessor& p)
    {
        static const juce::Identifier id ("gateSeconds");
        return nearestSeconds ((float) (double) p.uiState.getProperty (id, 4.0));
    }
}

//==============================================================================
GatePanel::GatePanel (StGuitarProcessor& p)
    : BarPanel (area(), { { 188.0f, 0.14f }, { 284.0f, 0.1f } }),       // the levels, the controls and the foot, apart from each other
      proc (p), readout (p), levels (p), response (p, readout),
      threshold (p, ids::gateThreshold, "Threshold", "Threshold: anything quieter is treated as noise. Set it just above the noise, so the pick attack and your quietest notes pass"),
      strength (p, ids::gateStrength, "Strength", "Strength: how far the noise is turned down"),
      release (p, ids::gateRelease, "Release", "Release: how fast the noise is turned down once a note has faded. Short for tight stops, long for notes that ring out"),
      delta (p, ids::gateListen, "Delta", "Hear only what is being taken away. Click to switch it, or press and hold to listen until you let go. If you hear guitar in it, lower the threshold")
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &levels, &response, &threshold, &strength, &release, &delta, &time }) addAndMakeVisible (c);
    time.setDropdownArrow (true);
    time.setFontHeight (13.5f * u * 1.21f);
    time.onClick = [this]
    {
        juce::PopupMenu m;
        for (float s : { 2.0f, 4.0f, 8.0f, 16.0f })
            m.addItem (juce::PopupMenu::Item (juce::String ((int) s) + " s").setTicked (std::abs (s - seconds) < 0.1f)
                           .setAction ([safe = juce::Component::SafePointer<GatePanel> (this), s] { if (safe != nullptr) safe->setSeconds (s); }));
        st::showMenu (m, &time);
    };
    setSeconds (keptSeconds (proc));
    resized();
}

void GatePanel::setSeconds (float s)
{
    seconds = nearestSeconds (s);
    proc.uiState.setProperty ("gateSeconds", seconds, nullptr);
    levels.setSeconds (seconds);
    time.setButtonText (juce::String ((int) seconds) + " s");
    time.setDimmedText ("Time  ");
}

void GatePanel::openChanged()
{
    proc.gatePanelOpen = isOpen();
    if (! isOpen()) endDelta();
}

void GatePanel::endDelta()
{
    delta.letGo();
    auto& listen = proc.param (ids::gateListen);
    if (listen.getValue() < 0.5f) return;
    listen.beginChangeGesture();
    listen.setValueNotifyingHost (0.0f);
    listen.endChangeGesture();
}

void GatePanel::tickContent (double dt)
{
    if (const float s = keptSeconds (proc); ! juce::exactlyEqual (s, seconds)) setSeconds (s);      // a session loaded meanwhile
    readout.tick (dt);
    levels.tick (dt);
    response.tick (dt);
    if (! juce::exactlyEqual (readout.light, paintedLight) || readout.playing != paintedPlaying || (! readout.playing && readout.number != paintedNumber))
        repaint (lightArea());
}

juce::Rectangle<int> GatePanel::lightArea() const { return { margin + 10, margin + 208, 98, 40 }; }

void GatePanel::resized()
{
    const int x = margin, y = margin, w = getWidth() - 2 * margin, h = getHeight() - 2 * margin;
    levels.setBounds (x + 2, y + 6, w - 10, 176);
    const float row = (float) y + 222.0f;
    threshold.place ({ (float) x + 158.0f, row });
    strength.place ({ (float) x + 233.0f, row });
    release.place ({ (float) x + 308.0f, row });
    response.setBounds (x + 366, y + 198, w - 366 - 14, 72);
    time.setBounds (x + 8, y + h - 27, 84, 20);
    delta.setBounds (x + w - 72, y + h - 27, 62, 20);
}

void GatePanel::paint (juce::Graphics& g)
{
    BarPanel::paint (g);

    // the detection light and its words
    paintedLight = readout.light;
    paintedPlaying = readout.playing;
    paintedNumber = readout.number;
    const auto c = inside (24.0f, 224.0f);
    auto disc = [&] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); };
    const auto red = style::red();
    if (paintedLight > 0.0f)
    {
        g.setColour (red.withAlpha (0.2f * paintedLight));
        g.fillEllipse (disc (8.5f));
        g.setColour (red.withAlpha (0.26f * paintedLight));
        g.fillEllipse (disc (6.0f));
    }
    g.setColour (style::hardwareFace().interpolatedWith (style::hot (red, 0.25f), paintedLight));
    g.fillEllipse (disc (3.7f));
    g.setColour (style::lines().withAlpha (0.45f).interpolatedWith (style::hot (red, 0.5f), paintedLight));
    g.drawEllipse (disc (3.7f), 0.9f);
    const float x = c.x + 14.0f;
    g.setColour (style::textDim());
    art::drawText (g, "Detection", x, c.y - 2.5f, art::font (12.5f * u));
    g.setColour (readout.playing ? style::text() : readout.reductionDb < -0.05f ? style::hot (red, 0.2f) : style::textFaint());
    art::drawText (g, readout.playing ? juce::String ("Playing") : withMinus (readout.number), x, c.y + 12.0f, art::font (14.0f * u));
}

} // namespace stg
