#include "PedalArt.h"

namespace stg
{

namespace
{
    /** What a pedal shows: its name, the line under it, and its knobs (parameter, caption, tooltip; left, right, middle). */
    struct Spec
    {
        const char* name;
        const char* sub;
        struct Knob { const juce::String* id; const char* caption; const char* tooltip; };
        Knob knobs[3];
        const char* footswitch;
    };

    const Spec& specOf (PedalId)
    {
        static const Spec drive { "Drive", "Tight boost",
                                  { { &ids::driveDrive, "Drive", "Drive: how hard the pedal pushes into its clipping" },
                                    { &ids::driveLevel, "Level", "Level: how loud the pedal sends it on (about as loud as it came in at noon, with little drive)" },
                                    { &ids::driveTone, "Tone", "Tone: darker to the left, brighter to the right" } },
                                  "Footswitch: turns the Drive on or off" };
        return drive;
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

PedalUnit::PedalUnit (StGuitarProcessor& p, PedalId id) : Hardware (p, style::pedalColour (id), pedalPart (id)), pedal (id)
{
    setSwitch (pedalSwitch (id));
    build();
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip (juce::String (pedalName (id)) + ": drag it along the board to change the order; right-click to take it off");
}

void PedalUnit::build()
{
    const auto& spec = specOf (pedal);
    const float w = width, h = height, r = radius, z = front, cx = w * 0.5f;
    auto& a = body;
    a.clear();
    ink.clear();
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
    for (auto [x, t] : { std::pair<float, const char*> { cx - 80.0f, "In" }, { cx + 80.0f, "Out" } })
    {
        const auto box = art::roundedBox ({ x - 13.0f, -14.0f, 26.0f, 16.0f }, 3.0f);
        a.fill (box, style::hardwareBox());
        a.line (box, 0.7f);
        art::jack (a, x, -14.0f, 7.0f);
        engrave (x, 22.0f, t, 8.0f);
    }
    a.line (art::roundedBox ({ cx - 9.0f, -10.0f, 18.0f, 12.0f }, 2.5f), 0.6f);
    a.line (art::circle (cx, -6.0f, 3.0f), 0.6f);
    engrave (cx, 22.0f, "9V", 8.0f);

    // the knobs: left, right, and the smaller one between them
    struct K { float x, y, r; };
    const K places[] = { { cx - 74.0f, 102.0f, 29.0f }, { cx + 74.0f, 102.0f, 29.0f }, { cx, 160.0f, 23.0f } };
    std::vector<art::Feature> feats;
    for (int i = 0; i < 3; ++i)
    {
        const auto [x, y, kr] = places[i];
        const auto& k = spec.knobs[i];
        const float captionY = y + kr * 1.6f + 16.0f;
        engrave (x, captionY, k.caption, 9.5f);
        auto area = juce::Rectangle<float> (2.9f * kr, 2.9f * kr).withCentre ({ x, y + 0.1f * kr });
        const float capW = juce::GlyphArrangement::getStringWidth (hw::engraved (9.5f), hw::upper (k.caption));
        area = area.getUnion ({ x - juce::jmax (kr * 1.2f, capW * 0.5f + 8.0f), captionY - 12.0f, juce::jmax (kr * 2.4f, capW + 16.0f), 17.0f });
        auto& c = addControl (*k.id, HardwareControl::Kind::knob, area, k.tooltip);
        c.drawValue = [kx = x, ky = y, kkr = kr] (art::LineArt& la, float v) { hw::knob (la, kx, ky, kkr, v); };
        c.showValueAt ({ x, captionY }, 9.5f, capW);
        c.entryArea = { x - 32.0f, captionY - 12.0f, 64.0f, 16.0f };
        feats.push_back (art::Feature::circle ({ x, y + 4.0f }, kr * 1.62f));
    }

    // the lamp (its light is drawn live: it eases with the switch)
    const auto lamp = lampAt();
    art::led (a, lamp.x, lamp.y, false, 5.5f);
    feats.push_back (art::Feature::circle (lamp, 16.0f));

    // the name in outlined letters, glowing a little, and the line under it
    const float ny = 318.0f;
    const auto name = hw::textOutline (hw::upper (spec.name), cx, ny, art::font (40.0f, st::fonts::Weight::bold, 0.12f), juce::Justification::horizontallyCentred);
    a.halo (name, 0.35f, 3.0f, 2.5f);
    a.line (name, 1.0f);
    engrave (cx, ny + 24.0f, spec.sub, 8.5f, 0.3f);
    feats.push_back (art::Feature::box ({ 22.0f, ny - 40.0f, w - 44.0f, 72.0f }, 24.0f));

    // the footswitch: its nut, then the switch standing out of it
    const auto fs = footswitchAt();
    const float fx = fs.x, fy = fs.y;
    a.line (art::hexagon (fx, fy, 27.0f), 0.6f);
    a.line (art::hexagon (fx, fy, 22.0f), 0.3f);
    a.line (art::arc (fx, fy, 15.0f, -90.0f, 90.0f), 0.55f);
    a.line (art::segment (fx - 15.0f, fy, fx - 15.0f, fy + 6.0f), 0.55f);
    a.line (art::segment (fx + 15.0f, fy, fx + 15.0f, fy + 6.0f), 0.55f);
    for (int an = -75; an <= 75; an += 15)
    {
        const auto p0 = art::polar (fx, fy, 15.0f, (float) an), p1 = art::polar (fx, fy + 6.0f, 15.0f, (float) an);
        a.line (art::segment (p0.x, p0.y, p1.x, p1.y), 0.24f);
    }
    a.fill (art::circle (fx, fy + 6.0f, 15.0f), style::hardwareFace());
    a.line (art::circle (fx, fy + 6.0f, 15.0f), 0.95f);
    a.line (art::circle (fx, fy + 6.0f, 10.0f), 0.4f);
    a.line (art::circle (fx, fy + 6.0f, 5.0f), 0.22f);
    feats.push_back (art::Feature::circle ({ fx, fy + 3.0f }, 34.0f));
    addControl (pedalSwitch (pedal), HardwareControl::Kind::toggle, { fx - 28.0f, fy - 28.0f, 56.0f, 60.0f }, spec.footswitch);

    // behind it all, lines from the edge in to the controls
    feats.push_back (art::Feature::box ({ cx - 110.0f, 8.0f, 220.0f, 22.0f }, 10.0f));
    const juce::Rectangle<float> inner (7.0f, 7.0f, w - 14.0f, h - 14.0f);
    art::field (a, { 0.0f, 0.0f, w, h }, [inner, r] (float x, float y) { return art::sdRoundRect (x, y, inner, r - 6.0f); }, feats, 9, 0.26f, 0.15f);

    finish();
}

void PedalUnit::paintLive (juce::Graphics& g)
{
    const float u = std::sqrt (std::abs (toLocal().getDeterminant()));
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
