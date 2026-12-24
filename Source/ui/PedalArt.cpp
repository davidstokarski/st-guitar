#include "PedalArt.h"

namespace stg
{

namespace
{
    /** What a pedal shows: its name and the line under it, its knobs (parameter, caption, tooltip). */
    struct Spec
    {
        const char* name;
        const char* sub;
        struct Knob { const juce::String* id; const char* caption; const char* tooltip; };
        std::vector<Knob> knobs;
    };

    const Spec& specOf (PedalId p)
    {
        static const std::array<Spec, (size_t) PedalId::count> all { {
            { "Drive", "Tight boost",
              { { &ids::driveDrive, "Drive", "Drive: how hard the pedal pushes into its clipping" },
                { &ids::driveLevel, "Level", "Level: how loud the pedal sends it on (about as loud as it came in at noon, with little drive)" },
                { &ids::driveTone, "Tone", "Tone: darker to the left, brighter to the right" } } },
            { "Growl", "Low dirt",
              { { &ids::growlAmount, "Growl", "Growl: how much of the wall of low dirt goes under the guitar" },
                { &ids::growlLevel, "Level", "Level: how loud the pedal sends it on (5 = as it is)" } } },
            { "Chug", "Tight attack",
              { { &ids::chugAmount, "Chug", "Chug: how long the lows stay out of the way after each pick" },
                { &ids::chugFreq, "Freq", "Frequency: what is below it makes way for the pick" } } },
            { "Transpose", "Whole guitar",
              { { &ids::transposeSemitones, "Semitones", "Semitones: moves the whole guitar up or down (0 = untouched)" } } },
            { "Thicken", "Octave below",
              { { &ids::thickenAmount, "Thicken", "Thicken: from the guitar alone to the octave below it alone" },
                { &ids::thickenCut, "High cut", "High cut: takes the top off the octave below" } } },
            { "Bend", "Pitch treadle",
              { { &ids::bendRange, "Range", "Range: how far the pitch goes with the toe all the way down (semitones)" },
                { &ids::bendPosition, "", "Treadle: drag up to press the toe down; automate it or map it to a foot controller in your host" } } },
            { "Squeeze", "Fast compressor",
              { { &ids::squeezeInput, "Input", "Input: how hard the guitar goes into the compressor (its threshold stands still)" },
                { &ids::squeezeOutput, "Output", "Output: brings the level back (4 dB a step)" },
                { &ids::squeezeDry, "Dry", "Dry: the guitar as it came in, mixed under the squeezed one" },
                { &ids::squeezeAttack, "Attack", "Attack: how fast it grabs; to the left even the pick is caught, to the right the pick gets through" },
                { &ids::squeezeRatio, "Ratio", "Ratio: how firmly it holds, 4:1 to 20:1" },
                { &ids::squeezeRelease, "Release", "Release: how fast it lets go" } } },
            { "Ember", "Soft overdrive",
              { { &ids::softGain, "Gain", "Gain: from almost clean to a warm, open breakup that follows how hard you play" },
                { &ids::softTone, "Tone", "Tone: darker to the left, more open to the right" },
                { &ids::softVolume, "Volume", "Volume: how loud the pedal sends it on (5 = about as loud as it came in); all the way up it pushes the amp" } } },
            { "Swirl", "Phaser",
              { { &ids::phaserSpeed, "Speed", "Speed: from one slow turn in many seconds to a fast warble" },
                { &ids::phaserFeedback, "Edge", "Edge: off is round and soft, on sings more" } } } } };
        return all[(size_t) juce::jlimit (0, (int) PedalId::count - 1, (int) p)];
    }

    /** A sine across a box: `periods` of it, cut off at `clip` of its height. */
    juce::Path wave (juce::Rectangle<float> box, float periods, float clip = 1.0f)
    {
        juce::Path p;
        for (int i = 0; i <= 72; ++i)
        {
            const float t = (float) i / 72.0f;
            const float y = juce::jlimit (-clip, clip, std::sin (t * periods * juce::MathConstants<float>::twoPi)) / clip;
            const juce::Point<float> at (box.getX() + t * box.getWidth(), box.getCentreY() - y * box.getHeight() * 0.5f);
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        return p;
    }

    /** A small picture of what the pedal does to the sound. */
    void motif (art::LineArt& a, PedalId p, juce::Rectangle<float> box)
    {
        switch (p)
        {
            case PedalId::growl:            // a wave driven flat, the one it was behind it
                a.line (wave (box.reduced (0.0f, 3.0f), 2.0f, 0.3f), 0.85f);
                a.line (wave (box, 2.0f), 0.3f);
                break;
            case PedalId::chug:             // the lows are cut, and come back
            {
                for (int i = 0; i < 4; ++i)
                {
                    const float drop = 1.0f - (float) i / 3.6f, x0 = box.getX(), y0 = box.getY() + 3.0f, y1 = y0 + drop * (box.getHeight() - 3.0f);
                    juce::Path c;
                    c.startNewSubPath (x0, y1);
                    c.cubicTo (x0 + box.getWidth() * 0.26f, y1, x0 + box.getWidth() * 0.3f, y0, x0 + box.getWidth() * 0.56f, y0);
                    c.lineTo (box.getRight(), y0);
                    a.line (c, i == 0 ? 0.85f : 0.4f - 0.09f * (float) i);
                }
                break;
            }
            case PedalId::thicken:          // the guitar and the octave below
                a.line (wave (box, 1.5f), 0.85f);
                a.line (wave (box.reduced (0.0f, 6.0f), 3.0f), 0.34f);
                break;
            case PedalId::drive: case PedalId::transpose: case PedalId::bend: case PedalId::squeeze: case PedalId::soft: case PedalId::phaser: case PedalId::count: default: break;
        }
    }

    /** The treadle (Bend): `v` 0 = heel down, 1 = toe down. Seen from above and in front, so what is lifted sits higher;
        only up and down. `well`: the frame it stands in. */
    void treadle (art::LineArt& a, juce::Rectangle<float> well, float v, const juce::Path& name)
    {
        const float toe = (1.0f - v) * 22.0f, heel = v * 24.0f;
        const float yt = well.getY() + 12.0f - toe, yb = well.getBottom() - 20.0f - heel;
        const float lt = well.getX() + 9.0f - (1.0f - v) * 3.0f, lb = well.getX() + 9.0f - v * 3.0f;
        const float rt = well.getRight() - 9.0f + (1.0f - v) * 3.0f, rb = well.getRight() - 9.0f + v * 3.0f;
        const float side = 10.0f;
        auto plate = [] (float x0t, float x1t, float y0, float x0b, float x1b, float y1, float r)
        {
            juce::Path p;
            p.startNewSubPath (x0t, y0);
            p.lineTo (x1t, y0);
            p.lineTo (x1b, y1);
            p.lineTo (x0b, y1);
            p.closeSubPath();
            return p.createPathWithRoundedCorners (r);
        };
        // its side under the edge nearest to us (only what shows below the plate is drawn), and the plate
        constexpr float pi = juce::MathConstants<float>::pi, round = 9.0f;
        juce::Path under;
        under.startNewSubPath (lb + 0.5f, yb - round);
        under.lineTo (lb + 0.5f, yb + side - round);
        under.addCentredArc (lb + 0.5f + round, yb + side - round, round, round, 0.0f, 1.5f * pi, pi);
        under.lineTo (rb - 0.5f - round, yb + side);
        under.addCentredArc (rb - 0.5f - round, yb + side - round, round, round, 0.0f, pi, 0.5f * pi);
        under.lineTo (rb - 0.5f, yb - round);
        const auto top = plate (lt, rt, yt, lb, rb, yb, 11.0f);
        auto lip = under;
        lip.closeSubPath();
        a.fill (lip, style::hardwareBox());
        a.line (under, 0.6f);
        a.fill (top, style::hardwareFace());
        a.halo (top, 0.3f, 3.0f, 3.0f);
        a.line (top, 0.95f);
        a.line (plate (lt + 4.0f, rt - 4.0f, yt + 4.0f, lb + 4.0f, rb - 4.0f, yb - 4.0f, 8.0f), 0.3f);
        // the ribs of its rubber, room for the name in the middle
        constexpr int ribs = 21;
        for (int i = 1; i < ribs; ++i)
        {
            const float t = (float) i / (float) ribs, y = yt + t * (yb - yt), l = lt + t * (lb - lt) + 14.0f, r = rt + t * (rb - rt) - 14.0f;
            if (std::abs (t - 0.5f) < 0.12f) continue;
            a.line (art::segment (l, y, r, y), 0.34f);
            a.line (art::segment (l, y + 3.0f, r, y + 3.0f), 0.16f);
        }
        auto moved = name;
        moved.applyTransform (juce::AffineTransform::translation (0.5f * well.getWidth() + well.getX(), 0.5f * (yt + yb)));
        a.halo (moved, 0.35f, 3.0f, 2.5f);
        a.line (moved, 1.0f);
    }

    /** The front band of the enclosure, open at the top (closed: its outline). */
    juce::Path frontBand (float w, float h, float r, float z, bool closed)
    {
        constexpr float pi = juce::MathConstants<float>::pi;
        juce::Path p;
        p.startNewSubPath (0.0f, h - r);
        p.lineTo (0.0f, h - r + z);
        p.addCentredArc (r, h - r + z, r, r, 0.0f, -0.5f * pi, -pi);
        p.lineTo (w - r, h + z);
        p.addCentredArc (w - r, h - r + z, r, r, 0.0f, pi, 0.5f * pi);
        p.lineTo (w, h - r);
        if (closed) p.closeSubPath();
        return p;
    }
}

float PedalUnit::widthOf (PedalId p) noexcept { return p == PedalId::drive ? 280.0f : p == PedalId::bend || p == PedalId::soft ? 236.0f : p == PedalId::squeeze ? 232.0f : 180.0f; }

juce::Point<float> PedalUnit::lampAt() const noexcept
{
    return pedal == PedalId::bend ? juce::Point<float> (width * 0.5f, 74.0f) : juce::Point<float> (width * 0.5f, pedal == PedalId::squeeze ? 233.0f : 238.0f);
}

juce::Point<float> PedalUnit::footswitchAt() const noexcept
{
    return pedal == PedalId::bend ? juce::Point<float> (width * 0.5f + 62.0f, 74.0f) : juce::Point<float> (width * 0.5f, 400.0f);
}

PedalUnit::PedalUnit (StGuitarProcessor& p, PedalId id)
    : Hardware (p, style::pedalColour (id), pedalPart (id)), pedal (id), width (widthOf (id))
{
    setSwitch (pedalSwitch (id));
    build();
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip (juce::String (pedalName (id)) + ": drag it along the board to change the order; double-click to turn it on or off; right-click to take it off");
}

HardwareControl& PedalUnit::addKnob (const juce::String& id, float x, float y, float r, const char* caption, const juce::String& tooltip, float captionY)
{
    auto& c = addControl (id, HardwareControl::Kind::knob, juce::Rectangle<float> (2.9f * r, 2.9f * r).withCentre ({ x, y + 0.1f * r }), tooltip);
    c.drawValue = [x, y, r] (art::LineArt& la, float v) { hw::knob (la, x, y, r, v); };
    feats.push_back (art::Feature::circle ({ x, y + 4.0f }, r * 1.62f));
    if (*caption != 0) addCaption (c, caption, x, captionY > 0.0f ? captionY : y + r * 1.6f + 17.0f);
    return c;
}

void PedalUnit::addCaption (HardwareControl& c, const char* caption, float x, float baseline)
{
    ink.add (hw::upper (caption), x, baseline, hw::captionFont());
    feats.push_back (hw::roundCaption (caption, x, baseline));
    if (c.getKind() == HardwareControl::Kind::knob) c.showValueAt ({ x, baseline }, hw::captionSize, hw::captionWidth (caption));
}

void PedalUnit::fire (float x, float floor)
{
    // three tongues, each in nested lines that fade inwards; the middle one stands in front
    auto& a = body;
    auto tongue = [&] (float cx, float w, float h, float lean)
    {
        juce::Path p;
        p.startNewSubPath (cx, floor);
        p.cubicTo (cx - w * 0.75f, floor, cx - w * 0.62f, floor - h * 0.40f, cx - w * 0.22f + lean * 0.3f, floor - h * 0.58f);
        p.cubicTo (cx - w * 0.02f + lean * 0.5f, floor - h * 0.70f, cx + lean * 0.4f, floor - h * 0.84f, cx + lean, floor - h);
        p.cubicTo (cx + w * 0.16f + lean, floor - h * 0.80f, cx + w * 0.66f, floor - h * 0.58f, cx + w * 0.52f, floor - h * 0.26f);
        p.cubicTo (cx + w * 0.44f, floor - h * 0.08f, cx + w * 0.24f, floor, cx, floor);
        p.closeSubPath();
        return p;
    };
    // (what stands in front hides what is behind it: lines have no other way to do that)
    auto outside = [] (const juce::Path& p, auto&& hidden)
    {
        juce::Path shown;
        bool drawing = false;
        juce::PathFlatteningIterator it (p, {}, 0.05f);
        while (it.next())
        {
            const int steps = juce::jmax (1, (int) std::ceil (juce::Point<float> (it.x1, it.y1).getDistanceFrom ({ it.x2, it.y2 }) / 0.5f));
            for (int k = 0; k <= steps; ++k)
            {
                const float t = (float) k / (float) steps;
                const juce::Point<float> q (it.x1 + t * (it.x2 - it.x1), it.y1 + t * (it.y2 - it.y1));
                if (hidden (q)) { drawing = false; continue; }
                if (drawing) shown.lineTo (q); else shown.startNewSubPath (q);
                drawing = true;
            }
        }
        return shown;
    };
    const auto lamp = lampAt();
    const auto middle = tongue (x, 50.0f, 82.0f, 5.0f);
    const auto behind = [&middle] (juce::Point<float> q) { return middle.contains (q); };
    const auto atLamp = [lamp] (juce::Point<float> q) { return q.getDistanceFrom (lamp) < 10.5f; };
    for (auto [dx, w, h, lean] : { std::array<float, 4> { -27.0f, 30.0f, 50.0f, -7.0f }, std::array<float, 4> { 28.0f, 28.0f, 44.0f, 8.0f }, std::array<float, 4> { 0.0f, 50.0f, 82.0f, 5.0f } })
        for (int i = 0; i < 5; ++i)
        {
            const float k = 1.0f - 0.17f * (float) i;
            const auto whole = tongue (x + dx, w * k, h * k * (1.0f - 0.03f * (float) i), lean * k);
            const auto p = juce::exactlyEqual (dx, 0.0f) ? (i == 0 ? whole : outside (whole, atLamp)) : outside (whole, behind);
            if (i == 0) a.halo (p, 0.45f, 4.0f, 3.0f);
            a.line (p, i == 0 ? 0.95f : 0.62f - 0.11f * (float) i);
        }
    // what flies up from it, and the coals it stands on
    for (auto [dx, dy, r] : { std::array<float, 3> { -34.0f, 66.0f, 1.3f }, std::array<float, 3> { -19.0f, 86.0f, 1.0f }, std::array<float, 3> { -48.0f, 46.0f, 1.0f },
                              std::array<float, 3> { 24.0f, 82.0f, 1.5f }, std::array<float, 3> { 40.0f, 62.0f, 1.0f }, std::array<float, 3> { 54.0f, 40.0f, 1.2f }, std::array<float, 3> { -57.0f, 72.0f, 0.8f }, std::array<float, 3> { 58.0f, 80.0f, 0.8f } })
    {
        const auto spark = art::circle (x + dx, floor - dy, r);
        a.halo (spark, 0.6f, 3.0f, 2.0f);
        a.line (spark, 0.9f);
    }
    for (int i = 0; i < 3; ++i)
        a.line (art::segment (x - 52.0f + 9.0f * (float) i, floor + 5.0f + 4.0f * (float) i, x + 52.0f - 9.0f * (float) i, floor + 5.0f + 4.0f * (float) i), 0.6f - 0.18f * (float) i);
    feats.push_back (art::Feature::box ({ x - 60.0f, floor - 92.0f, 120.0f, 110.0f }, 40.0f));
}

juce::Point<float> PedalUnit::whirlPoint (int arm, float along) const noexcept
{
    return art::polar (whirlEye().x, whirlEye().y, whirlFrom + (whirlTo - whirlFrom) * std::pow (along, 2.4f), 360.0f * (float) arm / (float) whirlArms + 250.0f * along);
}

void PedalUnit::whirl()
{
    // arms that turn round the knob, each a little further on
    for (int i = 0; i < whirlArms; ++i)
    {
        juce::Path p;
        p.startNewSubPath (whirlPoint (i, 0.0f));
        for (int k = 1; k <= 60; ++k) p.lineTo (whirlPoint (i, (float) k / 60.0f));
        body.line (p, i % 2 == 0 ? 0.62f : 0.36f);
    }
    feats.push_back (art::Feature::circle (whirlEye(), whirlTo + 3.0f));
}

void PedalUnit::footswitch (float fx, float fy, const juce::String& tooltip)
{
    // its nut, then the switch standing out of it (the Bend's is a small one)
    auto& a = body;
    const float k = pedal == PedalId::bend ? 0.72f : 1.0f, r = 15.0f * k, z = 6.0f * k;
    a.line (art::hexagon (fx, fy, 27.0f * k), 0.6f);
    a.line (art::hexagon (fx, fy, 22.0f * k), 0.3f);
    a.line (art::arc (fx, fy, r, -90.0f, 90.0f), 0.55f);
    a.line (art::segment (fx - r, fy, fx - r, fy + z), 0.55f);
    a.line (art::segment (fx + r, fy, fx + r, fy + z), 0.55f);
    for (int an = -75; an <= 75; an += 15)
    {
        const auto p0 = art::polar (fx, fy, r, (float) an), p1 = art::polar (fx, fy + z, r, (float) an);
        a.line (art::segment (p0.x, p0.y, p1.x, p1.y), 0.24f);
    }
    a.fill (art::circle (fx, fy + z, r), style::hardwareFace());
    a.line (art::circle (fx, fy + z, r), 0.95f);
    a.line (art::circle (fx, fy + z, r * 0.667f), 0.4f);
    a.line (art::circle (fx, fy + z, r * 0.333f), 0.22f);
    feats.push_back (art::Feature::circle ({ fx, fy + 3.0f * k }, 34.0f * k));
    addControl (pedalSwitch (pedal), HardwareControl::Kind::toggle,
                { fx - 28.0f * k, fy - 28.0f * k, 56.0f * k, 60.0f * k }, tooltip);
}

void PedalUnit::build()
{
    const auto& spec = specOf (pedal);
    const float w = width, h = height, r = radius, z = front, cx = w * 0.5f;
    auto& a = body;
    a.clear();
    ink.clear();
    feats.clear();
    auto engrave = [this] (float x, float y, const juce::String& t, float size, float tracking = 0.16f)
    {
        ink.add (hw::upper (t), x, y, hw::engraved (size, tracking));
    };

    // the enclosure: its top, and its front side showing below
    const auto band = frontBand (w, h, r, z, true);
    a.fill (band, style::hardwareBox());
    a.halo (band);
    const auto top = art::roundedBox ({ 0.0f, 0.0f, w, h }, r);
    a.fill (top, style::hardwareFace());
    a.halo (top);
    a.line (frontBand (w, h, r, z, false), 0.7f);
    a.line (art::segment (r * 0.5f, h + 6.0f, w - r * 0.5f, h + 6.0f), 0.3f);
    a.line (art::segment (r * 0.5f, h + 12.0f, w - r * 0.5f, h + 12.0f), 0.16f);
    a.line (top, 0.95f);
    a.line (art::roundedBox ({ 3.5f, 3.5f, w - 7.0f, h - 7.0f }, r - 3.5f), 0.3f);

    // jacks on top: in, power, out
    const float jacks = juce::jmin (80.0f, cx - 44.0f);
    for (auto [x, t] : { std::pair<float, const char*> { cx - jacks, "In" }, { cx + jacks, "Out" } })
    {
        const auto box = art::roundedBox ({ x - 13.0f, -14.0f, 26.0f, 16.0f }, 3.0f);
        a.fill (box, style::hardwareBox());
        a.line (box, 0.7f);
        art::jack (a, x, -14.0f, 7.0f);
        engrave (x, 23.0f, t, 10.5f, 0.1f);
    }
    a.line (art::roundedBox ({ cx - 9.0f, -10.0f, 18.0f, 12.0f }, 2.5f), 0.6f);
    a.line (art::circle (cx, -6.0f, 3.0f), 0.6f);
    engrave (cx, 23.0f, "9V", 10.5f, 0.1f);

    // the lamp (its light is drawn live: it eases with the switch)
    const auto lamp = lampAt();
    art::led (a, lamp.x, lamp.y, false, 5.5f);
    feats.push_back (art::Feature::circle (lamp, 16.0f));

    // the name in outlined letters as large as the pedal allows (40 at most)
    const auto nameFont = [] (float size) { return art::font (size, st::fonts::Weight::bold, 0.12f); };
    const auto nameText = hw::upper (spec.name);
    const float nameSize = juce::jmin (40.0f, 40.0f * (w - 42.0f) / juce::GlyphArrangement::getStringWidth (nameFont (40.0f), nameText));
    const juce::String switchTip = "Footswitch: turns the " + juce::String (spec.name) + " on or off";
    const auto& knobs = spec.knobs;

    if (pedal == PedalId::bend)
    {
        addKnob (*knobs[0].id, cx - 62.0f, 74.0f, 19.0f, knobs[0].caption, knobs[0].tooltip);
        footswitch (footswitchAt().x, footswitchAt().y, switchTip);
        const juce::Rectangle<float> well (26.0f, 158.0f, w - 52.0f, 276.0f);
        a.fill (art::roundedBox (well, 13.0f), style::well());
        a.line (art::roundedBox (well, 13.0f), 0.6f);
        const float size = juce::jmin (34.0f, nameSize);
        const auto name = hw::textOutline (nameText, 0.0f, size * 0.36f, nameFont (size), juce::Justification::horizontallyCentred);
        auto& c = addControl (*knobs[1].id, HardwareControl::Kind::knob, well.expanded (0.0f, 14.0f).withBottom (well.getBottom()), knobs[1].tooltip);
        c.drawValue = [well, name] (art::LineArt& la, float v) { treadle (la, well, v, name); };
        c.showValueAt ({ cx, well.getBottom() - 5.0f }, hw::captionSize);
        engrave (cx, 454.0f, spec.sub, 11.0f, 0.2f);
        feats.push_back (art::Feature::box (well.expanded (4.0f, 16.0f), 16.0f));
        feats.push_back (art::Feature::box ({ cx - 70.0f, 444.0f, 140.0f, 14.0f }, 7.0f));
    }
    else
    {
        if (pedal == PedalId::drive)                    // left, right, and the smaller one between them
        {
            addKnob (*knobs[0].id, cx - 74.0f, 102.0f, 29.0f, knobs[0].caption, knobs[0].tooltip);
            addKnob (*knobs[1].id, cx + 74.0f, 102.0f, 29.0f, knobs[1].caption, knobs[1].tooltip);
            addKnob (*knobs[2].id, cx, 160.0f, 23.0f, knobs[2].caption, knobs[2].tooltip);
        }
        else if (pedal == PedalId::transpose)           // one big knob, its semitones always in figures
        {
            const float ky = 96.0f, kr = 35.0f, figures = 188.0f;
            auto& c = addKnob (*knobs[0].id, cx, ky, kr, "", knobs[0].tooltip);
            c.drawValue = [cx, ky, kr, figures, &param = c.getParameter()] (art::LineArt& la, float v)
            {
                hw::knob (la, cx, ky, kr, v);
                const int semitones = juce::roundToInt (param.convertFrom0to1 (v));
                const auto text = (semitones > 0 ? "+" : semitones < 0 ? juce::String::charToString ((juce::juce_wchar) 0x2212) : juce::String()) + juce::String (std::abs (semitones));
                la.line (hw::textOutline (text, cx, figures, art::font (32.0f, st::fonts::Weight::bold, 0.04f), juce::Justification::horizontallyCentred), 1.0f);
            };
            c.setArtArea ({ cx - 58.0f, ky - 56.0f, 116.0f, figures + 6.0f - ky + 56.0f });
            c.entryArea = { cx - 36.0f, figures - 26.0f, 72.0f, 30.0f };
            ink.add (hw::upper (knobs[0].caption), cx, 208.0f, hw::captionFont());
            feats.push_back (art::Feature::box ({ cx - 48.0f, 160.0f, 96.0f, 52.0f }, 14.0f));
        }
        else if (pedal == PedalId::squeeze)             // two that set the level, three that set how it squeezes, the dry one between
        {
            const std::array<std::array<float, 3>, 6> at { { { -63.0f, 82.0f, 22.5f }, { 63.0f, 82.0f, 22.5f }, { 0.0f, 78.0f, 14.5f },
                                                             { -64.0f, 165.0f, 16.0f }, { 0.0f, 165.0f, 16.0f }, { 64.0f, 165.0f, 16.0f } } };
            for (size_t i = 0; i < at.size(); ++i)
                addKnob (*knobs[i].id, cx + at[i][0], at[i][1], at[i][2], knobs[i].caption, knobs[i].tooltip);
            for (int i = 0; i < (int) reductionSteps.size(); ++i)
            {
                const auto l = reductionLight (i);
                a.line (art::circle (l.x, l.y, 3.4f), 0.7f);
                a.line (art::circle (l.x, l.y, 1.7f), 0.3f);
            }
            const auto first = reductionLight (0), last = reductionLight ((int) reductionSteps.size() - 1);
            engrave (first.x - 15.0f, first.y + 3.8f, "1", 10.5f, 0.0f);
            engrave (last.x + 17.0f, last.y + 3.8f, "20", 10.5f, 0.0f);
            feats.push_back (art::Feature::box ({ first.x - 24.0f, first.y - 9.0f, last.x - first.x + 48.0f, 18.0f }, 9.0f));
        }
        else if (pedal == PedalId::soft)                // three in a row, a fire under them, the lamp in its heart
        {
            for (int i = 0; i < 3; ++i) addKnob (*knobs[(size_t) i].id, cx + 70.0f * (float) (i - 1), 82.0f, 21.5f, knobs[(size_t) i].caption, knobs[(size_t) i].tooltip);
            fire (cx, 262.0f);
        }
        else if (pedal == PedalId::phaser)              // one large knob in a whirl, its switch and the lamp under it
        {
            const auto eye = whirlEye();
            whirl();
            addKnob (*knobs[0].id, eye.x, eye.y, 29.0f, knobs[0].caption, knobs[0].tooltip, 200.0f);
            const juce::Point<float> toggle (cx + 48.0f, lamp.y - 3.0f);
            auto& t = addControl (*knobs[1].id, HardwareControl::Kind::toggle, { toggle.x - 20.0f, toggle.y - 18.0f, 40.0f, 50.0f }, knobs[1].tooltip);
            addCaption (t, knobs[1].caption, toggle.x, toggle.y + 28.0f);
            t.drawValue = [toggle] (art::LineArt& la, float v) { art::miniToggle (la, toggle.x, toggle.y, v >= 0.5f); };
            feats.push_back (art::Feature::circle (toggle, 20.0f));
        }
        else                                            // two knobs, what the pedal does under them
        {
            addKnob (*knobs[0].id, cx - 39.0f, 98.0f, 24.5f, knobs[0].caption, knobs[0].tooltip);
            addKnob (*knobs[1].id, cx + 39.0f, 98.0f, 24.5f, knobs[1].caption, knobs[1].tooltip);
            const juce::Rectangle<float> picture (cx - 34.0f, 184.0f, 68.0f, 26.0f);
            motif (a, pedal, picture);
            feats.push_back (art::Feature::box (picture.expanded (14.0f, 10.0f), 14.0f));
        }

        // the name, glowing a little, and the line under it
        const float ny = 318.0f;
        const auto name = hw::textOutline (nameText, cx, ny, nameFont (nameSize), juce::Justification::horizontallyCentred);
        a.halo (name, 0.35f, 3.0f, 2.5f);
        a.line (name, 1.0f);
        engrave (cx, ny + 24.0f, spec.sub, 11.0f, 0.2f);
        feats.push_back (art::Feature::box ({ 22.0f, ny - 40.0f, w - 44.0f, 72.0f }, 24.0f));
        footswitch (footswitchAt().x, footswitchAt().y, switchTip);
    }

    // behind it all, lines from the edge in to the controls
    feats.push_back (art::Feature::box ({ cx - jacks - 30.0f, 8.0f, 2.0f * jacks + 60.0f, 22.0f }, 10.0f));
    const juce::Rectangle<float> inner (7.0f, 7.0f, w - 14.0f, h - 14.0f);
    art::field (a, { 0.0f, 0.0f, w, h }, [inner, r] (float x, float y) { return art::sdRoundRect (x, y, inner, r - 6.0f); }, feats, 9, 0.26f, 0.15f);

    finish();
}

juce::Point<float> PedalUnit::reductionLight (int i) const noexcept
{
    return { width * 0.5f + ((float) i - 0.5f * (float) (reductionSteps.size() - 1)) * 15.0f, 261.0f };
}

void PedalUnit::tick (double dt)
{
    Hardware::tick (dt);
    if (pedal == PedalId::phaser)
    {
        // (they rest while there is nothing to hear)
        const float now = proc.getEngine().phaser.getSweep();
        if (glow() < 0.01f || std::abs (now - sweep) < 0.002f) return;
        sweep = now;
        repaint (juce::Rectangle<float> (2.0f, 2.0f).withCentre (whirlEye()).expanded (whirlTo + 12.0f).transformedBy (toLocal()).getSmallestIntegerContainer());
    }
    if (pedal != PedalId::squeeze) return;
    const float target = switchedOn() ? proc.getEngine().squeeze.getGainReductionDb() : 0.0f;
    reduction.setTarget (target);
    reduction.tick (dt, target > reduction.current ? 60.0f : 14.0f);
    if (std::abs (reduction.current - paintedReduction) < 0.05f) return;
    paintedReduction = reduction.current;
    const auto first = reductionLight (0), last = reductionLight ((int) reductionSteps.size() - 1);
    repaint (juce::Rectangle<float> (first, last).expanded (20.0f).transformedBy (toLocal()).getSmallestIntegerContainer());
}

void PedalUnit::paintLive (juce::Graphics& g)
{
    if (pedal == PedalId::squeeze)
    {
        const float k = std::sqrt (std::abs (toLocal().getDeterminant()));
        for (int i = 0; i < (int) reductionSteps.size(); ++i)
        {
            const float from = i == 0 ? 0.0f : reductionSteps[(size_t) i - 1], lit = juce::jlimit (0.0f, 1.0f, (reduction.current - from) / (reductionSteps[(size_t) i] - from));
            paintLampLight (g, reductionLight (i).transformedBy (toLocal()), 3.4f * k, colour, lit * onAmount.current, glow());
        }
    }
    const float u = std::sqrt (std::abs (toLocal().getDeterminant()));
    if (pedal == PedalId::phaser)
        for (int i = 0; i < whirlArms; ++i) paintLampLight (g, whirlPoint (i, 0.1f + 0.85f * sweep).transformedBy (toLocal()), 2.2f * u, colour, onAmount.current * juce::jmin (1.0f, 2.0f * glow()), glow());
    paintLampLight (g, lampAt().transformedBy (toLocal()), 5.5f * u, colour, onAmount.current, glow());
}

bool PedalUnit::hitTest (int x, int y)
{
    const auto p = juce::Point<float> ((float) x, (float) y).transformedBy (toLocal().inverted());
    return juce::Rectangle<float> (0.0f, -16.0f, width, height + front + 16.0f).contains (p);
}

void PedalUnit::mouseDown (const juce::MouseEvent& e)
{
    pressed = false;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
    pressed = true;
}

void PedalUnit::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed || getParentComponent() == nullptr) return;
    const float x = e.getEventRelativeTo (getParentComponent()).position.x;
    if (! lifted)
    {
        if (std::abs (e.getDistanceFromDragStartX()) < 4) return;
        if (onLift) onLift (x - (float) e.getDistanceFromDragStartX());
    }
    if (onDrag) onDrag (x);
}

void PedalUnit::mouseUp (const juce::MouseEvent&)
{
    if (! pressed) return;
    pressed = false;
    if (lifted && onDrop) onDrop();
}

} // namespace stg
