#include "Reaper.h"

#include <cstring>

namespace stg
{

/*  Reaper, in order:

      in -> a gentle clip -> front filter -> Drive -> the clip -> voicing -> split at 69 Hz and 2.2 kHz
         -> each band through its own leveller -> sum -> final filter -> Low, Mid, High, Presence -> Volume

    The leveller follows a band's peaks and turns it by a power of its level: below the threshold every 10 dB less come out
    as 8.2 dB less, without an end, above it nearly nothing happens. Since the clip gives it much the same level whatever is
    played, it works on the decay of the notes. Everything runs at 176 kHz or more inside with the clips antialiased, so the
    filters sit where they are meant to at every rate. Knobs ease over ~25 ms. */

namespace
{
    constexpr int kBlock = 8;                          // knobs ease per block of this many samples

    enum class Kind { bell, lowShelf, highShelf, highPass, lowPass, highPass1 };
    /** A section as it is written down: corner, Q, gain in dB. A bell's Q is that of a boost and its cut mirrors it. */
    struct Spec { Kind kind; double hz, q, db; };

    constexpr double kFrontDb = 16.80, kVoiceDb = 4.775, kFinalDb = -50.297;
    constexpr std::array<Spec, 5> kFront { {
        { Kind::highPass1, 3.78, 0.0, 0.0 },
        { Kind::highPass, 668.95, 0.4160, 0.0 },
        { Kind::bell, 1268.38, 0.8615, 6.671 },
        { Kind::lowPass, 4822.74, 0.6023, 0.0 },
        { Kind::bell, 20149.18, 1.0313, -24.0 } } };
    constexpr std::array<Spec, 12> kVoice { {
        { Kind::highPass, 86.79, 2.2384, 0.0 },
        { Kind::highShelf, 1412.31, 0.7071, 20.442 },
        { Kind::lowPass, 15271.71, 1.0096, 0.0 },
        { Kind::lowShelf, 243.42, 0.7071, 2.969 },
        { Kind::bell, 52.42, 0.5090, 24.0 },
        { Kind::bell, 107.36, 9.0, -19.668 },
        { Kind::bell, 906.67, 0.8791, 3.612 },
        { Kind::bell, 9047.69, 2.6278, 1.566 },
        { Kind::bell, 107.97, 4.3251, 9.779 },
        { Kind::bell, 16790.74, 6.4624, -2.903 },
        { Kind::bell, 515.84, 5.2792, 1.468 },
        { Kind::bell, 36.45, 0.7356, -6.599 } } };
    constexpr std::array<Spec, 18> kFinal { {
        { Kind::lowShelf, 25.00, 0.7071, -24.000 },
        { Kind::highShelf, 1069.95, 0.7071, 5.653 },
        { Kind::lowPass, 7727.64, 1.9437, 0.000 },
        { Kind::bell, 2400.04, 2.7509, -3.491 },
        { Kind::bell, 25.00, 2.9224, 12.272 },
        { Kind::bell, 49.14, 2.6253, -3.157 },
        { Kind::bell, 9308.06, 4.8934, -5.753 },
        { Kind::bell, 6531.80, 7.6150, -5.070 },
        { Kind::bell, 184.15, 0.6347, -24.000 },
        { Kind::bell, 3235.14, 4.2087, -5.350 },
        { Kind::bell, 23000.00, 1.1195, -24.000 },
        { Kind::bell, 13236.45, 1.3096, 24.000 },
        { Kind::bell, 203.15, 0.3523, 24.000 },
        { Kind::bell, 17371.71, 2.7754, 24.000 },
        { Kind::bell, 13063.05, 6.1973, -6.756 },
        { Kind::bell, 1301.89, 5.0654, 1.163 },
        { Kind::bell, 516.77, 8.9757, -1.134 },
        { Kind::bell, 33.57, 1.1946, 14.200 } } };

    // Drive: dB in front of the clip at the knob's 0, 0.5, 1 .. 10
    constexpr std::array<double, 21> kDrive { 0.0, 13.2, 22.0, 29.5, 36.1, 42.3, 47.3, 52.1, 56.3, 60.2, 63.6, 66.6, 69.2, 71.5, 73.5, 74.9, 76.4, 77.4, 78.2, 78.6, 78.7 };
    constexpr double kInputDrive = 2.096;              // the input's own gentle clip: how far into it full scale reaches

    struct Band { double attack, release, thresholdDb, gainDb; };
    constexpr std::array<Band, 3> kBands { { { 6.57e-3, 42.8e-3, 4.480, 12.410 },
                                             { 0.754e-3, 17.9e-3, 1.532, 4.326 },
                                             { 3.78e-3, 6.87e-3, 0.0, 0.0 } } };
    constexpr double kSplitLow = 68.86, kSplitHigh = 2187.7;
    constexpr double kLift = 0.1835, kHold = 0.0410;   // the leveller's exponents under and over its threshold
    constexpr double kSilence = 1.0e-13;               // and where it stops lifting

    // the tone knobs, 12 dB either way: three bells and a shelf
    constexpr std::array<double, 4> kToneHz { 50.0, 666.0, 4182.0, 7763.0 }, kToneQ { 0.2, 0.5, 0.4, 0.0 };
    constexpr double kShelfSlope = 0.52, kToneRange = 2.4;                      // dB per step of a knob
    constexpr double kVolumeStep = 6.0;                                         // dB per step of Volume
    constexpr double kOutputDb = 1.7;                  // so that Volume 5 is as loud as the other heads at their defaults

    double fromDb (double db) noexcept { return std::pow (10.0, db / 20.0); }

    /** The clip: u - u|u| / 4 up to 2, flat beyond; and its antiderivative. */
    double curve (double u) noexcept
    {
        const double a = juce::jmin (2.0, std::abs (u));
        return std::copysign (a - 0.25 * a * a, u);
    }
    double area (double u) noexcept
    {
        const double a = std::abs (u);
        return a < 2.0 ? a * a * (0.5 - a / 12.0) : a - 2.0 / 3.0;
    }
    /** The clip's average over the straight line between two samples (what folds back is mostly gone). */
    double clip (double u, double& lastU, double& lastArea) noexcept
    {
        const double A = area (u), d = u - lastU;
        const double y = std::abs (d) > 1.0e-5 ? (A - lastArea) / d : curve (0.5 * (u + lastU));
        lastU = u;
        lastArea = A;
        return y;
    }
}

double Reaper::driveDb (double knob) noexcept
{
    // through the table's points, smooth and never falling
    const double p = juce::jlimit (0.0, 10.0, knob) * 2.0;
    const int i = juce::jlimit (0, (int) kDrive.size() - 2, (int) p);
    auto step = [] (int k) { return kDrive[(size_t) k + 1] - kDrive[(size_t) k]; };
    auto slope = [&step] (int k)
    {
        if (k <= 0) return step (0) + 0.5 * (step (0) - step (1));
        if (k >= (int) kDrive.size() - 1) return 0.0;
        return 2.0 * step (k - 1) * step (k) / (step (k - 1) + step (k));
    };
    const double t = p - i, s = step (i), a = slope (i), b = slope (i + 1);
    return kDrive[(size_t) i] + t * (a + t * (3.0 * s - 2.0 * a - b + t * (a + b - 2.0 * s)));
}

void Reaper::prepare (double sampleRate, int)
{
    fs = inner.prepare (sampleRate);

    auto tangent = [this] (double hz) { return std::tan (circuit::kPi * juce::jmin (hz, 0.45 * fs) / fs); };
    auto design = [&tangent] (const Spec& p)
    {
        // an analog section in s = (1 - z) / (1 + z) / w: (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0)
        const double w = tangent (p.hz), A = std::pow (10.0, p.db / 40.0), r = std::sqrt (A);
        double n2 = 0, n1 = 0, n0 = 0, d2 = 1, d1 = 0, d0 = 1;
        switch (p.kind)
        {
            case Kind::bell:      n2 = 1; n1 = A / p.q; n0 = 1; d1 = 1.0 / (A * p.q); break;
            case Kind::lowShelf:  n2 = A; n1 = A * r / p.q; n0 = A * A; d2 = A; d1 = r / p.q; break;
            case Kind::highShelf: n2 = A * A; n1 = A * r / p.q; n0 = A; d1 = r / p.q; d0 = A; break;
            case Kind::highPass:  n2 = 1; d1 = 1.0 / p.q; break;
            case Kind::lowPass:   n0 = 1; d1 = 1.0 / p.q; break;
            case Kind::highPass1: n1 = 1; d2 = 0; d1 = 1; break;
        }
        const double w2 = w * w, norm = 1.0 / (d2 + d1 * w + d0 * w2);
        Section s;
        if (p.kind == Kind::highPass1)
        {
            s.b0 = 1.0 / (1.0 + w);
            s.b1 = -s.b0;
            s.a1 = (w - 1.0) / (w + 1.0);
            return s;
        }
        s.b0 = (n2 + n1 * w + n0 * w2) * norm;
        s.b1 = 2.0 * (n0 * w2 - n2) * norm;
        s.b2 = (n2 - n1 * w + n0 * w2) * norm;
        s.a1 = 2.0 * (d0 * w2 - d2) * norm;
        s.a2 = (d2 - d1 * w + d0 * w2) * norm;
        return s;
    };
    auto scaled = [] (Section s, double db) { const double g = fromDb (db); s.b0 *= g; s.b1 *= g; s.b2 *= g; return s; };
    for (size_t i = 0; i < numFront; ++i) front.sections[i] = design (kFront[i]);
    for (size_t i = 0; i < numVoice; ++i) voice.sections[i] = design (kVoice[i]);
    for (size_t i = 0; i < numFinal; ++i) last.sections[i] = design (kFinal[i]);
    front.sections[0] = scaled (front.sections[0], kFrontDb);
    voice.sections[0] = scaled (voice.sections[0], kVoiceDb);
    last.sections[0] = scaled (last.sections[0], kFinalDb + kOutputDb);

    splitLow.set (tangent (kSplitLow), std::sqrt (2.0));
    splitHigh.set (tangent (kSplitHigh), std::sqrt (2.0));
    for (size_t b = 0; b < (size_t) numBands; ++b)
    {
        attack[b] = circuit::follow (kBands[b].attack, fs);
        release[b] = circuit::follow (kBands[b].release, fs);
    }
    for (size_t t = 0; t < (size_t) numTones; ++t) toneG[t] = tangent (kToneHz[t]);

    ease = circuit::follow (0.025, sampleRate / kBlock);
    standbyStep = (float) (1.0 / (sampleRate * 0.02));
    reset();
}

void Reaper::reset() noexcept
{
    for (auto& c : channels) c = {};
    fresh = true;
    silent = false;
    linked = true;
}

//==============================================================================
void Reaper::updateGains() noexcept
{
    set.drive = fromDb (driveDb (drive.value));
    set.volume = fromDb (kVolumeStep * (volume.value - 5.0));
}

void Reaper::updateTones() noexcept
{
    const std::array<double, 3> knobs { low.value, mid.value, high.value };
    for (size_t t = 0; t < 3; ++t)
    {
        auto& tone = set.tones[t];
        const double A = std::pow (10.0, kToneRange * (knobs[t] - 5.0) / 40.0), k = 1.0 / (kToneQ[t] * A);
        tone.corner.set (toneG[t], k);
        tone.band = k * (A * A - 1.0);
    }
    auto& shelf = set.tones[3];
    const double A = std::pow (10.0, kToneRange * (presence.value - 5.0) / 40.0), k = std::sqrt ((A + 1.0 / A) * (1.0 / kShelfSlope - 1.0) + 2.0);
    shelf.corner.set (toneG[3] * std::sqrt (A), k);
    shelf.in = A * A;
    shelf.band = k * (1.0 - A) * A;
    shelf.low = 1.0 - A * A;
}

/** The levellers' gains for where their bands are now: a target per sample, reached over the ticks inside it. */
void Reaper::level (Channel& c) const noexcept
{
    static const std::array<double, 3> thresholds { std::log (fromDb (kBands[0].thresholdDb)), std::log (fromDb (kBands[1].thresholdDb)), std::log (fromDb (kBands[2].thresholdDb)) };
    static const std::array<double, 3> gains { std::log (fromDb (kBands[0].gainDb)), std::log (fromDb (kBands[1].gainDb)), std::log (fromDb (kBands[2].gainDb)) };
    const double share = 1.0 / inner.factor;
    for (size_t b = 0; b < (size_t) numBands; ++b)
    {
        const double over = std::log (juce::jmax (kSilence, c.level[b])) - thresholds[b];
        const double target = std::exp (gains[b] - (over < 0.0 ? kLift : kHold) * over);
        c.gainStep[b] = (target - c.gain[b]) * share;
    }
}

double Reaper::tick (Channel& c, double x, const Glide& g) const noexcept
{
    double v = clip (kInputDrive * x, c.frontX, c.frontF) * (1.0 / kInputDrive);
    v = front.run (v, c.front);
    v = voice.run (clip (g.drive * v, c.clipX, c.clipF), c.voice);

    // three bands: the highs come off first, then the lows
    double l1, b1, l2, b2, hi, bh;
    splitHigh.run (v, c.split[0], l1, b1);
    const double h1 = v - splitHigh.k * b1 - l1;
    splitHigh.run (h1, c.split[1], hi, bh);
    const double top = h1 - splitHigh.k * bh - hi;
    splitHigh.run (l1, c.split[2], l2, b2);
    const double rest = l2;
    splitLow.run (rest, c.split[3], l1, b1);
    const double h3 = rest - splitLow.k * b1 - l1;
    splitLow.run (h3, c.split[4], hi, bh);
    const double middle = h3 - splitLow.k * bh - hi;
    splitLow.run (l1, c.split[5], l2, b2);

    const std::array<double, 3> bands { l2, middle, top };
    double sum = 0.0;
    for (size_t b = 0; b < (size_t) numBands; ++b)
    {
        const double a = std::abs (bands[b]);
        c.level[b] += (a > c.level[b] ? attack[b] : release[b]) * (a - c.level[b]);
        c.gain[b] += c.gainStep[b];
        sum += c.gain[b] * bands[b];
    }

    v = last.run (sum, c.last);
    for (size_t t = 0; t < (size_t) numTones; ++t)
    {
        double lowPart, band;
        const auto& tone = g.tones[t];
        tone.corner.run (v, c.tones[t], lowPart, band);
        v = tone.in * v + tone.band * band + tone.low * lowPart;
    }
    return g.volume * v;
}

void Reaper::process (float* const* x, int n, const AmpParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const float wanted = p.standby ? 0.0f : 1.0f;
    auto knob = [] (float v) { return juce::jlimit (0.0, 10.0, (double) v); };
    drive.target = knob (p.reaper.drive);
    low.target = knob (p.reaper.low);
    mid.target = knob (p.reaper.mid);
    high.target = knob (p.reaper.high);
    presence.target = knob (p.reaper.presence);
    volume.target = knob (p.reaper.volume);

    if (fresh)
    {
        fresh = false;
        for (auto* e : { &drive, &low, &mid, &high, &presence, &volume }) e->snap (e->target);
        standbyGain = wanted;
        updateGains();
        updateTones();
    }

    // standby: silent once it has faded; it starts afresh when it comes back
    if (silent || (standbyGain <= 0.0f && wanted <= 0.0f))
    {
        if (wanted <= 0.0f)
        {
            std::fill_n (x[0], n, 0.0f);
            std::fill_n (x[1], n, 0.0f);
            if (! silent) { reset(); fresh = false; silent = true; }
            lamp.store (0.0f, std::memory_order_relaxed);
            return;
        }
        silent = false;
    }

    // a mono guitar comes in as two equal channels: then one runs and the other is a copy (bit for bit what it would be)
    if (linked && std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) != 0)
    {
        channels[1] = channels[0];
        linked = false;
    }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double inv = 1.0 / (double) (end - start);
        bool gains = false, tone = false;
        for (auto* e : { &drive, &volume }) gains = e->step (ease) || gains;
        for (auto* e : { &low, &mid, &high, &presence }) tone = e->step (ease) || tone;

        // the gains glide by ratios (Drive spans 80 dB), the tone's coefficients in straight lines
        Glide now = set;
        const Glide from = set;
        double driveRatio = 1.0, volumeRatio = 1.0;
        if (gains)
        {
            updateGains();
            driveRatio = std::pow (set.drive / from.drive, inv);
            volumeRatio = std::pow (set.volume / from.volume, inv);
        }
        if (tone) updateTones();
        for (int i = start; i < end; ++i)
        {
            if (gains) { now.drive *= driveRatio; now.volume *= volumeRatio; }
            if (tone)
            {
                const double t = (double) (i - start + 1) * inv;
                for (size_t k = 0; k < (size_t) numTones; ++k)
                {
                    auto& to = now.tones[k];
                    const auto& a = from.tones[k];
                    const auto& b = set.tones[k];
                    to.corner.set (a.corner.g + t * (b.corner.g - a.corner.g), a.corner.k + t * (b.corner.k - a.corner.k));
                    to.in = a.in + t * (b.in - a.in);
                    to.band = a.band + t * (b.band - a.band);
                    to.low = a.low + t * (b.low - a.low);
                }
            }
            for (int ch = 0; ch < (linked ? 1 : 2); ++ch)
            {
                auto& c = channels[(size_t) ch];
                level (c);
                x[ch][i] = circuit::settled (inner.run ((double) x[ch][i], c.inner, [this, &c, &now] (double v) { return tick (c, v, now); }));
            }
            if (linked) x[1][i] = x[0][i];
        }
    }

    // standby fades
    if (! juce::exactlyEqual (standbyGain, wanted))
    {
        for (int i = 0; i < n; ++i)
        {
            standbyGain = wanted > standbyGain ? juce::jmin (wanted, standbyGain + standbyStep) : juce::jmax (wanted, standbyGain - standbyStep);
            x[0][i] *= standbyGain;
            x[1][i] *= standbyGain;
        }
    }
    lamp.store (standbyGain, std::memory_order_relaxed);

    for (auto& c : channels)
    {
        c.inner.flush();
        auto quiet = [] (double& v) { if (std::abs (v) < 1.0e-30) v = 0.0; };
        auto flush = [&quiet] (auto& chain) { for (auto& s : chain.s) { quiet (s.s1); quiet (s.s2); } };
        flush (c.front);
        flush (c.voice);
        flush (c.last);
        for (auto& s : c.split) s.flush();
        for (auto& s : c.tones) s.flush();
        for (auto& v : c.level) quiet (v);
    }
}

//==============================================================================
void Amps::prepare (double sampleRate, int maxBlock)
{
    tight.prepare (sampleRate, maxBlock);
    reaper.prepare (sampleRate, maxBlock);
    for (auto& o : other) o.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    fadeStep = (float) (1.0 / juce::jmax (1.0, sampleRate * 0.012));
    reset();
}

void Amps::reset() noexcept
{
    tight.reset();
    reaper.reset();
    fade = 0.0f;
    fresh = true;
}

void Amps::restart (AmpModel m) noexcept
{
    if (m == AmpModel::reaper) reaper.reset();
    else tight.reset();
}

void Amps::run (AmpModel m, float* const* x, int n, const AmpParams& p) noexcept
{
    if (m == AmpModel::reaper) reaper.process (x, n, p);
    else tight.process (x, n, p);
}

void Amps::process (float* const* x, int n, const AmpParams& p) noexcept
{
    auto now = playing.load (std::memory_order_relaxed);
    if (fresh)
    {
        fresh = false;
        next = now = p.model;
        playing.store (now, std::memory_order_relaxed);
    }
    if (next == now && p.model != now)
    {
        next = p.model;
        fade = 0.0f;
        restart (next);
    }
    if (next == now) { run (now, x, n, p); return; }

    n = juce::jmin (n, (int) other[0].size());
    float* y[2] { other[0].data(), other[1].data() };
    std::copy_n (x[0], n, y[0]);
    std::copy_n (x[1], n, y[1]);
    run (now, x, n, p);
    run (next, y, n, p);
    for (int i = 0; i < n; ++i)
    {
        fade = juce::jmin (1.0f, fade + fadeStep);
        const float s = fade * fade * (3.0f - 2.0f * fade);
        x[0][i] += s * (y[0][i] - x[0][i]);
        x[1][i] += s * (y[1][i] - x[1][i]);
    }
    if (fade >= 1.0f) playing.store (next, std::memory_order_relaxed);
}

} // namespace stg
