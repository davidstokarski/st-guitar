#pragma once
#include "GatePanel.h"

namespace stg
{

/** The Doubler as it is meant to be heard: two players, left and right, and the notes they play going out from each as rings.
    Both play the same ones, but on every note one of them comes a little later: its rings are red, and the band in front of
    them, up to a fine ring where the other one is already, is by how much (drawn larger than life, or nobody would see it).
    They stand as far apart as Width says; while the Doubler is off there is only one, in the middle. The rings are the
    guitar's own level running outwards; in silence they stand still, as an example of what Time and Loose do.

    The picture depends only on the distance to each player, so it is made from two lists of colours (an entry for every
    quarter of a pixel of distance) in which each pixel looks up its two distances. */
class DoublerTakes : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DoublerTakes (StGuitarProcessor&);
    /** Starts afresh, with no notes: it did not tick for a while. */
    void restart();
    void tick (double dt);
    void paint (juce::Graphics&) override;

    /** Where the notes come from: the engine's Doubler (tests put in their own). */
    std::function<Doubler::Look()> readLook;

    /** A note of the two takes. */
    struct Note
    {
        double onset = 0.0;             // in frames of the level history
        float distanceMs = 0.0f;
        int first = 0;                  // the side that had it first
    };
    const std::vector<Note>& getNotes() const noexcept { return notes; }
    const std::vector<Note>& getExample() const noexcept { return example; }
    /** How far apart the settings let the notes be: the least and the most (ms). */
    juce::Range<float> getDistances() const;
    /** How far each player stands from the middle now (px). */
    float getSpread() const noexcept { return spread.current; }
    /** 1 while there is something to hear, 0 while the example shows. */
    float getLive() const noexcept { return live.current; }

    static constexpr float playerRadius = 12.5f, furthest = 158.0f;         // px, as all of these
    static constexpr float reach = 330.0f;                                  // where the rings have faded out
    static constexpr float perSecond = 150.0f, perMs = 1.35f;               // how fast they go; a millisecond between the two

private:
    StGuitarProcessor& proc;
    st::HistoryReader reader;
    st::SmoothScroll scroll;
    std::vector<Note> notes, example;
    uint32_t heard = 0;                 // the engine's count of notes
    juce::int64 seenTo = 0;             // the end of the level history when it was read last
    bool started = false, dirty = true;
    double sinceSound = 100.0, sinceAudio = 0.0;
    float exampleTime = -1.0f, exampleLoose = -1.0f;
    st::Animated spread, on, live;
    std::array<st::Animated, 2> flash;  // the players light up as their notes set off

    juce::Image image;
    float scale = 0.0f;                 // image pixels to a px
    std::array<std::vector<juce::uint32>, 2> rings;
    std::array<std::vector<int>, 2> distances;
    std::vector<juce::uint32> across;

    float value (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load (std::memory_order_relaxed); }
    float widthInPixels() const;
    float strengthAt (double onset) const;
    void takeNote();
    void makeExample();
    struct Light;
    void addRings (int side, const std::vector<Note>&, bool isLive, float share, std::vector<Light>&) const;
    void renderRings (int side);
    void render();
};

//==============================================================================
/** The Doubler's switch as a line icon, lit while it is on, with its state beside it. */
class PowerSwitch : public ParameterControl
{
public:
    PowerSwitch (StGuitarProcessor&, const juce::String& paramId, const juce::String& name, const juce::String& tooltip);
    void tick (double dt);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { wheelFlips (e, w); }

private:
    const juce::String name;
    st::Animated light;
    bool isOn() const noexcept { return normValue >= 0.5f; }
    void valueChanged() override { repaint(); }
};

//==============================================================================
/** Everything the Doubler has, under its fader in the bar, opened and closed like the gate's: the two players, its switch,
    Time (how far apart the two takes are on average), Loose (how much every note differs) and Width, and by how much the last
    note missed; before the first one, how far apart the notes will be. */
class DoublerPanel : public BarPanel
{
public:
    explicit DoublerPanel (StGuitarProcessor&);

    /** The panel in the window (px): the gate's place, mirrored; as deep as it takes to cover the names on every amp's plate. */
    static juce::Rectangle<float> area() noexcept { return { 496.0f, 121.0f, 560.0f, 316.0f }; }
    DoublerTakes& getTakes() noexcept { return takes; }
    PowerSwitch& getPower() noexcept { return power; }
    LineKnob& getKnob (int i) noexcept { return i == 0 ? time : i == 1 ? loose : width; }
    /** What stands beside the knobs: "Last note", "Right 9.4 ms later"; or "Notes", "3 to 17 ms apart". */
    const juce::String& getWordsTitle() const noexcept { return title; }
    const juce::String& getWords() const noexcept { return words; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    DoublerTakes takes;
    PowerSwitch power;
    LineKnob time, loose, width;
    juce::String title, words;
    double shownOnset = -1.0, sinceChange = 1.0;
    st::Animated lit;                                   // the words and the knobs fade while it is off

    void openChanged() override { if (isOpen()) takes.restart(); }
    void tickContent (double dt) override;
    juce::Rectangle<int> wordsArea() const;
};

} // namespace stg
