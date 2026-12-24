#include "Harness.h"
#include <art/Kit.h>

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
