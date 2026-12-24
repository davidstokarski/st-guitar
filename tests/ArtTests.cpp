#include "Harness.h"
#include <art/Drift.h>
#include <art/Kit.h>
#include <art/Pixels.h>

using namespace stg;

namespace
{
    std::vector<art::ContourLine> grille()
    {
        const juce::Rectangle<float> box (0, 0, 400, 160);
        const std::vector<art::Feature> feats { art::Feature::circle ({ 120, 90 }, 22), art::Feature::box ({ 220, 60, 90, 40 }, 8) };
        return art::contours (box, [box] (float x, float y) { return art::sdRoundRect (x, y, box.reduced (4), 14); },
                              [&feats] (float x, float y) { return art::featureDistance (feats, x, y, 14.0f); });
    }

    juce::String describe (const std::vector<art::ContourLine>& lines)
    {
        juce::String s;
        for (auto& l : lines) s << l.index << ":" << l.path.toString().hashCode64() << ";";
        return s;
    }
}

static test::Suite contourLines ("art: contour lines", []
{
    const auto lines = grille();
    test::check (! lines.empty(), "lines");
    std::array<int, 10> perLevel {};
    bool inside = true;
    for (auto& l : lines)
    {
        perLevel[(size_t) juce::jlimit (0, 9, l.index)]++;
        inside = inside && juce::Rectangle<float> (-1, -1, 402, 162).contains (l.path.getBounds());
    }
    test::check (inside, "inside the box");
    int levels = 0;
    for (int i = 1; i <= 9; ++i) levels += perLevel[(size_t) i] > 0 ? 1 : 0;
    test::check (levels == 9, "a line on every level: " + juce::String (levels));
    test::check (describe (lines) == describe (grille()), "the same every time");
    test::check (std::abs (art::smoothMin ({ 10.0f, 10.0f }, 14.0f) - (10.0f - 14.0f * std::log (2.0f))) < 1.0e-3f, "smooth minimum");
    test::check (art::sdRoundRect (50, 50, { 0, 0, 100, 100 }, 10) < 0 && art::sdRoundRect (150, 50, { 0, 0, 100, 100 }, 10) > 0, "distance to a box");
});

static test::Suite layers ("art: layers render once and composite", []
{
    art::LineArt a;
    a.setColour (style::red());
    juce::Path p;
    p.addEllipse (10, 10, 80, 80);
    a.line (p, 0.8f);
    a.halo (p);
    a.lit (art::segment (20, 50, 80, 50));
    a.text ("GAIN", 50, 110, art::font (10.5f), style::text(), juce::Justification::horizontallyCentred);
    a.setTransform (juce::AffineTransform::scale (art::kMockupUnit));
    a.render (2.0f);
    test::check (a.isRenderedFor (2.0f) && ! a.isRenderedFor (1.0f), "rendered for its scale");
    const auto bytes = a.imageBytes();
    test::check (bytes > 0 && bytes < 4 * 4 * 200 * 200, "four small images: " + juce::String ((int) bytes) + " bytes");
    juce::Image target (juce::Image::ARGB, 200, 200, true);
    auto paintAt = [&] (float level)
    {
        juce::Graphics g (target);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        a.paint (g, level);
        return a.imageBytes();
    };
    const auto painted = paintAt (0.4f);
    target.clear (target.getBounds());
    test::check (paintAt (0.7f) == painted && painted <= 2 * bytes && a.isRenderedFor (2.0f), "painting doesn't render again");
    int lit = 0;
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 200; ++x) lit += target.getPixelAt (x, y).getAlpha() > 10 ? 1 : 0;
    test::check (lit > 200, "something drawn: " + juce::String (lit) + " pixels");
    a.setTransform (juce::AffineTransform::scale (1.0f));
    test::check (! a.isRenderedFor (2.0f), "a new mapping renders again");
});

static test::Suite fourPixels ("art: four pixels at once come out as one by one", []
{
    juce::Random random (5);
    // premultiplied, now and then with nothing or everything in it
    auto pixel = [&random]
    {
        const int a = random.nextInt (4) == 0 ? 255 * random.nextInt (2) : random.nextInt (256);
        auto channel = [&] { return (juce::uint32) random.nextInt (a + 1); };
        return ((juce::uint32) a << 24) | (channel() << 16) | (channel() << 8) | channel();
    };
    int wrong = 0, tooBright = 0;
    for (int k = 0; k < 20000; ++k)
    {
        juce::uint32 a[5], b[5], x[4], y[4], out[4][4], left[4], right[4];
        for (auto& p : a) p = pixel();
        for (auto& p : b) p = pixel();
        for (int i = 0; i < 4; ++i)
        {
            x[i] = k == 0 ? 0u : (juce::uint32) random.nextInt (256);
            y[i] = k == 0 ? 0u : (juce::uint32) random.nextInt (256);
        }
        const auto share = (juce::uint32) random.nextInt (257);
        art::store (out[0], art::part (art::load (a), art::four (share | (share << 16))));
        art::store (out[1], art::over (art::load (a), art::load (b)));
        art::store (out[2], art::between (art::load (a), art::load (b), art::load (x)));
        art::store (out[3], art::between (art::load (a), art::load (a + 1), art::load (b), art::load (b + 1), art::load (x), art::load (y)));
        for (int i = 0; i < 4; ++i)
        {
            wrong += out[0][i] != art::part (a[i], share) ? 1 : 0;
            wrong += out[1][i] != art::over (a[i], b[i]) ? 1 : 0;
            wrong += out[2][i] != art::between (a[i], b[i], x[i]) ? 1 : 0;
            wrong += out[3][i] != art::between (a + i, b + i, x[i], y[i]) ? 1 : 0;
            for (auto& o : out)
                for (int c = 0; c < 24; c += 8) tooBright += ((o[i] >> c) & 255u) > (o[i] >> 24) ? 1 : 0;
        }
        const juce::uint32* from[4] = { a, b, a + 3, b + 2 };
        art::Four l, r;
        art::loadPairs (from, 0, l, r);
        art::store (left, l);
        art::store (right, r);
        for (int i = 0; i < 4; ++i) wrong += left[i] != from[i][0] || right[i] != from[i][1] ? 1 : 0;
    }
    test::check (wrong == 0, juce::String (wrong) + " pixels differ");
    test::check (tooBright == 0, juce::String (tooBright) + " channels above their alpha");
});

static test::Suite drifting ("art: a drawing that drifts is the drawing, bent, with nothing left out", []
{
    art::LineArt a, glow;
    for (auto* d : { &a, &glow }) d->setColour (style::red());
    juce::Path ring, bar;
    ring.addEllipse (12, 9, 70, 52);
    bar.addRoundedRectangle (30, 30, 24, 9, 3);
    a.line (ring, 0.8f);
    a.fill (bar, style::text());
    a.line (art::segment (5, 64, 118, 41), 0.5f);
    glow.halo (ring, 0.8f, 2.0f, 2.0f);
    const auto cover = a.getBounds().getUnion (glow.getBounds()).expanded (4.0f);
    for (auto* d : { &a, &glow }) d->setCover (cover);

    using P = juce::Point<float>;
    struct Case { const char* name; std::function<P (P)> gone; };
    const std::vector<Case> cases {
        { "not at all", [] (P) { return P(); } },
        { "across", [] (P) { return P (1.3f, 0.0f); } },
        { "down", [] (P) { return P (0.0f, -1.7f); } },
        { "both ways", [] (P) { return P (-1.1f, 0.9f); } },
        { "stretched", [] (P q) { return P (0.03f * q.x - 1.0f, 0.02f * q.y - 0.01f * q.x); } },
        { "only on the right", [] (P q) { return P (0.0f, q.x < 60.0f ? 0.0f : 1.5f); } },
        { "out of the picture", [] (P) { return P (-9.0f, 7.0f); } } };
    for (float scale : { 1.0f, 1.5f, 2.0f, 3.0f })
        for (auto& c : cases)
        {
            const bool jumps = juce::String (c.name).startsWith ("only");           // (between the grid's points it isn't what `gone` says)
            art::Drift drift;
            drift.setMotion ({ [] (P) { return P (1.0f, 1.0f); }, { { 5.0, c.gone, [] (P) { return 0.25f; } } } });      // at the crest from the start
            const int w = (int) (140.0f * scale), h = (int) (90.0f * scale);
            for (float level : { 0.7f, 0.2f })
            {
                juce::Image plain (juce::Image::ARGB, w, h, true), moved (juce::Image::ARGB, w, h, true);
                {
                    juce::Graphics g (plain), m (moved);
                    for (auto* to : { &g, &m }) to->addTransform (juce::AffineTransform::scale (scale).translated (std::floor (6.0f * scale), 0.0f));
                    a.paint (g, level);
                    glow.paint (g, level);
                    glow.paint (g, level);
                    drift.paint (m, { { &a }, { &glow, true } }, level);
                }
                const juce::Image::BitmapData from (plain, juce::Image::BitmapData::readOnly), is (moved, juce::Image::BitmapData::readOnly);
                auto at = [&] (int x, int y) { return from.getPixelColour (juce::jlimit (0, w - 1, x), juce::jlimit (0, h - 1, y)).getPixelARGB(); };
                // (what leaves the images can't show)
                const auto images = a.getArea().toFloat().transformedBy (juce::AffineTransform::scale (scale).translated (std::floor (6.0f * scale), 0.0f)).toNearestInt();
                int most = 0, shown = 0;
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x)
                    {
                        const P q (((float) x - std::floor (6.0f * scale)) / scale, (float) y / scale);
                        if (! images.contains (x, y) || (jumps && std::abs (q.x - 60.0f) < 6.0f)) continue;
                        const auto place = P ((float) x, (float) y) - c.gone (q) * scale;
                        const int px = (int) std::floor (place.x), py = (int) std::floor (place.y);
                        const float fx = place.x - (float) px, fy = place.y - (float) py;
                        const auto p00 = at (px, py), p10 = at (px + 1, py), p01 = at (px, py + 1), p11 = at (px + 1, py + 1);
                        const auto got = is.getPixelColour (x, y).getPixelARGB();
                        auto off = [&] (auto&& channel)
                        {
                            const float want = ((float) channel (p00) * (1.0f - fx) + (float) channel (p10) * fx) * (1.0f - fy) + ((float) channel (p01) * (1.0f - fx) + (float) channel (p11) * fx) * fy;
                            most = juce::jmax (most, juce::roundToInt (std::abs (want - (float) channel (got))));
                        };
                        off ([] (juce::PixelARGB p) { return (int) p.getAlpha(); });
                        off ([] (juce::PixelARGB p) { return (int) p.getRed(); });
                        off ([] (juce::PixelARGB p) { return (int) p.getGreen(); });
                        shown += got.getAlpha() > 0 ? 1 : 0;
                    }
                test::check (most <= 4 && shown > (int) (300.0f * scale), juce::String (c.name) + " at " + juce::String (scale, 1) + "x, level " + juce::String (level, 1) + ": off by up to "
                             + juce::String (most) + " of 255, " + juce::String (shown) + " pixels shown");
            }
        }
});

static test::Suite driftEdges ("art: a drift at its pictures' edge, without a motion, and with nothing in one drawing", []
{
    // its last column and its last row are covered by half: they stay as they are where it moves the other way
    art::LineArt a, nothing;
    juce::Path box;
    box.addRectangle (8.0f, 8.0f, 41.0f, 31.0f);
    a.fill (box, juce::Colours::white);
    for (auto* d : { &a, &nothing }) d->setTransform (juce::AffineTransform::scale (0.5f));
    auto picture = [] (auto&& paint)
    {
        juce::Image i (juce::Image::ARGB, 30, 26, true);
        juce::Graphics g (i);
        paint (g);
        return i;
    };
    const auto plain = picture ([&a] (juce::Graphics& g) { a.paint (g, 0.5f); });
    const auto area = a.getArea();
    auto unlike = [&] (const juce::Image& i, juce::Rectangle<int> where)
    {
        int n = 0;
        for (int y = where.getY(); y < where.getBottom(); ++y)
            for (int x = where.getX(); x < where.getRight(); ++x) n += std::abs ((int) i.getPixelAt (x, y).getAlpha() - (int) plain.getPixelAt (x, y).getAlpha()) > 1 ? 1 : 0;
        return n;
    };
    const int last = plain.getPixelAt (area.getRight() - 1, area.getCentreY()).getAlpha();
    test::check (last > 100 && last < 155, "the last column is covered by half: " + juce::String (last));
    for (const auto gone : { juce::Point<float> (0.0f, 2.0f), juce::Point<float> (0.0f, -2.0f), juce::Point<float> (2.0f, 0.0f), juce::Point<float> (-2.0f, 0.0f) })
    {
        art::Drift drift;
        drift.setMotion ({ [] (juce::Point<float>) { return juce::Point<float> (1.0f, 1.0f); },
                           { { 5.0, [gone] (juce::Point<float>) { return gone; }, [] (juce::Point<float>) { return 0.25f; } } } });
        const auto moved = picture ([&] (juce::Graphics& g) { drift.paint (g, { { &a } }, 0.5f); });
        const bool across = std::abs (gone.x) > 0.0f;
        const auto along = across ? area.reduced (4, 0) : area.reduced (0, 4);
        test::check (unlike (moved, along) == 0, "moved by " + gone.toString() + ": " + juce::String (unlike (moved, along)) + " pixels differ along the other edges");
    }
    art::Drift still, withNothing;
    test::check (unlike (picture ([&] (juce::Graphics& g) { still.paint (g, { { &a } }, 0.5f); }), plain.getBounds()) == 0, "without a motion it stands still");
    test::check (unlike (picture ([&] (juce::Graphics& g) { withNothing.paint (g, { { &a }, { &nothing, true } }, 0.5f); }), plain.getBounds()) == 0, "with an empty drawing over it");
    test::check (unlike (picture ([&] (juce::Graphics& g) { withNothing.paint (g, { { &nothing }, { &a } }, 0.5f); }), plain.getBounds()) == 0, "and with one under it");
});

static test::Suite blurring ("art: blur", []
{
    juce::Image img (juce::Image::ARGB, 64, 64, true);
    img.setPixelAt (32, 32, juce::Colours::white);
    art::blur (img, 4.0f);
    float sum = 0.0f;
    for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) sum += img.getPixelAt (x, y).getFloatAlpha();
    test::check (img.getPixelAt (32, 32).getFloatAlpha() < 0.2f && img.getPixelAt (36, 32).getAlpha() > 0, "spreads");
    test::check (sum > 0.5f && sum < 1.5f, "keeps (about) what there was: " + juce::String (sum));
});

static test::Suite kit ("art: kit parts", []
{
    art::LineArt a;
    const float bottom = art::ampKnob (a, 100, 100, 20, 0.5f);
    test::check (std::abs (bottom - (100 + 20 * 1.3f)) < 1.0e-4f, "an amp knob says where its bottom is: " + juce::String (bottom));
    test::check (! a.isEmpty() && a.getBounds().contains (juce::Rectangle<float> (80, 80, 40, 40)), "and draws round its centre");
    test::check (std::abs (art::knobAngle (0.0f) + 135.0f) < 1.0e-4f && std::abs (art::knobAngle (1.0f) - 135.0f) < 1.0e-4f, "knob angles");
    const auto at = art::polar (0, 0, 10, 90);
    test::check (std::abs (at.x - 10) < 1.0e-4f && std::abs (at.y) < 1.0e-4f, "angles go clockwise from up");
});

//==============================================================================
namespace
{
    /** Every part of the kit on one card, in two colours, dark and glowing. */
    struct ArtCard : juce::Component
    {
        std::vector<std::pair<art::LineArt, float>> parts;          // art, level
        ArtCard()
        {
            setSize (1100, 520);
            for (int row = 0; row < 2; ++row)
            {
                const auto c = row == 0 ? style::red() : style::driveColour();
                const float lv = row == 0 ? 0.7f : 0.0f, y = 120.0f + (float) row * 340.0f;
                art::LineArt a;
                a.setColour (c);
                float x = 90;
                for (float v : { 0.0f, 0.38f, 0.72f, 1.0f })
                {
                    const float b = art::ampKnob (a, x, y, 26, v, false, row == 1);
                    art::caption (a, x, b + 26, "Gain", style::ink (c, lv));
                    x += 100;
                }
                const float b = art::ampKnob (a, x, y, 26, 0.3f, true);
                art::caption (a, x, b + 26, "Resonance", style::ink (c, lv));
                art::led (a, 560, y - 40, true, 6, lv);
                art::led (a, 600, y - 40, false);
                art::miniToggle (a, 660, y - 30, true);
                art::miniToggle (a, 700, y - 30, false);
                art::jack (a, 760, y - 40);
                art::screw (a, 800, y - 40);
                art::grip (a, 850, y - 40);
                art::lineBox (a, { 540, y, 180, 44 }, 12, row == 0);
                art::lineSlider (a, { 740, y, 240, 44 }, row == 0 ? 0.62f : 0.0f, "-12.0", "dB");
                art::fadingLine (a, 540, 1000, y + 80);
                art::fadingLineDown (a, 1030, y - 80, y + 80);
                art::field (a, { 40, y + 100, 980, 120 }, [y] (float px, float py) { return art::sdRoundRect (px, py, { 44, y + 104, 972, 112 }, 16); },
                            { art::Feature::circle ({ 300, y + 160 }, 20), art::Feature::box ({ 600, y + 140, 160, 40 }, 10) });
                art::valueText (a, 1040, y + 140, "3.8", "", 15, juce::Justification::right);
                a.setTransform (juce::AffineTransform::scale (art::kMockupUnit));
                parts.emplace_back (std::move (a), lv);
            }
        }
        void paint (juce::Graphics& g) override
        {
            style::paintBackdrop (g, getLocalBounds().toFloat());
            for (auto& [a, lv] : parts) a.paint (g, lv);
        }
    };

    test::ViewShot card ("art_card", {}, [] (StGuitarProcessor&) { return std::make_unique<ArtCard>(); }, 4);
}
