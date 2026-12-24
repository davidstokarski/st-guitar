#include "Tuner.h"

namespace stg
{

using namespace st::dsp;

namespace
{
constexpr double twoPi = 6.283185307179586, centsPerE = 1731.234;   // 1200 / ln 2
constexpr double kGate = 5.0e-5;              // rms of the last 60 ms (about -86 dBFS): quieter is silence
constexpr float kStrict = 0.96f;                    // for a string alone, before it shows
constexpr double kCompany = 3.0;                    // seconds a string that was read may ring on under the next one
constexpr double kShare = 0.97, kShareStays = 0.92; // how much of what sounds its partials must explain: to show, to stay
constexpr float kClear = 0.80f, kClearOver = 0.75f;   // how alike two periods must be; the same for a string over another that rings on
constexpr double kPriorStiffness = 8.0e-5, kPriorSpread = 8.0e-5, kMostStiffness = 1.2e-3;

float dot (const float* a, const float* b, int n) noexcept
{
    float s[8] {};
    int i = 0;
    for (; i + 8 <= n; i += 8) for (int k = 0; k < 8; ++k) s[k] += a[i + k] * b[i + k];
    float sum = 0.0f;
    for (; i < n; ++i) sum += a[i] * b[i];
    for (float v : s) sum += v;
    return sum;
}
int stretchOf (int lag) noexcept { return 48 + lag + lag / 8; }     // how much sound is compared at a lag
}

void Tuner::prepare (double sampleRate)
{
    fs = sampleRate;
    factor = juce::jmax (1, (int) std::lround (fs / 8000.0));
    rate = fs / factor;
    highPass.prepare (1);
    highPass.setParameters (BiquadType::highPass, fs, 16.0, 0.7071);
    const double qs[3] { 0.5176, 0.7071, 1.9319 }, softQs[2] { 0.5412, 1.3066 };
    for (int k = 0; k < 3; ++k)
    {
        guard[k].prepare (1);
        guard[k].setParameters (BiquadType::lowPass, fs, 0.3 * rate, qs[k]);
    }
    for (int k = 0; k < 2; ++k)
    {
        softer[k].prepare (1);
        softer[k].setParameters (BiquadType::lowPass, rate, 1000.0, softQs[k]);
    }
    bright.prepare (1);
    bright.setParameters (BiquadType::highPass, fs, 2000.0, 0.7071);
    pieceLength = (int) std::lround (0.004 * fs);
    workRate = 200000.0 / (0.008 * fs);
    minLag = juce::jmax (3, (int) std::floor (rate / kHighestHz));
    maxLag = (int) std::ceil (rate / kLowestHz);
    longest = juce::jmin (kFrame, (int) std::lround (0.3 * rate));
    ring.assign ((size_t) kRing, 0.0f);
    softRing.assign ((size_t) kRing, 0.0f);
    frame.assign ((size_t) kFrame + 4, 0.0f);                       // turn() reads four at a time, up to three behind the end
    soft.assign ((size_t) kFrame, 0.0f);
    squares.assign ((size_t) kFrame + 1, 0.0);
    window.assign ((size_t) kFrame, 0.0f);
    for (auto& t : turned) t.assign ((size_t) kFrame, 0.0f);
    like.assign ((size_t) maxLag + 3, 0.0f);
    reset();
}

void Tuner::reset() noexcept
{
    highPass.reset();
    bright.reset();
    for (auto& g : guard) g.reset();
    for (auto& s : softer) s.reset();
    std::fill (ring.begin(), ring.end(), 0.0f);
    std::fill (softRing.begin(), softRing.end(), 0.0f);
    written = noteStart = 0;
    phase = sinceHop = stage = 0;
    pieces.fill (1.0e9);                                             // unknown yet: what is on the wire already is no pick
    piece = 0.0;
    pieceCount = pieceAt = 0;
    credit = 0.0;
    sincePick = sinceClear = 1.0e6;
    loudestSince = mains = mainsLevel = 0.0;
    trackedStart = 0;
    lastAnalysis = 0;
    tracked = candidate = 0.0;
    agreed = missed = doubtful = 0;
    stiffness = kPriorStiffness;
    stiffnessSure = 0.0;
    level = 0.0;
    publish (0.0);
}

void Tuner::publish (double hz) noexcept
{
    const auto a = std::bit_cast<uint32_t> ((float) hz), b = std::bit_cast<uint32_t> ((float) gainToDb ((float) level));
    shared.store ((uint64_t) a | ((uint64_t) b << 32), std::memory_order_relaxed);
}

void Tuner::process (const float* const* x, int n) noexcept
{
    if (ring.empty()) return;
    constexpr int64_t mask = kRing - 1;
    for (int i = 0; i < n; ++i)
    {
        float v = 0.5f * (x[0][i] + x[1][i]);
        if (! std::isfinite (v)) v = 0.0f;
        v = highPass.processSample (0, juce::jlimit (-8.0f, 8.0f, v));

        // a pick: far more top than in the 40 ms before (longer than the longest period: a low string's top comes in pulses)
        const float top = bright.processSample (0, v);
        piece += (double) top * top;
        if (++pieceCount >= pieceLength)
        {
            double before = 0.0;
            for (int k = 2; k < kPieces; ++k) before = juce::jmax (before, pieces[(size_t) ((pieceAt + kPieces - k) % kPieces)]);
            if (piece > 5.0 * before + 1.0e-9 * pieceLength) noteStart = written + (int) (0.004 * rate);
            pieces[(size_t) pieceAt] = piece;
            pieceAt = (pieceAt + 1) % kPieces;
            piece = 0.0;
            pieceCount = 0;
        }

        for (auto& g : guard) v = g.processSample (0, v);
        if (++phase >= factor)
        {
            phase = 0;
            ring[(size_t) (written & mask)] = v;
            for (auto& s : softer) v = s.processSample (0, v);
            softRing[(size_t) (written & mask)] = v;
            ++written;
            ++sinceHop;
        }
    }
    if (stage == 0)
    {
        credit = 0.0;
        if (sinceHop < (int) ((tracked > 0.0 && agreed > 20 ? 0.016 : 0.008) * rate)) return;
        sinceHop = 0;
        stage = 1;
    }
    credit += n * workRate;
    while (stage > 0 && credit > 0.0) credit -= analyseStep();
}

//==============================================================================
int Tuner::analyseStep() noexcept
{
    switch (stage)
    {
        case 1:
        {
            constexpr int64_t mask = kRing - 1;
            const int64_t from = written - kFrame;
            for (int j = 0; j < kFrame; ++j)
            {
                const auto at = (size_t) ((from + j) & mask);
                frame[(size_t) j] = ring[at];
                soft[(size_t) j] = softRing[at];
            }
            squares[0] = 0.0;
            for (int j = 0; j < kFrame; ++j) squares[(size_t) j + 1] = squares[(size_t) j] + (double) soft[(size_t) j] * soft[(size_t) j];
            const int recent = (int) (0.06 * rate);
            level = std::sqrt ((squares[(size_t) kFrame] - squares[(size_t) (kFrame - recent)]) / recent);
            // has it just risen (a string that is picked does, hum and strings that ring along don't)?
            const double seconds = (double) (written - lastAnalysis) / rate;
            lastAnalysis = written;
            double least = level;
            for (int ago : { (int) (0.1 * rate), (int) (0.18 * rate), (int) (0.26 * rate) })
                if (written > ago + 2 * recent && ago + recent <= kFrame)
                    least = juce::jmin (least, std::sqrt (juce::jmax (0.0, squares[(size_t) (kFrame - ago)] - squares[(size_t) (kFrame - ago - recent)]) / recent));
            sincePick = level > 1.8 * least + 1.0e-5 || noteStart > trackedStart ? 0.0 : sincePick + seconds;
            sinceClear += seconds;
            loudestSince = sincePick > 0.0 ? juce::jmax (loudestSince, level) : level;

            available = (int) juce::jlimit<int64_t> (0, kFrame, written - noteStart);
            lagsKnown = 0;
            while (lagsKnown < maxLag + 1 && lagsKnown + 1 + stretchOf (lagsKnown + 1) <= available) ++lagsKnown;
            lagsDone = 0;
            stage = level > kGate && lagsKnown > minLag + 2 ? 2 : 99;
            if (stage == 99) coarse = 0.0;
            return 3 * kFrame;
        }
        case 2:
        {
            int to = lagsDone, work = 0;
            while (to <= lagsKnown && work < 8000) work += stretchOf (to++);
            compareLags (lagsDone, to - 1);
            lagsDone = to;
            if (lagsDone > lagsKnown) stage = 3;
            return work;
        }
        case 3:
            stage = choosePeriod() ? 4 : 99;
            return 10000;
        case 4:
            preparePartials();
            stage = windows >= 2 ? 5 : 99;
            return 2 * windowLength;
        case 5:
            followPartial (partial++);
            if (partial > partialsUsed) stage = 6;
            return 5 * (windowLength + (windows - 1) * windowHop);
        case 6:
            found = fit();
            prepareShare();
            stage = 7;
            return 2000 + shareLength;
        case 7:
        {
            const int work = shareStep();
            if (work > 0) return work;
            decide (found);
            stage = 0;
            return 100;
        }
        default:
            decide (0.0);
            stage = 0;
            return 100;
    }
}

void Tuner::compareLags (int from, int to) noexcept
{
    constexpr int N = kFrame;
    for (int lag = juce::jmax (from, 0); lag <= to; ++lag)
    {
        const int length = stretchOf (lag);
        const float* now = soft.data() + (N - length);
        const double energy = squares[(size_t) N] - squares[(size_t) (N - length)] + squares[(size_t) (N - lag)] - squares[(size_t) (N - length - lag)];
        like[(size_t) lag] = energy > 1.0e-20 ? (float) (2.0 * (double) dot (now, now - lag, length) / energy) : 0.0f;
    }
}

/** The peak at a lag, placed between the lags: exactly for a sine, by a parabola where the lags are fine. */
double Tuner::placeOf (int lag) const noexcept
{
    const double a = like[(size_t) (lag - 1)], b = like[(size_t) lag], e = like[(size_t) (lag + 1)], ratio = juce::jlimit (-1.0, 1.0, (a + e) / (2.0 * b));
    double shift = 0.0;
    if (ratio < 0.97)
    {
        const double w = std::acos (ratio);
        shift = std::atan2 (e - a, 2.0 * b * std::sin (w)) / w;
    }
    else if (const double bend = a - 2.0 * b + e; std::abs (bend) > 1.0e-9) shift = 0.5 * (a - e) / bend;
    return lag + juce::jlimit (-0.5, 0.5, shift);
}

/** A string always sounds its first partial, notes that only share a root (a chord) don't. Returns the period, half of it when only
    every other partial is there, or 0 when nobody plays that root. */
double Tuner::rooted (double period) noexcept
{
    const double f = rate / period;
    const int length = juce::jmin (available, (int) std::lround (period * juce::jlimit (2, 8, (int) (available / period))));
    double size[7] {};
    for (int n = 1; n <= 6; ++n) size[n] = sizeAt (n * f, length);
    if (size[1] + size[2] + size[3] < 0.3 * juce::jmax (size[4], size[5], size[6])) return 0.0;
    if (size[1] >= 0.06 * juce::jmax (size[2], size[3])) return period;
    return size[3] < 0.06 * size[2] && 2.0 * f < kHighestHz ? 0.5 * period : 0.0;
}

bool Tuner::choosePeriod() noexcept
{
    const float* d = like.data();
    struct Peak { int lag; float value; };
    std::array<Peak, 40> peaks {};
    int count = 0, t = 1;
    while (t < lagsKnown && d[t] > 0.0f) ++t;
    for (; t < lagsKnown && count < (int) peaks.size(); ++t)
    {
        if (d[t] <= 0.0f) continue;
        Peak p { t, d[t] };
        while (t < lagsKnown && d[t] > 0.0f) { if (d[t] > p.value) p = { t, d[t] }; ++t; }
        if (p.lag >= minLag && p.lag < lagsKnown) peaks[(size_t) count++] = p;
    }
    coarse = 0.0;
    if (count == 0) return false;
    float best = 0.0f;
    for (int k = 0; k < count; ++k) best = juce::jmax (best, peaks[(size_t) k].value);

    // a string that has been followed for a moment stays the one until it is picked again or gone: what else is on the wire (hum,
    // the strings beside it) comes through more and more while it dies away, and must not turn it into another note
    if (tracked > 0.0 && agreed >= 8 && noteStart == trackedStart)
    {
        const double expected = rate / tracked;
        for (int k = 0; k < count; ++k)
            if (const auto& p = peaks[(size_t) k]; std::abs (p.lag - expected) <= juce::jmax (1.0, 0.03 * expected) && p.value > juce::jmax (0.55f, best - 0.35f))
            {
                coarse = rate / placeOf (p.lag);
                clarity = p.value;
                return true;
            }
    }

    // a string over one that was read before and rings on may be less clear than one alone; without such a one it is a chord
    const bool company = sinceClear < kCompany;
    const float clear = company ? kClear : kStrict, clearOver = company ? kClearOver : kStrict;
    if (best < clear) return false;
    const float enough = best - (0.02f + 0.3f * (1.0f - best));
    Peak chosen = peaks[0];
    for (int k = 0; k < count; ++k)
        if (peaks[(size_t) k].value >= enough) { chosen = peaks[(size_t) k]; break; }
    // a period twice as long could still be the true one: wait until it has been compared, unless this one is as good as perfect
    if (chosen.value < 0.97f && lagsKnown < maxLag && lagsKnown < (int) (2.15 * chosen.lag)) return false;
    double period = rooted (placeOf (chosen.lag));
    clarity = chosen.value;
    // nobody plays that root: it can still be one loud string over a quieter one that rings on
    for (int k = 0; k < count && period <= 0.0 && peaks[(size_t) k].lag < chosen.lag; ++k)
        if (peaks[(size_t) k].value > clearOver)
        {
            period = rooted (placeOf (peaks[(size_t) k].lag));
            clarity = peaks[(size_t) k].value;
        }
    if (period <= 0.0) return false;
    coarse = rate / period;
    return coarse >= kLowestHz && coarse <= kHighestHz;
}

//==============================================================================
/** Turns `length` samples of the frame down by `hz`; the phase counts from the frame's start. */
void Tuner::turn (double hz, int from, int length) noexcept
{
    const double w = twoPi * hz / rate;
    float* re = turned[0].data();
    float* im = turned[1].data();
    const float* x = frame.data() + from;
    const auto stepR = (float) std::cos (4.0 * w), stepI = (float) -std::sin (4.0 * w);
    for (int at = 0; at < length; at += 256)
    {
        float c[4], s[4];
        for (int k = 0; k < 4; ++k) { const double p = w * (from + at + k); c[k] = (float) std::cos (p); s[k] = (float) -std::sin (p); }
        const int end = juce::jmin (length, at + 256);
        for (int j = at; j < end; j += 4)
            for (int k = 0; k < 4; ++k)
            {
                re[j + k] = x[j + k] * c[k];                             // the last four may reach beyond `length`: both have the room
                im[j + k] = x[j + k] * s[k];
                const float t = c[k] * stepR - s[k] * stepI;
                s[k] = c[k] * stepI + s[k] * stepR;
                c[k] = t;
            }
    }
}

double Tuner::sizeAt (double hz, int length) noexcept
{
    length = juce::jmin (length, kFrame - 4);
    turn (hz, kFrame - length, juce::jmax (4, length - 3));
    const double v = twoPi / length;
    double c = 1.0, s = 0.0, re = 0.0, im = 0.0, sum = 0.0;
    const double cs = std::cos (v), sn = std::sin (v);
    for (int j = 0; j < length - 4; ++j)
    {
        const double w = 0.5 - 0.5 * c;
        re += w * turned[0][(size_t) j];
        im += w * turned[1][(size_t) j];
        sum += w;
        const double t = c * cs - s * sn;
        s = s * cs + c * sn;
        c = t;
    }
    return sum > 0.0 ? 2.0 * std::sqrt (re * re + im * im) / sum : 0.0;
}

void Tuner::preparePartials() noexcept
{
    // from here on the followed string's own frequency, while it is the same note: it is far finer than the period
    start = tracked > 0.0 && std::abs (coarse / tracked - 1.0) < 0.012 ? tracked : coarse;
    const double period = rate / start;
    // twelve periods, but a seventh of a second at least (a tremble of the hand averages out) and 0.3 s at most
    const int total = juce::jmin (available, longest, (int) juce::jmax (0.14 * rate, 12.0 * period));
    const int periods = juce::jlimit (2, juce::jmax (6, (int) (0.07 * rate / period)), (int) (total / (2.0 * period)));
    windowLength = (int) std::lround (periods * period);
    windows = 0;
    partial = 1;
    if (total < windowLength + (int) (0.75 * period)) return;
    windows = juce::jlimit (2, kWindows, 1 + (int) std::lround ((total - windowLength) / (0.5 * windowLength)));
    windowHop = (total - windowLength) / (windows - 1);
    // a Hann window a whole number of periods long: the other partials fall on its zeros
    const double v = twoPi / windowLength, cs = std::cos (v), sn = std::sin (v);
    double c = 1.0, s = 0.0;
    for (int j = 0; j < windowLength; ++j)
    {
        window[(size_t) j] = (float) (0.5 - 0.5 * c);
        const double t = c * cs - s * sn;
        s = s * cs + c * sn;
        c = t;
    }
    partialsUsed = juce::jlimit (1, kPartials, (int) (0.27 * rate / start));
}

void Tuner::followPartial (int n) noexcept
{
    auto& p = partials[n];
    const double hz = start * n * std::sqrt ((1.0 + stiffness * n * n) / (1.0 + stiffness));
    const int total = windowLength + (windows - 1) * windowHop, from = kFrame - total;
    turn (hz, from, total);
    double angle[kWindows], size[kWindows], last = 0.0;
    for (int m = 0; m < windows; ++m)
    {
        const int at = m * windowHop;
        const float re = dot (window.data(), turned[0].data() + at, windowLength), im = dot (window.data(), turned[1].data() + at, windowLength);
        double a = std::atan2 ((double) im, (double) re);
        a += twoPi * std::round ((last - a) / twoPi);
        angle[m] = last = a;
        size[m] = 4.0 * std::sqrt ((double) re * re + (double) im * im) / windowLength;
    }
    // the line through the phases
    const double middle = 0.5 * (windows - 1);
    double slope = 0.0, wide = 0.0, mean = 0.0;
    for (int m = 0; m < windows; ++m) { slope += (m - middle) * angle[m]; wide += (m - middle) * (m - middle); mean += angle[m] / windows; }
    slope /= wide;
    double left = 0.0;
    for (int m = 0; m < windows; ++m) left += std::pow (angle[m] - mean - slope * (m - middle), 2.0);
    p.hz = hz + slope * rate / (twoPi * windowHop);
    p.size = size[windows - 1];
    p.spread = windows > 2 ? std::sqrt (left / (windows - 2)) : 0.0;
}

double Tuner::fit() noexcept
{
    double loudest = 0.0;
    for (int n = 1; n <= partialsUsed; ++n) loudest = juce::jmax (loudest, partials[n].size);
    if (! (loudest > 0.0)) return 0.0;
    // what disturbs the phases, as a level: the partials share it
    double noise = 0.0, weights = 0.0;
    for (int n = 1; n <= partialsUsed; ++n) if (partials[n].size > 0.02 * loudest) { noise += partials[n].spread * partials[n].size; weights += 1.0; }
    noise = weights > 0.0 ? juce::jmax (noise / weights, 0.003 * loudest) : 0.003 * loudest;

    const double middle = 0.5 * (windows - 1);
    double wide = 0.0;
    for (int m = 0; m < windows; ++m) wide += (m - middle) * (m - middle);
    double y[kPartials + 1], w[kPartials + 1], trust[kPartials + 1];
    for (int n = 1; n <= partialsUsed; ++n)
    {
        const auto& p = partials[n];
        trust[n] = 1.0;
        if (! (p.size > 0.02 * loudest) || ! (p.hz > 0.0)) { w[n] = y[n] = 0.0; continue; }
        y[n] = std::log (p.hz / (n * start));
        const double phaseError = juce::jmin (1.5, std::sqrt (std::pow (noise / p.size, 2.0) + 0.5 * p.spread * p.spread + 1.0e-5));
        const double error = phaseError * rate / (twoPi * windowHop * std::sqrt (wide)) / p.hz;
        // no partial is trusted closer than a quarter of a cent; a quiet one less (it may be something else that is steady there), and
        // least one that stands close to a line of the hum heard before the pick
        double doubt = 0.25 * (1.0 + std::pow (0.25 * loudest / p.size, 2.0));
        if (mains > 0.0) doubt += 4.0 * juce::jmax (0.0, 1.0 - std::abs (p.hz - mains * std::round (p.hz / mains)) * windowLength / (2.0 * rate));
        w[n] = 1.0 / (error * error + std::pow (doubt / centsPerE, 2.0));
    }
    // y = a + B (n n - 1) / 2, with what is known of B
    const double before = 1.0 / std::pow (kPriorSpread, 2.0) + stiffnessSure;
    double a = 0.0, b = stiffness, sureB = 0.0;
    for (int turnCount = 0; turnCount < 4; ++turnCount)
    {
        double s0 = 0.0, s1 = 0.0, s2 = before, t0 = 0.0, t1 = before * stiffness;
        for (int n = 1; n <= partialsUsed; ++n)
        {
            const double g = w[n] * trust[n], x = 0.5 * (n * n - 1);
            s0 += g; s1 += g * x; s2 += g * x * x; t0 += g * y[n]; t1 += g * x * y[n];
        }
        const double det = s0 * s2 - s1 * s1;
        if (! (s0 > 0.0) || ! (det > 0.0)) return 0.0;
        a = (t0 * s2 - t1 * s1) / det;
        b = (s0 * t1 - s1 * t0) / det;
        if (b < 0.0 || b > kMostStiffness) { b = juce::jlimit (0.0, kMostStiffness, b); a = (t0 - b * s1) / s0; }
        sureB = det / s0 - before;
        // a partial that says something else (hum, another string on it) loses its say
        for (int n = 1; n <= partialsUsed; ++n)
        {
            const double off = std::abs (y[n] - a - 0.5 * b * (n * n - 1)) * std::sqrt (w[n]);
            trust[n] = off > 1.5 ? 1.5 / off : 1.0;
        }
    }
    stiffness = b;
    stiffnessSure = juce::jmin (1.0 / std::pow (1.0e-5, 2.0), 0.9 * stiffnessSure + 0.1 * juce::jmax (0.0, sureB));
    return start * std::exp (a);
}

//==============================================================================
/*  How much of all that sounds (up to 1 kHz) are this string's partials? Nearly everything for one string, however stiff; a chord's other
    strings are left over. Measured over eight periods at least, when nothing else than its own partials falls into their windows. */
void Tuner::prepareShare() noexcept
{
    share = 1.0;
    sharePeriods = 0;
    sharePartial = shareLast = shareLength = 0;
    if (! (found > 0.0) || (sincePick > 0.6 && std::abs (found / juce::jmax (1.0, tracked) - 1.0) < 0.02)) return;
    const double period = rate / found;
    const int periods = (int) ((double) juce::jmin (available, kFrame - 4, juce::jmax ((int) (8.0 * period) + 2, (int) (0.1 * rate))) / period);
    if (periods < 4) return;
    sharePeriods = periods;
    shareLength = (int) std::lround (periods * period) / 2;                    // every other sample: the soft ring has nothing above 1 kHz
    const float* x = soft.data() + (kFrame - 2 * shareLength);
    const double v = twoPi / shareLength, cs = std::cos (v), sn = std::sin (v);
    double c = 1.0, q = 0.0, energy = 0.0, sum = 0.0, power = 0.0;
    for (int j = 0; j < shareLength; ++j)
    {
        const double w = 0.5 - 0.5 * c, y = w * x[2 * j];
        turned[0][(size_t) j] = (float) y;
        energy += y * y;
        sum += w;
        power += w * w;
        const double t = c * cs - q * sn;
        q = q * cs + c * sn;
        c = t;
    }
    shareScale = energy > 1.0e-20 ? 2.0 * power / (sum * sum * energy) : 0.0;
    share = 0.0;
    shareLast = juce::jlimit (1, 40, (int) (0.244 * rate / found));             // up to what every other sample can hold
    sharePartial = 1;
}

int Tuner::shareStep() noexcept
{
    if (sharePartial < 1 || sharePartial > shareLast) return 0;
    const int n = sharePartial++;
    const double w = 2.0 * twoPi * found * n * std::sqrt ((1.0 + stiffness * n * n) / (1.0 + stiffness)) / rate;
    // a resonator (Goertzel's): one product a sample
    const double k = 2.0 * std::cos (w);
    double a = 0.0, b = 0.0;
    for (int j = 0; j < shareLength; ++j) { const double t = turned[0][(size_t) j] + k * a - b; b = a; a = t; }
    share += (a * a + b * b - k * a * b) * shareScale;
    return 2 * shareLength;
}

//==============================================================================
/** 50 or 60 when it could be mains hum, or 0. */
double Tuner::mainsOf (double hz) const noexcept
{
    for (double m : { 50.0, 60.0 }) if (std::abs (hz - m) < 0.012 * m || std::abs (hz - 2.0 * m) < 0.024 * m) return m;
    return 0.0;
}

void Tuner::decide (double hz) noexcept
{
    const auto same = [] (double x, double y) { return x > 0.0 && y > 0.0 && std::abs (x / y - 1.0) < 0.02; };
    if (hz > 0.0 && ! same (hz, coarse)) hz = 0.0;                       // the partials belong to something else
    // one string alone explains nearly everything that sounds; what doesn't is a chord, unless a string that was read before rings on
    const bool company = sinceClear < kCompany;
    if (hz > 0.0 && ! company && sharePeriods >= 4)
    {
        const bool alone = clarity >= kStrict && share >= kShare - 0.03 * juce::jlimit (0.0, 1.0, (clarity - kStrict) / 0.02);
        if (! same (hz, tracked)) { if (! alone) hz = 0.0; }
        else if (share >= kShareStays || clarity >= 0.95f) doubtful = 0;
        else if (++doubtful >= 3) { hz = tracked = 0.0; missed = 100; }           // taken back
    }
    const bool fresh = ! same (hz, tracked);
    int needed = clarity > 0.93f ? 2 : clarity > 0.85f ? 4 : 12;          // a chord can look like one string for a moment
    if (hz > 0.0 && fresh)
    {
        const bool picked = noteStart > trackedStart && sincePick < 0.5 && level > 2.0 * mainsLevel;
        if (const double m = mainsOf (hz); m > 0.0 && ! picked)
        {
            // hum, or what is left of a note that was read and has some of the hum's partials: remembered, never shown
            if (sincePick > 0.5) { mains = m; mainsLevel = level; }
            hz = 0.0;
        }
        // nothing was picked: a string that rings on while the one that was read has died away is no news
        else if (sincePick > 0.5)
        {
            needed = juce::jmax (needed, 16);
            if (level < 0.1 * loudestSince) hz = 0.0;
        }
    }
    // the string has sunk into the hum beside it
    if (hz > 0.0 && ! fresh && mains > 0.0 && level < 2.5 * mainsLevel && std::abs (hz - mains) < 4.0) hz = 0.0;
    if (hz > 0.0)
    {
        agreed = same (hz, candidate) ? agreed + 1 : 1;
        candidate = hz;
        if (agreed >= needed || ! fresh)
        {
            if (fresh) stiffnessSure = 0.0;
            tracked = hz;
            trackedStart = noteStart;
            missed = 0;
            if (fresh) doubtful = 0;
            if (agreed >= 12 && clarity > 0.93f) sinceClear = 0.0;
            publish (hz);
            return;
        }
    }
    else { candidate = 0.0; agreed = 0; }
    if (++missed >= 12)                                                  // 0.1 to 0.2 s: between two strokes the reading stays
    {
        tracked = 0.0;
        stiffness = kPriorStiffness;
        stiffnessSure = 0.0;
        publish (0.0);
    }
}

} // namespace stg
