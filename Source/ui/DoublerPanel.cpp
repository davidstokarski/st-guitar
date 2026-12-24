#include "DoublerPanel.h"
#include "EqArt.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    constexpr int perPixel = 4;                                 // entries of the lists of colours to an image pixel
    constexpr double fineEvery = 10.0;                          // frames of the level history from one fine ring to the next
    constexpr float quietDb = -58.0f;

    float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
    float smooth01 (float v) noexcept { v = clamp01 (v); return v * v * (3.0f - 2.0f * v); }
}

/** A premultiplied colour, and light laid over it. */
struct DoublerTakes::Light
{
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
    void add (juce::Colour c, float opacity) noexcept
    {
        const float o = clamp01 (opacity), keep = 1.0f - o;
        r = r * keep + o * c.getFloatRed();
        g = g * keep + o * c.getFloatGreen();
        b = b * keep + o * c.getFloatBlue();
        a = a * keep + o;
    }
    juce::uint32 packed() const noexcept
    {
        auto byte = [] (float v) { return (juce::uint32) (v * 255.0f + 0.5f); };
        return (byte (a) << 24) | (byte (r) << 16) | (byte (g) << 8) | byte (b);
    }
};

//==============================================================================
DoublerTakes::DoublerTakes (StGuitarProcessor& p) : proc (p), reader (p.getEngine().gate.history, 4096, 600.0f)
{
    readLook = [&p] { return p.getEngine().doubler.getLook(); };
    setTooltip ("Two players, left and right, and the notes going out from them. Each note comes a little later (red) from one of the two. "
                "The rings stand still while nothing is played.");
    on.snap (value (ids::doublerOn) >= 0.5f ? 1.0f : 0.0f);
    spread.snap (on.current * widthInPixels());
}

/** Half of the way between the players: at 0 % they stand side by side in the middle. */
float DoublerTakes::widthInPixels() const
{
    return juce::jmap (0.01f * value (ids::doublerWidth), playerRadius + 1.5f, furthest);
}

float DoublerTakes::strengthAt (double onset) const
{
    float db = -120.0f;
    for (auto f = (juce::int64) onset; f < (juce::int64) onset + 12; ++f)
        if (f >= (juce::int64) reader.begin() && f < (juce::int64) reader.end()) db = juce::jmax (db, reader.at ((uint32_t) f).outDb);
    return juce::jlimit (0.25f, 1.0f, (db + 50.0f) / 42.0f);
}

void DoublerTakes::restart()
{
    started = false;
    notes.clear();
    sinceSound = 100.0;
    live.snap (0.0f);
    dirty = true;
}

void DoublerTakes::takeNote()
{
    const auto look = readLook();
    const auto more = (juce::int32) (look.notes - heard);
    heard = look.notes;
    const auto end = (juce::int64) reader.end(), from = std::exchange (seenTo, end) - 4;        // (the Doubler knows it a moment after the pick)
    if (! started || more <= 0) return;                         // the count so far, or one that began again: no note of now
    // where the pick is: the steepest rise since the last look (the sound comes in blocks, so it may be some time ago)
    const auto after = notes.empty() ? 0 : (juce::int64) notes.back().onset + 4;
    double onset = (double) juce::jmax (after, end - 1);
    float steepest = 0.0f;
    for (auto f = juce::jmax ((juce::int64) reader.begin() + 1, from, after); f < end; ++f)
        if (const float rise = reader.at ((uint32_t) f).inDb - reader.at ((uint32_t) f - 1).inDb; rise > steepest) { steepest = rise; onset = (double) f; }
    notes.push_back ({ onset, look.distanceMs, look.first == 0 ? 0 : 1 });
}

/** As the Doubler makes it from Time, Loose (0..1) and a draw: 1 = as far apart as Time says (0.45 .. 2.2). */
juce::Range<float> DoublerTakes::getDistances() const
{
    const float time = value (ids::doublerTime), loose = 0.01f * value (ids::doublerLoose);
    return { (float) Doubler::distanceMs (time, loose, (float) Doubler::kLeast), (float) Doubler::distanceMs (time, loose, (float) Doubler::kMost) };
}

/** Notes as the settings make them, at rest: the same draws every time, so the knobs move them and nothing else does. */
void DoublerTakes::makeExample()
{
    const float time = value (ids::doublerTime), loose = 0.01f * value (ids::doublerLoose);
    if (juce::exactlyEqual (time, exampleTime) && juce::exactlyEqual (loose, exampleLoose)) return;
    exampleTime = time;
    exampleLoose = loose;
    dirty = true;
    struct Draw { float secondsAgo, distance; int first; };
    static constexpr Draw draws[] { { 1.61f, 0.6f, 0 }, { 1.32f, 1.3f, 1 }, { 1.03f, 0.84f, 0 }, { 0.74f, 1.62f, 1 }, { 0.45f, 0.55f, 1 }, { 0.16f, 1.12f, 0 } };
    example.clear();
    for (auto& d : draws)
        example.push_back ({ -(double) d.secondsAgo * reader.getFrameRate(), (float) Doubler::distanceMs (time, loose, d.distance), d.first });
}

void DoublerTakes::tick (double dt)
{
    sinceAudio = reader.update() > 0 ? 0.0 : sinceAudio + dt;
    takeNote();
    started = true;
    makeExample();
    const double before = scroll.getPosition(), now = scroll.update (dt, reader.end(), reader.getFrameRate());

    on.setTarget (value (ids::doublerOn) >= 0.5f ? 1.0f : 0.0f);
    spread.setTarget (on.target * widthInPixels());
    dirty |= on.tick (dt, 9.0f);
    dirty |= spread.tick (dt, 9.0f);
    if (std::abs (spread.target - spread.current) < 0.02f) spread.snap (spread.target);      // (in pixels: the last bit of the way can be less than a float can go)

    // the example comes back once the last ring has faded out
    const bool sounds = sinceAudio < 0.2 && reader.size() > 0 && reader.peakOfNewest (8).outDb > quietDb;
    sinceSound = sounds ? 0.0 : sinceSound + dt;
    live.setTarget (sinceSound < (double) (reach / perSecond) ? 1.0f : 0.0f);
    dirty |= live.tick (dt, 5.0f);
    dirty |= live.current > 0.0f && now - before > 1.0e-3;

    const double framesPerMs = (double) (perMs / perSecond) * reader.getFrameRate();
    std::erase_if (notes, [&] (const Note& n) { return now - n.onset > 1.4 * (double) (reach / perSecond) * reader.getFrameRate(); });
    for (auto& n : notes)
        for (int side = 0; side < 2; ++side)
            if (const double sets = n.onset + (side == n.first ? 0.0 : (double) n.distanceMs * framesPerMs); sets > before && sets <= now) flash[(size_t) side].snap (1.0f);
    for (auto& f : flash)
    {
        f.setTarget (0.0f);
        dirty |= f.tick (dt, 7.0f);
    }
    if (dirty) repaint();
}

/** The rings of one player, by distance from it: light added to `list` (an entry for every quarter of an image pixel). */
void DoublerTakes::addRings (int side, const std::vector<Note>& all, bool isLive, float share, std::vector<Light>& list) const
{
    if (isLive && reader.size() < 2) return;
    const double framesPerPixel = reader.getFrameRate() / (double) perSecond, position = isLive ? scroll.getPosition() : 0.0;

    // when this player has each note, and by how much later than the other one (frames; no longer while the Doubler is off)
    struct Part { double start, late; float strength; };
    std::vector<Part> parts;
    for (size_t i = 0; i < all.size(); ++i)
    {
        double late = all[i].first == side ? 0.0 : (double) (on.current * all[i].distanceMs * perMs) * framesPerPixel;
        if (i + 1 < all.size()) late = juce::jmin (late, 0.75 * (all[i + 1].onset - all[i].onset));       // drawn this large it could run into the next one
        parts.push_back ({ all[i].onset + late, late, isLive ? strengthAt (all[i].onset) : 0.8f });
    }
    auto levelAt = [&] (double frame, int note)
    {
        if (! isLive) return note < 0 ? -120.0f : -7.0f - 0.34f * (float) (frame - parts[(size_t) note].start + parts[(size_t) note].late);
        const double f = juce::jlimit ((double) reader.begin(), (double) reader.end() - 1.0, frame);
        const auto a = (uint32_t) f, b = juce::jmin (a + 1u, reader.end() - 1u);
        return reader.at (a).outDb + (reader.at (b).outDb - reader.at (a).outDb) * (float) (f - (double) a);
    };

    const auto firstInk = style::grey().interpolatedWith (style::white(), on.current), lateInk = style::grey().interpolatedWith (style::red(), on.current);
    const float px = 1.0f / (scale * (float) perPixel);
    int k = (int) parts.size() - 1;                              // the note that is heard here: from the newest outwards
    for (size_t i = 0; i < list.size(); ++i)
    {
        const float r = ((float) i + 0.5f) * px;
        if (r < playerRadius - 1.0f) continue;
        const double t = position - (double) (r - playerRadius) * framesPerPixel;
        while (k >= 0 && parts[(size_t) k].start > t) --k;
        const bool late = k >= 0 && parts[(size_t) k].late > 0.0;
        double source = late ? t - parts[(size_t) k].late : t;                                            // of the guitar's history
        if (k + 1 < (int) parts.size()) source = juce::jmin (source, parts[(size_t) k + 1].start - parts[(size_t) k + 1].late - 1.0);
        const float fade = share * std::pow (1.0f - clamp01 ((r - playerRadius) / (reach - playerRadius)), 1.35f);
        const float bright = fade * juce::square (clamp01 ((levelAt (source, k) - quietDb) / 52.0f));

        // the sound itself, and fine rings that go out with it
        Light l;
        l.add (late ? lateInk : firstInk, (late ? 0.2f : 0.13f) * bright);
        const float off = (float) (std::abs (std::remainder (source, fineEvery)) / framesPerPixel);
        l.add (late ? lateInk : firstInk, 0.42f * bright * clamp01 ((0.9f - off) * 1.6f));
        // the picks: the last one that got this far, and the next
        for (int n = juce::jmax (0, k); n < juce::jmin (k + 2, (int) parts.size()); ++n)
        {
            const auto& part = parts[(size_t) n];
            const float at = playerRadius + (float) ((position - part.start) / framesPerPixel), d = std::abs (r - at), lit = fade * part.strength;
            if (at < playerRadius) continue;
            const auto ink = part.late > 0.0 ? lateInk : firstInk;
            l.add (ink, 0.3f * lit * std::exp (-0.12f * d * d));
            l.add (style::hot (ink, 0.15f), lit * clamp01 ((1.15f - d) * scale));
            // from there to where the other player's is
            if (const float other = at + (float) (part.late / framesPerPixel); part.late > 0.0 && r > at && r < other + 1.0f)
            {
                l.add (lateInk, 0.18f * lit * clamp01 (other - r));
                l.add (firstInk, 0.5f * lit * clamp01 ((0.8f - std::abs (r - other)) * scale));
            }
        }
        auto& sum = list[i];
        sum.r += l.r; sum.g += l.g; sum.b += l.b; sum.a += l.a;
    }
}

void DoublerTakes::renderRings (int side)
{
    std::vector<Light> light ((size_t) std::ceil (reach * scale * (float) perPixel));
    // the right one comes out of the left one, in the middle, as the Doubler goes on
    const float share = side == 0 ? 1.0f : on.current;
    if (live.current > 0.003f && share > 0.003f) addRings (side, notes, true, share * live.current, light);
    if (live.current < 0.997f && share > 0.003f) addRings (side, example, false, 0.55f * share * (1.0f - live.current), light);
    auto& list = rings[(size_t) side];
    list.resize (light.size() + 1);
    list.back() = 0;                                             // out of reach
    for (size_t i = 0; i < light.size(); ++i)
    {
        auto l = light[i];
        if (l.a > 1.0f) { l.r /= l.a; l.g /= l.a; l.b /= l.a; l.a = 1.0f; }
        list[i] = l.packed();
    }
}

void DoublerTakes::render()
{
    const int w = juce::roundToInt ((float) getWidth() * scale), h = juce::roundToInt ((float) getHeight() * scale);
    if (image.isNull() || image.getWidth() != w || image.getHeight() != h) image = juce::Image (juce::Image::ARGB, w, h, false);
    for (int side = 0; side < 2; ++side)
    {
        renderRings (side);
        distances[(size_t) side].resize ((size_t) w);
    }
    // it fades out towards its edges, 0..256
    across.resize ((size_t) w);
    for (int x = 0; x < w; ++x) across[(size_t) x] = (juce::uint32) juce::roundToInt (256.0f * smooth01 ((float) juce::jmin (x, w - 1 - x) / (46.0f * scale)));

    constexpr juce::uint32 two = 0x00ff00ffu, carry = 0x01000100u;         // two of a pixel's four parts at a time
    auto full = [] (juce::uint32 sum) { return (sum | (carry - ((sum >> 8) & 0x00010001u))) & two; };      // at most 255 each
    juce::Image::BitmapData bd (image, juce::Image::BitmapData::writeOnly);
    const int outside = (int) rings[0].size() - 1;
    for (int y = 0; y < (h + 1) / 2; ++y)                        // below the players it is the same as above them
    {
        const float dy = (float) y + 0.5f - 0.5f * (float) h, dy2 = dy * dy;
        for (int side = 0; side < 2; ++side)
        {
            const float cx = 0.5f * (float) w - 0.5f + (side == 0 ? -1.0f : 1.0f) * spread.current * scale;
            int* d = distances[(size_t) side].data();
            for (int x = 0; x < w; ++x) d[x] = juce::jmin (outside, (int) (std::sqrt (((float) x - cx) * ((float) x - cx) + dy2) * (float) perPixel));
        }
        const auto down = (juce::uint32) juce::roundToInt (256.0f * smooth01 ((float) y / (34.0f * scale)));
        auto* px = reinterpret_cast<juce::uint32*> (bd.getLinePointer (y));                                 // premultiplied 0xAARRGGBB
        const juce::uint32 *left = rings[0].data(), *right = rings[1].data();
        const int *dl = distances[0].data(), *dr = distances[1].data();
        for (int x = 0; x < w; ++x)
        {
            const juce::uint32 a = left[dl[x]], b = right[dr[x]], fade = (across[(size_t) x] * down) >> 8;
            const juce::uint32 rb = full ((a & two) + (b & two)), ag = full (((a >> 8) & two) + ((b >> 8) & two));
            px[x] = (((rb * fade) >> 8) & two) | ((ag * fade) & ~two);
        }
        std::memcpy (bd.getLinePointer (h - 1 - y), px, (size_t) w * sizeof (juce::uint32));
    }
}

void DoublerTakes::paint (juce::Graphics& g)
{
    const float wanted = juce::jlimit (1.0f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (dirty || image.isNull() || std::abs (wanted - scale) > 0.001f)
    {
        scale = wanted;
        render();
        dirty = false;
    }
    g.setOpacity (1.0f);
    g.drawImage (image, getLocalBounds().toFloat());

    const auto middle = getLocalBounds().toFloat().getCentre();
    const auto letters = art::font (11.0f, st::fonts::Weight::bold);
    const float lit = on.current;
    for (int side = 1; side >= 0; --side)
    {
        const float way = side == 0 ? -1.0f : 1.0f;
        // where the two would stand
        if (lit < 0.99f)
        {
            const auto c = middle.translated (way * widthInPixels(), 0.0f);
            g.setColour (style::grey().withAlpha (0.4f * (1.0f - lit)));
            g.drawEllipse (juce::Rectangle<float> (2.0f * playerRadius - 1.0f, 2.0f * playerRadius - 1.0f).withCentre (c), 0.8f);
            art::drawText (g, side == 0 ? "L" : "R", c.x, c.y + 3.9f, letters, juce::Justification::horizontallyCentred);
        }
        // the players (off: the one there is)
        const float shown = side == 0 ? 1.0f : juce::jmin (1.0f, 4.0f * lit), hit = lit * flash[(size_t) side].current;
        if (shown < 0.01f) continue;
        const auto c = middle.translated (way * spread.current, 0.0f);
        auto disc = [&] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); };
        g.setColour (style::red().withAlpha (0.3f * hit));
        g.fillEllipse (disc (playerRadius + 3.5f));
        g.setColour (style::hardwareFace().withAlpha (shown));
        g.fillEllipse (disc (playerRadius));
        g.setColour (style::red().withAlpha (shown * lit * (0.12f + 0.4f * hit)));
        g.fillEllipse (disc (playerRadius));
        g.setColour (style::grey().interpolatedWith (style::hot (style::red(), 0.2f), lit).withAlpha (shown));
        g.drawEllipse (disc (playerRadius - 0.6f), 1.2f);
        g.setColour (style::text().withAlpha (shown * lit));
        art::drawText (g, side == 0 ? "L" : "R", c.x, c.y + 3.9f, letters, juce::Justification::horizontallyCentred);
    }
}

//==============================================================================
PowerSwitch::PowerSwitch (StGuitarProcessor& p, const juce::String& id, const juce::String& what, const juce::String& tooltip)
    : ParameterControl (p.param (id), &p.undoManager), name (what)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    light.snap (isOn() ? 1.0f : 0.0f);
}

void PowerSwitch::tick (double dt)
{
    light.setTarget (isOn() ? 1.0f : 0.0f);
    if (light.tick (dt, 18.0f)) repaint();
}

void PowerSwitch::paint (juce::Graphics& g)
{
    const juce::Point<float> c (15.0f, 0.5f * (float) getHeight());
    const auto red = style::red();
    const float k = light.current;
    if (k > 0.01f)
    {
        juce::ColourGradient glow (red.withAlpha (0.18f * k), c.x, c.y, red.withAlpha (0.0f), c.x + 15.0f, c.y, true);
        glow.addColour (0.6, red.withAlpha (0.12f * k));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (c));
        g.setColour (style::hot (red, 0.3f).withAlpha (0.1f * k));
        g.fillEllipse (juce::Rectangle<float> (21.0f, 21.0f).withCentre (c));
    }
    const auto ink = style::rest (red).withAlpha (0.95f).interpolatedWith (style::hot (red, 0.25f), k);
    eqart::drawIcon (g, eqart::Icon::power, c, 13.5f, isMouseOver() ? ink.brighter (0.25f) : ink, 1.1f);
    g.setColour (style::textDim());
    art::drawText (g, name, c.x + 17.0f, c.y - 2.5f, art::font (12.5f * u));
    g.setColour (isOn() ? style::text() : style::textFaint());
    art::drawText (g, isOn() ? "On" : "Off", c.x + 17.0f, c.y + 12.0f, art::font (14.0f * u));
}

void PowerSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    setNormalisedAsGesture (isOn() ? 0.0f : 1.0f);
}

//==============================================================================
DoublerPanel::DoublerPanel (StGuitarProcessor& p)
    : BarPanel (area(), { { 222.0f, 0.14f } }), takes (p),
      power (p, ids::doublerOn, "Doubler", "Doubler on or off: the guitar once, in the middle, or twice, left and right"),
      time (p, ids::doublerTime, "Time", "Time: how far apart the two takes are on average; every note is different. 5 ms is tight, 8 a good player, 14 loose"),
      loose (p, ids::doublerLoose, "Loose", "Loose: how much the notes differ from each other in their distance, tuning, loudness and tone"),
      width (p, ids::doublerWidth, "Width", "Width: at 100% one take is on each side, at 0% both are in the middle. Turned down, or in mono, a clean sound can shimmer like a chorus")
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &takes, &power, &time, &loose, &width }) addAndMakeVisible (c);
    lit.snap (power.getNormalised() >= 0.5f ? 1.0f : 0.0f);
    for (auto* k : { &time, &loose, &width }) k->setAlpha (0.45f + 0.55f * lit.current);
    resized();
}

void DoublerPanel::resized()
{
    takes.setBounds (margin + 4, margin + 4, getWidth() - 2 * margin - 8, 214);
    power.setBounds (margin + 14, margin + 237, 92, 38);
    time.place (inside (205.0f, 256.0f));
    loose.place (inside (280.0f, 256.0f));
    width.place (inside (355.0f, 256.0f));
}

juce::Rectangle<int> DoublerPanel::wordsArea() const { return { getWidth() - margin - 154, margin + 237, 140, 38 }; }

void DoublerPanel::tickContent (double dt)
{
    takes.tick (dt);
    power.tick (dt);
    const bool on = power.getNormalised() >= 0.5f;
    lit.setTarget (on ? 1.0f : 0.0f);
    if (lit.tick (dt, 9.0f))
    {
        for (auto* k : { &time, &loose, &width }) k->setAlpha (0.45f + 0.55f * lit.current);
        repaint (wordsArea());
    }

    sinceChange += dt;
    const auto& notes = takes.getNotes();
    const juce::String before = words;
    if (takes.getLive() < 0.5f || notes.empty())
    {
        const auto apart = takes.getDistances();
        const int least = juce::roundToInt (apart.getStart()), most = juce::roundToInt (apart.getEnd());
        title = "Notes";
        words = juce::String (least) + (least == most ? "" : " to " + juce::String (most)) + " ms apart";
        shownOnset = -1.0;
    }
    else if (notes.back().onset > shownOnset && sinceChange > 0.12)      // long enough to be read
    {
        shownOnset = notes.back().onset;
        title = "Last note";
        words = juce::String (notes.back().first == 0 ? "Right " : "Left ") + juce::String (notes.back().distanceMs, 1) + " ms later";
    }
    if (words == before) return;
    sinceChange = 0.0;
    repaint (wordsArea());
}

void DoublerPanel::paint (juce::Graphics& g)
{
    BarPanel::paint (g);
    if (lit.current < 0.01f) return;
    const auto area = wordsArea().toFloat();
    g.setColour (style::textDim().withMultipliedAlpha (lit.current));
    art::drawText (g, title, area.getRight(), area.getCentreY() - 2.5f, art::font (12.5f * u), juce::Justification::right);
    g.setColour (style::text().withMultipliedAlpha (lit.current));
    art::drawText (g, words, area.getRight(), area.getCentreY() + 12.0f, art::font (14.0f * u), juce::Justification::right);
}

} // namespace stg
