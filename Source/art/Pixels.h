#pragma once
#include <juce_graphics/juce_graphics.h>

namespace stg::art
{

/** Premultiplied 32-bit pixels, two channels at a time. */
inline constexpr juce::uint32 everyOtherChannel = 0x00ff00ffu;

/** A pixel at `share` (0..256) of its strength. */
inline juce::uint32 part (juce::uint32 p, juce::uint32 share) noexcept
{
    constexpr juce::uint32 half = 0x00800080u;
    return ((((p & everyOtherChannel) * share + half) >> 8) & everyOtherChannel) | ((((p >> 8) & everyOtherChannel) * share + half) & ~everyOtherChannel);
}

/** `p` laid over another one (no channel comes out above 255, whatever its alpha). */
inline juce::uint32 over (juce::uint32 under, juce::uint32 p) noexcept
{
    const juce::uint32 a = p >> 24;
    return p + part (under, 256u - a - (a >> 7));
}

} // namespace stg::art
