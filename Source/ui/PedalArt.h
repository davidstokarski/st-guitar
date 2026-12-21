#pragma once
#include "../art/Kit.h"
#include "../dsp/Settings.h"

namespace stg::art
{

/** A pedal's drawing (picture 1A): its enclosure in its colour, knobs (amp knobs, smaller), the footswitch, the lamp, its
    name engraved. Built once per pedal and size; painted with the pedal's level (dark and grey when it is off).

    Stub of the foundation: the enclosure's outline. Branch build/views draws the rest. */
class PedalArt
{
public:
    struct Control { juce::String paramId; juce::Point<float> centre; float radius = 14.0f; juce::String caption; };

    /** The size of a pedal on the board (pictures' units). */
    static juce::Rectangle<float> size (PedalId);
    void build (PedalId);
    PedalId getPedal() const noexcept { return pedal; }
    const std::vector<Control>& controls() const noexcept { return knobs; }
    /** `toView` places the pedal (its top left at the origin of the pictures' units it was built in). */
    void paint (juce::Graphics&, const juce::AffineTransform& toView, bool on, float level);

private:
    PedalId pedal = PedalId::drive;
    LineArt art;
    std::vector<Control> knobs;
    juce::AffineTransform mapping;
};

} // namespace stg::art
