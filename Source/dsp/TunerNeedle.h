#pragma once
#include "Tuner.h"

namespace stg
{

/** What the tuner's view shows of the readings: the note against a reference pitch and how far it is off, calm while the string is
    steady, quick when it moves; the last note stays for a while after it has faded. One thread. */
class TunerNeedle
{
public:
    static constexpr float inTune = 2.0f, outOfTune = 3.0f;             // cents: where it lights and where it goes out again

    void follow (Tuner::Reading r, float reference, double dt) noexcept
    {
        const auto passed = (float) dt;
        if (! (r.hz > 0.0f))
        {
            ringing = false;
            quiet += passed;
            steady = 0.0f;
            if (quiet > 0.05f) lit = false;
            return;
        }
        const float midi = 69.0f + 12.0f * std::log2 (r.hz / reference);
        const bool fresh = ! ringing && quiet > 0.25f;                   // a new stroke comes in at its place
        // a note keeps its name until the string is clearly nearer to the next one
        const float away = std::abs (midi - (float) current);
        if (current < 0 || fresh || away > 0.56f)
        {
            const int nearest = (int) std::lround (midi);
            if (nearest != current || fresh) { shown = 100.0f * (midi - (float) nearest); drift = 0.0f; steady = 0.0f; lit = false; }
            current = nearest;
        }
        ringing = true;
        quiet = 0.0f;
        hertz = r.hz;
        const float target = 100.0f * (midi - (float) current), off = target - shown;
        // calm while what is left is wobble (its mean stays near zero), quick when it goes somewhere
        drift += (off - drift) * (1.0f - std::exp (-passed / 0.10f));
        const float hurry = juce::jlimit (0.0f, 1.0f, (std::abs (drift) - 1.0f) / 6.0f);
        const float seconds = 0.12f + (0.03f - 0.12f) * std::sqrt (hurry);
        shown += off * (1.0f - std::exp (-passed / seconds));
        const bool near = std::abs (shown) < (lit ? outOfTune : inTune);
        steady = near ? steady + passed : 0.0f;
        lit = near && (lit || steady > 0.2f);
    }
    void clear() noexcept { *this = {}; }

    bool rings() const noexcept { return ringing; }
    /** MIDI number of the note that rings or rang last, -1 before the first. */
    int note() const noexcept { return current; }
    /** -50..50, a little further while a note keeps its name. */
    float cents() const noexcept { return shown; }
    float hz() const noexcept { return hertz; }
    /** Within 2 cents for a fifth of a second, until it is 3 off. */
    bool isInTune() const noexcept { return lit; }
    /** Seconds since it last rang. */
    float silence() const noexcept { return quiet; }

private:
    int current = -1;
    bool ringing = false, lit = false;
    float shown = 0.0f, drift = 0.0f, hertz = 0.0f, quiet = 1000.0f, steady = 0.0f;
};

} // namespace stg
