#include "MicPanel.h"

namespace stg
{

namespace
{
    using namespace art;

    // the panel's places (pictures' units, from `side` in ui10.mjs), relative to its frame
    constexpr float kInset = 22.0f, kMenuY = 22.0f, kMenuH = 40.0f, kPowerW = 48.0f, kKnobR = 25.0f;
    constexpr float kRows[] = { 178.0f, 342.0f }, kCols[] = { 0.27f, 0.73f };
    constexpr float kRoomY = 508.0f, kPhaseY = 632.0f, kPhaseW = 118.0f;
    const char* const kDialIds[] = { "pos", "dist", "level", "pan" };
    const char* const kDialNames[] = { "Position", "Distance", "Level", "Pan" };

    juce::Path chevron (float cx, float cy)
    {
        juce::Path p;
        p.startNewSubPath (cx - 4.5f, cy - 2.2f);
        p.lineTo (cx, cy + 2.3f);
        p.lineTo (cx + 4.5f, cy - 2.2f);
        return p;
    }

    /** "−3.0 dB" -> "−3.0" and "dB"; "60 L" stays whole. */
    std::pair<juce::String, juce::String> splitUnit (const juce::String& t)
    {
        for (auto u : { "dB", "cm", "ms" })
            if (t.endsWith (juce::String (" ") + u)) return { t.dropLastCharacters ((int) std::strlen (u) + 1), u };
        return { t, {} };
    }

    /** A cab's name as it is shown: "4×12 Modern". */
    juce::String shownCab (const juce::String& name)
    {
        juce::String s;
        for (int i = 0; i < name.length(); ++i)
        {
            const auto ch = name[i];
            const bool between = ch == 'x' && i > 0 && i + 1 < name.length() && juce::CharacterFunctions::isDigit (name[i - 1]) && juce::CharacterFunctions::isDigit (name[i + 1]);
            s += between ? juce::String::charToString ((juce::juce_wchar) 0x00d7) : juce::String::charToString (ch);
        }
        return s;
    }

    /** The value then its unit, centred at x (as kit valueText, in a chosen ink). */
    void value (LineArt& a, float x, float baseline, const juce::String& text, juce::Colour ink, juce::Colour unitInk)
    {
        const auto [v, u] = splitUnit (text);
        const auto vf = font (15.0f, st::fonts::Weight::semibold), uf = font (15.0f, st::fonts::Weight::medium);
        const float space = juce::GlyphArrangement::getStringWidth (vf, " ");
        const float wv = juce::GlyphArrangement::getStringWidth (vf, v);
        const float wu = u.isEmpty() ? 0.0f : space + juce::GlyphArrangement::getStringWidth (uf, u);
        const float left = x - (wv + wu) * 0.5f;
        a.text (v, left, baseline, vf, ink);
        if (u.isNotEmpty()) a.text (u, left + wv + space, baseline, uf, unitInk);
    }

    /** Text cut to a width with an ellipsis. */
    juce::String fit (const juce::String& s, const juce::Font& f, float width)
    {
        if (juce::GlyphArrangement::getStringWidth (f, s) <= width) return s;
        auto t = s;
        while (t.isNotEmpty() && juce::GlyphArrangement::getStringWidth (f, t + "...") > width) t = t.dropLastCharacters (1);
        return t.trimEnd() + "...";
    }

    /** Clears rounded boxes (blurred) out of a mask, where text and controls sit over the lines behind. */
    LineArt::Mask clearing (std::vector<juce::Rectangle<float>> areas, juce::AffineTransform toLocal, float units)
    {
        return [boxes = std::move (areas), toLocal, units] (juce::Image& m, const juce::AffineTransform& toImage)
        {
            const auto t = toLocal.followedBy (toImage);
            juce::Image clear (juce::Image::ARGB, m.getWidth(), m.getHeight(), true);
            {
                juce::Graphics g (clear);
                g.setColour (juce::Colours::white);
                for (auto& b : boxes)
                {
                    juce::Path p;
                    p.addRoundedRectangle (b, 10.0f);
                    g.fillPath (p, t);
                }
            }
            blur (clear, 3.0f * units * std::sqrt (std::abs (toImage.getDeterminant())));
            juce::Image::BitmapData dm (m, juce::Image::BitmapData::readWrite), dc (clear, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < dm.height; ++y)
                for (int x = 0; x < dm.width; ++x)
                {
                    const auto c = dc.getPixelColour (x, y).getAlpha();
                    reinterpret_cast<juce::PixelARGB*> (dm.getPixelPointer (x, y))->setARGB ((juce::uint8) (255 - c), 255, 255, 255);
                }
        };
    }
}

//==============================================================================
float MicPanel::roomToFill (float dB) noexcept
{
    if (dB <= limits::roomOffDb + 0.05f) return 0.0f;
    const float a0 = std::pow (std::pow (10.0f, limits::roomOffDb / 20.0f), 0.7f);
    const float a = std::pow (std::pow (10.0f, dB / 20.0f), 0.7f);
    return juce::jlimit (0.0f, 1.0f, (a - a0) / (1.0f - a0));
}

float MicPanel::fillToRoom (float f) noexcept
{
    if (f <= 0.0f) return limits::roomOffDb;
    const float a0 = std::pow (std::pow (10.0f, limits::roomOffDb / 20.0f), 0.7f);
    const float a = std::pow (f * (1.0f - a0) + a0, 1.0f / 0.7f);
    return juce::jlimit (limits::roomOffDb, 0.0f, 20.0f * std::log10 (a));
}

//==============================================================================
MicPanel::MicPanel (StGuitarProcessor& p, ViewState& v, int s) : proc (p), view (v), side (s)
{
    setOpaque (false);
    const auto mic = proc.readMic (side);
    on.snap (mic.on ? 1.0f : 0.0f);
    setAlpha (0.42f + 0.58f * on.current);

    micMenu = &add (ids::mic (side, "model"), HotSpot::Kind::menu, "The microphone on this side's speaker, or an impulse response from a file");
    micMenu->onMenu = [this] { showMicMenu(); };
    power = &add (ids::mic (side, "on"), HotSpot::Kind::toggle, "Turns this side on or off");
    cabMenu = &add (ids::cab (side), HotSpot::Kind::menu, "The cab this side plays through");
    cabMenu->onMenu = [this] { showCabMenu(); };
    const char* tips[] = { "Where the microphone points: from the middle of the cap to the edge of the cone (or drag the mic on the cab)",
                           "How far the microphone is from the speaker",
                           "This side's level",
                           "Where this side sits between left and right" };
    for (int i = 0; i < 4; ++i)
        dials[(size_t) i] = &add (ids::mic (side, kDialIds[i]), HotSpot::Kind::knob, tips[i]);
    dials[2]->toDisplay = [] (float dB) { return levelToKnob (dB); };
    dials[2]->fromDisplay = [] (float k) { return knobToLevel (k); };
    roomSlider = &add (ids::mic (side, "room"), HotSpot::Kind::slider, "How much of this side goes to the room (Off at the left end)");
    roomSlider->toDisplay = [] (float dB) { return roomToFill (dB); };
    roomSlider->fromDisplay = [] (float f) { return fillToRoom (f); };
    phaseButton = &add (ids::mic (side, "phase"), HotSpot::Kind::toggle, "Turns this side's polarity over");
}

MicPanel::~MicPanel() = default;

HotSpot& MicPanel::add (const juce::String& id, HotSpot::Kind kind, const juce::String& tooltip)
{
    controls.push_back (std::make_unique<HotSpot> (proc.param (id), &proc.undoManager, kind, tooltip));
    auto& c = *controls.back();
    c.onChange = [this] { if (! toLocal.isIdentity()) refresh(); };
    addAndMakeVisible (c);
    return c;
}

HotSpot* MicPanel::getControl (const juce::String& paramId) const
{
    for (auto& c : controls)
        if (c->getParameter().getParameterID() == paramId) return c.get();
    return nullptr;
}

std::vector<MicPanel::Piece*> MicPanel::pieces()
{
    std::vector<Piece*> v { &frame, &lines, &menu, &cab, &room, &phase };
    for (auto& k : knobs) v.push_back (&k);
    return v;
}

void MicPanel::place (HotSpot& c, juce::Rectangle<float> r)
{
    c.setBounds (r.transformedBy (toLocal).getSmallestIntegerContainer());
}

void MicPanel::resized()
{
    toLocal = juce::AffineTransform::scale (kMockupUnit).translated (0.0f, (float) -ViewBase::top).translated ((float) -getX(), (float) -getY());
    for (auto* p : pieces()) p->key.clear();                 // built again for the place (the masks follow it)
    const auto f = frameFor (side);
    const float x = f.getX(), y = f.getY(), w = f.getWidth(), X = x + kInset, W = w - 2.0f * kInset;
    place (*micMenu, { X, y + kMenuY, W - kPowerW, kMenuH });
    place (*power, { X + W - kPowerW, y + kMenuY, kPowerW, kMenuH });
    place (*cabMenu, { X - 6.0f, y + 76.0f, W + 12.0f, 24.0f });
    for (int i = 0; i < 4; ++i)
    {
        const float kx = x + w * kCols[i % 2], ky = y + kRows[i / 2], fb = ky + kKnobR * 1.3f;
        const juce::Rectangle<float> area (kx - 46.0f, ky - kKnobR * 1.6f, 92.0f, fb + 30.0f - (ky - kKnobR * 1.6f));
        place (*dials[(size_t) i], area);
        const auto entry = juce::Rectangle<float> (kx - 40.0f, fb + 9.0f, 80.0f, 22.0f).transformedBy (toLocal).getSmallestIntegerContainer();
        dials[(size_t) i]->entryArea = entry - dials[(size_t) i]->getPosition();
    }
    const float ry = y + kRoomY;
    place (*roomSlider, { X, ry + 16.0f, W, 38.0f });
    roomSlider->travel = W * kMockupUnit;
    roomSlider->entryArea = roomSlider->getLocalBounds().withSizeKeepingCentre (juce::jmin (roomSlider->getWidth(), 90), juce::jmin (roomSlider->getHeight(), 22));
    place (*phaseButton, { x + w * 0.5f - kPhaseW * 0.5f, y + kPhaseY, kPhaseW, 34.0f });
    refresh();
}

//==============================================================================
void MicPanel::refresh()
{
    const auto mic = proc.readMic (side);
    const bool ir = proc.hasImpulseResponse (side), off = ! mic.on;
    colour = off ? style::textDim() : style::sideColour (mic.cab, ir);
    const auto ink = style::ink (colour, off ? 0.0f : 0.7f);
    const auto stamp = juce::String::toHexString ((int) colour.getARGB()) + (off ? "o" : "i");
    const auto f = frameFor (side);
    const float x = f.getX(), y = f.getY(), w = f.getWidth(), X = x + kInset, W = w - 2.0f * kInset, cxp = x + w * 0.5f;
    const float ry = y + kRoomY, bx = cxp - kPhaseW * 0.5f, by = y + kPhaseY;
    auto rebuild = [this] (Piece& p, const juce::String& key, auto&& draw)
    {
        if (p.key == key) return;
        p.key = key;
        p.art.clear();
        p.art.setMask ({});
        p.art.setColour (colour);
        draw (p.art);
        p.art.setTransform (toLocal);
        ++builds;
        repaint();
    };

    // the frame, its fading lines across, and the lines behind (they part round the knobs, the slider and the button)
    rebuild (frame, stamp, [&] (LineArt& a)
    {
        const auto box = roundedBox (f, 22.0f);
        a.fill (box, style::hardwareFace(), 0.9f);
        a.halo (box);
        a.line (box, 0.95f);
        a.line (roundedBox (f.reduced (3.5f), 18.5f), 0.3f);
        fadingLine (a, X, X + W, y + 466.0f);
        fadingLine (a, X, X + W, y + 604.0f);
    });
    rebuild (lines, stamp, [&] (LineArt& a)
    {
        std::vector<Feature> feats;
        std::vector<juce::Rectangle<float>> clear { { X - 6.0f, y + kMenuY - 6.0f, W + 12.0f, kMenuH + 12.0f }, { X - 6.0f, y + 76.0f, W + 12.0f, 24.0f } };
        for (int i = 0; i < 4; ++i)
        {
            const float kx = x + w * kCols[i % 2], ky = y + kRows[i / 2], fb = ky + kKnobR * 1.3f + kKnobR;
            feats.push_back (Feature::circle ({ kx, ky + 4.0f }, kKnobR * 1.54f + 12.0f));
            clear.push_back ({ kx - 46.0f, fb + 6.0f, 92.0f, 44.0f });
        }
        feats.push_back (Feature::box ({ X - 10.0f, ry + 6.0f, W + 20.0f, 58.0f }, 22.0f));
        feats.push_back (Feature::box ({ bx - 12.0f, by - 12.0f, kPhaseW + 24.0f, 58.0f }, 29.0f));
        clear.push_back ({ X + 20.0f, ry - 18.0f, W - 40.0f, 26.0f });
        clear.push_back ({ X - 6.0f, ry + 10.0f, W + 12.0f, 50.0f });
        clear.push_back ({ bx - 8.0f, by - 8.0f, kPhaseW + 16.0f, 50.0f });
        ContourOptions o;
        o.count = 9;
        o.step = 2.0f;
        o.exponent = 1.1f;
        const auto inner = f.reduced (7.0f);
        for (auto& l : contours (f, [inner] (float px, float py) { return sdRoundRect (px, py, inner, 16.0f); },
                                 [feats] (float px, float py) { return featureDistance (feats, px, py, 16.0f); }, o))
            a.line (l.path, 0.36f - 0.2f * l.level, 0.9f);
        a.setMask (clearing (std::move (clear), toLocal, kMockupUnit));
    });

    // the mic (or the impulse response) and its power: one control, a line between them
    const auto name = ir ? proc.getImpulseResponseName (side) : juce::String (micName (mic.model));
    rebuild (menu, stamp + name, [&] (LineArt& a)
    {
        const float ty = y + kMenuY, dx = X + W - kPowerW;
        lineBox (a, { X, ty, W, kMenuH }, 12.0f, false);
        const auto nf = font (16.0f);
        a.text (fit (name, nf, dx - 30.0f - (X + 16.0f)), X + 16.0f, ty + 26.0f, nf, style::text());
        a.line (chevron (dx - 18.0f, ty + 20.0f), 0.85f);
        fadingLineDown (a, dx, ty + 5.0f, ty + kMenuH - 5.0f, 0.55f);
        const float pc = dx + kPowerW * 0.5f - 0.5f, pcy = ty + kMenuH * 0.5f + 1.0f;
        a.line (arc (pc, pcy + 0.265f, 7.4f, 44.6f, 315.4f), 0.85f);
        a.line (segment (pc, pcy - 9.0f, pc, pcy - 1.0f), 0.85f);
    });

    // the cab this side plays through (an impulse response takes its place: dim)
    const auto cabText = shownCab (cabName (mic.cab));
    rebuild (cab, stamp + cabText + (ir ? "r" : ""), [&] (LineArt& a)
    {
        const auto cf = font (13.5f);
        const float gap = juce::GlyphArrangement::getStringWidth (cf, "Cab ");
        a.text ("Cab", X + 2.0f, y + 92.0f, cf, ir ? style::textFaint() : style::textDim());
        a.text (cabText, X + 2.0f + gap, y + 92.0f, cf, ir ? style::textFaint() : style::text());
        a.line (chevron (X + W - 8.0f, y + 87.0f), ir ? 0.4f : 0.7f);
    });

    // four knobs like the amp's: the value, then the engraved caption
    for (int i = 0; i < 4; ++i)
    {
        auto& d = *dials[(size_t) i];
        const float shown = d.displayed();
        const bool dim = off || (ir && i < 2), bipolar = i >= 2;
        const auto text = d.valueText();
        rebuild (knobs[(size_t) i], stamp + text + juce::String (shown, 4) + (dim ? "d" : ""), [&] (LineArt& a)
        {
            const float kx = x + w * kCols[i % 2], ky = y + kRows[i / 2];
            const float fb = ampKnob (a, kx, ky, kKnobR, shown, bipolar, dim);
            value (a, kx, fb + 24.0f, text, dim && ! off ? style::textDim() : style::text(), style::textFaint());
            caption (a, kx, fb + 42.0f, kDialNames[i], ink);
        });
    }

    // the room: a filled slider, Off at the left
    {
        const float fill = roomSlider->displayed();
        const auto text = roomSlider->valueText();
        rebuild (room, stamp + text + juce::String (fill, 4), [&] (LineArt& a)
        {
            caption (a, cxp, ry, "Room send", fill > 0.0f && ! off ? style::text().interpolatedWith (style::textDim(), 0.3f) : ink, 11.0f);
            const auto [v, u] = splitUnit (text);
            const juce::Rectangle<float> box (X, ry + 16.0f, W, 38.0f);
            if (off)
            {
                // nothing lit: the box and how far it is filled as plain lines
                lineBox (a, box, 12.0f, false);
                const float x1 = X + W * fill;
                if (fill > 0.0f)
                {
                    a.line (segment (X + 9.0f, box.getBottom() - 5.0f, x1 - 1.0f, box.getBottom() - 5.0f), 0.8f);
                    a.line (segment (x1 - 1.0f, box.getY() + 7.0f, x1 - 1.0f, box.getBottom() - 7.0f), 0.8f);
                    valueText (a, X + 15.0f, box.getCentreY() + 5.5f, v, u, 15.0f, juce::Justification::left);
                }
                else a.text ("Off", X + 15.0f, box.getCentreY() + 5.5f, font (15.0f), style::textFaint());
            }
            else lineSlider (a, box, fill, v, u);
        });
    }

    // phase
    {
        const bool lit = mic.phase && ! off;
        rebuild (phase, stamp + (mic.phase ? "1" : "0"), [&] (LineArt& a)
        {
            lineBox (a, { bx, by, kPhaseW, 34.0f }, 17.0f, lit);
            caption (a, cxp - 10.0f, by + 22.0f, "Phase", lit ? style::white() : style::text().interpolatedWith (style::textDim(), 0.3f), 11.0f);
            juce::Path ph;
            ph.addEllipse (cxp + 32.0f, by + 11.0f, 12.0f, 12.0f);
            ph.startNewSubPath (cxp + 32.0f, by + 25.0f);
            ph.lineTo (cxp + 44.0f, by + 9.0f);
            if (lit) a.lit (ph, 1.4f);
            else a.line (ph, 0.85f);
        });
    }
}

//==============================================================================
void MicPanel::tick (double dt)
{
    const auto mic = proc.readMic (side);
    on.setTarget (mic.on ? 1.0f : 0.0f);
    on.tick (dt, 12.0f);
    const float alpha = 0.42f + 0.58f * on.current;
    if (std::abs (alpha - getAlpha()) > 1.0e-4f) setAlpha (alpha);
    refresh();
    const float lv = mic.on ? proc.getEngine().level (cabPart (side)) : 0.0f;
    if (std::abs (lv - level) > 0.005f || (lv == 0.0f && level != 0.0f))
    {
        level = lv;
        repaint();
    }
}

void MicPanel::paint (juce::Graphics& g)
{
    for (auto* p : pieces()) p->art.paint (g, level);
}

//==============================================================================
void MicPanel::showMicMenu()
{
    const auto mic = proc.readMic (side);
    const bool ir = proc.hasImpulseResponse (side);
    juce::PopupMenu m;
    for (int i = 0; i < (int) MicModel::count; ++i)
        m.addItem (i + 1, micName ((MicModel) i), true, ! ir && (int) mic.model == i);
    m.addSeparator();
    if (ir)
    {
        m.addItem (100, proc.getImpulseResponseName (side), true, true);
        m.addItem (101, "Another impulse response...");
        m.addItem (102, "Remove impulse response");
    }
    else m.addItem (101, "Impulse response...");
    st::showMenu (m, micMenu, [safe = juce::Component::SafePointer<MicPanel> (this)] (int id)
    {
        if (safe == nullptr || id == 0) return;
        auto& self = *safe;
        if (id >= 1 && id <= (int) MicModel::count)
        {
            if (self.proc.hasImpulseResponse (self.side)) self.proc.clearImpulseResponse (self.side);
            auto& p = self.proc.param (ids::mic (self.side, "model"));
            p.beginChangeGesture();
            p.setValueNotifyingHost (p.convertTo0to1 ((float) (id - 1)));
            p.endChangeGesture();
        }
        else if (id == 101) self.chooseImpulseResponse();
        else if (id == 102) self.proc.clearImpulseResponse (self.side);
        self.refresh();
    });
}

void MicPanel::showCabMenu()
{
    const auto mic = proc.readMic (side);
    juce::PopupMenu m;
    const auto names = cabNames();
    for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, shownCab (names[i]), true, (int) mic.cab == i);
    st::showMenu (m, cabMenu, [safe = juce::Component::SafePointer<MicPanel> (this)] (int id)
    {
        if (safe == nullptr || id == 0) return;
        auto& self = *safe;
        if (self.proc.hasImpulseResponse (self.side)) self.proc.clearImpulseResponse (self.side);
        auto& p = self.proc.param (ids::cab (self.side));
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.convertTo0to1 ((float) (id - 1)));
        p.endChangeGesture();
        self.refresh();
    });
}

void MicPanel::chooseImpulseResponse()
{
    chooser = std::make_unique<juce::FileChooser> ("Impulse response for the " + juce::String (side == 0 ? "left" : "right") + " side",
                                                   juce::File(), "*.wav;*.aif;*.aiff");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MicPanel> (this)] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto file = fc.getResult();
        if (! file.existsAsFile()) return;
        if (! safe->proc.loadImpulseResponse (safe->side, file))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Impulse response",
                                                    "\"" + file.getFileName() + "\" can't be read as an impulse response (a wav or aiff file).");
        safe->refresh();
    });
}

} // namespace stg
