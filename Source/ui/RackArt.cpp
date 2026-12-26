#include "RackArt.h"

namespace stg
{

namespace
{
    // Where things stand on a panel (art units): six columns, the same in every unit, so that the knobs of the whole rack stand
    // under each other. A column has one large knob, or two small places over each other; all captions end on one line.
    constexpr float kColumn0 = 384.0f, kColumnPitch = 94.5f, kLargeY = 76.0f, kLargeR = 19.0f, kUpperY = 37.5f, kLowerY = 96.0f, kSmallR = 13.0f;
    constexpr float kFootline = 126.0f, kUpperLine = 68.0f;
    enum class Row { large, upper, lower };

    const juce::String kBetween = juce::String::fromUTF8 ("\xc2\xb7");       // between the note and "Synced": the window breaks the line there

    struct Place { const juce::String* id; const char* caption; int column; Row row; const char* tooltip; };

    float columnX (int column) noexcept { return kColumn0 + kColumnPitch * (float) column; }
    float rowY (Row r) noexcept { return r == Row::large ? kLargeY : r == Row::upper ? kUpperY : kLowerY; }
    float captionY (Row r) noexcept { return r == Row::upper ? kUpperLine : kFootline; }

    std::vector<Place> knobsOf (RackId r)
    {
        switch (r)
        {
            case RackId::comp:
                return { { &ids::compThresh, "Threshold", 0, Row::large, "Threshold: the level above which the compressor works" },
                         { &ids::compRatio, "Ratio", 1, Row::large, "Ratio: how hard it holds back what goes over the threshold" },
                         { &ids::compAttack, "Attack", 2, Row::large, "Attack: how fast it takes hold" },
                         { &ids::compRelease, "Release", 3, Row::large, "Release: how fast it lets go" },
                         { &ids::compMakeup, "Makeup", 4, Row::large, "Makeup: gain after the compressor" },
                         { &ids::compMix, "Mix", 5, Row::large, "Mix: how much of the compressed sound is heard (to the right: all of it)" } };
            case RackId::delay:
                return { { &ids::delayTime, "Time", 0, Row::large, "" },
                         { &ids::delayFeedback, "Feedback", 1, Row::large, "" },
                         { &ids::delayTone, "Tone", 2, Row::large, "Tone: darker repeats to the left, brighter to the right" },
                         { &ids::delayMod, "Mod", 3, Row::upper, "" },
                         { &ids::delayDuck, "Duck", 3, Row::lower, "Duck: the repeats step back while you play and come up when you stop; its lamp shows how far" },
                         { &ids::delayMix, "Mix", 5, Row::large, "Mix: how loud the repeats are" } };
            case RackId::chorus:
                return { { &ids::chorusRate, "Rate", 1, Row::large, "Rate: how fast the voices sway" },
                         { &ids::chorusDepth, "Depth", 2, Row::large, "Depth: how far they sway, and bend the pitch" },
                         { &ids::chorusTone, "Tone", 3, Row::large, "Tone: darker voices to the left, brighter to the right" },
                         { &ids::chorusWidth, "Width", 4, Row::large, "Width: how far the two sides go apart (to the left: the same on both)" },
                         { &ids::chorusMix, "Mix", 5, Row::large, "Mix: how loud the voices are beside the guitar; with Wide the guitar itself always stays whole" } };
            case RackId::reverb:
            case RackId::count:
            default:
                return { { &ids::reverbPre, "Pre-delay", 0, Row::upper, "Pre-delay: time before the space answers" },
                         { &ids::reverbSize, "Size", 0, Row::lower, "" },
                         { &ids::reverbDecay, "Decay", 1, Row::large, "Decay: how long it rings" },
                         { &ids::reverbLow, "Low", 2, Row::upper, "" },
                         { &ids::reverbDamp, "Damping", 2, Row::lower, "Damping: how soon the highs die away" },
                         { &ids::reverbMod, "Mod", 3, Row::large, "" },
                         { &ids::reverbDuck, "Duck", 4, Row::upper, "Duck: the space steps back while you play and comes up when you stop; its lamp shows how far" },
                         { &ids::reverbMix, "Mix", 5, Row::large, "Mix: how loud the space is" } };
        }
    }

    /** What some knobs do depends on the kind of space ({}: this one doesn't). */
    juce::String reverbTooltip (const juce::String& id, ReverbType type)
    {
        const bool cloud = Reverb::canHold (type), springs = type == ReverbType::spring;
        if (id == ids::reverbSize) return cloud ? "Size: of the space; the larger, the more slowly it comes up" : springs ? "Size: how long the springs are" : "Size: of the space";
        if (id == ids::reverbLow) return cloud ? "Low: thin to the left; to the right the lows come in and ring longer" : "Low: thin to the left; to the right the lows come in";
        if (id == ids::reverbMod) return cloud ? "Mod: how far the echoes wander; a note grows into an ensemble" : springs ? "Mod: how far the springs sway" : "Mod: how much the space moves, so that no single tone rings on";
        return {};
    }

    /** Likewise of delay. */
    juce::String delayTooltip (const juce::String& id, DelayType type)
    {
        if (id == ids::delayMod)
            switch (type)
            {
                case DelayType::tape:    return "Mod: how worn the machine is: the tape wanders and flutters";
                case DelayType::bucket:  return "Mod: how far the clock sways, and the pitch of the repeats with it";
                case DelayType::smear:   return "Mod: how far the repeats dissolve into a haze";
                case DelayType::reverse: return "Mod: how softly the backwards pieces run into each other";
                case DelayType::clean: case DelayType::count: default: return "Mod: a slow chorus on the repeats";
            }
        if (id == ids::delayFeedback) return type == DelayType::tape || type == DelayType::bucket ? "Feedback: how many repeats; from about 90 % on they sing on by themselves" : "Feedback: how many repeats";
        if (id != ids::delayNote && id != ids::delayTime) return {};
        const juce::String what = type == DelayType::reverse ? "how long the pieces are that play backwards" : "between the repeats";
        return id == ids::delayNote ? "Time: " + what + ", as a note at the host's tempo (Sync is on)" : "Time: " + what + " (with Sync on: a note at the host's tempo)";
    }

    const char* onTooltip (RackId r)
    {
        switch (r)
        {
            case RackId::comp:  return "On: turns the Compressor on or off";
            case RackId::delay: return "On: turns the Delay on or off";
            case RackId::chorus: return "On: turns the Chorus on or off";
            case RackId::reverb: case RackId::count: default: return "On: turns the Reverb on or off";
        }
    }

    /** A line down the ear's edge that fades at both ends. */
    void earLine (art::LineArt& a, float x, float y0, float y1)
    {
        const auto c = style::rest (a.getColour());
        juce::ColourGradient g (c.withAlpha (0.0f), x, y0, c.withAlpha (0.0f), x, y1, false);
        g.addColour (0.2, c.withAlpha (0.35f));
        g.addColour (0.8, c.withAlpha (0.35f));
        juce::Path p;
        p.addRectangle (x - 0.5f, y0, 1.0f, y1 - y0);
        a.top (p, g);
    }
}

float RackUnit::needleAngle (float db) noexcept
{
    const float d = juce::jmax (0.0f, -db);
    return juce::jlimit (-48.0f, 48.0f, d <= 5.0f ? 38.0f * (1.0f - d / 5.0f) : -38.0f * (d - 5.0f) / 15.0f);
}

RackUnit::RackUnit (StGuitarProcessor& p, RackId id) : Hardware (p, style::rackColour (id), rackPart (id)), unit (id)
{
    setSwitch (rackSwitch (id));
    needle.snap (needleAngle (0.0f));
    shownNeedle = needle.current;
    if (unit == RackId::chorus) shownTurn = p.getEngine().chorus.getTurn();
    build();
}

void RackUnit::build()
{
    const float w = width, h = height, fx0 = ear, fw = w - 2.0f * ear, cy = h * 0.5f;
    auto& a = body;
    a.clear();
    ink.clear();
    auto engrave = [this] (float x, float y, const juce::String& t, float size, float tracking = 0.16f, juce::Justification j = juce::Justification::horizontallyCentred)
    {
        ink.add (hw::upper (t), x, y, hw::engraved (size, tracking), j);
    };

    const auto panel = art::roundedBox ({ 0.0f, 0.0f, w, h }, 8.0f);
    art::body (a, panel);
    a.line (panel, 0.95f);
    a.line (art::roundedBox ({ 3.5f, 3.5f, w - 7.0f, h - 7.0f }, 5.0f), 0.3f);
    earLine (a, fx0, 6.0f, h - 6.0f);
    earLine (a, w - ear, 6.0f, h - 6.0f);
    for (float x : { ear * 0.5f, w - ear * 0.5f })
    {
        art::screw (a, x, 24.0f);
        art::screw (a, x, h - 24.0f);
        art::grip (a, x, cy);
    }

    // name and power
    engrave (fx0 + 26.0f, 30.0f, rackName (unit), 13.5f, 0.2f, juce::Justification::left);
    const auto lamp = lampAt();
    art::led (a, lamp.x, lamp.y, false, 4.5f);
    ink.add ("ON", lamp.x, cy + 38.0f, hw::captionFont());
    addControl (rackSwitch (unit), HardwareControl::Kind::toggle, { lamp.x - 22.0f, lamp.y - 22.0f, 44.0f, 60.0f }, onTooltip (unit));
    std::vector<art::Feature> feats { art::Feature::box ({ fx0 + 10.0f, 12.0f, 200.0f, 26.0f }, 12.0f), art::Feature::circle (lamp, 22.0f), hw::roundCaption ("On", lamp.x, cy + 38.0f) };

    // the window: a meter, a readout or a choice
    const auto wb = window();
    const float wx = wb.getX(), wy = wb.getY(), ww = wb.getWidth(), wh = wb.getHeight();
    feats.push_back (art::Feature::box (wb.expanded (8.0f), 16.0f));
    a.fill (art::roundedBox (wb, 10.0f), style::well());
    a.line (art::roundedBox (wb, 10.0f), 0.75f);
    a.line (art::roundedBox (wb.reduced (3.0f), 7.5f), 0.22f);
    if (unit == RackId::comp)
    {
        // a needle meter of the gain reduction (the needle is drawn live)
        const float px = wx + ww * 0.5f, py = wy + wh + 26.0f, R = wh + 4.0f;
        for (int i = 0; i <= 10; ++i)
        {
            const float an = -48.0f + 9.6f * (float) i;
            const auto p0 = art::polar (px, py, R - 12.0f, an), p1 = art::polar (px, py, R - (i % 5 != 0 ? 18.0f : 22.0f), an);
            if (i >= 7) a.lit (art::segment (p0.x, p0.y, p1.x, p1.y), 1.3f);
            else a.line (art::segment (p0.x, p0.y, p1.x, p1.y), i % 5 != 0 ? 0.4f : 0.7f);
        }
        a.line (art::arc (px, py, R - 12.0f, -48.0f, 48.0f), 0.4f);
        engrave (px, wy + wh - 9.0f, "Gain reduction", 10.5f, 0.1f);
        for (auto [s, an] : { std::pair<const char*, float> { "\xe2\x88\x92" "20", -38.0f }, { "\xe2\x88\x92" "5", 0.0f }, { "0", 38.0f } })
        {
            const auto t = art::polar (px, py, R - 32.0f, an);
            a.text (juce::String::fromUTF8 (s), t.x, t.y + 4.0f, art::font (11.0f), style::textFaint(), juce::Justification::horizontallyCentred);
        }
    }
    // a lamp for each kind, its name beside it, down one column after the other (their light is drawn live)
    const auto addLamps = [&] (const juce::String& id, const juce::StringArray& names, juce::Rectangle<float> box, int columns, float light, const juce::String& tooltip)
    {
        lamps.id = id;
        lamps.light = light;
        const int rows = (names.size() + columns - 1) / columns;
        const float cellW = box.getWidth() / (float) columns, cellH = box.getHeight() / (float) rows, r = 0.18f * light;
        for (int i = 0; i < names.size(); ++i)
        {
            const juce::Point<float> at (box.getX() + cellW * (float) (i / rows) + 12.0f, box.getY() + cellH * ((float) (i % rows) + 0.5f));
            lamps.at.push_back (at);
            a.line (art::circle (at.x, at.y, r), 0.7f);
            ink.add (hw::upper (names[i]), at.x + 12.0f, at.y + 0.36f * hw::captionSize, hw::captionFont(), juce::Justification::left);
        }
        auto& c = addControl (id, HardwareControl::Kind::choice, box, tooltip);
        c.choiceAt = [=, last = names.size() - 1] (juce::Point<float> p)
        {
            const int column = juce::jlimit (0, columns - 1, (int) ((p.x - box.getX()) / cellW)), row = juce::jlimit (0, rows - 1, (int) ((p.y - box.getY()) / cellH));
            return juce::jmin (last, column * rows + row);
        };
    };
    const auto inWindow = wb.reduced (4.0f, 5.0f);
    if (unit == RackId::reverb)
        addLamps (ids::reverbType, reverbTypeNames, inWindow.withTrimmedRight (3.0f), 2, 21.0f, "The kind of space. Room: small and close. Hall: wide and deep. Plate: dense from the first moment on. Cloud: vast and soft, it swells up slowly. Spring: a tank of springs that drips. Shimmer: a cloud with an octave rising out of it");
    else if (unit == RackId::delay)
        addLamps (ids::delayType, delayTypeNames, inWindow.withLeft (wb.getRight() - 97.0f), 1, 16.0f, "The kind of delay. Clean: as it came in. Tape: warm and wandering. Analog: dark, the darker the longer the time. Smear: dissolves into a haze. Reverse: backwards");
    else if (unit == RackId::chorus)
        addLamps (ids::chorusMode, chorusModeNames, inWindow.withLeft (wb.getRight() - 109.0f), 1, 20.0f, "How it moves. Classic: one voice a side, rich and turning. Ensemble: three voices with a shimmer on top. Wide: hardly moves, opens up to the sides. The lows stay in the middle");
    if (unit == RackId::delay || unit == RackId::chorus)
        art::fadingLineDown (a, lamps.at.front().x - 15.0f, wy + 8.0f, wy + wh - 8.0f, 0.4f);

    // knobs and switches; the lines flow round each column and its widest captions
    struct Column { float top = height, half = 0.0f; const char* upper = ""; const char* foot = ""; };
    std::array<Column, 6> columns;
    const auto flowRound = [&] (const Place& p, float half)
    {
        auto& c = columns[(size_t) p.column];
        c.top = juce::jmin (c.top, rowY (p.row) - 1.35f * kSmallR);
        c.half = juce::jmax (c.half, half);
        auto& widest = p.row == Row::upper ? c.upper : c.foot;
        if (hw::captionWidth (p.caption) > hw::captionWidth (widest)) widest = p.caption;
    };
    const auto addPlace = [&] (const Place& p) -> HardwareControl&
    {
        const float x = columnX (p.column), y = rowY (p.row), r = p.row == Row::large ? kLargeR : kSmallR;
        auto& c = addControl (*p.id, HardwareControl::Kind::knob, juce::Rectangle<float> (2.9f * r, 2.9f * r).withCentre ({ x, y + 0.1f * r }), p.tooltip);
        c.drawValue = [x, y, r] (art::LineArt& la, float v) { hw::knob (la, x, y, r, v); };
        flowRound (p, 1.45f * r);
        c.showValueAt ({ x, captionY (p.row) }, hw::captionSize, hw::captionWidth (p.caption));
        return c;
    };
    const auto caption = [&] (InkText& to, const Place& p)
    {
        to.add (hw::upper (p.caption), columnX (p.column), captionY (p.row), hw::captionFont());
    };
    // a large knob that makes room, smaller and further up, for one that only some kinds of the reverb have
    const auto kind = [this] { return (ReverbType) chosenLamp(); };
    using Has = std::function<bool()>;
    const auto makesRoom = [&] (const Place& p, const std::vector<std::pair<Place, Has>>& own)
    {
        const Has taken = [own] { return std::any_of (own.begin(), own.end(), [] (const auto& o) { return o.second(); }); };
        auto small = p;
        small.row = Row::upper;
        caption (addGuest (addPlace (p), 0.0f, [taken] { return ! taken(); }).caption, p);
        caption (addGuest (addPlace (small), 0.0f, taken).caption, small);
        for (const auto& [place, has] : own) caption (addGuest (addPlace (place), 0.0f, has).caption, place);
    };
    for (const auto& p : knobsOf (unit))
    {
        if (p.id == &ids::reverbDecay)
        {
            makesRoom (p, { { { &ids::reverbShimmer, "Shimmer", p.column, Row::lower, "Shimmer: how much of the octave above rises out of the space, again and again" }, [kind] { return kind() == ReverbType::shimmer; } } });
            continue;
        }
        if (p.id == &ids::reverbMod)
        {
            makesRoom (p, { { { &ids::reverbDiffusion, "Diffusion", p.column, Row::lower, "Diffusion: to the left single echoes, to the right a smooth swell" }, [kind] { return Reverb::canHold (kind()); } },
                            { { &ids::reverbDwell, "Dwell", p.column, Row::lower, "Dwell: how hard the springs are driven: soft notes come up, loud ones growl" }, [kind] { return kind() == ReverbType::spring; } } });
            continue;
        }
        auto& c = addPlace (p);
        caption (ink, p);
        if (p.id == &ids::delayTime)
        {
            // the time, or the note while Sync is on: two knobs in one place
            const auto synced = [this] { return proc.param (ids::delaySync).getValue() >= 0.5f; };
            addGuest (c, 0.0f, [synced] { return ! synced(); });
            addGuest (addPlace ({ &ids::delayNote, "Time", p.column, p.row, "" }), 0.0f, synced);
        }
        if (p.id == &ids::delayDuck || p.id == &ids::reverbDuck)
        {
            duckLamp = { columnX (p.column) + 0.5f * hw::captionWidth (p.caption) + 11.0f, captionY (p.row) - 0.36f * hw::captionSize };
            a.line (art::circle (duckLamp.x, duckLamp.y, duckLampSize), 0.7f);
        }
    }
    if (unit == RackId::reverb)
    {
        // Hold: a button with its lamp in it
        const Place hold { &ids::reverbHold, "Hold", 4, Row::lower, "" };
        holdLamp = { columnX (hold.column), rowY (hold.row) };
        auto& c = addControl (*hold.id, HardwareControl::Kind::toggle, { holdLamp.x - 24.0f, holdLamp.y - 18.0f, 48.0f, 50.0f }, "Hold: what rings now stays for good, and what you play over it stays out of it. Click again to let it go");
        // (while the unit is off there is nothing to hold)
        c.onPress = [this] { return ! proc.canHoldTail() || proc.holdAfresh(); };
        c.isLit = [this] { return proc.isTailHeld(); };
        c.drawValue = [at = holdLamp] (art::LineArt& la, float)
        {
            for (auto [r, al] : { std::pair<float, float> { 13.0f, 0.95f }, { 10.5f, 0.3f }, { 5.0f, 0.75f }, { 2.6f, 0.4f } }) la.line (art::circle (at.x, at.y, r), al);
        };
        flowRound (hold, 24.0f);
        caption (addGuest (c, 0.3f, [this] { return canHold(); }).caption, hold);
    }
    else if (unit == RackId::delay)
        for (const auto& p : { Place { &ids::delaySync, "Sync", 4, Row::upper, "Sync: the time follows the host's tempo as a note" },
                               Place { &ids::delayPingPong, "Ping-pong", 4, Row::lower, "Ping-pong: the repeats go from side to side" } })
        {
            const float x = columnX (p.column), y = rowY (p.row) + 3.0f, half = juce::jmax (26.0f, 0.5f * hw::captionWidth (p.caption) + 3.0f);
            auto& c = addControl (*p.id, HardwareControl::Kind::toggle, juce::Rectangle<float>::leftTopRightBottom (x - half, y - 20.0f, x + half, captionY (p.row) + 3.0f), p.tooltip);
            c.drawValue = [x, y] (art::LineArt& la, float v) { art::miniToggle (la, x, y, v >= 0.5f); };
            flowRound (p, 24.0f);
            caption (ink, p);
        }

    for (int i = 0; i < (int) columns.size(); ++i)
    {
        const auto& c = columns[(size_t) i];
        const float x = columnX (i);
        if (c.top >= h) continue;
        feats.push_back (art::Feature::box (juce::Rectangle<float>::leftTopRightBottom (x - c.half, c.top, x + c.half, kFootline), 26.0f));
        if (*c.upper != 0) feats.push_back (hw::roundCaption (c.upper, x, kUpperLine));
        if (*c.foot != 0) feats.push_back (hw::roundCaption (c.foot, x, kFootline));
    }

    // behind it all, lines from the edge in to the controls
    const juce::Rectangle<float> inner (fx0 + 6.0f, 6.0f, fw - 12.0f, h - 12.0f);
    art::field (a, { fx0, 0.0f, fw, h }, [inner] (float x, float y) { return art::sdRoundRect (x, y, inner, 4.0f); }, feats, 6, 0.22f, 0.12f);

    finish();
    for (auto& g : guests)
    {
        g->caption.setColour (colour);
        g->caption.setTransform (toLocal());
        g->amount.snap (g->wanted() ? 1.0f : g->rest);
        showGuest (*g);
    }
    swing.snap (proc.param (ids::chorusDepth).getValue());
    noteInk.setColour (colour);
    noteInk.setTransform (toLocal());
    timeGlow.setTransform (toLocal());
    timeText.setTransform (toLocal());
    lamps.lit.resize (lamps.at.size());
    for (size_t i = 0; i < lamps.lit.size(); ++i) lamps.lit[i].snap ((int) i == chosenLamp() ? 1.0f : 0.0f);
    if (unit == RackId::delay)
    {
        const auto [t, n] = readout();
        setReadout (t, n);
    }
    speakOf (chosenLamp());
}

RackUnit::Guest& RackUnit::addGuest (HardwareControl& c, float rest, std::function<bool()> wanted)
{
    guests.push_back (std::make_unique<Guest>());
    auto& g = *guests.back();
    g.control = &c;
    g.rest = rest;
    g.wanted = std::move (wanted);
    return g;
}

float RackUnit::presenceOf (const juce::String& id) const
{
    float most = -1.0f;
    for (auto& g : guests) if (g->control->getParameter().getParameterID() == id) most = juce::jmax (most, g->amount.current);
    return most >= 0.0f ? most : findControl (id) != nullptr ? 1.0f : 0.0f;
}

void RackUnit::showGuest (Guest& g)
{
    const bool wanted = g.wanted();
    g.control->setAlpha (g.amount.current);
    g.control->setVisible (g.amount.current > 0.004f);
    g.control->setInterceptsMouseClicks (wanted, false);      // what rests lets the click through; the unit says why
    g.control->setEnabled (wanted);                           // and a screen reader hears that it can't be used
    if (! wanted) g.control->finish();                        // a field that is open over it closes with it
}

int RackUnit::chosenLamp() const
{
    if (lamps.id.isEmpty()) return -1;
    auto& p = proc.param (lamps.id);
    return juce::roundToInt (p.convertFrom0to1 (p.getValue()));
}

std::pair<juce::String, juce::String> RackUnit::readout() const
{
    const auto s = proc.readSettings();
    const bool sync = proc.param (ids::delaySync).getValue() >= 0.5f;
    const auto time = juce::String (juce::roundToInt (s.delay.seconds * 1000.0f));
    if (! sync) return { time, "Not synced" };
    auto& note = proc.param (ids::delayNote);
    return { time, note.getText (note.getValue(), 32) + " " + kBetween + " Synced" };
}

void RackUnit::setReadout (const juce::String& time, const juce::String& note)
{
    if (time == shownTime && note == shownNote) return;
    shownTime = time;
    shownNote = note;
    const auto wb = window();
    const float cx = 0.5f * (wb.getX() + lamps.at.front().x - 15.0f), base = wb.getY() + (note.contains (kBetween) ? 43.0f : 48.0f);
    const auto big = art::font (25.0f, st::fonts::Weight::semibold, 0.02f), small = art::font (12.0f, st::fonts::Weight::semibold);
    const float wBig = juce::GlyphArrangement::getStringWidth (big, time), wSmall = juce::GlyphArrangement::getStringWidth (small, "ms");
    const float left = cx - (wBig + 4.0f + wSmall) * 0.5f;
    const auto digits = hw::textOutline (time, left, base, big, juce::Justification::left);
    const auto unitText = hw::textOutline ("ms", left + wBig + 4.0f, base, small, juce::Justification::left);
    const auto c = colour;
    timeGlow.set ([digits, unitText, c] (juce::Graphics& g)
    {
        g.setColour (c.withAlpha (0.55f));
        g.fillPath (digits);
        g.fillPath (unitText);
    }, digits.getBounds().getUnion (unitText.getBounds()), 3.0f);
    timeText.set ([digits, unitText, c] (juce::Graphics& g)
    {
        g.setColour (style::hot (c, 0.45f));
        g.fillPath (digits);
        g.setColour (style::hot (c, 0.2f));
        g.fillPath (unitText);
    }, digits.getBounds().getUnion (unitText.getBounds()));
    noteInk.clear();
    const auto lines = juce::StringArray::fromTokens (note, kBetween, {});
    for (int i = 0; i < lines.size(); ++i) noteInk.add (hw::upper (lines[i].trim()), cx, base + 18.0f + 15.0f * (float) i, hw::engraved (11.0f, 0.06f));
    repaint (windowInLocal());
}

juce::Rectangle<int> RackUnit::windowInLocal() const
{
    return window().transformedBy (toLocal()).expanded (2.0f).getSmallestIntegerContainer();
}

void RackUnit::tick (double dt)
{
    Hardware::tick (dt);
    if (unit == RackId::comp)
    {
        const float target = needleAngle (switchedOn() ? proc.getEngine().comp.getGainReductionDb() : 0.0f);
        needle.setTarget (target);
        needle.tick (dt, target < needle.current ? 30.0f : 9.0f);
        if (isUnlike (needle, shownNeedle, 0.05f))
        {
            shownNeedle = needle.current;
            repaint (windowInLocal());
        }
    }
    else if (unit == RackId::delay)
    {
        const auto [t, n] = readout();
        setReadout (t, n);
    }
    else if (unit == RackId::chorus)
    {
        // the voices sway as fast as the engine sways them, and stand still when there is nothing to hear
        const float turn = proc.getEngine().chorus.getTurn();
        swing.setTarget (proc.param (ids::chorusDepth).getValue());
        if (swing.tick (dt, 14.0f) || (glow() > 0.01f && std::abs (turn - shownTurn) > 0.002f))
        {
            shownTurn = turn;
            repaint (windowInLocal());
        }
    }
    if (! lamps.lit.empty())
    {
        const int now = chosenLamp();
        bool moves = false;
        for (size_t i = 0; i < lamps.lit.size(); ++i)
        {
            lamps.lit[i].setTarget ((int) i == now ? 1.0f : 0.0f);
            moves = lamps.lit[i].tick (dt, 16.0f) || moves;
        }
        if (moves) repaint (windowInLocal());
        if (now != shownKind) speakOf (now);
    }
    for (auto& g : guests)
    {
        g->amount.setTarget (g->wanted() ? 1.0f : g->rest);
        const float before = g->amount.current;
        g->amount.tick (dt, 16.0f);
        if (juce::exactlyEqual (before, g->amount.current) && g->control->isVisible() == (g->amount.current > 0.004f)) continue;
        showGuest (*g);
        repaint (g->control->getBounds());
    }
    // (a lamp shines five times its size: paintLampLight)
    const auto lampAround = [this] (juce::Point<float> at, float r) { return juce::Rectangle<float> (10.0f * r + 4.0f, 10.0f * r + 4.0f).withCentre (at).transformedBy (toLocal()).getSmallestIntegerContainer(); };
    if (unit == RackId::delay || unit == RackId::reverb)
    {
        auto& engine = proc.getEngine();
        // (a host that stops asking for sound leaves the engine where it was: nothing steps back any more)
        const auto written = (uint32_t) engine.gate.history.getWritten();
        sinceAudio = std::exchange (heardTo, written) != written ? 0.0 : sinceAudio + dt;
        const float down = ! switchedOn() || sinceAudio > 0.25 ? 0.0f : unit == RackId::delay ? engine.delay.getDucking() : engine.reverb.getDucking();
        ducking.setTarget (down);
        ducking.tick (dt, down > ducking.current ? 40.0f : 14.0f);
        if (isUnlike (ducking, shownDucking, 0.01f))
        {
            shownDucking = ducking.current;
            repaint (lampAround (duckLamp, duckLampSize));
        }
    }
    if (unit == RackId::reverb)
    {
        holding.setTarget (proc.isTailHeld() ? 1.0f : 0.0f);
        if (holding.tick (dt, 16.0f)) repaint (lampAround (holdLamp, holdLampSize));
    }
}

bool RackUnit::canHold() const
{
    return unit == RackId::reverb && Reverb::canHold ((ReverbType) chosenLamp());
}

void RackUnit::speakOf (int kind)
{
    shownKind = kind;
    for (auto& c : controls)
    {
        const auto id = c->getParameter().getParameterID();
        if (const auto says = unit == RackId::delay ? delayTooltip (id, (DelayType) kind) : unit == RackId::reverb ? reverbTooltip (id, (ReverbType) kind) : juce::String(); says.isNotEmpty())
            c->setTooltip (says);
    }
}

void RackUnit::paintLive (juce::Graphics& g)
{
    const auto m = toLocal();
    const float u = std::sqrt (std::abs (m.getDeterminant())), lv = glow(), on = isOn();
    paintLampLight (g, lampAt().transformedBy (m), 4.5f * u, colour, on, lv);
    for (auto& guest : guests) guest->caption.paint (g, lv, guest->amount.current);
    paintLampLight (g, duckLamp.transformedBy (m), duckLampSize * u, colour, shownDucking, lv);
    paintLampLight (g, holdLamp.transformedBy (m), holdLampSize * u, colour, holding.current * (0.3f + 0.7f * on), lv);

    // the window's light, from its foot
    const auto wb = window();
    juce::Path inside = art::roundedBox (wb.reduced (1.0f), 9.0f);
    inside.applyTransform (m);
    const juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (inside);
    const auto foot = juce::Point<float> (wb.getCentreX(), wb.getBottom()).transformedBy (m);
    if (lv > 0.002f)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.34f * lv), foot, colour.withAlpha (0.0f), foot.translated (wb.getWidth() * 0.62f * u, 0.0f), true));
        g.fillRect (inside.getBounds());
    }
    const float bright = 0.3f + 0.7f * on;
    if (unit == RackId::comp)
    {
        const float px = wb.getCentreX(), py = wb.getBottom() + 26.0f, R = wb.getHeight() + 4.0f;
        const auto from = juce::Point<float> (px, py).transformedBy (m), to = art::polar (px, py, R - 8.0f, shownNeedle).transformedBy (m);
        juce::Path n;
        n.startNewSubPath (from);
        n.lineTo (to);
        const juce::PathStrokeType::EndCapStyle round = juce::PathStrokeType::rounded;
        for (auto [wd, al] : { std::pair<float, float> { 10.0f, 0.06f }, { 7.0f, 0.1f }, { 4.4f, 0.18f } })
        {
            g.setColour (colour.withAlpha (al * bright));
            g.strokePath (n, juce::PathStrokeType (wd * u, juce::PathStrokeType::curved, round));
        }
        g.setColour (style::hot (colour, 0.3f).withMultipliedAlpha (bright));
        g.strokePath (n, juce::PathStrokeType (1.4f * u, juce::PathStrokeType::curved, round));
    }
    else if (unit == RackId::delay)
    {
        timeGlow.paint (g, bright);
        timeText.paint (g, bright);
        noteInk.paint (g, lv);
    }
    else if (unit == RackId::chorus)
        paintWaves (g);
    for (size_t i = 0; i < lamps.lit.size(); ++i)
    {
        const float k = lamps.lit[i].current * bright;
        if (k <= 0.002f) continue;
        const auto c = lamps.at[i].transformedBy (m);
        const float reach = lamps.light * u, jewel = 0.145f * lamps.light * u;
        juce::ColourGradient light (colour.withAlpha (0.34f * k), c, colour.withAlpha (0.0f), c.translated (reach, 0.0f), true);
        light.addColour (0.5, colour.withAlpha (0.26f * k));
        light.addColour (0.75, colour.withAlpha (0.1f * k));
        g.setGradientFill (light);
        g.fillEllipse (juce::Rectangle<float> (2.0f * reach, 2.0f * reach).withCentre (c));
        g.setColour (style::hot (colour, 0.5f).withMultipliedAlpha (k));
        g.fillEllipse (juce::Rectangle<float> (2.0f * jewel, 2.0f * jewel).withCentre (c));
    }
}

void RackUnit::paintWaves (juce::Graphics& g)
{
    // each voice's delay as it comes and goes, a turn and a half of it; each mode's own voices, as lit as its lamp
    const auto m = toLocal();
    const auto wb = window();
    const juce::Rectangle<float> box (wb.getX() + 16.0f, wb.getY() + 16.0f, lamps.at.front().x - 15.0f - wb.getX() - 32.0f, wb.getHeight() - 32.0f);
    const float u = std::sqrt (std::abs (m.getDeterminant())), lv = glow();
    const auto line = style::rest (colour).interpolatedWith (colour, 0.55f * lv);
    struct Voice { ChorusMode mode; float lag, size, opacity; };
    for (const auto& v : { Voice { ChorusMode::classic, 0.0f, 1.0f, 0.8f }, { ChorusMode::classic, 0.5f, 1.0f, 0.5f },
                           { ChorusMode::ensemble, 0.0f, 0.8f, 0.8f }, { ChorusMode::ensemble, 1.0f / 3.0f, 0.8f, 0.6f }, { ChorusMode::ensemble, 2.0f / 3.0f, 0.8f, 0.45f },
                           { ChorusMode::wide, 0.0f, 0.55f, 0.8f }, { ChorusMode::wide, 0.5f, 0.55f, 0.5f } })
    {
        const float seen = lamps.lit[(size_t) v.mode].current;
        if (seen < 0.01f) continue;
        for (int k = 0; k < 3; ++k)
        {
            const float high = box.getHeight() * v.size * (0.2f + 0.8f * swing.current) * (0.5f - 0.13f * (float) k);
            juce::Path p;
            for (int i = 0; i <= 64; ++i)
            {
                const float t = (float) i / 64.0f;
                const auto at = juce::Point<float> (box.getX() + t * box.getWidth(), box.getCentreY() - high * std::sin (juce::MathConstants<float>::twoPi * (1.5f * t - shownTurn + v.lag))).transformedBy (m);
                if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
            }
            g.setColour (line.withMultipliedAlpha (seen * (v.opacity - 0.15f * (float) k)));
            g.strokePath (p, juce::PathStrokeType (u));
        }
    }
}

bool RackUnit::isOnEar (juce::Point<float> local) const
{
    const auto p = local.transformedBy (toLocal().inverted());
    return p.y >= 0.0f && p.y <= height && (p.x < ear || p.x > width - ear);
}

juce::String RackUnit::tooltipAt (juce::Point<float> at) const
{
    if (isOnEar (at)) return juce::String (rackName (unit)) + ": drag it by its ears to change the order; double-click to turn it on or off; right-click to take it out of the rack";
    if (window().contains (at.transformedBy (toLocal().inverted())))
    {
        if (unit == RackId::comp) return "Gain reduction: how much the compressor takes away right now";
        if (unit == RackId::delay) return "The time of the repeats, and their note while Sync is on";
        if (unit == RackId::chorus) return "The voices as they sway: how far with Depth, how fast with Rate";
    }
    if (isOnRestingHold (at)) return "Hold: only Cloud and Shimmer can hold their sound";
    return {};
}

bool RackUnit::isOnRestingHold (juce::Point<float> local) const
{
    return unit == RackId::reverb && ! canHold() && findControl (ids::reverbHold)->getBounds().toFloat().contains (local);
}

void RackUnit::mouseDoubleClick (const juce::MouseEvent& e)
{
    // (who tries Hold twice while it rests doesn't mean the whole unit)
    if (! isOnRestingHold (e.position)) Hardware::mouseDoubleClick (e);
}

bool RackUnit::hitTest (int x, int y)
{
    const auto p = juce::Point<float> ((float) x, (float) y).transformedBy (toLocal().inverted());
    return juce::Rectangle<float> (0.0f, 0.0f, width, height).contains (p);
}

void RackUnit::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (isOnEar (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void RackUnit::mouseDown (const juce::MouseEvent& e)
{
    pressed = false;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
    pressed = isOnEar (e.position);
}

void RackUnit::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed || getParentComponent() == nullptr) return;
    const float y = e.getEventRelativeTo (getParentComponent()).position.y;
    if (! lifted)
    {
        if (std::abs (e.getDistanceFromDragStartY()) < 4) return;
        if (onLift) onLift (y - (float) e.getDistanceFromDragStartY());
    }
    if (onDrag) onDrag (y);
}

void RackUnit::mouseUp (const juce::MouseEvent&)
{
    if (! pressed) return;
    pressed = false;
    if (lifted && onDrop) onDrop();
}

} // namespace stg
