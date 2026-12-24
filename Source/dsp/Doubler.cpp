#include "Doubler.h"

namespace stg
{

using namespace st::dsp;

/*  How far two takes of one part are apart is not a guess: players on a click have beats that scatter by about 9 ms, so two takes
    are 7 ms apart on average, and either one is first. In tune they differ by a few cents a note, in level by about a decibel.
    A copy that is only late, or only out of tune, stays a copy: in mono it combs, in stereo it leans to the side that is first.
    The allpasses are what makes the second amp worth its while: they give it another wave to distort. */
namespace
{
    // What the second player does differently, as standard deviations at Loose 50 % (they scale with it, 0 .. 100 %)
    constexpr double kCents = 3.0, kLevelDb = 0.8, kBellDb = 1.5, kTiltDb = 0.9;
    // The distance as shares of Time: |a normal number|, neither so close that the copy were only a filter nor a flam. Mean 1
    constexpr double kSpread = 0.92, kLeastOfAll = 0.35;
    constexpr double kShortestMs = 1.8, kBeyondMs = 15.0;

    // Moving the tap: under the first take's attack, while both places still play the old note; or, with no room for that, later
    constexpr double kHeardMs = 1.5, kSpareMs = 0.3, kSpliceMs = 1.5, kTightestMs = 0.7, kLateMs = 28.0, kPastMs = 12.0, kLateSpliceMs = 4.0;
    constexpr double kTurnSeconds = 0.15;                           // the tuning turns round this long before the tap runs out of room,
    constexpr double kRoomSeconds = 3.0;                            // starts the way in which that takes longer than this, if there is one,
    constexpr double kPull = 0.01;                                  // and goes this fast to where a new Time wants it (17 cents)

    constexpr double kPhaseLowHz = 90.0, kPhaseHighHz = 1500.0;     // the allpasses' range: any higher and they soften the pick
    constexpr double kPhaseQ = 0.7, kWander = 0.12 /* octaves */;
    constexpr std::array<double, 2> kBellLowHz { 250.0, 900.0 }, kBellHighHz { 900.0, 3500.0 }, kBellQ { 1.0, 1.2 };
    constexpr double kTiltHz = 1000.0;

    constexpr double kSwapMs = 15.0;
    constexpr int kMostStays = 2;                                   // three notes in a row with the same side first
    constexpr double kLowsGain = 0.891;                             // -1 dB: in mono both sides' lows add up, two takes only by half as much

    double onePole (double hz, double fs) noexcept { const double t = std::tan (kPi * hz / fs); return t / (1.0 + t); }
}

//==============================================================================
void Doubler::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    ms = 0.001 * fs;
    const int length = juce::nextPowerOfTwo ((int) std::ceil (80.0 * ms) + kMaxChunk);
    mask = length - 1;
    line.assign ((size_t) length, 0.0f);

    between = SincTable::shared (512);
    picks.prepare (fs, 0.03);
    hop = juce::jmax (1, juce::roundToInt (fs / 6000.0));
    const double seconds = hop / fs;
    const auto ease = [] (double step, double time) { return 1.0 - std::exp (-step / time); };
    easeBend = ease (seconds, 0.12);
    easeCorner = ease (seconds, 0.0012);
    easeHand = ease (1.0 / fs, 0.0012);
    wanderKeep = 1.0 - ease (seconds, 1.2);
    wanderStep = kWander * std::sqrt (3.0 * (1.0 - wanderKeep * wanderKeep));      // from even random numbers, -1 .. 1
    easeWander = ease (seconds, 0.15);
    tiltG = onePole (kTiltHz, fs);
    sideStep = 1.0 / (kSwapMs * ms);
    switchStep = 1.0 / (20.0 * ms);
    width.prepare (fs, 20.0);
    reset();
}

void Doubler::reset() noexcept
{
    std::fill (line.begin(), line.end(), 0.0f);
    newest = 0;
    random.setSeed (5);
    drift.setSeed (6);
    fresh = true;
    running = on = false;
    share = placing = 0.0;
}

/** It comes on: the second take as far away as Time says, its hand at rest, the first take on the left. */
void Doubler::start (const DoublerParams& p) noexcept
{
    picks.reset();
    distance = was = p.timeMs * ms;
    fade = 1.0;
    nextIn = swapIn = -1;
    slope = bend = 0.0;
    hopLeft = 0;
    const double step = std::log2 (kPhaseHighHz / kPhaseLowHz) / kPhasers;
    for (int i = 0; i < kPhasers; ++i) wanted[(size_t) i] = { std::log2 (kPhaseLowHz) + step * (i + 0.5), 1.0 / kPhaseQ };
    for (size_t i = 0; i < kBells; ++i) wanted[kPhasers + i] = { 0.5 * std::log2 (kBellLowHz[i] * kBellHighHz[i]), 1.0 / kBellQ[i] };
    places = wanted;
    wanders = {};
    gains = gainsWanted = { 0.0, 0.0, 1.0, 1.0 };
    for (auto& s : sections) s.clear();
    for (auto& s : splits) s.clear();
    highs = {};
    lows = tilt = {};
    side = 0.0;
    sideWanted = stays = 0;
    width.setCurrentAndTarget (juce::jlimit (0.0f, 1.0f, p.width));
    opened = turned = spread = -1.0;
}

//==============================================================================
double Doubler::normal() noexcept
{
    const double u = 1.0 - random.nextDouble(), v = random.nextDouble();
    return std::sqrt (-2.0 * std::log (juce::jmax (1.0e-300, u))) * std::cos (kTwoPi * v);
}

double Doubler::distanceMs (double timeMs, double loose, double draw) noexcept
{
    const double spreading = 0.3 + 1.4 * juce::jlimit (0.0, 1.0, loose);
    return juce::jlimit (kShortestMs, timeMs + kBeyondMs, timeMs * juce::jmax (kLeastOfAll, 1.0 + spreading * (draw - 1.0)));
}

double Doubler::drawDistance (const DoublerParams& p) noexcept
{
    double u = 1.0;
    for (int k = 0; k < 20; ++k)
        if (const double d = std::abs (kSpread * normal()); d >= kLeast && d <= kMost) { u = d; break; }
    return distanceMs (p.timeMs, p.loose, u) * ms;
}

/** Between these the distance may run while a note rings (samples). */
double Doubler::shortest (const DoublerParams& p) const noexcept { return juce::jmax (kShortestMs, 0.3 * p.timeMs) * ms; }
double Doubler::longest (const DoublerParams& p) const noexcept  { return juce::jmin (kBeyondMs + 4.0 + p.timeMs, 8.0 + 2.2 * p.timeMs) * ms; }

/** A pick: everything about the second take's next note. */
void Doubler::strike (const DoublerParams& p) noexcept
{
    const double loose = 2.0 * juce::jlimit (0.0f, 1.0f, p.loose);

    // Where it is read from. The first take's attack is playing now, the second one's comes out of the line only after the
    // shorter of the old and the new distance: until then both places play the old note, and the tap can go from one to the other.
    const double to = drawDistance (p), busy = fade < 1.0 ? (1.0 - fade) / fadeStep : 0.0;
    const double room = juce::jmin (distance, to) - juce::jmax (kHeardMs * ms, (double) picks.sinceLast()) - kSpareMs * ms - busy;
    const bool now = room >= kTightestMs * ms;
    next = to;
    nextIn = juce::roundToInt (now ? busy : juce::jmax (kLateMs * ms, distance + kPastMs * ms));
    nextStep = 1.0 / (now ? juce::jmin (room, kSpliceMs * ms) : kLateSpliceMs * ms);
    const double apart = now ? to : distance;                       // of this note's attacks

    // its tuning: the distance runs along a line, the way it has more room to
    slope = kCents * loose * normal (2.5) * std::log (2.0) / 1200.0;
    const double down = to - shortest (p), up = longest (p) - to;
    if (std::abs (slope) * kRoomSeconds * fs > (slope > 0.0 ? up : down) && (slope > 0.0) == (down > up)) slope = -slope;
    bend = slope;

    const double step = std::log2 (kPhaseHighHz / kPhaseLowHz) / kPhasers;
    for (int i = 0; i < kPhasers; ++i)
        wanted[(size_t) i] = { std::log2 (kPhaseLowHz) + step * (i + 0.5 + 1.4 * (random.nextDouble() - 0.5)), std::exp2 (0.6 - 1.4 * random.nextDouble()) / kPhaseQ };
    for (size_t i = 0; i < kBells; ++i)
    {
        const double low = std::log2 (kBellLowHz[i]), high = std::log2 (kBellHighHz[i]), k = 1.0 / kBellQ[i];
        wanted[kPhasers + i] = { low + (high - low) * random.nextDouble(), k };
        gainsWanted[i] = k * (dbToGain ((float) (kBellDb * loose * normal (2.0))) - 1.0f);
    }
    const double level = kLevelDb * loose * normal (2.0), lean = kTiltDb * loose * normal (2.0);
    gainsWanted[2] = dbToGain ((float) (level - lean));
    gainsWanted[3] = dbToGain ((float) (level + lean));

    // Which side is first next time. They change once this note has begun on both; if the next pick is quicker, they do not.
    if (swapIn >= 0) { swapIn = -1; ++stays; }
    lookDistance.store ((float) (apart / ms), std::memory_order_relaxed);
    lookFirst.store (sideWanted, std::memory_order_relaxed);
    lookNotes.fetch_add (1, std::memory_order_relaxed);
    if (random.nextBool() && stays < kMostStays) ++stays;
    else swapIn = juce::roundToInt (juce::jmax (kLateMs * ms, apart + kPastMs * ms));
}

/** What moves slowly, every `hop` samples. */
void Doubler::move (const DoublerParams& p) noexcept
{
    const double least = shortest (p), most = longest (p);
    double pace = slope;
    if (distance < least) pace = kPull;
    else if (distance > most) pace = -kPull;
    else if (const double soon = distance + bend * kTurnSeconds * fs; (bend < 0.0 && soon < least) || (bend > 0.0 && soon > most)) pace = slope = -std::copysign (slope, bend);
    bend += easeBend * (pace - bend);

    for (size_t i = 0; i < sections.size(); ++i)
    {
        auto& at = places[i];
        at.hz += easeCorner * (wanted[i].hz - at.hz);
        at.k += easeCorner * (wanted[i].k - at.k);
        double hz = at.hz;
        if (i < kPhasers)
        {
            auto& w = wanders[i];
            w.raw = wanderKeep * w.raw + wanderStep * (2.0 * drift.nextDouble() - 1.0);
            w.first += easeWander * (w.raw - w.first);
            w.second += easeWander * (w.first - w.second);
            hz += w.second;
        }
        sections[i].set (std::tan (kPi * std::exp2 (hz) / fs), at.k);
    }
}

void Doubler::split (float* const* x, int n, const DoublerParams& p) noexcept
{
    on = p.on;
    if (fresh) share = placing = on ? 1.0 : 0.0;
    fresh = false;
    if (! on && share <= 0.0 && placing <= 0.0)
    {
        running = false;
        for (int i = 0; i < n; ++i)
        {
            newest = (newest + 1) & mask;
            line[(size_t) newest] = 0.5f * (x[0][i] + x[1][i]);
        }
        return;
    }
    if (! running) { running = true; start (p); }
    width.setTarget (juce::jlimit (0.0f, 1.0f, p.width));

    for (int i = 0; i < n; ++i)
    {
        const float guitar = 0.5f * (x[0][i] + x[1][i]);
        newest = (newest + 1) & mask;
        line[(size_t) newest] = guitar;
        if (picks.next (guitar)) strike (p);
        if (--hopLeft <= 0) { hopLeft = hop; move (p); }

        if (nextIn >= 0 && nextIn-- == 0) { was = distance; distance = next; fade = 0.0; fadeStep = nextStep; }
        distance += bend;
        double y = read (distance);
        if (fade < 1.0)
        {
            fade = juce::jmin (1.0, fade + fadeStep);
            const double w = 0.5 - 0.5 * std::cos (kPi * fade), old = read (was);
            y = old + w * (y - old);
        }

        for (size_t k = 0; k < kPhasers; ++k) y -= 2.0 * sections[k].k * sections[k].band (y);
        for (size_t k = 0; k < gains.size(); ++k) gains[k] += easeHand * (gainsWanted[k] - gains[k]);
        for (size_t k = 0; k < kBells; ++k) y += gains[k] * sections[kPhasers + k].band (y);
        const double low = tilt.lp (y, tiltG);
        y = gains[2] * low + gains[3] * (y - low);

        if (swapIn >= 0 && swapIn-- == 0) { sideWanted = 1 - sideWanted; stays = 0; }
        side = sideWanted > side ? juce::jmin (1.0, side + sideStep) : juce::jmax ((double) sideWanted, side - sideStep);
        sides[(size_t) i] = (float) side;

        share = on ? juce::jmin (1.0, share + switchStep) : juce::jmax (0.0, share - switchStep);
        if (share >= 1.0) { x[0][i] = guitar; x[1][i] = (float) y; }
        else if (share > 0.0)
        {
            x[0][i] += (float) share * (guitar - x[0][i]);
            x[1][i] = (float) (std::cos (0.5 * kPi * share) * x[1][i] + std::sin (0.5 * kPi * share) * y);
        }
    }
    for (auto& s : sections) s.flush();
    tilt.flush();
}

//==============================================================================
void Doubler::place (float* const* x, float* const* room, int n) noexcept
{
    if (! running) return;
    for (int i = 0; i < n; ++i)
    {
        // The switch: the channels as they are fade over to the placed ones while the corner of the lows is still far below any
        // note, so both are the same; then the corner rises to its place (a crossfade with the filters there would take out what
        // they turn round), and Width opens.
        placing = on ? juce::jmin (1.0, placing + switchStep) : juce::jmax (0.0, placing - switchStep);
        const double come = juce::jmin (1.0, 4.0 * placing), open = juce::jmax (0.0, (placing - 0.25) / 0.75);
        if (const double w = 1.0 + open * (width.getNext() - 1.0), s = sides[(size_t) i]; ! juce::exactlyEqual (w, spread) || ! juce::exactlyEqual (s, turned))
        {
            spread = w;
            turned = s;
            const double inward = (1.0 - w) * 0.25 * kPi, turn = 0.5 * kPi * s;
            own = std::cos (inward - turn);
            others = std::sin (inward + turn);
            const double norm = 1.0 / std::sqrt (own * own + others * others);
            own *= norm;
            others *= norm;
        }
        if (! juce::exactlyEqual (open, opened))
        {
            opened = open;
            const double g = std::tan (kPi * 6.0 * std::pow (kMonoBelowHz / 6.0, open) / fs);
            for (auto& s : splits) s.set (g, 1.0);
            lowsG = g / (1.0 + g);
        }

        // the lows of the first take on both sides, everything above them at the takes' own places
        const double one = x[0][i], two = x[1][i];
        double low1, low2;
        const double band1 = splits[0].split (one, low1), band2 = splits[1].split (two, low2);
        const double first = highs[0].hp (one - band1 - low1, lowsG), second = highs[1].hp (two - band2 - low2, lowsG);
        const double low = kLowsGain * lows.lp (low1, lowsG);
        x[0][i] = (float) (one + come * (low + own * first + others * second - one));
        x[1][i] = (float) (two + come * (low + own * second + others * first - two));

        const double r1 = room[0][i], r2 = room[1][i];
        room[0][i] = (float) (r1 + come * (own * r1 + others * r2 - r1));
        room[1][i] = (float) (r2 + come * (own * r2 + others * r1 - r2));
    }
    for (auto& s : splits) s.flush();
    for (auto* s : { &highs[0], &highs[1], &lows }) s->flush();
}

} // namespace stg
