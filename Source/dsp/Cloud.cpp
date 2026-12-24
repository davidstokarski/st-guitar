#include "Cloud.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    // Lengths without a common measure, no two alike: the sides' differ, so the same guitar on both comes out wide.
    constexpr float kStageMs[2][8] { { 5.3f, 8.9f, 13.7f, 20.9f, 29.3f, 37.1f, 47.3f, 61.1f }, { 5.9f, 8.1f, 15.1f, 19.3f, 31.7f, 34.7f, 50.9f, 58.3f } };
    constexpr float kLineMs[16] { 83.0f, 89.3f, 97.1f, 104.9f, 113.3f, 121.9f, 131.7f, 141.1f, 151.9f, 163.3f, 174.7f, 187.1f, 199.9f, 213.7f, 227.9f, 241.3f };
    constexpr float kInnerMs[16] { 13.1f, 7.3f, 19.9f, 9.7f, 23.3f, 11.9f, 17.3f, 8.3f, 21.7f, 14.9f, 10.7f, 25.1f, 12.7f, 18.7f, 9.1f, 16.1f };
    constexpr float kDriftHz[4] { 0.43f, 0.61f, 0.49f, 0.55f };                      // two a side
    constexpr float kTurnHz[8] { 0.33f, 0.51f, 0.39f, 0.57f, 0.36f, 0.48f, 0.42f, 0.54f };
    constexpr float kTurn = 1.0f;                                                    // how far a pair of lines turns (radians)
    constexpr float kInner = 0.4f;                                                   // the allpasses in the tank
    constexpr float kSmall = 0.35f, kLarge = 1.9f;                                   // Size 0 and 10: the stages' lengths, times
    constexpr float kLowHz = 220.0f, kHighHz = 3400.0f;                              // below and above, the tail has its own decay
    constexpr float kLevel = 0.72f;                                                  // the tank: as loud as a Hall
    constexpr float kEarly = 0.2f;                                                   // the diffusers alone beside it
    constexpr float kOctave = 0.075f;                                                // per step of the knob: 5 = the first octave 3 dB below the note
    constexpr float kLn1000 = 6.90775528f;
    constexpr double kGlideMs = 50.0, kFadeMs = 30.0;

    /** Rows of a Hadamard matrix: patterns of signs that have nothing in common with each other. */
    constexpr float sign (int row, int column) noexcept { return std::popcount ((unsigned) (row & column)) % 2 != 0 ? -1.0f : 1.0f; }
    constexpr std::array<float, 16> pattern (int row) noexcept
    {
        std::array<float, 16> p {};
        for (int i = 0; i < 16; ++i) p[(size_t) i] = 0.25f * sign (row, i);
        return p;
    }
    // left and right go in, and come out, by patterns of their own
    alignas (16) constexpr auto kInL = pattern (5), kInR = pattern (10), kOutL = pattern (3), kOutR = pattern (12), kMix = pattern (9);

    float square (float x) noexcept { return x * x; }
    float onePole (float w) noexcept { return w / (1.0f + w); }

    /** n samples of a ring from `from` on; the first `silent` of them were never written. */
    void readRing (const float* ring, int mask, int from, int silent, float* out, int n) noexcept
    {
        silent = juce::jlimit (0, n, silent);
        std::fill_n (out, silent, 0.0f);
        const int start = (from + silent) & mask, count = n - silent, first = juce::jmin (count, mask + 1 - start);
        std::copy_n (ring + start, first, out + silent);
        std::copy_n (ring, count - first, out + silent + first);
    }

    void writeRing (float* ring, int mask, int from, const float* x, int n) noexcept
    {
        const int start = from & mask, first = juce::jmin (n, mask + 1 - start);
        std::copy_n (x, first, ring + start);
        std::copy_n (x + first, n - first, ring);
    }
}

//==============================================================================
void Cloud::prepare (double sampleRate)
{
    outer = sampleRate;
    factor = space::innerRateFactor (outer);
    fs = (float) (outer / factor);
    // flat to 18 kHz at 44.1, which is more than the high cut lets in
    near.design (7, 0.25 - 0.5 * 0.41);
    far.design (4, 0.25 - 0.25 * 0.41);
    preDelay.prepare (fs);
    lowCut.prepare (fs, true);
    highCut.prepare (fs, false);
    aboveLow.prepare (fs, true);
    aboveHigh.prepare (fs, false, 0.541);
    aboveHigher.prepare (fs, false, 1.307);
    above[0].prepare (fs, 80.0);
    above[1].prepare (fs, 90.0);

    // prime numbers of samples, so no two lines ever meet
    std::vector<int> used;
    const auto prime = [&used] (float samples)
    {
        for (int n = juce::jmax (3, juce::roundToInt (samples));; ++n)
        {
            bool good = std::find (used.begin(), used.end(), n) == used.end();
            for (int d = 2; good && d * d <= n; ++d) good = n % d != 0;
            if (good) { used.push_back (n); return n; }
        }
    };
    for (size_t l = 0; l < (size_t) kLines; ++l) lineLength[l] = prime (kLineMs[l] * 0.001f * fs);
    for (size_t l = 0; l < (size_t) kLines; ++l) innerLength[l] = prime (kInnerMs[l] * 0.001f * fs);

    // every delay has a ring of its own length
    wrap = 0;
    const auto place = [this] (std::vector<float>& all, Ring& ring, double samples)
    {
        const int size = juce::nextPowerOfTwo ((int) std::ceil (samples) + 32);
        ring = { (int) all.size(), size - 1 };
        all.resize (all.size() + (size_t) size);
        wrap = juce::jmax (wrap, ring.mask);
    };
    for (auto* v : { &stages, &lines, &inners }) *v = {};
    for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < (size_t) kStages; ++k) place (stages, stageRing[c][k], 0.001 * fs * (double) (kStageMs[c][k] * kLarge + 2.0f));
    for (size_t l = 0; l < (size_t) kLines; ++l) place (lines, lineRing[l], lineLength[l]);
    for (size_t l = 0; l < (size_t) kLines; ++l) place (inners, innerRing[l], innerLength[l]);
    for (auto* v : { &stages, &lines, &inners }) v->shrink_to_fit();
    ease = fx::blockCoeff (kGlideMs, fs, kTick);
    at = 0;
    reset();
}

void Cloud::reset() noexcept
{
    converters = {};
    come = 0;
    preDelay.reset();
    for (auto* c : { &lowCut, &highCut, &aboveLow, &aboveHigh, &aboveHigher }) c->reset();
    for (auto& a : above) a.reset();
    lowState = highState = {};
    age = tick = 0;
    progress = 0.0f;
    climbs = false;
    juce::uint32 number = 11;
    for (size_t i = 0; i < drift.size(); ++i) drift[i].start (kDriftHz[i], fs / kTick, number++);
    for (size_t i = 0; i < turns.size(); ++i) turns[i].start (kTurnHz[i], fs / kTick, 30u + number++);
    fresh = true;
}

//==============================================================================
/** Once a step: everything that moves gets its next goal. */
void Cloud::control (const Params& p) noexcept
{
    const auto knob = [] (float v) { return juce::jlimit (0.0f, 10.0f, v); };
    const float holding = p.hold ? 0.0f : 1.0f;
    const float wantedDecay = std::log2 (juce::jlimit (kLeastDecay, 20.0f, p.decaySeconds)), mod = knob (p.mod);
    const float wantedDepth = 1.5f * 0.001f * fs * juce::jmin (mod, 7.0f) / 7.0f, speed = mod <= 7.0f ? 1.0f : std::pow (3.0f, (mod - 7.0f) / 3.0f);
    if (! juce::exactlyEqual (p.size, lastSize) || ! juce::exactlyEqual (p.diffusion, lastDiffusion) || ! juce::exactlyEqual (p.decaySeconds, lastDecay)) aimStages (p);

    for (auto& d : drift) d.move (speed);
    for (auto& t : turns) t.move (1.0f);
    if (fresh)
    {
        fresh = false;
        open.snap (holding);
        depth.snap (wantedDepth);
        decay = wantedDecay;
        damping = knob (p.damping);
        low = knob (p.low);
        octave = knob (p.octave);
        climb.snap (kOctave * octave);
        length = goal;
        fade.snap (0.0f);
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < (size_t) kStages; ++k) stageGain[c][k].snap (gainGoal[c][k]);
        designTank();
        aimTank();
        keep = keepGoal;
        lowAdd = lowGoal;
        highAdd = highGoal;
        ramping = false;
        level.snap (level.goal);
        for (size_t i = 0; i < turns.size(); ++i) { cosine[i].snap (std::cos (kTurn * turns[i].sine)); sine[i].snap (std::sin (kTurn * turns[i].sine)); }
        for (int s = 0; s < 2; ++s) for (int k = 0; k < kStages; ++k) sway[(size_t) s][(size_t) k].snap (0.0f);
    }

    const float move = (float) (kTick / (0.001 * kGlideMs * fs));
    const float wasOpen = open.goal;
    open.aim (holding > wasOpen ? juce::jmin (holding, wasOpen + move) : juce::jmax (holding, wasOpen - move));
    depth.aim (depth.goal + ease * (wantedDepth - depth.goal));

    // while it holds, the tank's knobs wait: they would change how loud the held tail is
    bool moved = false;
    if (! p.hold)
    {
        moved = space::follow (decay, wantedDecay, ease);
        moved = space::follow (damping, knob (p.damping), ease) || moved;
        moved = space::follow (low, knob (p.low), ease) || moved;
    }
    if (moved) designTank(); else level.aim (level.goal);
    if (ramping)
    {
        keep = keepGoal;
        lowAdd = lowGoal;
        highAdd = highGoal;
        ramping = false;
    }
    if (moved || ! juce::exactlyEqual (open.goal, wasOpen)) aimTank();

    for (size_t i = 0; i < turns.size(); ++i)
    {
        const float angle = kTurn * turns[i].sine;
        cosine[i].aim (std::cos (angle));
        sine[i].aim (std::sin (angle));
    }
    moveStages();

    space::follow (octave, knob (p.octave), ease);
    climb.aim (kOctave * octave);
    if (climb.goal > 0.0f && ! climbs)
    {
        climbs = true;
        for (auto& a : above) a.reset();
        for (auto* c : { &aboveLow, &aboveHigh, &aboveHigher }) c->reset();
    }
    else if (climb.goal <= 0.0f && climb.now <= 0.0f) climbs = false;
}

/** The lengths and gains of the diffusers for the knobs: Size and Diffusion, and less of both for a short decay, which they
    would outlast otherwise. */
void Cloud::aimStages (const Params& p) noexcept
{
    lastSize = p.size;
    lastDiffusion = p.diffusion;
    lastDecay = p.decaySeconds;
    const float size = juce::jlimit (0.0f, 1.0f, p.size * 0.1f), diffusion = juce::jlimit (0.0f, 1.0f, p.diffusion * 0.1f), t = juce::jmax (kLeastDecay, p.decaySeconds);
    const float scale = kSmall * std::pow (kLarge / kSmall, size) * juce::jlimit (0.35f, 1.0f, std::sqrt (t / 3.0f)) * (0.2f + 0.8f * std::sqrt (diffusion));
    const float most = 0.70f * (1.0f - std::pow (1.0f - diffusion, 1.6f));
    for (size_t c = 0; c < 2; ++c)
        for (size_t k = 0; k < (size_t) kStages; ++k)
        {
            const float seconds = 0.001f * scale * kStageMs[c][k];
            goal[c][k] = juce::jmax (4.0f, seconds * fs);
            gainGoal[c][k] = juce::jmin (most, std::exp (-kLn1000 * seconds / (0.6f * t)));
        }
}

void Cloud::moveStages() noexcept
{
    if (progress >= 1.0f)
    {
        for (size_t c = 0; c < 2; ++c) length[c][(size_t) turn] = next[c][(size_t) turn];
        turn = (turn + 1) % kStages;
        progress = 0.0f;
        fade.snap (0.0f);
    }
    if (progress <= 0.0f)
        for (int k = 0; k < kStages; ++k)
        {
            const auto s = (size_t) ((turn + k) % kStages);
            if (juce::exactlyEqual (length[0][s], goal[0][s]) && juce::exactlyEqual (length[1][s], goal[1][s])) continue;
            turn = (int) s;
            for (size_t c = 0; c < 2; ++c) next[c][s] = goal[c][s];
            progress = 1.0e-6f;
            break;
        }
    if (progress > 0.0f)
    {
        progress = juce::jmin (1.0f, progress + (float) (kTick / (0.001 * kFadeMs * fs)));
        fade.aim (fx::smooth (progress));
    }

    for (size_t c = 0; c < 2; ++c)
        for (size_t k = 0; k < (size_t) kStages; ++k)
        {
            const auto& d = drift[2 * c + k / 4];
            sway[c][k].aim ((k % 4 < 2 ? 1.0f : -1.0f) * (k % 2 == 0 ? d.sine : d.cosine));
            stageGain[c][k].aim (stageGain[c][k].goal + ease * (gainGoal[c][k] - stageGain[c][k].goal));
        }
}

/** What each line loses on a round, from its length and the decay of each band. */
void Cloud::designTank() noexcept
{
    const float t = std::exp2 (decay), d = damping * 0.1f, w = 0.1f * low;
    const float air = 14.0f * std::pow (2.5f / 14.0f, d);                            // no real space keeps its top for long
    const float high = 1.0f / (1.0f / (0.95f * std::pow (0.17f / 0.95f, d) * t) + 1.0f / air);
    const float lows = t * (low < 5.0f ? 0.35f * std::pow (1.25f / 0.35f, w) : 0.66f + 0.69f * (2.0f * w - 1.0f));
    const float wLow = std::tan ((float) kPi * kLowHz / fs), wHigh = std::tan ((float) kPi * juce::jmin (kHighHz, 0.45f * fs) / fs), at1k = std::tan ((float) kPi * juce::jmin (1000.0f, 0.4f * fs) / fs);
    float mean = 0.0f;
    for (size_t l = 0; l < (size_t) kLines; ++l)
    {
        const float round = kLn1000 * (float) (lineLength[l] + innerLength[l]) / fs, mid = -round / t;
        lnLow[l] = -round * (1.0f / lows - 1.0f / t);
        lnHigh[l] = -round * (1.0f / high - 1.0f / t);
        // the shelves reach into the mids: what they take from 1 kHz the gain gives back (as long as the low mids don't ring on)
        const float gl = std::exp (lnLow[l]), gh = std::exp (lnHigh[l]);
        const auto left = [at1k] (float base, float add, float corner)
        {
            const float q = square (corner) + square (at1k), re = base + add * square (corner) / q, im = add * corner * at1k / q;
            return square (re) + square (im);
        };
        const float shelves = left (1.0f, gl - 1.0f, wLow / std::sqrt (gl)) * left (gh, 1.0f - gh, wHigh * std::sqrt (gh));
        lnMid[l] = juce::jmin (0.0f, mid + juce::jmin (-0.5f * std::log (shelves), -0.17f * mid));
        mean += std::exp (2.0f * mid) / (float) kLines;
    }
    // the less a tank loses, the more of what it is fed with builds up: this keeps it about as loud, whatever the decay
    level.aim (kLevel * std::sqrt ((float) kLines * (1.0f - mean)) * std::pow (0.5f * t, 0.08f));
}

/** The lines' gains for how far they are held. */
void Cloud::aimTank() noexcept
{
    const float wLow = std::tan ((float) kPi * kLowHz / fs), wHigh = std::tan ((float) kPi * juce::jmin (kHighHz, 0.45f * fs) / fs);
    for (size_t l = 0; l < (size_t) kLines; ++l)
    {
        const float gl = std::exp (open.goal * lnLow[l]), gh = std::exp (open.goal * lnHigh[l]);
        keepGoal[l] = std::exp (open.goal * lnMid[l]);
        lowGoal[l] = gl - 1.0f;
        highGoal[l] = gh - 1.0f;
        lowG[l] = onePole (wLow / std::sqrt (gl));
        highG[l] = onePole (wHigh * std::sqrt (gh));
        keepStep[l] = (keepGoal[l] - keep[l]) / (float) kTick;
        lowStep[l] = (lowGoal[l] - lowAdd[l]) / (float) kTick;
        highStep[l] = (highGoal[l] - highAdd[l]) / (float) kTick;
    }
    ramping = true;
}

//==============================================================================
void Cloud::allpass (int side, int stage, float* x, int n) noexcept
{
    const auto c = (size_t) side, k = (size_t) stage;
    float* d = stages.data() + stageRing[c][k].start;
    const int mask = stageRing[c][k].mask;
    const auto read = [d, mask, this] (int i, float delay)
    {
        const int whole = (int) delay, w = at + i - whole;
        if (whole + 2 > age + i) return 0.0f;
        return space::between (d[(w + 1) & mask], d[w & mask], d[(w - 1) & mask], d[(w - 2) & mask], delay - (float) whole);
    };
    // short stages move less: never more than an eighth of their length
    const float whole = 0.012f * fs, now = length[c][k], then = next[c][k], share = juce::jmin (1.0f, now / whole), shareThen = juce::jmin (1.0f, then / whole);
    const bool fading = progress > 0.0f && stage == turn;
    auto& gain = stageGain[c][k];
    auto& move = sway[c][k];
    Ramp reach = depth, cross = fade;
    for (int i = 0; i < n; ++i)
    {
        const float moved = reach.next() * move.next(), g = gain.next();
        float y = read (i, now + share * moved);
        if (fading) y += cross.next() * (read (i, then + shareThen * moved) - y);
        const float v = x[i] + g * y;
        d[(at + i) & mask] = v;
        x[i] = y - g * v;
    }
}

void Cloud::diffuse (float* l, float* r, int n) noexcept
{
    constexpr float half = 0.70710678f;
    for (int k = 0; k < kStages; ++k)
    {
        allpass (0, k, l, n);
        allpass (1, k, r, n);
        if (k % 2 != 0 && k < kStages - 1)
            for (int i = 0; i < n; ++i)
            {
                const float a = l[i], b = r[i];
                l[i] = half * (a + b);
                r[i] = half * (a - b);
            }
    }
    depth.now += depth.step * (float) n;
    fade.now += fade.step * (float) n;
}

/** l, r: in what comes from the diffusers, out what is heard. */
void Cloud::tank (float* l, float* r, int n) noexcept
{
    constexpr int fours = kLines / 4;
    alignas (16) float y[kTick][kLines], z[kTick][kLines];
    for (int k = 0; k < kLines; ++k)
    {
        float in[kTick], past[kTick], now[kTick];
        const auto c = (size_t) k;
        float* inner = inners.data() + innerRing[c].start;
        readRing (lines.data() + lineRing[c].start, lineRing[c].mask, at - lineLength[c], lineLength[c] - age, in, n);
        readRing (inner, innerRing[c].mask, at - innerLength[c], innerLength[c] - age, past, n);
        for (int i = 0; i < n; ++i) now[i] = in[i] + kInner * past[i];
        for (int i = 0; i < n; ++i) y[i][k] = past[i] - kInner * now[i];
        writeRing (inner, innerRing[c].mask, at, now, n);
    }
    const auto total = [] (Float4 v) { return lane (v, 0) + lane (v, 1) + lane (v, 2) + lane (v, 3); };
    for (int i = 0; i < n; ++i)
    {
        float* a = y[i];
        Float4 left = four (0.0f), right = four (0.0f);
        for (int q = 0; q < fours; ++q)
        {
            const int k = 4 * q;
            const Float4 v = load4 (a + k);
            left += load4 (kOutL.data() + k) * v;
            right += load4 (kOutR.data() + k) * v;
            if (ramping)
            {
                store4 (keep.data() + k, load4 (keep.data() + k) + load4 (keepStep.data() + k));
                store4 (lowAdd.data() + k, load4 (lowAdd.data() + k) + load4 (lowStep.data() + k));
                store4 (highAdd.data() + k, load4 (highAdd.data() + k) + load4 (highStep.data() + k));
            }
            const Float4 s = load4 (lowState.data() + k), u = (v - s) * load4 (lowG.data() + k), deep = u + s;
            store4 (lowState.data() + k, deep + u);
            const Float4 b = v + load4 (lowAdd.data() + k) * deep;
            const Float4 t = load4 (highState.data() + k), w = (b - t) * load4 (highG.data() + k), dull = w + t;
            store4 (highState.data() + k, dull + w);
            store4 (a + k, load4 (keep.data() + k) * (b + load4 (highAdd.data() + k) * (b - dull)));
        }
        // the level is on what goes in: a turn of Decay leaves what rings already as loud as it is
        const float loud = level.next(), inL = loud * l[i], inR = loud * r[i];
        l[i] = kEarly * l[i] + total (left);
        r[i] = kEarly * r[i] + total (right);

        for (int h = kLines / 2; h > 0; h /= 2)
            for (int s = 0; s < kLines; s += 2 * h)
                for (int k = s; k < s + h; ++k)
                {
                    const float u = a[k], v = a[k + h];
                    a[k] = u + v;
                    a[k + h] = u - v;
                }
        for (int k = 0; k < kLines / 2; ++k)
        {
            const auto e = (size_t) (2 * k), o = e + 1;
            const float u = kMix[e] * a[(5 * e + 3) % kLines], v = kMix[o] * a[(5 * o + 3) % kLines];
            const float c = cosine[(size_t) k].next(), s = sine[(size_t) k].next();
            z[i][e] = c * u - s * v + kInL[e] * inL + kInR[e] * inR;
            z[i][o] = s * u + c * v + kInL[o] * inL + kInR[o] * inR;
        }
    }
    for (int k = 0; k < kLines; ++k)
    {
        const auto ring = lineRing[(size_t) k];
        float* line = lines.data() + ring.start;
        for (int i = 0; i < n; ++i) line[(at + i) & ring.mask] = z[i][k];
    }
}

//==============================================================================
/** At the inner rate, in place. */
void Cloud::run (float* l, float* r, int n, const Params& p) noexcept
{
    const float cutLow = 220.0f * std::pow (45.0f / 220.0f, juce::jlimit (0.0f, 1.0f, p.low * 0.1f));
    const float cutHigh = 14000.0f * std::pow (4500.0f / 14000.0f, juce::jlimit (0.0f, 1.0f, p.damping * 0.1f));
    // what is above this gets no octave: an octave above an amp's bite is only fizz
    const float cutAbove = 5000.0f * std::pow (2000.0f / 5000.0f, juce::jlimit (0.0f, 1.0f, p.damping * 0.1f));
    for (int done = 0; done < n;)
    {
        if (tick == 0) control (p);
        const int m = juce::jmin (n - done, kTick - tick);
        float* x = l + done;
        float* y = r + done;
        float gate[kTick];
        for (int i = 0; i < m; ++i)
        {
            gate[i] = open.next();
            x[i] *= gate[i];
            y[i] *= gate[i];
        }
        preDelay.process (x, y, m, p.preDelayMs);
        if (climbs)
        {
            float up[2][kTick];
            above[0].read (up[0], m);
            above[1].read (up[1], m);
            for (int i = 0; i < m; ++i)
            {
                const float g = climb.next() * gate[i];
                x[i] += g * up[0][i];
                y[i] += g * up[1][i];
            }
        }
        lowCut.process (x, y, m, cutLow);
        highCut.process (x, y, m, cutHigh);
        diffuse (x, y, m);
        tank (x, y, m);
        if (climbs)
        {
            float a[kTick], b[kTick];
            std::copy_n (x, m, a);
            std::copy_n (y, m, b);
            aboveLow.process (a, b, m, 180.0f);
            aboveHigh.process (a, b, m, cutAbove);
            aboveHigher.process (a, b, m, cutAbove);
            above[0].write (a, m);
            above[1].write (b, m);
        }
        at = (at + m) & wrap;
        tick = (tick + m) % kTick;
        age = juce::jmin (age + m, 1 << 24);
        done += m;
    }
}

void Cloud::process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p) noexcept
{
    const FastNoDenormals quick;
    if (factor == 1)
    {
        std::copy_n (inL, n, outL);
        std::copy_n (inR, n, outR);
        run (outL, outR, n, p);
        return;
    }
    float inside[2][kMaxChunk];
    const float* in[2] { inL, inR };
    float* out[2] { outL, outR };
    int m = 0;
    const int before = come;
    for (int c = 0; c < 2; ++c)
    {
        auto& s = converters[(size_t) c];
        come = before;
        m = 0;
        for (int i = 0; i < n; ++i)
        {
            s.in[(size_t) come] = in[c][i];
            if (++come < factor) continue;
            come = 0;
            const double v = factor == 2 ? near.down (s.in[0], s.in[1], s.downNear)
                                         : near.down (far.down (s.in[0], s.in[1], s.downFar), far.down (s.in[2], s.in[3], s.downFar), s.downNear);
            inside[c][m++] = (float) v;
        }
    }
    run (inside[0], inside[1], m, p);
    for (int c = 0; c < 2; ++c)
    {
        auto& s = converters[(size_t) c];
        int phase = before, k = 0;
        for (int i = 0; i < n; ++i)
        {
            if (++phase == factor)
            {
                phase = 0;
                double a = 0.0, b = 0.0, d = 0.0, e = 0.0;
                near.up (inside[c][k++], a, b, s.upNear);
                if (factor == 4)
                {
                    const double first = a, second = b;
                    far.up (first, a, b, s.upFar);
                    far.up (second, d, e, s.upFar);
                }
                s.out = { (float) a, (float) b, (float) d, (float) e };
            }
            out[c][i] = s.out[(size_t) phase];
        }
    }
}

} // namespace stg
