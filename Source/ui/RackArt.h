#pragma once
#include "../art/Kit.h"
#include "../dsp/Settings.h"

namespace stg::art
{

/** A rack unit's drawing (picture 1G): the faceplate between grey rails, its knobs, the power switch and lamp, its display
    (the compressor's gain reduction, the delay's taps, the reverb's decay), in its colour. Built once per unit and size;
    painted with the unit's level.

    Stub of the foundation: the faceplate's outline. Branch build/views draws the rest. */
class RackArt
{
public:
    struct Control { juce::String paramId; juce::Point<float> centre; float radius = 16.0f; juce::String caption; };

    /** The size of a unit in the rack (pictures' units). */
    static juce::Rectangle<float> size (RackId);
    void build (RackId);
    RackId getUnit() const noexcept { return unit; }
    const std::vector<Control>& controls() const noexcept { return knobs; }
    void paint (juce::Graphics&, const juce::AffineTransform& toView, bool on, float level);

private:
    RackId unit = RackId::comp;
    LineArt art;
    std::vector<Control> knobs;
    juce::AffineTransform mapping;
};

} // namespace stg::art
