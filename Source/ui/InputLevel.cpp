#include "InputLevel.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    const juce::String minus = juce::String::charToString (0x2212);
}

//==============================================================================
void InputLevel::start()
{
    state = State::listening;
    played.clear();
    partPeak = highest = now = -100.0f;
    quietest = 0.0f;
    partTime = quietTime = shownTime = 0.0;
}

float InputLevel::getLoudest() const noexcept
{
    return played.empty() ? -100.0f : played[juce::jmin ((size_t) 2, played.size() - 1)];
}

void InputLevel::add (float peakDb, float gainDb, double dt)
{
    if (state == State::off) return;
    now = peakDb;
    if (state != State::listening)
    {
        // long enough to be read
        if ((shownTime += dt) > (state == State::silent || getAdvice().isNotEmpty() ? 5.0 : 2.6)) state = State::off;
        return;
    }
    // while the gain is moved, the level of now says nothing about the guitar
    if (std::abs (gainDb - partGain) > 0.05f)
    {
        partGain = gainDb;
        partPeak = -100.0f;
        partTime = -0.1;
    }
    if (partTime >= 0.0) partPeak = juce::jmax (partPeak, peakDb - gainDb);
    quietTime += dt;
    if ((partTime += dt) < partSeconds) return;

    // hum and hiss are no playing: it stands well out of what is there when nobody plays
    quietest = juce::jmin (quietest, partPeak);
    if (partPeak > -40.0f || (partPeak > -55.0f && partPeak > quietest + 12.0f))
    {
        played.insert (std::upper_bound (played.begin(), played.end(), partPeak, std::greater<float>()), partPeak);
        highest = juce::jmax (highest, partPeak);
        quietTime = 0.0;
    }
    partPeak = -100.0f;
    partTime = 0.0;
    if ((int) played.size() >= neededParts) finish();
    else if (quietTime > patience)
    {
        if ((int) played.size() >= neededParts / 4) finish();           // it was little, but it was playing
        else state = State::silent;
    }
}

void InputLevel::finish()
{
    state = State::found;
    foundGain = juce::jlimit (-maxGainDb, maxGainDb, targetDb - getLoudest());
    if (onFound) onFound (foundGain);
}

juce::String InputLevel::getAdvice() const
{
    if (state != State::found) return {};
    if (highest > -0.1f) return "Your interface clips: turn it down there, then do this again";
    if (targetDb - getLoudest() > maxGainDb) return "The guitar is very quiet: turn your interface up";
    return {};
}

//==============================================================================
InputPanel::InputPanel (StGuitarProcessor& p, InputLevel& l) : BarPanel (area(), {}), proc (p), level (l)
{
    addAndMakeVisible (stop);
    stop.setFontHeight (13.5f * u * 1.21f);
    stop.onClick = [this] { setOpen (false); };
    resized();
}

void InputPanel::resized() { stop.setBounds (getWidth() - margin - 64, margin + 10, 50, 22); }

void InputPanel::openChanged()
{
    if (! isOpen()) { level.stop(); return; }
    fill = 0.0f;
    mark.snap (0.0f);
    lights.snap (0.0f);
}

void InputPanel::tickContent (double dt)
{
    const auto state = level.getState();
    fill = juce::jmax (onMeter (level.getNow()), fill - 0.9f * (float) dt);
    if (state != InputLevel::State::off)
    {
        remaining.clear();
        // the loudest playing goes to where the gain puts it: into the zone, once it is found
        mark.setTarget (onMeter (level.getLoudest() + gainDb()));
        if (mark.current <= 0.0f) mark.snap (mark.target);
        lights.setTarget (level.getProgress());
        if (state == InputLevel::State::found)
        {
            const float gain = level.getFoundGain();
            headline = "Input set to " + (gain < 0.0f ? minus : juce::String ("+")) + juce::String (std::abs (gain), 1) + " dB";
            detail = level.getAdvice().isNotEmpty() ? level.getAdvice() : "Your loudest notes now peak at about " + minus + "9 dBFS";
        }
        else if (state == InputLevel::State::silent)
        {
            headline = "Nothing came in";
            detail = "Look at the cable and at the input channel; nothing was changed";
        }
        else
        {
            const int seconds = juce::roundToInt (std::ceil ((1.0 - (double) level.getProgress()) * InputLevel::neededParts * InputLevel::partSeconds));
            remaining = juce::String (seconds) + (seconds == 1 ? " second more" : " seconds more");
            headline = "Play as hard as you ever will";
            detail = "Listening for your loudest notes";
        }
        const bool listens = state == InputLevel::State::listening;
        stop.setButtonText (listens ? "Stop" : "OK");
        stop.setTooltip (listens ? stopTip : "Closes this");
    }
    mark.tick (dt, 9.0f);
    lights.tick (dt, 12.0f);
    repaint();
}

void InputPanel::paint (juce::Graphics& g)
{
    BarPanel::paint (g);
    const float left = inside (16.0f, 0.0f).x, right = (float) (getWidth() - margin) - 16.0f;
    g.setColour (style::text());
    art::drawText (g, headline, left, inside (0.0f, 25.0f).y, art::font (17.0f * u, st::fonts::Weight::semibold));
    g.setColour (style::textDim());
    art::drawText (g, detail, left, inside (0.0f, 40.5f).y, art::font (13.0f * u));

    g.setColour (style::lines().withAlpha (0.3f));
    g.drawRoundedRectangle (stop.getBounds().toFloat().reduced (0.5f), 10.5f, 0.8f);

    // the level, with the zone its peaks belong in
    const juce::Rectangle<float> track (left, inside (0.0f, 57.0f).y, right - left, 9.0f);
    const auto at = [&track] (float v) { return track.getX() + track.getWidth() * v; };
    const bool hit = mark.current >= onMeter (targetLowDb) && mark.current <= onMeter (targetHighDb);
    const auto zone = track.withLeft (at (onMeter (targetLowDb))).withRight (at (onMeter (targetHighDb)));
    const auto zoneInk = hit ? style::inTarget() : style::lines();
    g.setColour (style::shadow().withAlpha (0.5f));
    g.fillRoundedRectangle (track, 4.5f);
    g.setColour (zoneInk.withAlpha (hit ? 0.3f : 0.16f));
    g.fillRect (zone);
    if (fill > 0.02f)
    {
        g.setGradientFill (juce::ColourGradient (style::meterBottom(), track.getX(), 0.0f, style::meterTop(), track.getRight(), 0.0f, false));
        g.fillRoundedRectangle (track.withRight (at (fill)).reduced (0.0f, 2.0f), 2.5f);
    }
    g.setColour (zoneInk.withAlpha (hit ? 0.95f : 0.55f));
    for (float x : { zone.getX(), zone.getRight() }) g.fillRect (juce::Rectangle<float> (1.0f, track.getHeight() + 5.0f).withCentre ({ x, track.getCentreY() }));
    if (mark.current > 0.01f)
    {
        g.setColour (hit ? style::inTarget() : style::white());
        g.fillRoundedRectangle (juce::Rectangle<float> (2.4f, track.getHeight() + 4.0f).withCentre ({ at (mark.current), track.getCentreY() }), 1.2f);
    }
    g.setColour (style::textFaint());
    const auto small = art::font (12.5f * u);
    art::drawText (g, minus + "12", zone.getX(), track.getBottom() + 12.5f, small, juce::Justification::horizontallyCentred);
    art::drawText (g, minus + "6", zone.getRight(), track.getBottom() + 12.5f, small, juce::Justification::horizontallyCentred);

    // how much it has heard
    const float y = inside (0.0f, 89.0f).y, step = 7.2f, on = lights.current * (float) InputLevel::neededParts;
    for (int i = 0; i < InputLevel::neededParts; ++i)
    {
        const juce::Point<float> c (left + 2.0f + step * (float) i, y);
        const float k = juce::jlimit (0.0f, 1.0f, on - (float) i);
        g.setColour (style::lines().withAlpha (0.22f).interpolatedWith (style::hot (style::red(), 0.1f), k));
        g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre (c));
    }
    if (remaining.isEmpty()) return;
    g.setColour (style::textFaint());
    art::drawText (g, remaining, left + step * (float) InputLevel::neededParts + 6.0f, y + 2.8f, small);
}

} // namespace stg
