#include "SpringTank.h"

namespace stg
{

using namespace st::dsp;
using circuit::onePoleGain;

namespace
{
    constexpr float kLeastDecay = 0.3f;                  // the first way through a spring takes a tenth of that
    constexpr float kShort = 0.85f, kLong = 1.2f;        // Size 0 and 10
    constexpr double kLossHz = 3600.0;                   // Damping at its default: the amp's springs
    constexpr double kSwayMs = 0.15;                     // Mod 10
    constexpr double kUsual = 0.25;                      // a guitar as loud as this leaves the driver as it came, whatever Dwell is
    constexpr double kLevel = 2.0;                       // behind an amp, within 2 dB of a Hall
}

void SpringTank::prepare (double sampleRate)
{
    fs = sampleRate;
    preDelay.prepare (fs);
    for (size_t s = 0; s < sides.size(); ++s) sides[s].design.prepare (fs, s == 1);
    gTop = onePoleGain (7500.0, fs);
    step = juce::jmax (1, juce::roundToInt (fs / 3000.0));
    ease = fx::blockCoeff (50.0, fs, step);
    reset();
}

void SpringTank::reset() noexcept
{
    constexpr double hz[2][kLanes] { { 0.37, 0.53, 0.41, 0.59 }, { 0.49, 0.43, 0.57, 0.35 } };
    preDelay.reset();
    juce::uint32 number = 61;
    for (size_t s = 0; s < sides.size(); ++s)
    {
        auto& side = sides[s];
        side.spring.reset();
        side.motion = {};
        side.top = {};
        side.driven = 0.0;
        side.root = 1.0;
        for (size_t l = 0; l < (size_t) kLanes; ++l) side.sway[l].start (hz[s][l], fs / step, number++);
    }
    count = left = 0;
    fresh = true;
}

/** Once a step. */
void SpringTank::control (const Params& p) noexcept
{
    const auto knob = [] (float v) { return juce::jlimit (0.0f, 10.0f, v); };
    const float wantedDecay = std::log2 (juce::jlimit (kLeastDecay, 20.0f, p.decaySeconds)), wantedSize = kShort * std::pow (kLong / kShort, 0.1f * knob (p.size));
    if (fresh)
    {
        decay = wantedDecay;
        damping = knob (p.damping);
        low = knob (p.low);
        mod = knob (p.mod);
        dwell = knob (p.dwell);
        size = wantedSize;
        for (auto& s : sides) for (size_t l = 0; l < (size_t) kLanes; ++l) s.design.delay[l] = s.design.delayFor (l, size);
        design();
        arrive();
        fresh = false;
    }
    arrive();

    bool moved = space::follow (decay, wantedDecay, ease);
    moved = space::follow (damping, knob (p.damping), ease) || moved;
    moved = space::follow (low, knob (p.low), ease) || moved;
    moved = space::follow (dwell, knob (p.dwell), ease) || moved;
    space::follow (mod, knob (p.mod), ease);

    // a new size: one spring after the other fades over to its new length, so none ever bends its pitch
    auto& fading = sides[0].motion;
    if (fading.lane >= 0 && fading.fade >= 1.0f)
    {
        for (auto& s : sides)
        {
            s.design.delay[(size_t) turn] = s.motion.delay;
            s.motion.lane = -1;
        }
        turn = (turn + 1) % kLanes;
        --left;
        moved = true;
    }
    if (fading.lane < 0)
    {
        if (! juce::exactlyEqual (size, wantedSize)) { size = wantedSize; left = kLanes; }
        if (left > 0)
            for (auto& s : sides)
            {
                s.motion.lane = turn;
                s.motion.delay = s.design.delayFor ((size_t) turn, size);
                s.motion.fade = 0.0f;
            }
    }
    if (moved) design();

    const auto far = (float) (0.001 * kSwayMs * sides[0].design.inside) * 0.1f * mod;
    for (auto& s : sides)
        for (size_t l = 0; l < (size_t) kLanes; ++l)
        {
            s.sway[l].move (1.0f);
            s.swayStep[l] = (far * s.sway[l].sine - s.motion.sway[l]) / (float) step;
        }
}

/** Where the last step was going to, exactly. */
void SpringTank::arrive() noexcept
{
    for (auto& s : sides)
    {
        s.design.gain = s.gainGoal;
        s.design.loss = s.lossGoal;
        s.gainStep = s.lossStep = {};
    }
    push = pushGoal;
    pull = pullGoal;
    level = levelGoal;
    pushStep = pullStep = levelStep = 0.0;
}

void SpringTank::design() noexcept
{
    const double t = std::exp2 ((double) decay), darker = std::exp2 (0.25 * (4.4 - (double) damping));
    double mean = 0.0;
    for (auto& s : sides)
    {
        const double at1k = std::tan (circuit::kPi * 1000.0 / s.design.inside);
        for (size_t l = 0; l < (size_t) kLanes; ++l)
        {
            // what a round may leave of 1 kHz; and of the lows, which must not ring on for more than a quarter longer
            const double wanted = std::pow (10.0, -3.0 * s.design.roundAt (l, 1000.0) / t), most = std::pow (10.0, -3.0 * s.design.roundAt (l, 100.0) / (1.25 * t));
            // a long decay leaves a spring more of its top, or the lows would outlast everything else
            const double least = at1k / std::sqrt (juce::jmax (1.0e-6, juce::square (most / wanted) - 1.0));
            const double corner = darker * juce::jmax (least, std::tan (circuit::kPi * kLossHz / s.design.inside));
            const double left1k = 1.0 / std::sqrt (1.0 + juce::square (at1k / corner));
            s.gainGoal[l] = (float) juce::jmin (most, wanted / left1k);
            s.lossGoal[l] = (float) (corner / (1.0 + corner));
            s.gainStep[l] = (s.gainGoal[l] - s.design.gain[l]) / (float) step;
            s.lossStep[l] = (s.lossGoal[l] - s.design.loss[l]) / (float) step;
            mean += 0.125 * wanted * wanted;
        }
        s.design.gLow = onePoleGain (320.0 * std::exp2 (1.0 - 0.2 * (double) low), fs);
    }
    pushGoal = 0.5 * std::pow (16.0, 0.1 * (double) dwell);
    pullGoal = std::sqrt (1.0 + juce::square (pushGoal * kUsual)) / pushGoal;
    levelGoal = kLevel * std::sqrt (1.0 - mean) * std::pow (0.5 * t, 0.08);
    pushStep = (pushGoal - push) / step;
    pullStep = (pullGoal - pull) / step;
    levelStep = (levelGoal - level) / step;
}

void SpringTank::process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p) noexcept
{
    const FastNoDenormals quick;
    std::copy_n (inL, n, outL);
    std::copy_n (inR, n, outR);
    preDelay.process (outL, outR, n, p.preDelayMs);
    const auto fadeStep = (float) (1.0 / (0.03 * fs));
    for (int done = 0; done < n;)
    {
        if (count == 0) control (p);
        const int m = juce::jmin (n - done, step - count);
        const double push0 = push, pull0 = pull, level0 = level;
        for (size_t c = 0; c < sides.size(); ++c)
        {
            auto& s = sides[c];
            float* x = (c == 0 ? outL : outR) + done;
            push = push0;
            pull = pull0;
            level = level0;
            for (int i = 0; i < m; ++i)
            {
                push += pushStep;
                pull += pullStep;
                level += levelStep;
                for (size_t l = 0; l < (size_t) kLanes; ++l)
                {
                    s.design.gain[l] += s.gainStep[l];
                    s.design.loss[l] += s.lossStep[l];
                    s.motion.sway[l] += s.swayStep[l];
                }
                if (s.motion.lane >= 0) s.motion.fade = juce::jmin (1.0f, s.motion.fade + fadeStep);
                double v = x[i];
                for (auto& t : s.top) v = t.lp (v, gTop);
                // x / sqrt (1 + x x), averaged between two samples: nothing folds back
                v *= push;
                const double root = std::sqrt (1.0 + v * v), driven = level * pull * (v + s.driven) / (root + s.root);
                s.driven = v;
                s.root = root;
                x[i] = circuit::settled (s.spring.run (driven, s.design, &s.motion));
            }
        }
        count = (count + m) % step;
        done += m;
    }
}

} // namespace stg
