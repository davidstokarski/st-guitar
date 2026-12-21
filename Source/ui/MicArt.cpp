#include "MicArt.h"

namespace stg::art
{

namespace
{
    /** One stroke of a drawing: an outline (1.7 art units wide) or a fine line (`width` drawing units), or a dot. */
    struct Stroke
    {
        juce::Path path;
        bool outline = true, dot = false;
        float width = 1.0f, opacity = 1.0f;
    };

    juce::Path svg (const char* d) { return juce::Drawable::parseSVGPath (d); }

    void add (std::vector<Stroke>& s, const char* d) { s.push_back ({ svg (d), true, false, 1.0f, 1.0f }); }
    void fine (std::vector<Stroke>& s, juce::Path p, float width = 1.0f, float opacity = 0.5f) { s.push_back ({ std::move (p), false, false, width, opacity }); }
    void fine (std::vector<Stroke>& s, float x0, float y0, float x1, float y1, float width = 1.0f, float opacity = 0.5f) { fine (s, segment (x0, y0, x1, y1), width, opacity); }
    /** k - 1 lines across between two heights, `half` either side of the middle. */
    void rows (std::vector<Stroke>& s, float half, float y0, float y1, int k)
    {
        for (int i = 1; i < k; ++i) { const float y = y0 + (y1 - y0) * (float) i / (float) k; fine (s, -half, y, half, y); }
    }
    /** k - 1 lines down between the two sides. */
    void cols (std::vector<Stroke>& s, float half, float y0, float y1, int k)
    {
        for (int i = 1; i < k; ++i) { const float x = -half + 2.0f * half * (float) i / (float) k; fine (s, x, y0, x, y1); }
    }

    std::vector<Stroke> strokes (MicModel m)
    {
        std::vector<Stroke> s;
        switch (m)
        {
            case MicModel::ribbon121:                       // a plain slim block with a long window
                add (s, "M-9-41H9Q11-41 11-39V36Q11 38 9 38H-9Q-11 38-11 36V-39Q-11-41-9-41Z");
                fine (s, roundedBox ({ -6.5f, -34.0f, 13.0f, 38.0f }, 6.5f), 1.2f, 0.8f);
                for (float x : { -2.6f, 0.0f, 2.6f }) fine (s, x, -28.0f, x, -2.0f, 1.0f, 0.55f);
                fine (s, -11.0f, 12.0f, 11.0f, 12.0f, 1.5f, 1.0f);
                add (s, "M-4 38V42H4V38");
                break;
            case MicModel::dynamic421:                      // a long slotted head as wide as the body, a clip ring
                add (s, "M-6.5-41H6.5Q11.5-41 11.5-36V-6H-11.5V-36Q-11.5-41-6.5-41Z");
                rows (s, 11.5f, -38.0f, -8.0f, 8);
                fine (s, -11.5f, -6.0f, 11.5f, -6.0f, 1.4f, 1.0f);
                add (s, "M-11.5-6L-10 34Q-10 37-7 37H7Q10 37 10 34L11.5-6");
                fine (s, -10.8f, 8.0f, 10.8f, 8.0f);
                fine (s, -10.5f, 12.0f, 10.5f, 12.0f);
                add (s, "M-4 37V42H4V37");
                break;
            case MicModel::large87:                         // a broad basket that narrows upwards, one mark
                add (s, "M-14-41H14Q17-41 17.5-38L19-8H-19L-17.5-38Q-17-41-14-41Z");
                rows (s, 17.0f, -41.0f, -9.0f, 8);
                cols (s, 16.0f, -41.0f, -9.0f, 7);
                add (s, "M-17-8L-15 34Q-15 37-12 37H12Q15 37 15 34L17-8");
                fine (s, -16.6f, -2.0f, 16.6f, -2.0f);
                add (s, "M-5 37V42H5V37");
                s.push_back ({ circle (0.0f, 10.0f, 2.2f), false, true, 1.0f, 1.0f });
                break;
            case MicModel::small84:                         // a slim body, slots at the top
                add (s, "M-6-40H6Q8-40 8-38V34Q8 36 6 36H-6Q-8 36-8 34V-38Q-8-40-6-40Z");
                rows (s, 8.0f, -38.0f, -26.0f, 4);
                fine (s, -8.0f, -24.0f, 8.0f, -24.0f, 1.6f, 1.0f);
                fine (s, -8.0f, -18.0f, 8.0f, -18.0f);
                add (s, "M-4.5 36V42H4.5V36");
                break;
            case MicModel::dynamic57:                       // a stubby head on a tapered handle
            case MicModel::count:
            default:
                add (s, "M-10-41H10Q13-41 13-38V-24H-13V-38Q-13-41-10-41Z");
                cols (s, 12.0f, -41.0f, -31.0f, 8);
                fine (s, -13.0f, -31.0f, 13.0f, -31.0f, 1.4f, 1.0f);
                add (s, "M-13-24L-11-14L-8 34Q-8 37-5.5 37H5.5Q8 37 8 34L11-14L13-24");
                fine (s, -11.0f, -14.0f, 11.0f, -14.0f);
                add (s, "M-4 37V42H4V37");
                break;
        }
        return s;
    }

    juce::AffineTransform place (juce::Point<float> centre, float degrees, float scale)
    {
        return juce::AffineTransform::scale (scale).rotated (juce::degreesToRadians (degrees)).translated (centre);
    }
}

void micDrawing (LineArt& a, MicModel m, juce::Point<float> centre, float degrees, float scale, juce::Colour c, float lineScale)
{
    const auto t = place (centre, degrees, scale);
    for (auto& s : strokes (m))
    {
        auto p = s.path;
        p.applyTransform (t);
        if (s.dot) a.top (p, c.withMultipliedAlpha (s.opacity));
        else a.topStroke (p, c.withMultipliedAlpha (s.opacity), s.outline ? 1.7f * lineScale : s.width * scale);
    }
}

juce::Path micSilhouette (MicModel m, juce::Point<float> centre, float degrees, float scale)
{
    // the body's outline, a little wider than drawn (easy to catch)
    const float half = m == MicModel::large87 ? 19.0f : m == MicModel::small84 ? 8.0f : 13.0f;
    juce::Path p;
    p.addRoundedRectangle (-half - 4.0f, -45.0f, 2.0f * half + 8.0f, 91.0f, 6.0f);
    p.applyTransform (place (centre, degrees, scale));
    return p;
}

} // namespace stg::art
