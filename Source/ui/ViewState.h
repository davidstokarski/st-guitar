#pragma once
#include "../PluginProcessor.h"

namespace stg
{

/** The five views, in the notch's order. */
enum class View { pedals, amp, cab, eq, effects };
constexpr int kNumViews = 5;
inline const char* viewName (View v)
{
    static const char* names[] = { "Pedals", "Amp", "Cab", "EQ", "Effects" };
    return names[juce::jlimit (0, kNumViews - 1, (int) v)];
}

/** What the window shows, shared by its parts: the view and the EQ's chosen band. Kept in uiState, so it comes back with
    the session; never part of a preset. Message thread only. Listeners are told after a change. */
class ViewState : public juce::ChangeBroadcaster
{
public:
    explicit ViewState (StGuitarProcessor& p) : proc (p) {}

    View view() const                 { return (View) get ("view", (int) View::amp, kNumViews - 1); }
    void setView (View v)             { set ("view", (int) v); }

    /** The chosen band of the EQ, or -1 (also when its slot isn't used any more). */
    int eqBand() const
    {
        const int b = (int) proc.uiState.getProperty ("eqBand", 3);
        if (! juce::isPositiveAndBelow (b, limits::numBands)) return -1;
        auto* used = proc.apvts.getRawParameterValue (ids::band (b, "used"));
        return used != nullptr && used->load() >= 0.5f ? b : -1;
    }
    void setEqBand (int b)            { set ("eqBand", juce::jlimit (-1, limits::numBands - 1, b)); }

    StGuitarProcessor& processor() const noexcept { return proc; }

private:
    StGuitarProcessor& proc;
    int get (const char* key, int fallback, int most) const { return juce::jlimit (0, most, (int) proc.uiState.getProperty (key, fallback)); }
    void set (const char* key, int v)
    {
        if (proc.uiState.hasProperty (key) && (int) proc.uiState.getProperty (key) == v) return;
        proc.uiState.setProperty (key, v, nullptr);
        sendChangeMessage();
    }
};

} // namespace stg
