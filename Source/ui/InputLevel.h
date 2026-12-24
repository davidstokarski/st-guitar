#pragma once
#include "BarPanel.h"

namespace stg
{

/** The bar's meters: where a level stands from the foot (0) to the top (1). The upper levels get more room than the quiet ones,
    so that the target zone, where a guitar's peaks belong, is wide enough to aim at. */
inline float onMeter (float db) noexcept { return juce::square (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)); }
constexpr float targetLowDb = -12.0f, targetHighDb = -6.0f;

/** "Set Input Level": listens to a few seconds of playing and finds the input gain that brings its loudest notes to -9 dBFS,
    the middle of the meter's target zone. Silence between the notes doesn't count, and one knock on the guitar doesn't either:
    what is taken is the third loudest of the fifths of a second that were played. The bar feeds it, once per frame. */
class InputLevel
{
public:
    enum class State { off, listening, found, silent };

    void start();
    /** Ends it, at any time; the gain stays as it is. */
    void stop() noexcept { state = State::off; }
    /** The loudest sample of the last frame after the input gain, and that gain (dB). */
    void add (float peakDb, float gainDb, double dt);
    /** The gain it found (dB): called once. */
    std::function<void (float)> onFound;

    State getState() const noexcept { return state; }
    /** How much of the playing it needs it has heard (0..1). */
    float getProgress() const noexcept { return juce::jmin (1.0f, (float) played.size() / (float) neededParts); }
    /** The loudest playing so far, before the input gain (dBFS); -100 while there is none. */
    float getLoudest() const noexcept;
    float getFoundGain() const noexcept { return foundGain; }
    /** The last frame's level after the input gain (dBFS). */
    float getNow() const noexcept { return now; }
    /** What stands in the way of a good level, or empty: only the interface can help there. */
    juce::String getAdvice() const;

    static constexpr float targetDb = -9.0f, maxGainDb = 24.0f;
    static constexpr double partSeconds = 0.2, patience = 15.0;         // it gives up after so long without a note
    static constexpr int neededParts = 20;

private:
    State state = State::off;
    std::vector<float> played;                      // the peak of every part that was played, loudest first
    float partPeak = -100.0f, partGain = 0.0f, quietest = 0.0f, foundGain = 0.0f, highest = -100.0f, now = -100.0f;
    double partTime = 0.0, quietTime = 0.0, shownTime = 0.0;
    void finish();
};

/** What InputLevel is doing, under the Input fader: what to do, the level on its way into the target zone, a row of lights
    that fills up while there is playing, and Stop. Esc, Stop or a click on the view behind it ends the listening. */
class InputPanel : public BarPanel
{
public:
    InputPanel (StGuitarProcessor&, InputLevel&);

    static juce::Rectangle<float> area() noexcept { return { 14.0f, 121.0f, 316.0f, 104.0f }; }
    st::FlatButton& getStop() noexcept { return stop; }
    const juce::String& getHeadline() const noexcept { return headline; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    StGuitarProcessor& proc;
    InputLevel& level;
    static constexpr const char* stopTip = "Stop listening; the input gain stays as it is";
    st::FlatButton stop { "Stop", stopTip };
    juce::String headline, detail, remaining;
    float fill = 0.0f;                              // the level now, on the meter's scale; it falls slowly
    st::Animated mark, lights;                      // the loudest playing, on that scale; how many lights are on

    void openChanged() override;
    void tickContent (double dt) override;
    float gainDb() const { return proc.apvts.getRawParameterValue (ids::inputGain)->load (std::memory_order_relaxed); }
};

} // namespace stg
