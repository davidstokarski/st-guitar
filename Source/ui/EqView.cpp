#include "EqView.h"
#include "EqSketch.h"
#include "Editor.h"

namespace stg
{

namespace
{
    using G = EqView::Geometry;
    constexpr float u = art::kMockupUnit;                     // window pixels per unit of the pictures
    constexpr float handleReach = 12.0f;                      // pixels
    constexpr float floorDb = -100.0f, perDb = 4.6f, tallest = 350.0f;  // the analyser: dB to the pictures' units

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

    const float r = (float) (double) proc.uiState.getProperty ("eqRange", 12.0);
    range = juce::exactlyEqual (r, 3.0f) || juce::exactlyEqual (r, 6.0f) || juce::exactlyEqual (r, 24.0f) ? r : 12.0f;
    analyserMode = juce::jlimit (0, 3, (int) proc.uiState.getProperty ("eqAnalyser", 1));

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
    const float x = artX (band.params.freq);
    const float y = artY (juce::jlimit (-30.0f, 20.0f, sampleAt (band.far, x)));
    return juce::Point<float> (x, juce::jlimit (G::y + 16.0f, handleBottom (x), y)).transformedBy (toLocal);
}

//==============================================================================
/** Works out what changed. True when a curve differs from the last frame. */
bool EqView::updateCurves (double dt)
{
    const auto settings = proc.readSettings();
    const auto& eq = settings.eq;
    const double rate = proc.getSampleRateOrDefault();
    auto& engine = proc.getEngine().eq;
    bool changed = curvesChanged;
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
                changed = changed || moved;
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
                    changed = true;
                }
            }
        }
        else if (fresh) { band.dynamics = 0.0f; band.live = band.still; band.far.clear(); }
    }
    if (changed) addUp();
    return changed;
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
    // onto points every 6 units across, as many as the lines need: where the analyser has more, their mean; where it has
    // fewer, between its own; then smoothed once
    const float x0 = xs.front(), x1 = xs.back(), step = 6.0f;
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

bool EqView::updateAnalyser (double dt)
{
    if (analyserMode == 0) return false;
    bool moved = false;
    const bool wantPost = analyserMode != 2, wantPre = analyserMode >= 2;
    if (wantPost && post->update (dt)) { heights (*post, analyserTop); moved = true; }
    if (wantPre && pre->update (dt))
    {
        heights (*pre, analyserMode == 2 ? analyserTop : analyserPre);
        moved = true;
    }
    if (analyserMode != 3) analyserPre.clear();
    return moved;
}

//==============================================================================
void EqView::shown (bool on)
{
    if (! on)
    {
        if (entry != nullptr) commitEntry (true, false);
        if (sketching) setSketching (false);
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
        panelX.snap (juce::jlimit (G::x + 12.0f + EqPanel::halfWidth, G::x + G::w - 12.0f - EqPanel::halfWidth, artX (bands[(size_t) selected].params.freq)));
    }
    areaIn.snap (selected >= 0 && bands[(size_t) selected].params.isDynamic() ? 1.0f : 0.0f);
    tick (0.0);
}

void EqView::tick (double dt)
{
    if (getWidth() <= 0) return;
    bool moves = updateAnalyser (dt);
    moves = updateCurves (dt) || moves;

    const float lv = proc.getEngine().level (Part::eq);
    const bool glowMoved = std::abs (lv - level) > 0.004f;
    if (glowMoved) level = lv;

    // the panel: comes with a chosen band, glides along with it, stays inside the display
    if (selected >= 0)
    {
        const float wanted = juce::jlimit (G::x + 12.0f + EqPanel::halfWidth, G::x + G::w - 12.0f - EqPanel::halfWidth, artX (bands[(size_t) selected].params.freq));
        if (panel.getBand() != selected)
        {
            if (panelIn.current < 0.02f) panelX.snap (wanted);
            panel.setBand (selected);
            moves = true;
        }
        panelX.setTarget (wanted);
        panelIn.setTarget (1.0f);
    }
    else panelIn.setTarget (0.0f);
    if (dt <= 0.0) { panelX.snap (panelX.target); panelIn.snap (panelIn.target); }
    const bool glides = panelX.tick (dt, 18.0f), fades = panelIn.tick (dt, 14.0f);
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
void EqView::resized()
{
    backScale = 0.0f;
    for (auto& b : bands) b.drawn = false;
    curveDirty = true;
}

void EqView::renderBack (float scale)
{
    backScale = scale;
    backRange = range;
    const auto lines = style::rest (style::red()), red = style::red();
    const auto area = juce::Rectangle<float> (G::x - 18.0f, G::y - 18.0f, G::w + 36.0f, G::h + 36.0f).transformedBy (toLocal)
                          .getSmallestIntegerContainer().getIntersection (getLocalBounds()).toFloat();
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
        const auto whole = getLocalBounds().toFloat();
        juce::Image image (juce::Image::RGB, juce::roundToInt (whole.getWidth() * scale), juce::roundToInt (whole.getHeight() * scale), false);
        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale));
            {
                const juce::Graphics::ScopedSaveState s (g);
                g.addTransform (juce::AffineTransform::translation (0.0f, (float) -top));
                style::paintBackdrop (g, { 0.0f, 0.0f, (float) StGuitarEditor::designWidth, (float) StGuitarEditor::designHeight });
            }
            paintFrame (g);
        }
        back.set (std::move (image), whole, scale);
    }

    // the same lines in red with the halo round the frame: put down at 0.55 x level, only along the edges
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
    // cut into strips along the edges (the middle is empty), each put down by itself
    const auto a = area.toNearestInt();
    const int edge = juce::roundToInt ((18.0f + 26.0f) * u);
    const auto rb = rangeBoxArea().expanded (4.0f).getSmallestIntegerContainer();
    const auto topStrip = a.withHeight (juce::jmax (edge, rb.getBottom() - a.getY()));
    const auto sides = a.withTop (topStrip.getBottom()).withBottom (a.getBottom() - edge);
    const std::array<juce::Rectangle<int>, 4> strips { topStrip, a.withTop (a.getBottom() - edge), sides.withWidth (edge), sides.withLeft (a.getRight() - edge) };
    for (size_t k = 0; k < strips.size(); ++k)
    {
        tintStrips[k].clear();
        if (! tint.image.isValid()) continue;
        const auto px = (strips[k].toFloat().translated (-area.getX(), -area.getY()) * scale).toNearestInt().getIntersection (tint.image.getBounds());
        if (px.isEmpty()) continue;
        tintStrips[k].set (tint.image.getClippedImage (px).createCopy(),
                           { area.getX() + (float) px.getX() / scale, area.getY() + (float) px.getY() / scale, (float) px.getWidth() / scale, (float) px.getHeight() / scale }, scale);
    }
    tint.clear();
}

/** The curve: its glow and the dark under it (blurred), the line, the other placements' lines; fading out at the floor.
    Drawn into tiles along it when it changes. */
void EqView::renderCurve (float scale)
{
    curveDirty = false;
    const size_t n = xs.size();
    auto pointsOf = [&] (const Samples& db)
    {
        std::vector<juce::Point<float>> p (n);
        for (size_t k = 0; k < n; ++k) p[k] = juce::Point<float> (xs[k], artY (juce::jlimit (-30.0f, 20.0f, db[k]))).transformedBy (toLocal);
        return p;
    };
    const auto line = pointsOf (main);
    std::vector<std::vector<juce::Point<float>>> others;
    for (int s = 0; s < 5; ++s)
        if (sumShown[(size_t) s] && s != mainSum) others.push_back (pointsOf (sums[(size_t) s]));
    std::vector<const std::vector<juce::Point<float>>*> all { &line };
    for (auto& o : others) all.push_back (&o);

    const auto inner = innerFrame();
    const auto t = toLocal;
    const auto bounds = juce::Rectangle<float> (G::x + 3.5f, G::y + 3.5f, G::w - 7.0f, G::floor + 6.0f - G::y - 3.5f).transformedBy (toLocal).getSmallestIntegerContainer();
    // where nothing can reach past the frame's inner edge or its corners, no clipping is needed
    const auto safe = juce::Rectangle<float> (G::x + 3.5f + 19.0f, G::y + 3.5f + 19.0f, G::w - 7.0f - 38.0f, G::h - 7.0f - 38.0f).transformedBy (toLocal);
    auto clip = [&] (juce::Graphics& g, float x0, float x1)
    {
        if (x0 < safe.getX() || x1 > safe.getRight()) g.reduceClipRegion (inner, t);
        else g.reduceClipRegion (juce::Rectangle<float> (x0, safe.getY() - 19.0f * u, x1 - x0, safe.getHeight() + 38.0f * u).toNearestInt());
    };
    const float sigma = 3.0f * u, offset = 2.0f * u;
    const auto red = style::red(), hot = style::hot (red, 0.3f);
    const float floorTop = (G::floor - 46.0f) * u - (float) top, floorEnd = (G::floor + 4.0f) * u - (float) top;
    auto fade = [&] (juce::Image& image, juce::Rectangle<int> area, float pixels)
    {
        eqart::fadeRows (image, (floorTop - (float) area.getY()) * pixels, (floorEnd - (float) area.getY()) * pixels);
    };
    // the glow, soft anyway: at half the pixels
    const float glowScale = 0.35f * scale;
    curveGlow.render (bounds, glowScale, 48, juce::roundToInt (5.0f * u + 3.0f * sigma) + 2, all,
        [&] (juce::Graphics& g, float x0, float x1)
        {
            clip (g, x0, x1);
            const auto p = eqart::section (line, x0 - 4.0f, x1 + 4.0f);
            g.setColour (style::shadow().withAlpha (0.7f));
            g.strokePath (p, juce::PathStrokeType (5.0f * u, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded), juce::AffineTransform::translation (0.0f, offset));
            g.setColour (red.withAlpha (0.5f));
            g.strokePath (p, juce::PathStrokeType (5.0f * u, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
        },
        [&] (juce::Image& image, juce::Rectangle<int> area)
        {
            art::blur (image, sigma * glowScale);
            fade (image, area, glowScale);
        });
    // the lines, sharp
    curveTiles.render (bounds, scale, 48, juce::roundToInt (2.0f * u) + 2, all,
        [&] (juce::Graphics& g, float x0, float x1)
        {
            clip (g, x0, x1);
            g.setColour (hot.withAlpha (0.3f));
            for (auto& o : others) g.strokePath (eqart::section (o, x0 - 4.0f, x1 + 4.0f), juce::PathStrokeType (1.0f * u));
            g.setColour (hot);
            g.strokePath (eqart::section (line, x0 - 4.0f, x1 + 4.0f), juce::PathStrokeType (2.0f * u, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
        },
        [&] (juce::Image& image, juce::Rectangle<int> area) { fade (image, area, scale); });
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
    const float y0 = artY (0.0f);
    const int N = sel ? 9 : 5;
    auto pointsOf = [&] (auto&& dbAt, bool active)
    {
        std::vector<juce::Point<float>> q;
        q.reserve (n);
        for (size_t k = 0; k < n; ++k)
        {
            const float y = artY (juce::jlimit (-30.0f, 16.0f, dbAt (k)));
            if (! active || std::abs (y - y0) > 0.6f) q.push_back ({ xs[k], y });
        }
        return q;
    };
    const auto full = pointsOf ([&] (size_t k) { return b.still[k]; }, false);
    const auto act = pointsOf ([&] (size_t k) { return b.still[k]; }, true);
    if (act.size() < 2) return;
    const float e0 = act.front().x, e1 = act.back().x;

    // the woven lines
    const float octave = (G::axisRight - G::axisLeft) * std::log (2.0f) / std::log (G::highHz / G::lowHz);
    std::vector<std::pair<juce::Path, float>> threads;
    juce::Rectangle<float> bounds (e0, y0, e1 - e0, 0.0f);
    for (int k = 1; k <= N; ++k)
    {
        const float v = (float) k / (float) N;
        std::vector<juce::Point<float>> q;
        if (cut)
        {
            // the same slope, its corner moved (an analog cut's curve only depends on f / corner)
            const float shift = (p.shape == Shape::lowCut ? -1.0f : 1.0f) * (1.0f - v) * 1.6f * octave;
            q = pointsOf ([&] (size_t m) { return sampleAt (b.still, xs[m] - shift); }, true);
        }
        else q = pointsOf ([&] (size_t m) { return b.still[m] * v; }, true);
        if (q.size() <= 2) continue;
        const float alpha = k == N ? (sel ? 0.0f : 0.5f) : (sel ? 0.34f : 0.16f) * (0.4f + 0.6f * v);
        bounds = bounds.getUnion (eqart::polyline (q).getBounds());
        if (alpha > 0.0f) threads.push_back ({ eqart::polyline (q), alpha });
    }
    juce::Path fill = eqart::polyline (full);
    fill.lineTo (G::x + G::w - 6.0f, y0);
    fill.lineTo (G::x + 6.0f, y0);
    fill.closeSubPath();
    juce::Path dashed;
    if (sel && p.isDynamic() && b.far.size() == n)
    {
        const auto q = pointsOf ([&] (size_t k) { return b.far[k]; }, true);
        if (q.size() > 2)
        {
            const float dash[] = { 3.0f, 5.0f };
            juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (dashed, eqart::polyline (q), dash, 2);
            bounds = bounds.getUnion (dashed.getBounds());
        }
    }
    for (auto& pt : full) if (pt.x >= e0 && pt.x <= e1) bounds = bounds.getUnion ({ pt.x, pt.y, 0.0f, 0.0f });
    bounds = bounds.expanded (3.0f).getIntersection ({ G::x + 3.5f, G::y + 3.5f, G::w - 7.0f, G::floor + 6.0f - G::y });
    const auto area = bounds.transformedBy (toLocal).getSmallestIntegerContainer().toFloat();
    if (area.isEmpty()) return;

    const auto t = toLocal;
    const auto red = style::red(), grey = style::rest (red);
    const juce::PathStrokeType thin (1.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::butt);
    b.under.render (area, scale, 0.0f, [&] (juce::Graphics& g)
    {
        g.reduceClipRegion (innerFrame(), t);
        g.addTransform (t);
        g.setColour (red.withAlpha (sel ? 0.13f : 0.035f));
        g.fillPath (fill);
        for (auto& [path, alpha] : threads)
        {
            g.setColour ((sel ? red : grey).withAlpha (alpha));
            g.strokePath (path, thin);
        }
        if (! dashed.isEmpty())
        {
            g.setColour (style::hot (red, 0.2f).withAlpha (0.55f));
            g.fillPath (dashed);
        }
    });
    if (! sel)
        b.tint.render (area, scale, 0.0f, [&] (juce::Graphics& g)
        {
            g.reduceClipRegion (innerFrame(), t);
            g.addTransform (t);
            for (auto& [path, alpha] : threads)
            {
                g.setColour (red.withAlpha (alpha));
                g.strokePath (path, thin);
            }
        });

    // faded at the ends of where it works (unless that is the display's edge), and at the floor
    auto maskOf = [&] (eqart::SoftLayer& layer)
    {
        if (! layer.image.isValid()) return;
        const int w = layer.image.getWidth(), h = layer.image.getHeight();
        std::vector<float> columns ((size_t) w, 1.0f), rows ((size_t) h, 1.0f);
        const float a0 = e0 + 0.25f * (e1 - e0), a1 = e0 + 0.75f * (e1 - e0);
        const bool openLeft = e0 < G::x + 12.0f, openRight = e1 > G::x + G::w - 12.0f;
        for (int x = 0; x < w; ++x)
        {
            const float ax = (area.getX() + ((float) x + 0.5f) / layer.scale) / u;
            float m = 1.0f;
            if (! openLeft && ax < a0) m *= clamp01 ((ax - e0) / juce::jmax (1.0f, a0 - e0));
            if (! openRight && ax > a1) m *= clamp01 ((e1 - ax) / juce::jmax (1.0f, e1 - a1));
            columns[(size_t) x] = m;
        }
        for (int y = 0; y < h; ++y)
        {
            const float ay = (area.getY() + ((float) y + 0.5f) / layer.scale + (float) top) / u;
            rows[(size_t) y] = clamp01 ((G::floor + 4.0f - ay) / 50.0f);
        }
        eqart::mask (layer.image, columns, rows);
    };
    maskOf (b.under);
    maskOf (b.tint);
}

//==============================================================================
void EqView::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (scale - backScale) > 0.001f || ! juce::exactlyEqual (range, backRange) || ! back.image.isValid())
    {
        renderBack (scale);
        for (auto& b : bands) b.drawn = false;
    }
    const float life = 0.45f + 0.55f * eqOn.current;
    back.draw (g, 1.0f);
    for (auto& strip : tintStrips) strip.draw (g, 0.55f * clamp01 (level));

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
        b.under.draw (g, a);
        b.tint.draw (g, 0.55f * clamp01 (level) * a);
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

/** The output as lines under its edge: grey, with a copy in red that follows the level; fading at both ends. */
void EqView::paintAnalyser (juce::Graphics& g)
{
    if (analyserMode == 0 || analyserTop.size() < 2) return;
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float bot = G::floor, x0 = G::x, x1 = G::x + G::w, fadeW = 0.05f * G::w;
    const float lv = clamp01 (level), life = 0.55f + 0.45f * eqOn.current;
    const auto red = style::red(), grey = style::rest (red);

    // the lines, in component pixels: under the edge, each a little lower and smaller
    static constexpr float alphas[] = { 0.62f, 0.3f, 0.22f, 0.16f, 0.12f, 0.09f, 0.06f, 0.04f };
    for (int k = 0; k < 8; ++k)
    {
        auto& q = analyserLines[(size_t) k];
        q.resize (analyserTop.size());
        const float scaleK = 1.0f - 0.07f * (float) k, dy = 7.0f * (float) k;
        for (size_t i = 0; i < analyserTop.size(); ++i)
            q[i] = juce::Point<float> (analyserTop[i].x, juce::jmin (bot, bot - analyserTop[i].y * scaleK + dy)).transformedBy (toLocal);
    }
    juce::Path inDashes;
    if (analyserPre.size() > 1)
    {
        juce::Path p;
        p.startNewSubPath (juce::Point<float> (analyserPre.front().x, bot - analyserPre.front().y).transformedBy (toLocal));
        for (auto& pt : analyserPre) p.lineTo (juce::Point<float> (pt.x, juce::jmin (bot, bot - pt.y)).transformedBy (toLocal));
        const float dash[] = { 2.0f * u, 4.0f * u };
        juce::PathStrokeType (1.0f * u).createDashedStroke (inDashes, p, dash, 2);
    }
    const auto& edge = analyserLines[0];
    const float floorY = juce::Point<float> (0.0f, bot).transformedBy (toLocal).y;
    float highest = floorY;
    for (auto& p : edge) highest = juce::jmin (highest, p.y);

    // everything between two columns; the long lines in short pieces (much quicker to put down than one each)
    auto lines = [&] (juce::Graphics& gg, float from, float to, size_t piece)
    {
        auto stroke = [&] (const std::vector<juce::Point<float>>& line, float width, juce::Colour c)
        {
            if (c.getAlpha() == 0) return;
            gg.setColour (c);
            const juce::PathStrokeType type (width, juce::PathStrokeType::beveled, juce::PathStrokeType::butt);
            size_t a = 0, b = line.size() - 1;
            while (a + 1 < line.size() && line[a + 1].x < from) ++a;
            while (b > a + 1 && line[b - 1].x > to) --b;
            for (size_t i = a; i < b; i += piece)
            {
                juce::Path p;
                p.startNewSubPath (line[i]);
                for (size_t j = i + 1; j <= juce::jmin (b, i + piece); ++j) p.lineTo (line[j]);
                gg.strokePath (p, type);
            }
        };
        stroke (edge, 5.0f * u, red.withAlpha (0.1f * lv * life));               // its glow in red
        for (int k = 7; k >= 0; --k)                                               // grey, and the same in red at 0.55 x level
        {
            const float a = alphas[k] * life;
            stroke (analyserLines[(size_t) k], 1.0f, layered (grey, a, red, a * 0.55f * lv));
        }
        if (! inDashes.isEmpty())                                                       // what goes in, faintly
        {
            gg.setColour (grey.withAlpha (0.28f * life));
            gg.fillPath (inDashes);
        }
    };

    const float left = juce::Point<float> (x0, 0.0f).transformedBy (toLocal).x, right = juce::Point<float> (x1, 0.0f).transformedBy (toLocal).x;
    const float inL = std::round (juce::Point<float> (x0 + fadeW, 0.0f).transformedBy (toLocal).x), inR = std::round (juce::Point<float> (x1 - fadeW, 0.0f).transformedBy (toLocal).x);
    const float upper = std::floor (highest - 6.0f * u), foot = std::ceil (floorY + 2.0f);

    // a faint fill under its top line, fading to the floor: in bands of rows, each one colour (the steps are below what
    // eight bits can show at this faintness), much quicker to put down than a gradient
    {
        juce::Path shape;
        shape.preallocateSpace ((int) edge.size() * 3 + 9);
        shape.startNewSubPath (edge.front().x, floorY);
        for (auto& p : edge) shape.lineTo (p);
        shape.lineTo (edge.back().x, floorY);
        shape.closeSubPath();
        const float hi = std::floor (highest), span = juce::jmax (1.0f, floorY - hi);
        const int steps = 12;
        for (int j = 0; j < steps; ++j)
        {
            const float y0 = hi + span * (float) j / (float) steps, y1 = hi + span * (float) (j + 1) / (float) steps;
            const float alpha = 0.09f * life * (1.0f - ((float) j + 0.5f) / (float) steps);
            if (alpha < 0.004f) continue;
            const juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (juce::Rectangle<int> (juce::roundToInt (left) - 2, juce::roundToInt (y0), juce::roundToInt (right - left) + 4, juce::roundToInt (y1) - juce::roundToInt (y0)));
            g.setColour (grey.withAlpha (alpha));
            g.fillPath (shape);
        }
    }

    // the middle as it is
    {
        const juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (juce::Rectangle<float> (inL, upper, inR - inL, foot - upper).toNearestInt());
        lines (g, inL, inR, 5);
    }

    // the ends fading in over 5 % of the width: drawn into small pictures that are faded, then put down
    auto end = [&] (juce::Image& image, float from, float to, bool fadeIn)
    {
        const auto area = juce::Rectangle<float> (from, upper, to - from, foot - upper);
        const int w = juce::jmax (1, juce::roundToInt (area.getWidth() * scale)), h = juce::jmax (1, juce::roundToInt (area.getHeight() * scale));
        if (image.getWidth() != w || image.getHeight() != h) image = juce::Image (juce::Image::ARGB, w, h, true);
        else image.clear (image.getBounds());
        {
            juce::Graphics gg (image);
            gg.addTransform (juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (scale));
            lines (gg, from, to, 64);
        }
        std::vector<float> columns ((size_t) w), rowsOne ((size_t) h, 1.0f);
        const float edgeX = fadeIn ? left : right;
        for (int x = 0; x < w; ++x)
        {
            const float cx = area.getX() + ((float) x + 0.5f) / scale;
            columns[(size_t) x] = clamp01 (std::abs (cx - edgeX) / (std::abs (fadeIn ? inL - left : right - inR)));
        }
        eqart::mask (image, columns, rowsOne);
        g.drawImageTransformed (image, juce::AffineTransform::scale (area.getWidth() / (float) w, area.getHeight() / (float) h).translated (area.getX(), area.getY()));
    };
    end (analyserEnds[0], std::floor (left), inL, true);
    end (analyserEnds[1], inR, std::ceil (right), false);
}

void EqView::paintCurve (juce::Graphics& g, float scale)
{
    if (curveDirty || std::abs (curveTiles.scale - scale) > 0.001f) renderCurve (scale);
    const float life = 0.45f + 0.55f * eqOn.current;
    curveGlow.draw (g, life);
    curveTiles.draw (g, life);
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
        g.setColour (juce::Colours::white.withAlpha (0.05f));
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
    if (hoverRange) return "Dynamic range: how far the band moves with the level. Drag it up or down, double-click types it, Cmd-click clears it";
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
    const int h = s == Spot::none && ! sketching ? bandAt (e.position) : -1;
    const bool r = h < 0 && s == Spot::none && rangeMarker().getDistanceFrom (e.position) < 11.0f;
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
    movedX = movedDb = 0.0f;
    axisFree = true;
    axisX = axisY = true;
}

void EqView::dragBand (const juce::MouseEvent& e)
{
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto d = e.position - lastDrag;
    lastDrag = e.position;
    movedX += d.x * fine;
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
    else if (! eqbands::isCut (start.shape)) setHeld (band, "q", start.q * std::exp2 (db * 0.25f));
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
    for (auto [a, name] : items)
        m.addItem (juce::PopupMenu::Item (name).setTicked (getAnalyser() == a)
                       .setAction ([safe = juce::Component::SafePointer<EqView> (this), a] { if (safe != nullptr) safe->setAnalyser (a); }));
    st::showMenu (m, nullptr, {}, true);
}

void EqView::showDisplayMenu (juce::Point<float> at)
{
    juce::PopupMenu m;
    const bool room = eqbands::nextFree (proc) >= 0;
    const float f = hzForX (at.x), db = dbForY (at.y) - curveDb (f);
    m.addItem (juce::PopupMenu::Item (room ? "Add Band Here" : "All eight bands are in use").setEnabled (room)
                   .setAction ([safe = juce::Component::SafePointer<EqView> (this), f, db] { if (safe != nullptr) eqbands::add (safe->proc, safe->view, eqbands::forPlace (f, db)); }));
    m.addItem (juce::PopupMenu::Item ("EQ Sketch").setTicked (sketching)
                   .setAction ([safe = juce::Component::SafePointer<EqView> (this)] { if (safe != nullptr) safe->setSketching (! safe->sketching); }));
    m.addSeparator();
    m.addItem (juce::PopupMenu::Item ("EQ On").setTicked (isOnParam (proc, ids::eqOn)).setAction ([&p = proc]
    {
        const EqStep undoStep (p, "EQ on or off");
        auto& prm = p.param (ids::eqOn);
        prm.beginChangeGesture();
        prm.setValueNotifyingHost (prm.getValue() >= 0.5f ? 0.0f : 1.0f);
        prm.endChangeGesture();
    }));
    m.addItem (juce::PopupMenu::Item ("Delete All Bands").setEnabled (eqbands::count (proc) > 0).setAction ([&p = proc, &v = view]
    {
        const EqStep undoStep (p, "Delete all bands");
        for (int index : eqbands::inOrder (p))
        {
            for (auto& s : ids::bandSuffixes) eqbands::set (p, index, s, p.param (ids::band (index, s)).convertFrom0to1 (p.param (ids::band (index, s)).getDefaultValue()));
            eqbands::set (p, index, "used", 0.0f);
        }
        v.setEqBand (-1);
    }));
    m.addSeparator();
    juce::PopupMenu ranges;
    for (float r : { 3.0f, 6.0f, 12.0f, 24.0f })
        ranges.addItem (juce::PopupMenu::Item (juce::String ((int) r) + " dB").setTicked (juce::exactlyEqual (r, range))
                            .setAction ([safe = juce::Component::SafePointer<EqView> (this), r] { if (safe != nullptr) safe->setRange (r); }));
    m.addSubMenu ("Display Range", ranges);
    st::showMenu (m, nullptr, {}, true);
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
        proc.apvts.copyState();
        proc.undoManager.beginNewTransaction ("EQ Sketch");
        repaint();
        return;
    }

    const int h = bandAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            view.setEqBand (h);
            st::showMenu (eqbands::bandMenu (proc, view, h, [safe = juce::Component::SafePointer<EqView> (this), h] { if (safe != nullptr) safe->typeValue (h); }), nullptr, {}, true);
            return;
        }
        if (inside) showDisplayMenu (e.position);
        return;
    }

    if (h >= 0)
    {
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
    if (rangeMarker().getDistanceFrom (e.position) < 11.0f)
    {
        const int band = selected;
        if (e.mods.isCommandDown() || e.mods.isAltDown())
        {
            const EqStep undoStep (proc, "Clear dynamics");
            eqbands::set (proc, band, "dyn_range", 0.0f);
            return;
        }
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
        movedDb += (dbForY (e.position.y) - dbForY (e.position.y - dy)) * (e.mods.isShiftDown() ? 0.15f : 1.0f);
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
    if (rangeMarker().getDistanceFrom (e.position) < 11.0f) { typeValue (selected, 3); return; }
    if (! displayArea().reduced (4.0f).contains (e.position) || e.position.y >= G::floor * u - (float) top) return;
    const float f = hzForX (e.position.x), line = curveDb (f);
    const bool onLine = std::abs (e.position.y - yForDb (line)) < 8.0f;
    if (eqbands::add (proc, view, eqbands::forPlace (f, onLine ? 0.0f : dbForY (e.position.y) - line)) < 0)
        say ("All eight bands are in use", e.position);
}

void EqView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int over = bandAt (e.position), band = over >= 0 ? over : selected;
    const float turn = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (band < 0 || drag != Drag::none || juce::exactlyEqual (turn, 0.0f) || ! displayArea().contains (e.position)) { juce::Component::mouseWheelMove (e, w); return; }
    const auto p = proc.readBand (band);
    const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const bool gains = st::dsp::eq::hasGain (p.shape);
    if (wheelBand != band)
    {
        // one scroll is one step, closed shortly after its last movement
        endWheel();
        const EqStep undoStep (proc, "Band " + juce::String (band + 1) + " wheel");
        if (gains) hold (band, { "q", "gain", "dyn_range" }); else hold (band, { "q", "slope" });
        wheelBand = band;
    }
    wheelLeft = 0.4;
    if (gains && e.mods.isAltDown()) setHeld (band, "dyn_range", p.dynRange + turn * 4.0f * fine);
    else if (gains && e.mods.isCommandDown()) setHeld (band, "gain", p.gain + turn * 4.0f * fine);
    else if (eqbands::isCut (p.shape) && ! e.mods.isShiftDown() && ! w.isSmooth) setHeld (band, "slope", (float) juce::jlimit (0, slopeNames.size() - 1, p.slope + (turn > 0.0f ? 1 : -1)));
    else setHeld (band, "q", p.q * std::exp2 (turn * 1.5f * fine));
}

void EqView::endWheel()
{
    if (wheelBand < 0) return;
    wheelBand = -1;
    letGo();
}

bool EqView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && sketching) { setSketching (false); return true; }
    const int band = selected;
    if (band < 0) return false;
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) { eqbands::remove (proc, band); view.setEqBand (-1); return true; }
    if (key == juce::KeyPress::escapeKey) { view.setEqBand (-1); return true; }
    return false;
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
    if (apply && text.containsAnyOf ("0123456789"))
    {
        static constexpr const char* suffixes[] = { "freq", "gain", "q", "dyn_range" };
        static constexpr const char* names[] = { "Frequency", "Gain", "Q", "Dynamic range" };
        const auto clean = text.replace (minus, "-");
        const float v = field == 0 ? st::params::parseHz (clean) : field == 2 ? clean.retainCharacters (".0123456789").getFloatValue() : st::params::parseDb (clean);
        if (field == 1 || field == 3 || v > 0.0f)
        {
            const EqStep undoStep (proc, names[field]);
            eqbands::set (proc, band, suffixes[field], v);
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
