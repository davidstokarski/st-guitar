#include "EqView.h"
#include "SpokenPart.h"
#include "EqSketch.h"
#include "LevelRaster.h"
#include "Editor.h"

namespace stg
{

namespace
{
    using G = EqView::Geometry;
    constexpr float u = art::kMockupUnit;                     // window pixels per unit of the pictures
    constexpr float handleReach = 12.0f;                      // pixels
    constexpr float markerAway = 18.0f;
    constexpr float floorDb = -100.0f, perDb = 4.6f, tallest = 350.0f;  // the analyser: dB to the pictures' units
    constexpr float enoughToSee = 0.25f;                      // window pixels: half a pixel of a 2x screen
    constexpr float analyserStep = 6.0f;                      // the pictures' units from one of its points to the next

    float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
    float smoothstep (float v) noexcept { v = clamp01 (v); return v * v * (3.0f - 2.0f * v); }

    st::SpectrumAnalyzerOptions analyserOptions()
    {
        st::SpectrumAnalyzerOptions o;
        o.nonConsuming = true;
        o.minHz = 18.0f;
        o.maxHz = 21000.0f;
        o.slopeDbPerOct = 4.5f;
        o.smoothingPasses = 5;
        return o;
    }

    /** Value field: Return applies, Tab applies and goes to the next value, Escape cancels. */
    struct EntryField : juce::TextEditor
    {
        std::function<void()> onTab;
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::tabKey) { if (onTab) onTab(); return true; }
            return juce::TextEditor::keyPressed (k);
        }
    };

    juce::Path outerFrame() { return art::roundedBox ({ G::x, G::y, G::w, G::h }, G::radius); }
    juce::Path innerFrame() { return art::roundedBox ({ G::x + 3.5f, G::y + 3.5f, G::w - 7.0f, G::h - 7.0f }, 18.5f); }

    /** One colour for a line drawn in `under` at `a1` with the same line in `over` at `a2` on top (the pictures' grey line
        and its copy in the part's colour), so it takes one stroke. */
    juce::Colour layered (juce::Colour under, float a1, juce::Colour over, float a2)
    {
        a1 = clamp01 (a1);
        a2 = clamp01 (a2);
        const float a = 1.0f - (1.0f - a1) * (1.0f - a2);
        if (a <= 0.0005f) return juce::Colours::transparentBlack;
        const float wo = a2 / a, wu = a1 * (1.0f - a2) / a;
        auto mix = [wo, wu] (juce::uint8 x, juce::uint8 y) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt ((float) x * wu + (float) y * wo)); };
        return juce::Colour (mix (under.getRed(), over.getRed()), mix (under.getGreen(), over.getGreen()), mix (under.getBlue(), over.getBlue()), a);
    }

    /** "1k" as the scales write it. */
    juce::String hzLabel (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f) + "k" : juce::String ((int) f); }
    const juce::String minus { juce::CharPointer_UTF8 ("\xe2\x88\x92") };

    /** Grid and labels: every `step` dB. */
    float gridStep (float range) noexcept { return range <= 3.0f ? 1.0f : range <= 6.0f ? 2.0f : range <= 12.0f ? 3.0f : 6.0f; }

    /** The top edge of the panel at `dx` from its middle (the pictures' units). */
    float archTop (float dx) noexcept
    {
        const float R = EqPanel::archRadius(), x = juce::jmin (std::abs (dx), EqPanel::halfWidth - EqPanel::corner);
        return EqPanel::top + R - std::sqrt (R * R - x * x);
    }

    /** What the session keeps of the display, made to fit. */
    float keptRange (StGuitarProcessor& p)
    {
        static const juce::Identifier id ("eqRange");
        const float r = (float) (double) p.uiState.getProperty (id, 12.0);
        return juce::exactlyEqual (r, 3.0f) || juce::exactlyEqual (r, 6.0f) || juce::exactlyEqual (r, 24.0f) ? r : 12.0f;
    }
    int keptAnalyser (StGuitarProcessor& p)
    {
        static const juce::Identifier id ("eqAnalyser");
        return juce::jlimit (0, 3, (int) p.uiState.getProperty (id, 1));
    }

    bool isOnParam (StGuitarProcessor& p, const juce::String& id) { return p.param (id).getValue() >= 0.5f; }

}

//==============================================================================
EqView::EqView (StGuitarProcessor& p, ViewState& v)
    : ViewBase (p, v, View::eq), panel (p, v),
      post (std::make_unique<st::SpectrumAnalyzer> (p.postAnalyzer, analyserOptions())),
      pre (std::make_unique<st::SpectrumAnalyzer> (p.preAnalyzer, analyserOptions()))
{
    setWantsKeyboardFocus (true);
    setOpaque (true);                            // its picture includes the window's backdrop
    toLocal = fromMockup();
    toArt = toLocal.inverted();
    for (float x = G::x + 6.0f; x <= G::x + G::w - 6.0f + 0.01f; x += sampleStep)
    {
        xs.push_back (x);
        hz.push_back (G::lowHz * std::pow (G::highHz / G::lowHz, (x - G::axisLeft) / (G::axisRight - G::axisLeft)));
    }
    const size_t n = xs.size();
    for (auto& s : sums) s.assign (n, 0.0f);
    main.assign (n, 0.0f);
    still = far = main;

    range = keptRange (proc);
    analyserMode = keptAnalyser (proc);

    addAndMakeVisible (bandList);
    addChildComponent (panel);
    panel.setAlpha (0.0f);
    eqOn.snap (1.0f);
    level = proc.getEngine().level (Part::eq);
    updateCurves (0.0);
}

EqView::~EqView()
{
    letGo();
    if (sketching) proc.apvts.copyState();
}

//==============================================================================
float EqView::artX (float f) const noexcept { return G::axisLeft + (G::axisRight - G::axisLeft) * std::log (f / G::lowHz) / std::log (G::highHz / G::lowHz); }
float EqView::artY (float db) const noexcept { return G::zero - db / range * G::perRange; }
float EqView::xForHz (float f) const noexcept { return artX (f) * u; }
float EqView::hzForX (float x) const noexcept { return G::lowHz * std::pow (G::highHz / G::lowHz, (x / u - G::axisLeft) / (G::axisRight - G::axisLeft)); }
float EqView::yForDb (float db) const noexcept { return artY (db) * u - (float) top; }
float EqView::dbForY (float y) const noexcept { return (G::zero - (y + (float) top) / u) / G::perRange * range; }

juce::Point<float> EqView::onScreen (juce::Point<float> art, float scale) const noexcept { return art.transformedBy (toLocal) * scale + phase; }
juce::Rectangle<float> EqView::onPixels (juce::Rectangle<float> area, float scale) const noexcept
{
    return ((area * scale + phase).getSmallestIntegerContainer().toFloat() - phase) / scale;
}

juce::Rectangle<float> EqView::displayArea() const noexcept { return juce::Rectangle<float> (G::x, G::y, G::w, G::h).transformedBy (toLocal); }
juce::Rectangle<float> EqView::rangeBoxArea() const noexcept { return juce::Rectangle<float> (G::x + G::w - 96.0f, G::y + 16.0f, 72.0f, 30.0f).transformedBy (toLocal); }
juce::Rectangle<float> EqView::penArea() const noexcept { return juce::Rectangle<float> (32.0f, 32.0f).withCentre ({ G::x + 28.0f, G::y + G::h - 84.0f }).transformedBy (toLocal); }
juce::Rectangle<float> EqView::analyserArea() const noexcept { return juce::Rectangle<float> (32.0f, 32.0f).withCentre ({ G::x + 28.0f, G::y + G::h - 52.0f }).transformedBy (toLocal); }

float EqView::sampleAt (const Samples& s, float x) const noexcept
{
    if (s.size() < 2) return 0.0f;
    const float at = juce::jlimit (0.0f, (float) s.size() - 1.001f, (x - xs.front()) / sampleStep);
    const size_t k = (size_t) at;
    const float f = at - (float) k, p0 = s[k > 0 ? k - 1 : 0], p1 = s[k], p2 = s[k + 1], p3 = s[juce::jmin (k + 2, s.size() - 1)];
    return p1 + 0.5f * f * (p2 - p0 + f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + f * (3.0f * (p1 - p2) + p3 - p0)));
}

float EqView::curveDb (float f) const noexcept { return sampleAt (main, artX (f)); }

float EqView::bandCurveDb (int b, float f) const noexcept
{
    const auto& band = bands[(size_t) b];
    return band.presence.current * sampleAt (band.live, artX (f));
}

float EqView::handleBottom (float x) const noexcept
{
    float bottom = G::floor - 8.0f;
    const float in = smoothstep (panelIn.current);
    if (in > 0.001f && panel.getBand() >= 0)
    {
        const float dx = x - panelX.current;
        if (std::abs (dx) < EqPanel::halfWidth + 14.0f) bottom += (juce::jmin (bottom, archTop (dx) - 13.0f) - bottom) * in;
    }
    return bottom;
}

juce::Point<float> EqView::handleArt (int i) const noexcept
{
    const auto& band = bands[(size_t) i];
    const float x = artX (band.params.freq);
    // the chosen band's handle stays where you put it, the others ride on the line
    const bool movable = i == selected && band.params.isDynamic() && band.presence.target > 0.5f;
    const auto place = band.params.place;
    const auto& line = movable ? still : sums[place == Placement::stereo ? (size_t) mainSum : (size_t) place];
    float db = sampleAt (line, x);
    if (band.params.shape == Shape::notch && band.live.size() == hz.size()) db -= band.presence.current * sampleAt (band.live, x);    // over its gap
    const float y = artY (juce::jlimit (-30.0f, 20.0f, db));
    return { juce::jlimit (G::x + 9.0f, G::x + G::w - 9.0f, x), juce::jlimit (G::y + 18.0f, handleBottom (x), y) };
}

juce::Point<float> EqView::handle (int i) const noexcept { return handleArt (i).transformedBy (toLocal); }

int EqView::bandAt (juce::Point<float> p) const
{
    int best = -1;
    float nearest = handleReach;
    for (int i = 0; i < limits::numBands; ++i)
    {
        if (! bands[(size_t) i].params.used) continue;
        const float d = handle (i).getDistanceFrom (p) - (i == selected ? 2.0f : 0.0f);      // the chosen one wins when two lie on each other
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}

juce::Point<float> EqView::rangeMarker() const noexcept
{
    if (selected < 0 || areaIn.target < 0.5f) return { -100.0f, -100.0f };
    const auto& band = bands[(size_t) selected];
    if (! band.params.isDynamic() || band.far.size() != hz.size()) return { -100.0f, -100.0f };
    const float x = artX (band.params.freq), lo = G::y + 16.0f, hi = handleBottom (x), from = handleArt (selected).y;
    const float y = juce::jlimit (lo, hi, artY (juce::jlimit (-30.0f, 20.0f, sampleAt (band.far, x))));
    // a small range ends under the handle: the arrow stays far enough away to be taken, on the other side where there is no room
    const float side = band.params.dynRange < 0.0f ? 1.0f : -1.0f, away = markerAway / u;
    const float clear = from + side * away;
    return juce::Point<float> (x, (y - from) * side >= away ? y : clear >= lo && clear <= hi ? clear : from - side * away).transformedBy (toLocal);
}

bool EqView::onRangeMarker (juce::Point<float> p) const noexcept { return rangeMarker().getDistanceFrom (p) < 11.0f; }

void EqView::clearRange (int band)
{
    const EqStep undoStep (proc, "Clear dynamics");
    eqbands::set (proc, band, "dyn_range", 0.0f);
}

//==============================================================================
/** Works out what changed since the last frame. */
EqView::Moved EqView::updateCurves (double dt)
{
    const auto settings = proc.readSettings();
    const auto& eq = settings.eq;
    const double rate = proc.getSampleRateOrDefault();
    auto& engine = proc.getEngine().eq;
    bool changed = curvesChanged, breathes = false;
    curvesChanged = false;
    if (! juce::exactlyEqual (rate, sampleRate))
    {
        for (auto& band : bands) band.known = false;
        sampleRate = rate;
    }
    eqEnabled = eq.on;
    const size_t n = hz.size();
    const int now = view.eqBand();
    if (now != selected) { selected = now; changed = true; }

    for (int i = 0; i < limits::numBands; ++i)
    {
        auto& band = bands[(size_t) i];
        const auto& p = eq.bands[(size_t) i];
        const bool there = p.isActive();
        band.presence.setTarget (there ? 1.0f : 0.0f);
        if (dt <= 0.0) band.presence.snap (band.presence.target);
        else if (band.presence.tick (dt, 22.0f)) changed = true;
        if (! there)
        {
            // leaves with the shape it had
            if (! (band.params == p)) { if (p.used || band.presence.current <= 0.0f) { band.params = p; band.known = false; } changed = true; }
            if (band.presence.current > 0.0f || ! p.used) continue;
        }
        const bool fresh = ! band.known || ! (band.params == p);
        if (fresh)
        {
            const bool first = ! band.known;
            band.params = p;
            band.known = true;
            band.still.resize (n);
            for (size_t k = 0; k < n; ++k) band.still[k] = Eq::bandDb (p, 0.0f, rate, hz[k]);
            if (first || ! p.isDynamic()) band.live = band.still;
            changed = true;
        }
        if (p.isDynamic())
        {
            if (fresh || band.far.size() != n)
            {
                band.far.resize (n);
                for (size_t k = 0; k < n; ++k) band.far[k] = Eq::bandDb (p, p.dynRange, rate, hz[k]);
            }
            const float glide = dt <= 0.0 ? 1.0f : 1.0f - std::exp (-30.0f * (float) dt);
            if (p.isSpectral())
            {
                // each frequency moves by its own share of the way to the end of the range
                bool moved = fresh;
                band.live.resize (n);
                for (size_t k = 0; k < n; ++k)
                {
                    const float share = clamp01 (engine.spectralDb (i, hz[k]) / p.dynRange);
                    const float wanted = band.still[k] + (band.far[k] - band.still[k]) * share;
                    const float move = (wanted - band.live[k]) * glide;
                    moved = moved || std::abs (move) > 0.004f;
                    band.live[k] += move;
                }
                breathes = breathes || moved;
            }
            else
            {
                const float was = band.dynamics, wanted = engine.dynamicDb (i);
                band.dynamics = std::abs (wanted - was) < 0.005f ? wanted : was + (wanted - was) * glide;
                if (fresh || std::abs (band.dynamics - was) > 0.003f)
                {
                    if (std::abs (band.dynamics) < 0.001f) band.live = band.still;
                    else
                    {
                        band.live.resize (n);
                        for (size_t k = 0; k < n; ++k) band.live[k] = Eq::bandDb (p, band.dynamics, rate, hz[k]);
                    }
                    breathes = true;
                }
            }
        }
        else if (fresh) { band.dynamics = 0.0f; band.live = band.still; band.far.clear(); }
    }
    if (changed || breathes) addUp();
    return changed ? Moved::everything : breathes ? Moved::line : Moved::nothing;
}

/** The lines: every band, per placement. */
void EqView::addUp()
{
    const size_t n = hz.size();
    sumShown.fill (false);
    for (auto& band : bands)
    {
        const auto place = band.params.place;
        if (! band.params.used || place == Placement::stereo) continue;
        const bool sides = place == Placement::left || place == Placement::right;
        sumShown[(size_t) (sides ? Placement::left : Placement::mid)] = sumShown[(size_t) (sides ? Placement::right : Placement::side)] = true;
    }
    sumShown[0] = std::none_of (sumShown.begin(), sumShown.end(), [] (bool x) { return x; });
    const auto own = selected >= 0 ? bands[(size_t) selected].params.place : Placement::stereo;
    mainSum = own != Placement::stereo ? (int) own : (int) (std::find (sumShown.begin(), sumShown.end(), true) - sumShown.begin());

    for (int s = 0; s < 5; ++s)
    {
        auto& sum = sums[(size_t) s];
        std::fill (sum.begin(), sum.end(), 0.0f);
        for (auto& band : bands)
        {
            const float part = band.presence.current;
            if (part <= 0.0f || band.live.size() != n || (band.params.place != Placement::stereo && (int) band.params.place != s)) continue;
            for (size_t k = 0; k < n; ++k) sum[k] += part * band.live[k];
        }
    }
    main = sums[(size_t) mainSum];
    still = far = main;
    if (selected >= 0)
        if (const auto& band = bands[(size_t) selected]; band.params.isDynamic() && band.far.size() == n && band.live.size() == n)
            for (size_t k = 0; k < n; ++k)
            {
                still[k] += band.presence.current * (band.still[k] - band.live[k]);
                far[k] += band.presence.current * (band.far[k] - band.live[k]);
            }
    curveDirty = true;
}

//==============================================================================
EqView::Analyser EqView::getAnalyser() const { return (Analyser) analyserMode; }

void EqView::setAnalyser (Analyser a)
{
    analyserMode = (int) a;
    if (a != Analyser::off) proc.uiState.setProperty ("eqAnalyserOn", (int) a, nullptr);
    proc.uiState.setProperty ("eqAnalyser", (int) a, nullptr);
    analyserTop.clear();
    analyserPre.clear();
    repaint();
}

void EqView::setRange (float db)
{
    range = juce::exactlyEqual (db, 3.0f) || juce::exactlyEqual (db, 6.0f) || juce::exactlyEqual (db, 24.0f) ? db : 12.0f;
    proc.uiState.setProperty ("eqRange", range, nullptr);
    for (auto& b : bands) b.drawn = false;
    curveDirty = true;
    backRange = 0.0f;
    repaint();
}

void EqView::heights (const st::SpectrumAnalyzer& a, std::vector<juce::Point<float>>& out) const
{
    // onto points `analyserStep` apart, as many as the lines need: where the analyser has more, their mean; where it has
    // fewer, between its own; then smoothed once
    const float x0 = xs.front(), x1 = xs.back(), step = analyserStep;
    const int n = (int) std::floor ((x1 - x0) / step) + 1;
    std::vector<float> sum ((size_t) n, 0.0f), count ((size_t) n, 0.0f);
    const auto& levels = a.getLevelsDb();
    std::vector<juce::Point<float>> raw;
    raw.reserve ((size_t) a.getNumPoints());
    for (int i = 0; i < a.getNumPoints(); ++i)
    {
        const float x = artX (a.getFrequencyForPoint (i));
        if (x < x0 - 12.0f || x > x1 + 12.0f) continue;
        const float h = juce::jlimit (0.0f, tallest, (levels[(size_t) i] - floorDb) * perDb);
        raw.push_back ({ x, h });
        const int k = juce::roundToInt ((x - x0) / step);
        if (k >= 0 && k < n) { sum[(size_t) k] += h; count[(size_t) k] += 1.0f; }
    }
    out.clear();
    if (raw.size() < 2) return;
    std::vector<float> h ((size_t) n);
    size_t j = 0;
    for (int k = 0; k < n; ++k)
    {
        const float x = x0 + step * (float) k;
        if (count[(size_t) k] > 0.0f) { h[(size_t) k] = sum[(size_t) k] / count[(size_t) k]; continue; }
        while (j + 2 < raw.size() && raw[j + 1].x < x) ++j;
        const auto& p = raw[j];
        const auto& q = raw[j + 1];
        h[(size_t) k] = q.x > p.x ? juce::jmap (juce::jlimit (p.x, q.x, x), p.x, q.x, p.y, q.y) : p.y;
    }
    float most = 0.0f;
    out.resize ((size_t) n);
    for (int k = 0; k < n; ++k)
    {
        const float l = h[(size_t) juce::jmax (0, k - 1)], m = h[(size_t) k], r = h[(size_t) juce::jmin (n - 1, k + 1)];
        out[(size_t) k] = { x0 + step * (float) k, 0.25f * l + 0.5f * m + 0.25f * r };
        most = juce::jmax (most, out[(size_t) k].y);
    }
    if (most < 1.0f) out.clear();                // silence: no lines lying on the floor
}

void EqView::updateAnalyser (double dt)
{
    if (analyserMode == 0) return;
    bool moved = false;
    const bool wantPost = analyserMode != 2, wantPre = analyserMode >= 2;
    if (wantPost && post->update (dt)) { heights (*post, analyserTop); moved = true; }
    if (wantPre && pre->update (dt))
    {
        heights (*pre, analyserMode == 2 ? analyserTop : analyserPre);
        moved = true;
    }
    if (analyserMode != 3) analyserPre.clear();
    if (moved) repaintAnalyser();
}

//==============================================================================
void EqView::repaintMoved (std::vector<float>& drawn, const std::vector<float>& now, float x0, float step, float enough, float reach, float foot)
{
    if (drawn.size() != now.size()) drawn.assign (now.size(), 1.0e6f);
    const size_t n = now.size(), block = (size_t) juce::jmax (2, juce::roundToInt (90.0f / step));
    for (size_t from = 0; from < n; from += block)
    {
        // a column shares its last point with the next one: the line between them belongs to both
        const size_t to = juce::jmin (n - 1, from + block);
        bool moved = false;
        for (size_t i = from; i <= to && ! moved; ++i) moved = std::abs (now[i] - drawn[i]) > enough;
        if (! moved) continue;
        float highest = 1.0e6f, lowest = -1.0e6f;
        for (size_t i = from; i <= to; ++i)
        {
            highest = juce::jmin (highest, now[i], drawn[i]);
            lowest = juce::jmax (lowest, now[i], drawn[i] < 1.0e5f ? drawn[i] : now[i]);
            if (i < to || to == n - 1) drawn[i] = now[i];
        }
        if (foot > 0.0f) lowest = foot;
        repaint (juce::Rectangle<float>::leftTopRightBottom (x0 + step * (float) from - reach, highest - reach, x0 + step * (float) to + reach, lowest + reach)
                     .getSmallestIntegerContainer());
    }
}

void EqView::repaintAnalyser()
{
    const float floorY = G::floor * u - (float) top;
    const size_t n = (size_t) std::floor ((xs.back() - xs.front()) / analyserStep) + 1;
    auto show = [&] (std::vector<float>& drawn, const std::vector<juce::Point<float>>& line)
    {
        std::vector<float> y (n, floorY);                           // no line is one on the floor
        for (size_t i = 0; i < juce::jmin (n, line.size()); ++i) y[i] = floorY - line[i].y * u;
        if (drawn.empty()) drawn.assign (n, floorY);
        repaintMoved (drawn, y, xs.front() * u, analyserStep * u, line.empty() ? 0.0f : enoughToSee, 4.0f, floorY);
    };
    show (drawnTop, analyserTop);
    show (drawnPre, analyserPre);
}

/** The curve where the dynamics moved it, and what stands on it: the handles, the arrow of the range. */
void EqView::repaintCurve (float enough)
{
    std::vector<float> y (xs.size());
    for (size_t s = 0; s < sums.size(); ++s)
    {
        if (! sumShown[s]) { drawnSums[s].clear(); continue; }
        for (size_t k = 0; k < y.size(); ++k) y[k] = juce::jmin (artY (juce::jlimit (-30.0f, 20.0f, sums[s][k])), G::floor) * u - (float) top;
        repaintMoved (drawnSums[s], y, xs.front() * u, sampleStep * u, enough, 16.0f * u, 0.0f);          // with its glow
    }
    for (int i = 0; i <= limits::numBands; ++i)
    {
        const bool shown = i == limits::numBands || bands[(size_t) i].params.used;
        const auto at = ! shown ? juce::Point<float> (-100.0f, -100.0f) : i == limits::numBands ? rangeMarker() : handle (i);
        auto& was = drawnHandles[(size_t) i];
        if (at.getDistanceFrom (was) <= enough) continue;
        for (auto p : { was, at }) repaint (juce::Rectangle<float> (50.0f * u, 50.0f * u).withCentre (p).getSmallestIntegerContainer());
        was = at;
    }
}

//==============================================================================
float EqView::panelMiddle() const
{
    return juce::jlimit (G::x + 48.0f + EqPanel::halfWidth, G::x + G::w - 12.0f - EqPanel::halfWidth, artX (bands[(size_t) selected].params.freq));
}

void EqView::shown (bool on)
{
    if (! on)
    {
        if (entry != nullptr) commitEntry (true, false);
        if (sketching) setSketching (false);
        endWheel();
        letGo();
        panel.setSolo (false);
        return;
    }
    curvesChanged = true;
    updateCurves (0.0);
    panelIn.snap (selected >= 0 ? 1.0f : 0.0f);
    if (selected >= 0)
    {
        panel.setBand (selected);
        panelX.snap (panelMiddle());
    }
    areaIn.snap (selected >= 0 && bands[(size_t) selected].params.isDynamic() ? 1.0f : 0.0f);
    tick (0.0);
}

void EqView::release()
{
    back.clear();
    edges = {};
    for (auto& b : bands) { b.under.clear(); b.tint.clear(); b.drawn = false; }
    curveTiles.clear();
    curveDirty = true;
    analyserImage = {};
    panel.release();
}

void EqView::tick (double dt)
{
    if (getWidth() <= 0) return;
    // a session that is loaded while the window is open brings its own
    if (const float r = keptRange (proc); ! juce::exactlyEqual (r, range)) setRange (r);
    if (const int a = keptAnalyser (proc); a != analyserMode) setAnalyser ((Analyser) a);
    updateAnalyser (dt);
    const auto curves = updateCurves (dt);
    // what a value beside a handle is written on goes with it
    const bool readout = hover >= 0 || wheelBand >= 0 || drag != Drag::none;
    bool moves = curves == Moved::everything || (curves == Moved::line && readout);
    if (curves != Moved::nothing) repaintCurve (enoughToSee);
    else if (curveMoving) repaintCurve (0.0f);                      // come to rest: exactly where it is
    curveMoving = curves != Moved::nothing;

    // the glow follows the level in steps as fine as its pictures', and not back and forth over one
    const float lv = proc.getEngine().level (Part::eq);
    const bool glowMoved = std::abs (lv - level) >= 0.03f || (lv <= 0.0f && level > 0.0f) || (lv >= 1.0f && level < 1.0f);
    if (glowMoved) level = lv;

    // the panel: comes with a chosen band, glides along with it (but not away from under the pointer that turns its frequency),
    // stays inside the display
    if (selected >= 0)
    {
        const float wanted = panelMiddle();
        if (panel.getBand() != selected)
        {
            if (panelIn.current < 0.02f) panelX.snap (wanted);
            panel.setBand (selected);
            moves = true;
        }
        if (! panel.holdsFrequency()) panelX.setTarget (wanted);
        panelIn.setTarget (1.0f);
    }
    else panelIn.setTarget (0.0f);
    if (dt <= 0.0) { panelX.snap (panelX.target); panelIn.snap (panelIn.target); }
    bool glides = panelX.tick (dt, 18.0f);
    if (std::abs (panelX.target - panelX.current) < 0.02f) panelX.snap (panelX.target);      // (in pixels: the last bit of the way can be less than a float can go)
    const bool fades = panelIn.tick (dt, 14.0f);
    if (selected < 0 && panelIn.current <= 0.0f && panel.getBand() >= 0) panel.setBand (-1);
    if (glides || fades || dt <= 0.0 || ! juce::exactlyEqual (panel.getMiddle(), panelX.current))
    {
        panel.place (panelX.current);
        panel.setAlpha (smoothstep (panelIn.current));
        panel.setVisible (panelIn.current > 0.003f);
        moves = true;
    }
    panel.tick (dt, level);

    const bool dynamic = selected >= 0 && bands[(size_t) selected].params.isDynamic() && bands[(size_t) selected].presence.target > 0.5f;
    eqOn.setTarget (eqEnabled ? 1.0f : 0.0f);
    areaIn.setTarget (dynamic ? 1.0f : 0.0f);
    for (auto* a : { &eqOn, &areaIn })
    {
        if (dt <= 0.0) a->snap (a->target);
        else moves = a->tick (dt, 12.0f) || moves;
    }

    if (wheelBand >= 0 && (wheelLeft -= dt) <= 0.0) endWheel();
    if (hintLeft > 0.0 && (hintLeft -= dt) <= 0.0) hintIn.setTarget (0.0f);
    moves = hintIn.tick (dt, 10.0f) || moves;
    if (sketching && drag == Drag::sketch && juce::Time::getMillisecondCounterHiRes() - lastFit > 110.0 && sketchPoints.size() >= 6)
    {
        lastFit = juce::Time::getMillisecondCounterHiRes();
        refitSketch();
    }

    if (glowMoved) repaint();
    else if (moves) repaint (displayArea().expanded (24.0f).getSmallestIntegerContainer());
}

//==============================================================================
std::unique_ptr<juce::AccessibilityHandler> EqView::BandList::createAccessibilityHandler()
{
    auto& p = owner.proc;
    auto& v = owner.view;
    auto name = [&p] (int i)
    {
        const int b = eqbands::inOrder (p)[i];
        const auto params = p.readBand (b);
        auto text = [&p, b] (const char* suffix) { return p.param (ids::band (b, suffix)).getCurrentValueAsText(); };
        return text ("shape") + ", " + text ("freq") + (st::dsp::eq::hasGain (params.shape) ? ", " + text ("gain") : juce::String()) + (params.on ? "" : ", off");
    };
    auto add = [&p, &v] { eqbands::add (p, v, {}); };
    return SpokenPart::list (*this, { [&p] { return eqbands::count (p); }, [&p, &v] { return eqbands::inOrder (p).indexOf (v.eqBand()); },
                                      [&p, &v] (int i) { v.setEqBand (eqbands::inOrder (p)[i]); }, name },
                             juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, add));
}

void EqView::resized()
{
    bandList.setBounds (displayArea().getSmallestIntegerContainer());
    backScale = 0.0f;
    for (auto& b : bands) b.drawn = false;
    curveDirty = true;
}

void EqView::renderBack (float scale)
{
    backScale = scale;
    backRange = range;
    const auto lines = style::rest (style::red()), red = style::red();
    const auto area = onPixels (juce::Rectangle<float> (G::x - 18.0f, G::y - 18.0f, G::w + 36.0f, G::h + 36.0f).transformedBy (toLocal).getIntersection (getLocalBounds().toFloat()), scale);
    const auto t = toLocal;
    const float r = range;
    const auto box = juce::Rectangle<float> (G::x + G::w - 96.0f, G::y + 16.0f, 72.0f, 30.0f);

    // fill, grid, the frame in grey, the labels
    auto paintFrame = [&] (juce::Graphics& g)
    {
        g.addTransform (t);
        const auto outer = outerFrame(), inner = innerFrame();
        g.setColour (style::hardwareFace().withAlpha (0.92f));
        g.fillPath (outer);
        // the grid: faint lines that fade at their ends
        const float y0 = G::y + 14.0f, y1 = G::floor;
        for (float decade : { 10.0f, 100.0f, 1000.0f, 10000.0f })
            for (int k = 1; k < 10; ++k)
            {
                const float f = decade * (float) k;
                if (f < 20.0f || f > 20000.0f) continue;
                const float x = artX (f), alpha = k == 1 ? 0.1f : (k == 2 || k == 5) ? 0.07f : 0.035f;
                juce::ColourGradient grad (lines.withAlpha (0.0f), x, y0, lines.withAlpha (0.0f), x, y1, false);
                grad.addColour (0.12, lines.withAlpha (alpha));
                grad.addColour (0.88, lines.withAlpha (alpha));
                g.setGradientFill (grad);
                g.fillRect (juce::Rectangle<float> (x - 0.5f, y0, 1.0f, y1 - y0));
            }
        const float step = gridStep (r);
        for (int i = -4; i <= 4; ++i)
        {
            const float y = artY ((float) i * step), alpha = i == 0 ? 0.18f : (i % 2 != 0 ? 0.035f : 0.06f);
            const float x0 = G::x + 14.0f, x1 = G::x + G::w - 14.0f;
            juce::ColourGradient grad (lines.withAlpha (0.0f), x0, y, lines.withAlpha (0.0f), x1, y, false);
            grad.addColour (0.06, lines.withAlpha (alpha));
            grad.addColour (0.94, lines.withAlpha (alpha));
            g.setGradientFill (grad);
            g.fillRect (juce::Rectangle<float> (x0, y - 0.5f, x1 - x0, 1.0f));
        }
        g.setColour (lines.withAlpha (0.95f));
        g.strokePath (outer, juce::PathStrokeType (1.0f));
        g.setColour (lines.withAlpha (0.3f));
        g.strokePath (inner, juce::PathStrokeType (1.0f));

        // scales: frequencies along the foot, gains on the right
        const auto foot = art::font (12.0f, st::fonts::Weight::medium);
        g.setColour (style::textFaint());
        for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
            art::drawText (g, hzLabel (f), artX (f), G::y + G::h - 16.0f, foot, juce::Justification::horizontallyCentred);
        const auto side = art::font (12.0f);
        for (int i = -4; i <= 3; ++i)
        {
            const float d = (float) i * step;
            if (juce::Rectangle<float> (G::x + G::w - 40.0f, artY (d) - 15.0f, 26.0f, 11.0f).intersects (box.expanded (4.0f))) continue;     // the box says it
            const auto number = juce::String (std::abs (d), std::abs (d - std::round (d)) > 0.01f ? 1 : 0);
            g.setColour (i == 0 ? lines : style::textFaint());
            art::drawText (g, i == 0 ? juce::String ("0") : (i > 0 ? "+" : minus) + number, G::x + G::w - 14.0f, artY (d) - 5.0f, side, juce::Justification::right);
        }
        // the range box: a box drawn like the amp's edges, the range in it
        g.setColour (style::hardwareBox());
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (lines.withAlpha (0.8f));
        g.drawRoundedRectangle (box, 10.0f, 1.0f);
        g.setColour (lines.withAlpha (0.25f));
        g.drawRoundedRectangle (box.reduced (3.0f), 7.0f, 1.0f);
        g.setColour (style::text());
        art::drawText (g, juce::String ((int) r) + " dB", box.getCentreX(), G::y + 36.0f, art::font (13.0f), juce::Justification::horizontallyCentred);
    };
    // over the window's backdrop, as the editor paints it under the views: the view covers it all (it is opaque, so the
    // editor does not paint under it and the picture is put down without blending)
    {
        const auto whole = onPixels (getLocalBounds().toFloat(), scale);
        juce::Image image (juce::Image::ARGB, juce::roundToInt (whole.getWidth() * scale), juce::roundToInt (whole.getHeight() * scale), false);
        {
            juce::Graphics g (image);
            g.fillAll (juce::Colours::black);
            g.addTransform (juce::AffineTransform::translation (-whole.getX(), -whole.getY()).scaled (scale));
            {
                const juce::Graphics::ScopedSaveState s (g);
                g.addTransform (juce::AffineTransform::translation (0.0f, (float) -top));
                style::paintBackdrop (g, { 0.0f, 0.0f, (float) StGuitarEditor::designWidth, (float) StGuitarEditor::designHeight });
            }
            paintFrame (g);
        }
        back.set (std::move (image), whole, scale);
    }

    // the same lines in red with the halo round the frame: merged with it at 0.55 x level, only along the edges
    eqart::SoftLayer tint;
    tint.render (area, scale, 8.0f * u, [&] (juce::Graphics& g)
    {
        g.addTransform (t);
        g.setColour (red.withAlpha (juce::jmin (1.0f, 0.26f / 0.55f)));
        g.strokePath (outerFrame(), juce::PathStrokeType (5.0f));
    });
    if (tint.image.isValid())
    {
        juce::Graphics g (tint.image);
        g.addTransform (juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (scale));
        g.addTransform (t);
        g.setColour (red.withAlpha (0.95f));
        g.strokePath (outerFrame(), juce::PathStrokeType (1.05f));
        g.setColour (red.withAlpha (0.3f));
        g.strokePath (innerFrame(), juce::PathStrokeType (1.05f));
        g.setColour (red.withAlpha (0.8f));
        g.drawRoundedRectangle (box, 10.0f, 1.05f);
        g.setColour (red.withAlpha (0.25f));
        g.drawRoundedRectangle (box.reduced (3.0f), 7.0f, 1.05f);
    }
    // cut into strips along the edges (the middle is empty)
    const auto a = area.toNearestInt();
    const int edge = juce::roundToInt ((18.0f + 26.0f) * u);
    const auto rb = rangeBoxArea().expanded (4.0f).getSmallestIntegerContainer();
    const auto topStrip = a.withHeight (juce::jmax (edge, rb.getBottom() - a.getY()));
    const auto sides = a.withTop (topStrip.getBottom()).withBottom (a.getBottom() - edge);
    const std::array<juce::Rectangle<int>, 4> strips { topStrip, a.withTop (a.getBottom() - edge), sides.withWidth (edge), sides.withLeft (a.getRight() - edge) };
    const auto place = ((area.getPosition() - back.area.getPosition()) * scale).roundToInt();       // of the tint in the back
    for (size_t k = 0; k < strips.size(); ++k)
    {
        const auto px = (strips[k].toFloat().translated (-area.getX(), -area.getY()) * scale).toNearestInt()
                            .getIntersection (tint.image.getBounds()).getIntersection (back.image.getBounds() - place);
        edges[k] = {};
        if (px.isEmpty()) continue;
        const auto on = area.getPosition() + px.getPosition().toFloat() / scale;
        edges[k].clean.set (back.image.getClippedImage (px + place).createCopy(), px.toFloat().withPosition (on), scale);
        edges[k].red.set (tint.image.getClippedImage (px).createCopy(), px.toFloat().withPosition (on), scale);
    }
}

/** The curve: its glow and the dark under it (blurred), the line, the other placements' lines; fading out at the floor.
    Drawn into tiles along it when it changes. */
void EqView::renderCurve (float scale)
{
    curveDirty = false;
    const float unit = u * scale;
    auto pointsOf = [&] (const Samples& db)
    {
        std::vector<juce::Point<float>> p (xs.size());
        for (size_t k = 0; k < p.size(); ++k) p[k] = onScreen ({ xs[k], artY (juce::jlimit (-30.0f, 20.0f, db[k])) }, scale);
        return p;
    };
    const auto line = pointsOf (main);
    std::vector<std::vector<juce::Point<float>>> others;
    for (int s = 0; s < 5; ++s)
        if (sumShown[(size_t) s] && s != mainSum) others.push_back (pointsOf (sums[(size_t) s]));
    std::vector<const std::vector<juce::Point<float>>*> all { &line };
    for (auto& o : others) all.push_back (&o);

    const auto box = juce::Rectangle<float> (onScreen ({ G::x + 3.5f, G::y + 3.5f }, scale), onScreen ({ G::x + G::w - 3.5f, G::y + G::h - 3.5f }, scale));
    const float floorTop = onScreen ({ 0.0f, G::floor - 46.0f }, scale).y, floorEnd = onScreen ({ 0.0f, G::floor + 4.0f }, scale).y;
    const auto red = style::red(), hot = style::hot (red, 0.3f);
    // one height per column of a picture that starts at `left`, `size` of the screen's pixels to one of its own, and two more on each side
    auto trace = [] (const std::vector<juce::Point<float>>& p, float left, float size, int w, std::vector<float>& y, std::vector<float>& across)
    {
        const float first = p.front().x, step = p[1].x - first, last = (float) p.size() - 1.001f;
        y.resize ((size_t) w + 4);
        across.resize ((size_t) w);
        for (int i = 0; i < w + 4; ++i)
        {
            const float at = (left + ((float) i - 1.5f) * size - first) / step, on = juce::jlimit (0.0f, last, at);
            const size_t k = (size_t) on;
            y[(size_t) i] = p[k].y + (p[k + 1].y - p[k].y) * (on - (float) k);
            if (i >= 2 && i < w + 2) across[(size_t) i - 2] = at < 0.0f || at > last ? 0.0f : 1.0f;
        }
    };
    const float sigma = 3.0f * unit;
    const int margin = (int) std::ceil (5.0f * unit + 3.0f * sigma + 2.0f * scale);
    // the glow, soft anyway, is drawn at about a third of the pixels
    constexpr float coarse = 0.35f;
    const int beside = (int) std::ceil ((float) margin * coarse) + 1;
    std::vector<float> y, across, down;
    curveTiles.render (box.withBottom (onScreen ({ 0.0f, G::floor + 6.0f }, scale).y).getSmallestIntegerContainer(), scale, phase, 96, margin, all,
        [&] (juce::Image::BitmapData& to, juce::Rectangle<int> area)
        {
            const auto corner = juce::Point<int> ((int) std::floor ((float) area.getX() * coarse), (int) std::floor ((float) area.getY() * coarse)) - juce::Point<int> (beside, beside);
            juce::Image soft (juce::Image::ARGB, (int) std::ceil ((float) to.width * coarse) + 2 * beside, (int) std::ceil ((float) to.height * coarse) + 2 * beside, true);
            {
                juce::Image::BitmapData pixels (soft, juce::Image::BitmapData::readWrite);
                trace (line, (float) corner.x / coarse, 1.0f / coarse, pixels.width, y, across);
                down.resize ((size_t) pixels.height);
                for (int row = 0; row < pixels.height; ++row) down[(size_t) row] = clamp01 ((float) (corner.y + row + 1) - box.getY() * coarse);
                for (auto& v : y) v = (v + 2.0f * unit) * coarse - (float) corner.y;
                raster::strokeColumns (pixels, y, 5.0f * unit * coarse, style::shadow().withAlpha (1.0f), 0.7f, across, down, 2);
                for (auto& v : y) v -= 2.0f * unit * coarse;
                raster::strokeColumns (pixels, y, 5.0f * unit * coarse, red, 0.5f, across, down, 2);
            }
            art::blur (soft, sigma * coarse);
            down.resize ((size_t) to.height);
            for (int row = 0; row < to.height; ++row)
            {
                const float at = (float) (area.getY() + row) + 0.5f;
                down[(size_t) row] = clamp01 (at + 0.5f - box.getY()) * clamp01 ((floorEnd - at) / (floorEnd - floorTop));
            }
            eqart::layEnlarged (to, juce::Image::BitmapData (soft, juce::Image::BitmapData::readOnly),
                                { ((float) area.getX() + 0.5f) * coarse - 0.5f - (float) corner.x, ((float) area.getY() + 0.5f) * coarse - 0.5f - (float) corner.y }, coarse, down);
            // the lines, sharp
            auto stroke = [&] (const std::vector<juce::Point<float>>& points, float width, float alpha)
            {
                trace (points, (float) area.getX(), 1.0f, to.width, y, across);
                for (auto& v : y) v -= (float) area.getY();
                raster::strokeColumns (to, y, width, hot, alpha, across, down, 2);
            };
            for (auto& o : others) stroke (o, unit, 0.3f);
            stroke (line, 2.0f * unit, 1.0f);
            eqart::cutCorners (to, box - area.getPosition().toFloat(), 18.5f * unit);
        });
}

/** A band, woven from thin lines from 0 dB up to its own curve (a bell as scaled copies, a cut as a fan of the same slope at
    shifted corners); the chosen one in red with a soft fill and its dynamic range dashed. Drawn when the band changes. */
void EqView::drawBand (int i, float scale)
{
    auto& b = bands[(size_t) i];
    const auto& p = b.params;
    b.drawnParams = p;
    b.drawnSelected = i == selected;
    b.drawnRange = range;
    b.drawnScale = scale;
    b.drawn = true;
    b.under.clear();
    b.tint.clear();
    const size_t n = xs.size();
    if (! p.used || b.still.size() != n) return;
    ++drawings;

    const bool sel = i == selected, cut = eqbands::isCut (p.shape);
    const float y0 = artY (0.0f), unit = u * scale;
    const int N = sel ? 9 : 5;
    const auto height = [&] (float db) { return artY (juce::jlimit (-30.0f, 16.0f, db)); };
    // the samples from the first to the last that is away from 0 dB, as far as can be seen
    auto reachOf = [&] (auto&& dbAt)
    {
        size_t first = n, last = 0, count = 0;
        for (size_t k = 0; k < n; ++k)
            if (std::abs (height (dbAt (k)) - y0) > 0.6f) { first = juce::jmin (first, k); last = k; ++count; }
        return std::tuple (first, last, count);
    };
    const auto [from, to, count] = reachOf ([&] (size_t k) { return b.still[k]; });
    if (count < 2) return;
    const float e0 = xs[from], e1 = xs[to];
    float highest = y0, lowest = y0;
    for (size_t k = from; k <= to; ++k)
    {
        const float y = height (b.still[k]);
        highest = juce::jmin (highest, y);
        lowest = juce::jmax (lowest, y);
    }
    auto bounds = juce::Rectangle<float>::leftTopRightBottom (e0, highest, e1, lowest);
    juce::Path dashed;
    if (sel && p.isDynamic() && b.far.size() == n)
    {
        std::vector<juce::Point<float>> q;
        for (size_t k = 0; k < n; ++k)
            if (const float y = height (b.far[k]); std::abs (y - y0) > 0.6f) q.push_back ({ xs[k], y });
        if (q.size() > 2)
        {
            const float dash[] = { 3.0f, 5.0f };
            juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (dashed, eqart::polyline (q), dash, 2);
            bounds = bounds.getUnion (dashed.getBounds());
        }
    }
    bounds = bounds.expanded (3.0f).getIntersection ({ G::x + 3.5f, G::y + 3.5f, G::w - 7.0f, G::floor + 6.0f - G::y });
    if (bounds.isEmpty()) return;
    const auto area = juce::Rectangle<float> (onScreen (bounds.getTopLeft(), scale), onScreen (bounds.getBottomRight(), scale)).getSmallestIntegerContainer();
    const int w = area.getWidth(), h = area.getHeight();
    const auto box = juce::Rectangle<float> (onScreen ({ G::x + 3.5f, G::y + 3.5f }, scale), onScreen ({ G::x + G::w - 3.5f, G::y + G::h - 3.5f }, scale)) - area.getPosition().toFloat();

    // faded at the ends of where it works (unless that is the display's edge), and at the floor
    const float a0 = e0 + 0.25f * (e1 - e0), a1 = e0 + 0.75f * (e1 - e0);
    const bool openLeft = e0 < G::x + 12.0f, openRight = e1 > G::x + G::w - 12.0f;
    std::vector<float> at ((size_t) w), across ((size_t) w), down ((size_t) h), y ((size_t) w), shown ((size_t) w);
    for (int x = 0; x < w; ++x)
    {
        const float ax = ((float) (area.getX() + x) + 0.5f - phase.x) / unit;
        float m = clamp01 ((float) (x + 1) - box.getX()) * clamp01 (box.getRight() - (float) x);
        if (! openLeft && ax < a0) m *= clamp01 ((ax - e0) / juce::jmax (1.0f, a0 - e0));
        if (! openRight && ax > a1) m *= clamp01 ((e1 - ax) / juce::jmax (1.0f, e1 - a1));
        at[(size_t) x] = ax;
        across[(size_t) x] = m;
    }
    const float floorEnd = onScreen ({ 0.0f, G::floor + 4.0f }, scale).y - (float) area.getY();
    for (int row = 0; row < h; ++row) down[(size_t) row] = clamp01 ((floorEnd - (float) row - 0.5f) / (50.0f * unit)) * clamp01 ((float) (row + 1) - box.getY());
    // a curve of the band, per column
    auto lay = [&] (float share, float shift)
    {
        for (int x = 0; x < w; ++x) y[(size_t) x] = onScreen ({ 0.0f, height (share * sampleAt (b.still, at[(size_t) x] - shift)) }, scale).y - (float) area.getY();
    };

    const auto red = style::red(), grey = style::rest (red);
    juce::Image under (juce::Image::ARGB, w, h, false), tinted;
    if (! sel) tinted = juce::Image (juce::Image::ARGB, w, h, true);
    {
        juce::Image::BitmapData pixels (under, juce::Image::BitmapData::readWrite);
        std::optional<juce::Image::BitmapData> tintPixels;
        if (! sel) tintPixels.emplace (tinted, juce::Image::BitmapData::readWrite);
        lay (1.0f, 0.0f);
        for (int x = 0; x < w; ++x) shown[(size_t) x] = across[(size_t) x] * clamp01 ((at[(size_t) x] - e0) * unit + 0.5f) * clamp01 ((e1 - at[(size_t) x]) * unit + 0.5f);
        raster::fillColumns (pixels, y, onScreen ({ 0.0f, y0 }, scale).y - (float) area.getY(), red, sel ? 0.13f : 0.035f, shown, down);

        // the woven lines
        const float octave = (G::axisRight - G::axisLeft) * std::log (2.0f) / std::log (G::highHz / G::lowHz);
        for (int k = 1; k <= N; ++k)
        {
            const float v = (float) k / (float) N, alpha = k == N ? (sel ? 0.0f : 0.5f) : (sel ? 0.34f : 0.16f) * (0.4f + 0.6f * v);
            if (alpha <= 0.0f) continue;
            // a cut: the same slope, its corner moved (an analog cut's curve only depends on f / corner)
            const float shift = cut ? (p.shape == Shape::lowCut ? -1.0f : 1.0f) * (1.0f - v) * 1.6f * octave : 0.0f, share = cut ? 1.0f : v;
            const auto [first, last, points] = reachOf ([&] (size_t m) { return cut ? sampleAt (b.still, xs[m] - shift) : b.still[m] * v; });
            if (points <= 2) continue;
            lay (share, shift);
            for (int x = 0; x < w; ++x) shown[(size_t) x] = at[(size_t) x] >= xs[first] && at[(size_t) x] <= xs[last] ? across[(size_t) x] : 0.0f;
            raster::strokeColumns (pixels, y, unit, sel ? red : grey, alpha, shown, down);
            if (tintPixels) raster::strokeColumns (*tintPixels, y, unit, red, alpha, shown, down);
        }
        if (! dashed.isEmpty())
        {
            const auto t = toLocal.scaled (scale).translated (phase.x - (float) area.getX(), phase.y - (float) area.getY());
            const auto part = dashed.getBounds().transformedBy (t).getSmallestIntegerContainer().getIntersection ({ w, h });
            if (! part.isEmpty())
            {
                juce::Image dashes (juce::Image::ARGB, part.getWidth(), part.getHeight(), true);
                {
                    juce::Graphics g (dashes);
                    g.setColour (style::hot (red, 0.2f).withAlpha (0.55f));
                    g.fillPath (dashed, t.translated (-part.getPosition().toFloat()));
                }
                eqart::layOver (pixels, juce::Image::BitmapData (dashes, juce::Image::BitmapData::readOnly), part.getPosition(), across, down);
            }
        }
        for (auto* d : { &pixels, tintPixels ? &*tintPixels : nullptr })
            if (d != nullptr) eqart::cutCorners (*d, box, 18.5f * unit);
    }
    const auto place = (area.toFloat() - phase) / scale;
    b.under.set (std::move (under), place, scale);
    if (! sel) b.tint.set (std::move (tinted), place, scale);
}

//==============================================================================
void EqView::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (const auto now = raster::pixelPhase (*this, scale); std::abs (scale - backScale) > 0.001f || now != phase || ! juce::exactlyEqual (range, backRange) || ! back.image.isValid())
    {
        phase = now;
        curveDirty = true;
        renderBack (scale);
        for (auto& b : bands) b.drawn = false;
    }
    const float life = 0.45f + 0.55f * eqOn.current;
    back.draw (g, 1.0f);
    for (auto& e : edges) e.clean.draw (g, 1.0f, e.red, 0.55f * clamp01 (level));

    paintAnalyser (g);

    // the bands: the chosen one last
    auto paintBand = [&] (int i)
    {
        auto& b = bands[(size_t) i];
        if (! b.params.used && b.presence.current <= 0.0f) return;
        if (! b.drawn || ! (b.drawnParams == b.params) || b.drawnSelected != (i == selected) || ! juce::exactlyEqual (b.drawnRange, range) || std::abs (b.drawnScale - scale) > 0.001f)
            drawBand (i, scale);
        const float a = b.presence.current * life;
        if (a <= 0.003f) return;
        b.under.draw (g, a, b.tint, 0.55f * clamp01 (level) * a);
    };
    for (int i = 0; i < limits::numBands; ++i) if (i != selected) paintBand (i);
    if (selected >= 0) paintBand (selected);

    paintCurve (g, scale);
    paintHandles (g);
    paintIcons (g);
    if (sketching) paintSketch (g);
    paintReadout (g);
    paintHint (g);
}

/** The output as lines under its edge: grey, with a copy in red that follows the level; fading at both ends. Written pixel by
    pixel, and only where this paint reaches: everything in it is a function of x, eight strokes and a fill of paths across
    the display cost several times as much. */
void EqView::paintAnalyser (juce::Graphics& g)
{
    if (analyserMode == 0 || analyserTop.size() < 2) return;
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float lv = clamp01 (level), life = 0.55f + 0.45f * eqOn.current;
    const auto red = style::red(), grey = style::rest (red);
    float highest = 0.0f;
    for (auto& p : analyserTop) highest = juce::jmax (highest, p.y);
    for (auto& p : analyserPre) highest = juce::jmax (highest, p.y);

    // the device pixels this paint reaches of it, on the window's grid
    const auto area = juce::Rectangle<float>::leftTopRightBottom (analyserTop.front().x, G::floor - highest - 6.0f, analyserTop.back().x, G::floor + 3.0f).transformedBy (toLocal)
                          .getIntersection (g.getClipBounds().toFloat());
    if (area.isEmpty()) return;
    const auto device = (area * scale + phase).getSmallestIntegerContainer().expanded (2, 0);
    const int w = device.getWidth(), h = device.getHeight();
    if (analyserImage.getWidth() != w || h > analyserImage.getHeight() || h + 64 < analyserImage.getHeight())
        analyserImage = juce::Image (juce::Image::ARGB, w, (h + 31) / 32 * 32, false);
    const float unit = u * scale;                                                 // pixels to a unit of the pictures
    const float originX = ((float) device.getX() - phase.x) / unit;               // the pictures' x of its left edge
    const float floorY = (G::floor * u - (float) top) * scale + phase.y - (float) device.getY();

    // for each column how high the line stands, and how far it has faded in from the end of the display
    auto sample = [&] (const std::vector<juce::Point<float>>& line, std::vector<float>& out)
    {
        out.resize ((size_t) w);
        const float first = line.front().x, step = line[1].x - first, last = (float) line.size() - 1.001f;
        for (int x = 0; x < w; ++x)
        {
            const float at = juce::jlimit (0.0f, last, (originX + ((float) x + 0.5f) / unit - first) / step);
            const size_t k = (size_t) at;
            out[(size_t) x] = line[k].y + (line[k + 1].y - line[k].y) * (at - (float) k);
        }
    };
    sample (analyserTop, analyserHeights);
    analyserAcross.resize ((size_t) w);
    analyserY.resize ((size_t) w);
    analyserDown.assign ((size_t) analyserImage.getHeight(), 1.0f);
    for (int x = 0; x < w; ++x)
    {
        const float ax = originX + ((float) x + 0.5f) / unit, inside = juce::jmin (ax - G::x, G::x + G::w - ax);
        analyserAcross[(size_t) x] = ax < analyserTop.front().x || ax > analyserTop.back().x ? 0.0f : clamp01 (inside / (0.05f * G::w));
    }
    {
        juce::Image::BitmapData pixels (analyserImage, juce::Image::BitmapData::readWrite);
        // a faint fill under the top line, fading to the floor
        for (int x = 0; x < w; ++x) analyserY[(size_t) x] = analyserAcross[(size_t) x] > 0.0f ? floorY - analyserHeights[(size_t) x] * unit : 1.0e6f;
        const float span = juce::jmax (1.0f, highest * unit);
        for (int y = 0; y < pixels.height; ++y)
        {
            const float yy = (float) y + 0.5f, alpha = yy < floorY ? 0.09f * life * clamp01 ((floorY - yy) / span) : 0.0f;
            const auto ink = grey.withAlpha (alpha).getPixelARGB().getInARGBMaskOrder();
            auto* row = reinterpret_cast<juce::uint32*> (pixels.getLinePointer (y));
            const float* edge = analyserY.data();
            for (int x = 0; x < w; ++x) row[x] = edge[x] <= yy ? ink : 0u;
        }
        // the lines: each a little lower and smaller than the one above it; the top one with its glow in red
        static constexpr float alphas[] = { 0.62f, 0.3f, 0.22f, 0.16f, 0.12f, 0.09f, 0.06f, 0.04f };
        auto lay = [&] (int k)
        {
            for (int x = 0; x < w; ++x)
                analyserY[(size_t) x] = juce::jmin (floorY, floorY + (7.0f * (float) k - analyserHeights[(size_t) x] * (1.0f - 0.07f * (float) k)) * unit);
        };
        lay (0);
        raster::strokeColumns (pixels, analyserY, 5.0f * unit, red, 0.1f * lv * life, analyserAcross, analyserDown);
        for (int k = 7; k >= 0; --k)                                               // grey, and the same in red at 0.55 x level
        {
            lay (k);
            const float a = alphas[k] * life;
            const auto ink = layered (grey, a, red, a * 0.55f * lv);
            raster::strokeColumns (pixels, analyserY, scale, ink.withAlpha (1.0f), ink.getFloatAlpha(), analyserAcross, analyserDown);
        }
        // what goes in, faintly and dashed
        if (analyserPre.size() > 1)
        {
            sample (analyserPre, analyserHeights);
            lay (0);
            float along = 0.0f;                                                       // the way along it, in units
            for (int x = 0; x < w; ++x)
            {
                if (x > 0) along += std::hypot (1.0f, analyserY[(size_t) x] - analyserY[(size_t) x - 1]) / unit;
                if (std::fmod (along, 6.0f) > 2.0f) analyserAcross[(size_t) x] = 0.0f;
            }
            raster::strokeColumns (pixels, analyserY, unit, grey, 0.28f * life, analyserAcross, analyserDown);
        }
    }
    const juce::Graphics::ScopedSaveState s (g);
    g.addTransform (juce::AffineTransform::translation ((float) device.getX() - phase.x, (float) device.getY() - phase.y).scaled (1.0f / scale));
    g.setOpacity (1.0f);
    g.drawImageAt (analyserImage, 0, 0);
}

void EqView::paintCurve (juce::Graphics& g, float scale)
{
    if (curveDirty || std::abs (curveTiles.scale - scale) > 0.001f) renderCurve (scale);
    curveTiles.draw (g, 0.45f + 0.55f * eqOn.current);
}

void EqView::paintHandles (juce::Graphics& g)
{
    const juce::Graphics::ScopedSaveState s (g);
    g.addTransform (toLocal);
    const auto red = style::red(), face = style::hardwareFace();
    const float life = 0.45f + 0.55f * eqOn.current;
    auto draw = [&] (int i)
    {
        const auto& p = bands[(size_t) i].params;
        const auto at = handleArt (i);
        const bool chosen = i == selected, hot = i == hover || i == dragged;
        const float alpha = life * (p.on ? 1.0f : 0.5f);
        auto circle = [at] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (at); };
        if (chosen)
        {
            juce::ColourGradient glow (red.withAlpha (0.35f * alpha), at.x, at.y, red.withAlpha (0.0f), at.x + 22.0f, at.y, true);
            glow.addColour (0.45, red.withAlpha (0.2f * alpha));
            g.setGradientFill (glow);
            g.fillEllipse (circle (22.0f));
            g.setColour (face);
            g.fillEllipse (circle (7.5f));
            g.setColour (style::hot (red, hot ? 0.5f : 0.35f).withAlpha (alpha));
            g.drawEllipse (circle (7.5f), 2.0f);
            g.setColour (style::hot (red, 0.45f).withAlpha (p.on ? alpha : 0.0f));
            g.fillEllipse (circle (3.0f));
        }
        else
        {
            if (hot)
            {
                g.setColour (red.withAlpha (0.16f * alpha));
                g.fillEllipse (circle (12.0f));
            }
            g.setColour (face);
            g.fillEllipse (circle (5.6f));
            g.setColour (style::lines().interpolatedWith (red, 0.45f).brighter (hot ? 0.35f : 0.0f).withAlpha (alpha));
            g.drawEllipse (circle (5.6f), 1.5f);
        }
        if (p.place != Placement::stereo)
        {
            static const char* letters[] = { "", "L", "R", "M", "S" };
            g.setColour (style::textDim().withAlpha (alpha));
            art::drawText (g, letters[(int) p.place], at.x, at.y - (chosen ? 14.0f : 11.0f), art::font (10.0f, st::fonts::Weight::bold), juce::Justification::horizontallyCentred);
        }
    };
    for (int i = 0; i < limits::numBands; ++i) if (bands[(size_t) i].params.used && i != selected) draw (i);
    if (selected >= 0 && bands[(size_t) selected].params.used) draw (selected);

    // the small arrow at the end of the chosen band's dynamic range
    const auto m = rangeMarker();
    const float a = smoothstep (areaIn.current) * life;
    if (m.x > 0.0f && a > 0.01f)
    {
        const auto at = m.transformedBy (toArt);
        const float down = bands[(size_t) selected].params.dynRange < 0.0f ? 1.0f : -1.0f;
        juce::Path chevron;
        chevron.startNewSubPath (at.x - 4.0f, at.y + 2.0f * down);
        chevron.lineTo (at.x, at.y + 6.0f * down);
        chevron.lineTo (at.x + 4.0f, at.y + 2.0f * down);
        g.setColour (style::hot (red, hoverRange || drag == Drag::range ? 0.6f : 0.25f).withAlpha (a));
        g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void EqView::paintIcons (juce::Graphics& g)
{
    const juce::Graphics::ScopedSaveState s (g);
    g.addTransform (toLocal);
    const auto dim = style::textDim(), lit = style::hot (style::red(), 0.25f);
    auto ink = [&] (bool on, bool over, bool off) { return (on ? lit : off ? style::textFaint().withAlpha (0.55f) : dim).brighter (over ? 0.3f : 0.0f); };
    eqart::drawIcon (g, eqart::Icon::pen, { G::x + 28.0f, G::y + G::h - 84.0f }, 18.0f, ink (sketching, spot == Spot::pen, false), 1.5f * 0.9f);
    eqart::drawIcon (g, eqart::Icon::bars, { G::x + 28.0f, G::y + G::h - 52.0f }, 18.0f, ink (false, spot == Spot::analyser, analyserMode == 0), 1.5f * 0.9f);
    if (spot == Spot::rangeBox)
    {
        g.setColour (style::white().withAlpha (0.05f));
        g.fillRoundedRectangle (juce::Rectangle<float> (G::x + G::w - 96.0f, G::y + 16.0f, 72.0f, 30.0f).reduced (2.0f), 8.0f);
    }
}

void EqView::paintSketch (juce::Graphics& g)
{
    const juce::Graphics::ScopedSaveState s (g);
    g.addTransform (toLocal);
    const auto ink = style::hot (style::red(), 0.4f);
    if (sketchPoints.size() > 1)
    {
        g.setColour (ink.withAlpha (0.9f));
        g.strokePath (eqart::polyline (sketchPoints), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (style::textDim());
    art::drawText (g, sketchPoints.empty() ? "EQ Sketch: draw the curve you want (Esc cancels)" : "Release to make the bands",
                   G::x + G::w * 0.5f, G::y + 40.0f, art::font (13.0f), juce::Justification::horizontallyCentred);
}

void EqView::paintReadout (juce::Graphics& g)
{
    const int i = dragged >= 0 && drag != Drag::none ? dragged : wheelBand >= 0 ? wheelBand : hover;
    if (i < 0 || entry != nullptr || ! bands[(size_t) i].params.used) return;
    const auto p = proc.readBand (i);
    juce::StringArray parts { st::params::formatHz (p.freq) };
    if (drag == Drag::range) parts = { "Range " + withMinus (st::params::formatDb (p.dynRange)) };
    else
    {
        if (st::dsp::eq::hasGain (p.shape)) parts.add (withMinus (st::params::formatDb (p.gain)));
        else if (eqbands::isCut (p.shape)) parts.add (slopeNames[juce::jlimit (0, slopeNames.size() - 1, p.slope)]);
        parts.add ("Q " + juce::String (p.q, 2));
    }
    const auto font = st::fonts::semibold (11.2f);
    constexpr float gap = 9.0f;
    float w = 18.0f + gap * (float) (parts.size() - 1);
    for (auto& s : parts) w += st::fonts::stringWidth (font, s);
    const auto at = drag == Drag::range ? rangeMarker() : handle (i);
    const float y = at.y > displayArea().getY() + 40.0f ? at.y - 26.0f : at.y + 26.0f;
    auto box = juce::Rectangle<float> (w, 20.0f).withCentre ({ at.x, y });
    box.setX (juce::jlimit (displayArea().getX() + 6.0f, displayArea().getRight() - 6.0f - w, box.getX()));
    g.setColour (style::hardwareBox().withAlpha (0.94f));
    g.fillRoundedRectangle (box, 10.0f);
    g.setColour (style::lines().withAlpha (0.22f));
    g.drawRoundedRectangle (box.reduced (0.35f), 9.65f, 0.7f);
    g.setFont (font);
    float x = box.getX() + 9.0f;
    for (int k = 0; k < parts.size(); ++k)
    {
        const float wide = st::fonts::stringWidth (font, parts[k]);
        g.setColour (k == 0 ? style::text() : style::textDim());
        g.drawText (parts[k], juce::Rectangle<float> (x, box.getY(), wide + 2.0f, box.getHeight()), juce::Justification::centredLeft, false);
        x += wide + gap;
    }
}

void EqView::paintHint (juce::Graphics& g)
{
    const float alpha = smoothstep (hintIn.current);
    if (alpha < 0.01f) return;
    const auto font = st::fonts::semibold (11.2f);
    const float w = st::fonts::stringWidth (font, hintText) + 24.0f;
    auto box = juce::Rectangle<float> (w, 22.0f).withCentre ({ hintAt.x, hintAt.y > displayArea().getY() + 40.0f ? hintAt.y - 22.0f : hintAt.y + 22.0f });
    box.setX (juce::jlimit (6.0f, (float) getWidth() - 6.0f - w, box.getX()));
    g.setColour (style::hardwareBox().withAlpha (0.94f * alpha));
    g.fillRoundedRectangle (box, 11.0f);
    g.setColour (style::lines().withAlpha (0.22f * alpha));
    g.drawRoundedRectangle (box.reduced (0.35f), 10.65f, 0.7f);
    g.setFont (font);
    g.setColour (style::textDim().withMultipliedAlpha (alpha));
    g.drawText (hintText, box, juce::Justification::centred, false);
}

//==============================================================================
juce::String EqView::getTooltip()
{
    if (drag != Drag::none || hover >= 0 || entry != nullptr) return {};
    switch (spot)
    {
        case Spot::rangeBox: return "Display range: how many dB the scale shows. Click to choose";
        case Spot::pen:      return "EQ Sketch: draw the curve you want, bands are made to match";
        case Spot::analyser: return "Analyser: click turns it on or off; right-click chooses what it shows";
        case Spot::none: break;
    }
    if (hoverRange) return juce::String ("Dynamic range: how far the band moves with the level. Drag it up or down, double-click types it, ") + st::platform::kCmdKey + "-click clears it";
    return {};
}

EqView::Spot EqView::spotAt (juce::Point<float> p) const
{
    if (rangeBoxArea().contains (p)) return Spot::rangeBox;
    if (penArea().contains (p)) return Spot::pen;
    if (analyserArea().contains (p)) return Spot::analyser;
    return Spot::none;
}

void EqView::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    const auto s = spotAt (e.position);
    const int h = s != Spot::none || sketching ? -1 : wheel.isResting (e) ? hover : bandAt (e.position);
    const bool r = h < 0 && s == Spot::none && (wheel.isResting (e) ? hoverRange : onRangeMarker (e.position));
    if (h == hover && r == hoverRange && s == spot) return;
    hover = h;
    hoverRange = r;
    spot = s;
    setMouseCursor (s != Spot::none || h >= 0 ? juce::MouseCursor::PointingHandCursor : r ? juce::MouseCursor::UpDownResizeCursor
                    : sketching ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void EqView::mouseExit (const juce::MouseEvent& e)
{
    if (e.eventComponent != this || drag != Drag::none || (hover < 0 && ! hoverRange && spot == Spot::none)) return;
    hover = -1;
    hoverRange = false;
    spot = Spot::none;
    repaint();
}

void EqView::hold (int band, std::initializer_list<const char*> suffixes)
{
    letGo();
    int i = 0;
    for (auto* s : suffixes) { held[i] = &proc.param (ids::band (band, s)); held[i++]->beginChangeGesture(); }
    dragged = band;
}

void EqView::letGo()
{
    bool any = false;
    for (auto& h : held) if (h != nullptr) { h->endChangeGesture(); h = nullptr; any = true; }
    dragged = -1;
    if (any) proc.apvts.copyState();                     // the step is complete
}

void EqView::setHeld (int band, const char* suffix, float plain)
{
    auto& p = proc.param (ids::band (band, suffix));
    const float v = juce::jlimit (0.0f, 1.0f, p.convertTo0to1 (p.getNormalisableRange().getRange().clipValue (plain)));
    if (! juce::approximatelyEqual (v, p.getValue())) p.setValueNotifyingHost (v);
}

void EqView::beginBandDrag (int band, juce::Point<float> at, bool newStep)
{
    if (newStep) { const EqStep undoStep (proc, "Move band " + juce::String (band + 1)); }
    start = proc.readBand (band);
    const bool gains = st::dsp::eq::hasGain (start.shape);
    hold (band, { "freq", gains ? "gain" : "q" });
    drag = Drag::band;
    pressed = lastDrag = at;
    movedX = movedY = movedDb = 0.0f;
    axisFree = true;
    axisX = axisY = true;
}

void EqView::dragBand (const juce::MouseEvent& e)
{
    const float fine = e.mods.isShiftDown() ? st::feel::fine : 1.0f;
    const auto d = e.position - lastDrag;
    lastDrag = e.position;
    movedX += d.x * fine;
    movedY += d.y * fine;
    movedDb += (dbForY (e.position.y) - dbForY (e.position.y - d.y)) * fine;
    if (e.mods.isAltDown())
    {
        // Alt: along one axis only, the one you started on
        if (axisFree && e.position.getDistanceFrom (pressed) > 4.0f)
        {
            axisX = std::abs (e.position.x - pressed.x) >= std::abs (e.position.y - pressed.y);
            axisY = ! axisX;
            axisFree = false;
        }
    }
    else axisFree = axisX = axisY = true;

    const int band = dragged;
    const float x = axisX ? movedX : 0.0f, db = axisY ? movedDb : 0.0f;
    setHeld (band, "freq", hzForX (xForHz (start.freq) + x));
    if (st::dsp::eq::hasGain (start.shape)) setHeld (band, "gain", start.gain + db * (start.shape == Shape::tiltShelf ? 2.0f : 1.0f));
    else if (! eqbands::isCut (start.shape)) setHeld (band, "q", start.q * std::exp2 (axisY ? -movedY / st::feel::pixelsPerOctave : 0.0f));
    else if (slopeToOrder (start.slope) >= 2) setHeld (band, "q", eqbands::qForCutDb (eqbands::cutDb (start.q, start.slope) + db));
}

/** Brings the curves up to date between two frames; the next frame still draws them. */
void EqView::catchUp()
{
    updateCurves (0.001);
    curvesChanged = true;
}

void EqView::showRangeMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Display Range");
    for (float r : { 3.0f, 6.0f, 12.0f, 24.0f })
        m.addItem (juce::PopupMenu::Item (juce::String ((int) r) + " dB").setTicked (juce::exactlyEqual (r, range))
                       .setAction ([safe = juce::Component::SafePointer<EqView> (this), r] { if (safe != nullptr) safe->setRange (r); }));
    st::showMenu (m, nullptr, {}, true);
}

void EqView::showAnalyserMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Analyser");
    const std::pair<Analyser, const char*> items[] = { { Analyser::post, "What Comes Out" }, { Analyser::pre, "What Goes In" },
                                                       { Analyser::both, "Both" }, { Analyser::off, "Off" } };
    for (const auto& item : items)
        m.addItem (juce::PopupMenu::Item (item.second).setTicked (getAnalyser() == item.first)
                       .setAction ([safe = juce::Component::SafePointer<EqView> (this), a = item.first] { if (safe != nullptr) safe->setAnalyser (a); }));
    st::showMenu (m, nullptr, {}, true);
}

juce::PopupMenu EqView::displayMenu (juce::Point<float> at)
{
    juce::PopupMenu m;
    const bool room = eqbands::nextFree (proc) >= 0;
    const float f = hzForX (at.x), db = dbForY (at.y) - curveDb (f);
    m.addItem (juce::PopupMenu::Item (room ? "Add Band Here" : "All eight bands are in use").setEnabled (room)
                   .setAction ([safe = juce::Component::SafePointer<EqView> (this), f, db] { if (safe != nullptr) eqbands::add (safe->proc, safe->view, eqbands::forPlace (f, db)); }));
    m.addItem (juce::PopupMenu::Item ("EQ Sketch").setTicked (sketching)
                   .setAction ([safe = juce::Component::SafePointer<EqView> (this)] { if (safe != nullptr) safe->setSketching (! safe->sketching); }));
    m.addSeparator();
    m.addItem (juce::PopupMenu::Item ("EQ On").setTicked (isOnParam (proc, ids::eqOn)).setAction ([safe = juce::Component::SafePointer<EqView> (this)]
    {
        if (safe == nullptr) return;
        auto& p = safe->proc;
        const EqStep undoStep (p, "EQ on or off");
        auto& prm = p.param (ids::eqOn);
        prm.beginChangeGesture();
        prm.setValueNotifyingHost (prm.getValue() >= 0.5f ? 0.0f : 1.0f);
        prm.endChangeGesture();
    }));
    m.addItem (juce::PopupMenu::Item ("Delete All Bands").setEnabled (eqbands::count (proc) > 0).setAction ([safe = juce::Component::SafePointer<EqView> (this)]
    {
        if (safe == nullptr) return;
        auto& p = safe->proc;
        const EqStep undoStep (p, "Delete all bands");
        for (int index : eqbands::inOrder (p))
        {
            for (auto& s : ids::bandSuffixes) eqbands::set (p, index, s, p.param (ids::band (index, s)).convertFrom0to1 (p.param (ids::band (index, s)).getDefaultValue()));
            eqbands::set (p, index, "used", 0.0f);
        }
        safe->view.setEqBand (-1);
    }));
    m.addSeparator();
    juce::PopupMenu ranges;
    for (float r : { 3.0f, 6.0f, 12.0f, 24.0f })
        ranges.addItem (juce::PopupMenu::Item (juce::String ((int) r) + " dB").setTicked (juce::exactlyEqual (r, range))
                            .setAction ([safe = juce::Component::SafePointer<EqView> (this), r] { if (safe != nullptr) safe->setRange (r); }));
    m.addSubMenu ("Display Range", ranges);
    return m;
}

void EqView::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (isShowing()) grabKeyboardFocus();
    if (entry != nullptr) commitEntry (true, false);
    endWheel();
    catchUp();
    pressed = lastDrag = e.position;

    switch (spotAt (e.position))
    {
        case Spot::rangeBox:
            if (! e.mods.isPopupMenu() && (e.mods.isCommandDown() || e.mods.isAltDown())) setRange (12.0f);
            else showRangeMenu();
            return;
        case Spot::pen:
            if (! e.mods.isPopupMenu()) setSketching (! sketching);
            return;
        case Spot::analyser:
            if (e.mods.isPopupMenu()) showAnalyserMenu();
            else setAnalyser (analyserMode != 0 ? Analyser::off : (Analyser) juce::jlimit (1, 3, (int) proc.uiState.getProperty ("eqAnalyserOn", 1)));
            return;
        case Spot::none: break;
    }
    const float floorY = G::floor * u - (float) top;
    const bool inside = displayArea().reduced (4.0f).contains (e.position) && e.position.y < floorY;
    if (sketching && ! e.mods.isPopupMenu())
    {
        if (! inside) return;
        drag = Drag::sketch;
        sketchPoints = { e.position.transformedBy (toArt) };
        sketchBase = main;
        sketchBands.clear();
        proc.beginUndoStep ("EQ Sketch");
        repaint();
        return;
    }

    const int h = bandAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            view.setEqBand (h);
            st::showMenu (eqbands::bandMenu (proc, h, [safe = juce::Component::SafePointer<EqView> (this), h] { if (safe != nullptr) safe->typeValue (h); }), nullptr, {}, true);
            return;
        }
        if (onRangeMarker (e.position))
        {
            st::showParameterMenu (*this, proc.param (ids::band (selected, "dyn_range")), [this, band = selected] { clearRange (band); });
            return;
        }
        if (inside) st::showMenu (displayMenu (e.position), nullptr, {}, true);
        return;
    }

    if (h >= 0)
    {
        if (e.mods.isCommandDown() && e.mods.isShiftDown())
        {
            view.setEqBand (h);
            eqbands::invertGain (proc, h);
            return;
        }
        if (e.mods.isCommandDown())
        {
            // back to nothing: no gain, or the flat corner of a cut
            const auto p = proc.readBand (h);
            view.setEqBand (h);
            const EqStep undoStep (proc, st::dsp::eq::hasGain (p.shape) ? "Reset gain" : "Reset Q");
            if (st::dsp::eq::hasGain (p.shape)) eqbands::set (proc, h, "gain", 0.0f);
            else eqbands::set (proc, h, "q", p.shape == Shape::bell ? 1.0f : 0.7071f);
            return;
        }
        view.setEqBand (h);
        catchUp();
        pendingToggle = e.mods.isAltDown() ? h : -1;
        beginBandDrag (h, e.position, true);
        repaint();
        return;
    }
    if (onRangeMarker (e.position))
    {
        const int band = selected;
        if (e.mods.isCommandDown() || e.mods.isAltDown()) { clearRange (band); return; }
        { const EqStep undoStep (proc, "Dynamic range"); }
        start = proc.readBand (band);
        hold (band, { "dyn_range" });
        drag = Drag::range;
        movedDb = 0.0f;
        return;
    }
    if (inside) drag = Drag::fresh;
}

void EqView::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (drag == Drag::sketch)
    {
        // a drawn line: going back over it takes back what was drawn there
        const auto pt = e.position.transformedBy (toArt);
        const juce::Point<float> at (juce::jlimit (G::x + 6.0f, G::x + G::w - 6.0f, pt.x), juce::jlimit (G::y + 10.0f, G::floor, pt.y));
        while (sketchPoints.size() > 1 && (at.x - sketchPoints.front().x) * (sketchPoints.back().x - sketchPoints.front().x) >= 0.0f
               && std::abs (at.x - sketchPoints.front().x) < std::abs (sketchPoints.back().x - sketchPoints.front().x))
            sketchPoints.pop_back();
        if (sketchPoints.empty() || std::abs (at.x - sketchPoints.back().x) >= 1.0f) sketchPoints.push_back (at);
        repaint();
        return;
    }
    if (drag == Drag::fresh && e.position.getDistanceFrom (pressed) > 3.0f)
    {
        // pulled out of the line or the empty space: a new band, in one step with this drag
        drag = Drag::none;
        const float f = hzForX (pressed.x), line = curveDb (f), off = dbForY (pressed.y) - line;
        const bool onLine = std::abs (pressed.y - yForDb (line)) < 8.0f;
        const int band = eqbands::add (proc, view, eqbands::forPlace (f, onLine ? 0.0f : off));
        if (band < 0) { say ("All eight bands are in use", pressed); return; }
        catchUp();
        beginBandDrag (band, pressed, false);
    }
    if (drag == Drag::band)
    {
        if (pendingToggle >= 0 && e.position.getDistanceFrom (pressed) > 3.0f) pendingToggle = -1;
        if (pendingToggle < 0) dragBand (e);
    }
    else if (drag == Drag::range)
    {
        const float dy = e.position.y - lastDrag.y;
        lastDrag = e.position;
        movedDb += (dbForY (e.position.y) - dbForY (e.position.y - dy)) * (e.mods.isShiftDown() ? st::feel::fine : 1.0f);
        setHeld (dragged, "dyn_range", start.dynRange + movedDb * (start.shape == Shape::tiltShelf ? 2.0f : 1.0f));
    }
}

void EqView::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    const auto was = std::exchange (drag, Drag::none);
    if (was == Drag::sketch) { finishSketch(); return; }
    const int band = dragged;
    letGo();
    if (pendingToggle >= 0)
    {
        eqbands::toggle (proc, pendingToggle);
        pendingToggle = -1;
    }
    else if (was == Drag::fresh && e.getNumberOfClicks() < 2) view.setEqBand (-1);      // a click beside everything lets go of the band
    if (was != Drag::none && band >= 0) hover = bandAt (e.position);
    if (was != Drag::none) repaint();
}

void EqView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent != this || e.mods.isAnyModifierKeyDown() || e.mods.isPopupMenu() || sketching || spotAt (e.position) != Spot::none) return;
    drag = Drag::none;
    letGo();
    if (const int h = bandAt (e.position); h >= 0) { view.setEqBand (h); typeValue (h); return; }
    if (onRangeMarker (e.position)) { typeValue (selected, 3); return; }
    if (! displayArea().reduced (4.0f).contains (e.position) || e.position.y >= G::floor * u - (float) top) return;
    const float f = hzForX (e.position.x), line = curveDb (f);
    const bool onLine = std::abs (e.position.y - yForDb (line)) < 8.0f;
    if (eqbands::add (proc, view, eqbands::forPlace (f, onLine ? 0.0f : dbForY (e.position.y) - line)) < 0)
        say ("All eight bands are in use", e.position);
}

void EqView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (entry != nullptr) return;                    // what is being typed counts
    const bool same = goesOn (e);
    const int over = same ? wheelBand : bandAt (e.position), band = over >= 0 ? over : selected;
    if (band < 0 || drag != Drag::none || ! displayArea().contains (e.position)) { juce::Component::mouseWheelMove (e, w); return; }
    const float steps = st::feel::wheelSteps (e, w);
    if (juce::exactlyEqual (steps, 0.0f)) return;
    if (! same) wheelOnRange = over < 0 && onRangeMarker (e.position);
    const auto shape = proc.readBand (band).shape;
    const bool gains = st::dsp::eq::hasGain (shape);
    const char* suffix = gains && (wheelOnRange || e.mods.isAltDown()) ? "dyn_range" : gains && e.mods.isCommandDown() ? "gain"
                         : eqbands::isCut (shape) && ! e.mods.isShiftDown() ? "slope" : "q";
    if (wheelBand != band || wheelSuffix != suffix)
    {
        // one scroll is one step, closed shortly after its last movement
        endWheel();
        const EqStep undoStep (proc, "Band " + juce::String (band + 1) + " wheel");
        hold (band, { suffix });
        wheelBand = band;
        wheelSuffix = suffix;
        wheelAt = proc.param (ids::band (band, suffix)).getValue();
    }
    wheelLeft = 0.001 * st::WheelTurn::pauseMs;
    wheelStays = true;

    const auto& p = proc.param (ids::band (band, suffix));
    if (wheelSuffix != "slope") wheel.begins (&p);
    else { setHeld (band, suffix, std::round (p.convertFrom0to1 (p.getValue())) + (float) wheel.entries (&p, steps)); return; }
    if (std::abs (p.convertTo0to1 (p.convertFrom0to1 (wheelAt)) - p.getValue()) > 1.0e-5f) wheelAt = p.getValue();      // something else moved it meanwhile
    const float was = p.getValue();
    wheelAt = st::feel::wheelTarget (p, wheelAt, steps);
    setHeld (band, suffix, p.convertFrom0to1 (wheelAt));
    if (wheelSuffix == "dyn_range" && ! juce::exactlyEqual (p.getValue(), was)) eqbands::rangeMoved (proc, band);
}

/** Whether the wheel goes on turning the band it began on: a handle it moves leaves the pointer behind. Until the pointer moves. */
bool EqView::goesOn (const juce::MouseEvent& e) { return wheelStays = wheel.goesOn (e) && wheelStays && proc.readBand (wheelBand).used; }

void EqView::endWheel()
{
    wheelStays = false;
    if (wheelBand < 0) return;
    wheelBand = -1;
    letGo();
}

bool EqView::keyPressed (const juce::KeyPress& key)
{
    const int band = selected;
    if (band < 0 || (key != juce::KeyPress::deleteKey && key != juce::KeyPress::backspaceKey)) return false;
    if (drag != Drag::none || isMouseButtonDown (true)) return true;        // not a band that is in the hand, here or on the panel
    eqbands::remove (proc, band);
    view.setEqBand (-1);
    return true;
}

/** Only a click here gives it the keys: Tab would have Delete take a band nobody pointed at. */
void EqView::focusGained (FocusChangeType cause)
{
    if (cause == focusChangedByTabKey) if (auto* parent = getParentComponent()) parent->grabKeyboardFocus();
}

bool EqView::closeTopmost()
{
    if (sketching) { setSketching (false); return true; }
    if (selected < 0) return false;
    view.setEqBand (-1);
    return true;
}

//==============================================================================
void EqView::typeValue (int band, int field)
{
    if (! eqbands::isUsed (proc, band)) return;
    catchUp();
    const auto p = proc.readBand (band);
    if (field == 1 && ! st::dsp::eq::hasGain (p.shape)) field = 2;
    if (field == 3 && ! p.isDynamic()) field = 0;
    auto made = std::make_unique<EntryField>();
    made->onTab = [this] { commitEntry (true, true); };
    entry = std::move (made);
    entryBand = band;
    entryField = field;
    entry->setFont (st::fonts::semibold (12.0f));
    entry->setJustification (juce::Justification::centred);
    entry->setColour (juce::TextEditor::backgroundColourId, style::hardwareBox());
    entry->setColour (juce::TextEditor::textColourId, style::text());
    entry->setColour (juce::TextEditor::highlightColourId, style::red().withAlpha (0.35f));
    entry->setColour (juce::TextEditor::outlineColourId, style::red().withAlpha (0.5f));
    entry->setColour (juce::TextEditor::focusedOutlineColourId, style::red().withAlpha (0.8f));
    entry->setText (field == 0 ? st::params::formatHz (p.freq) : field == 1 ? withMinus (st::params::formatDb (p.gain)) : field == 2 ? "Q " + juce::String (p.q, 2) : withMinus (st::params::formatDb (p.dynRange)), false);
    entryShown = entry->getText();
    const auto at = field == 3 ? rangeMarker() : handle (band);
    const float y = at.y > displayArea().getY() + 40.0f ? at.y - 30.0f : at.y + 30.0f;
    entry->setBounds (juce::Rectangle<int> (92, 22).withCentre ({ juce::jlimit (60, getWidth() - 60, juce::roundToInt (at.x)), juce::roundToInt (y) }));
    entry->onReturnKey = [this] { commitEntry (true, false); };
    entry->onEscapeKey = [this] { commitEntry (false, false); };
    entry->onFocusLost = [this] { commitEntry (true, false); };
    addAndMakeVisible (*entry);
    if (entry->isShowing()) entry->grabKeyboardFocus();
    entry->selectAll();
    repaint();
}

void EqView::commitEntry (bool apply, bool next)
{
    if (entry == nullptr) return;
    const auto text = entry->getText();
    const int band = entryBand, field = entryField;
    // put away now, so that nothing applies it twice, but deleted later: this may be one of its own callbacks
    entry->onFocusLost = nullptr;
    entry->setVisible (false);
    retired = std::move (entry);
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<EqView> (this)] { if (safe != nullptr) safe->retired.reset(); });
    if (apply && text != entryShown)
    {
        static constexpr const char* suffixes[] = { "freq", "gain", "q", "dyn_range" };
        static constexpr const char* names[] = { "Frequency", "Gain", "Q", "Dynamic range" };
        // read as everywhere else; what makes no sense leaves the value as it was
        const auto& p = proc.param (ids::band (band, suffixes[field]));
        if (const float v = p.getValueForText (text); ! juce::approximatelyEqual (v, p.getValue()))
        {
            const EqStep undoStep (proc, names[field]);
            eqbands::set (proc, band, suffixes[field], p.convertFrom0to1 (v));
        }
    }
    if (next)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<EqView> (this), band, field]
        {
            if (safe == nullptr) return;
            const auto p = safe->proc.readBand (band);
            int to = (field + 1) % 4;
            if (to == 1 && ! st::dsp::eq::hasGain (p.shape)) to = 2;
            if (to == 3 && ! p.isDynamic()) to = 0;
            safe->typeValue (band, to);
        });
    repaint();
}

void EqView::say (const juce::String& text, juce::Point<float> at)
{
    hintText = text;
    hintAt = at;
    hintLeft = 2.2;
    hintIn.setTarget (1.0f);
    repaint();
}

//==============================================================================
void EqView::setSketching (bool on)
{
    if (on == sketching) return;
    if (! on && drag == Drag::sketch) { drag = Drag::none; proc.apvts.copyState(); }
    sketching = on;
    sketchPoints.clear();
    if (on) letGo();
    setMouseCursor (on ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void EqView::refitSketch()
{
    if (sketchPoints.size() < 4) return;
    // what is drawn, less the curve as it was before this stroke (bands are added on top)
    auto pts = sketchPoints;
    std::sort (pts.begin(), pts.end(), [] (auto& a, auto& b) { return a.x < b.x; });
    std::vector<std::pair<float, float>> target;
    for (auto& p : pts)
    {
        const float f = G::lowHz * std::pow (G::highHz / G::lowHz, (p.x - G::axisLeft) / (G::axisRight - G::axisLeft));
        if (target.empty() || f > target.back().first * 1.001f)
            target.push_back ({ f, (G::zero - p.y) / G::perRange * range - sampleAt (sketchBase, p.x) });
    }
    // this stroke's bands are made again (all in the stroke's undo step)
    for (int b : sketchBands) eqbands::set (proc, b, "used", 0.0f);
    sketchBands.clear();
    int free = 0;
    for (int b = 0; b < limits::numBands; ++b) free += eqbands::isUsed (proc, b) ? 0 : 1;
    for (auto& f : eqsketch::fit (target, juce::jmin (limits::numBands, free)))
    {
        const int b = eqbands::nextFree (proc);
        if (b < 0) break;
        for (auto& s : ids::bandSuffixes) eqbands::set (proc, b, s, proc.param (ids::band (b, s)).convertFrom0to1 (proc.param (ids::band (b, s)).getDefaultValue()));
        eqbands::set (proc, b, "dyn_range", 0.0f);
        eqbands::set (proc, b, "shape", (float) (int) f.shape);
        eqbands::set (proc, b, "freq", juce::jlimit (20.0f, 20000.0f, f.freq));
        eqbands::set (proc, b, "gain", juce::jlimit (-24.0f, 24.0f, f.gain));
        eqbands::set (proc, b, "q", juce::jlimit (0.1f, 30.0f, f.q));
        eqbands::set (proc, b, "on", 1.0f);
        eqbands::set (proc, b, "used", 1.0f);
        sketchBands.add (b);
    }
    catchUp();
}

void EqView::finishSketch()
{
    if (sketchPoints.size() >= 4) refitSketch();
    proc.apvts.copyState();
    const auto added = sketchBands;
    sketchBands.clear();
    setSketching (false);
    if (! added.isEmpty()) view.setEqBand (added.getLast());
}

} // namespace stg
