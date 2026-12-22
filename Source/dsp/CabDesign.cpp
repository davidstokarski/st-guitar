#include "CabDesign.h"
#include <bit>

namespace stg
{

namespace
{
    using Cpx = std::complex<float>;
    constexpr float pi = juce::MathConstants<float>::pi, twoPi = juce::MathConstants<float>::twoPi;
    constexpr float speedOfSound = 343.0f;

    float sq (float v) noexcept { return v * v; }
    float octavesFrom (float hz, float centre) noexcept { return std::log2 (juce::jmax (1.0f, hz) / centre); }
    /** A bell over log frequency: `db` at the centre, about 60 % of it `width` octaves away. */
    float hump (float hz, float centre, float width, float db) noexcept
    {
        const float o = octavesFrom (hz, centre) / width;
        return db * std::exp (-0.5f * o * o);
    }
    /** A step over log frequency: 0 dB below, `db` above, 10..90 % within about 2 * width octaves. */
    float step (float hz, float centre, float width, float db) noexcept
    {
        return db / (1.0f + std::exp (-2.2f * octavesFrom (hz, centre) / width));
    }
    /** Roll-offs of `order` poles (Butterworth magnitude), <= 0 dB. */
    float lowCut (float hz, float corner, int order) noexcept  { return -10.0f * std::log10 (1.0f + std::pow (corner / juce::jmax (1.0f, hz), 2.0f * (float) order)); }
    float highCut (float hz, float corner, int order) noexcept { return -10.0f * std::log10 (1.0f + std::pow (hz / corner, 2.0f * (float) order)); }
    float smoothstep (float a, float b, float x) noexcept
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a));
        return t * t * (3.0f - 2.0f * t);
    }

    //==============================================================================
    /** The four speakers of a cab are never quite alike (0 = upper left .. 3 = lower right): their resonance, where the cone
        breaks up, where the top ends. */
    struct Speaker { float resonance, breakup, top; bool upper; };
    constexpr Speaker speakers[limits::numSpeakers] {
        { 1.000f, 1.000f, 1.000f, true },
        { 0.965f, 1.030f, 0.985f, true },
        { 1.035f, 0.975f, 1.020f, false },
        { 0.985f, 1.050f, 0.970f, false } };
    int indexOf (int i) noexcept { return juce::jlimit (0, limits::numSpeakers - 1, i); }
    const Speaker& speakerOf (int i) noexcept { return speakers[(size_t) indexOf (i)]; }

    /** The cone doesn't move as one above a few hundred hertz: it breaks into rings and sectors, each a small narrow peak or
        dip of its own. They are what a real speaker's curve is made of (a smooth one sounds like a filter). Fixed per speaker;
        each fades in and out along the cone, so moving the mic changes the grain as well as the balance. */
    constexpr int numModes = 26;
    float modesDb (int speaker, float pos, float near, float hz) noexcept
    {
        struct Mode { float hz, width, db, turns, phase; };
        using PerSpeaker = std::array<std::array<Mode, (size_t) numModes>, (size_t) limits::numSpeakers>;
        static const PerSpeaker modes = []
        {
            PerSpeaker all {};
            uint32_t seed = 0x2f6e2b1u;
            auto next = [&seed] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffu) / 65535.0f; };
            std::array<Mode, (size_t) numModes> cone {};                                      // what the four have in common
            for (int i = 0; i < numModes; ++i)
            {
                const float f = 520.0f * std::exp2 (4.1f * ((float) i + 0.7f * (next() - 0.5f)) / (float) (numModes - 1));
                const float size = 0.7f + 2.0f * smoothstep (600.0f, 3000.0f, f);
                cone[(size_t) i] = { f, 0.034f + 0.03f * next(), (i % 2 == 0 ? size : -size) * (0.55f + 0.6f * next()), 0.4f + 1.3f * next(), next() };
            }
            for (auto& s : all)
                for (int i = 0; i < numModes; ++i)
                {
                    auto m = cone[(size_t) i];
                    m.hz *= std::exp2 (0.05f * (next() - 0.5f));
                    m.db *= 0.75f + 0.5f * next();
                    m.phase += 0.15f * (next() - 0.5f);
                    s[(size_t) i] = m;
                }
            return all;
        }();
        float v = 0.0f;
        for (auto& m : modes[(size_t) indexOf (speaker)])
            v += hump (hz, m.hz, m.width, m.db * (0.55f + 0.45f * std::cos (twoPi * (m.turns * near * pos + m.phase))));
        return v;
    }

    /** The oversized straight 4x12: a large closed box of birch with four modern 60-watt speakers (dB). `top`: where its steep
        roll-off starts. */
    float cabDb (CabModel, const Speaker& s, float hz, float top) noexcept
    {
        const float res = 104.0f * s.resonance, b = s.breakup;
        // the thump of the closed box, the scoop above it, the air standing in the box (up and across: narrow dips)
        const float low = lowCut (hz, 0.74f * res, 2) + hump (hz, res, 0.55f, 3.2f) + hump (hz, 1.08f * res, 0.22f, 2.0f)
             - hump (hz, 430.0f, 0.65f, 2.0f)
             - hump (hz, 238.0f, 0.07f, 1.8f) + hump (hz, 268.0f, 0.09f, 1.2f) - hump (hz, 500.0f, 0.06f, 1.4f);
        // the upper mids that cut: a broad peak above 2 kHz and a lower one near 4, with dips beside them
        const float cone = hump (hz, 1600.0f * b, 0.22f, 1.5f) + hump (hz, 2350.0f * b, 0.25f, 6.0f) + hump (hz, 3600.0f * b, 0.20f, 3.0f)
             + hump (hz, 4400.0f * b, 0.13f, 1.4f) - hump (hz, 1080.0f * b, 0.22f, 1.4f) - hump (hz, 2950.0f * b, 0.10f, 1.8f);
        // very steep from about 5 kHz, a notch, and a little of the cone's rattle left far below
        const float edge = highCut (hz, top * s.top, 5) - hump (hz, 6900.0f * s.top, 0.09f, 7.0f);
        const float rest = -31.0f + highCut (hz, 9500.0f, 3);
        return low + cone + 10.0f * std::log10 (std::pow (10.0f, 0.1f * edge) + std::pow (10.0f, 0.1f * rest));
    }

    /** How much the place on the cone counts: close up it decides, from further away the mic hears more of the whole cone. */
    float nearness (float cm) noexcept { return 1.0f / (1.0f + sq (cm / 25.0f)); }

    /** The place on the cone (dB): the cap brighter and fizzier, the cone edge darker with fuller low mids. */
    float placeDb (float pos, float near, float hz) noexcept
    {
        const float cap = 1.0f - smoothstep (0.0f, 0.35f, pos);                               // on the dust cap: its fizz
        return near * (hump (hz, 4800.0f, 0.38f, 3.5f * cap)
                     + step (hz, 2600.0f, 0.55f, 2.0f - 7.5f * pos)
                     + hump (hz, 330.0f, 0.9f, 3.0f * pos)
                     + hump (hz, 130.0f, 0.7f, 1.2f * pos));
    }
    /** Where the cab's roll-off starts at that place: higher on the cap, lower at the edge. */
    float topAt (float pos, float near) noexcept { return 5250.0f * std::exp2 (0.3f * near * (0.25f - pos)); }

    //==============================================================================
    /** Share of the velocity part of a mic: 0 = pressure (omni), 0.5 = cardioid, 1 = figure of eight. Proximity bass and
        what it hears from behind follow from it. */
    float gradientOf (MicModel m) noexcept
    {
        switch (m)
        {
            case MicModel::ribbon121:  return 1.0f;
            case MicModel::dynamic421: return 0.55f;
            case MicModel::large87:    return 0.4f;
            case MicModel::small84:    return 0.35f;
            case MicModel::dynamic57:
            case MicModel::count:
            default:                   return 0.5f;
        }
    }

    /** Each mic on axis, far from the cab (dB). */
    float micRaw (MicModel m, float f) noexcept
    {
        switch (m)
        {
            case MicModel::dynamic57:  // thin lows from afar, the presence peak at 4..6 kHz, a dip above it
                return lowCut (f, 150.0f, 1) + lowCut (f, 50.0f, 1) + hump (f, 230.0f, 0.8f, 0.6f) + hump (f, 5300.0f, 0.5f, 5.5f)
                     - hump (f, 8600.0f, 0.2f, 2.5f) + highCut (f, 13000.0f, 3);
            case MicModel::ribbon121:  // dark, a smooth top that falls away above 4 kHz
                return lowCut (f, 30.0f, 2) + hump (f, 800.0f, 1.6f, 0.5f) + step (f, 4300.0f, 0.9f, -4.5f) + highCut (f, 10500.0f, 2);
            case MicModel::dynamic421: // fuller lows, a broad presence
                return lowCut (f, 48.0f, 2) + hump (f, 140.0f, 1.0f, 1.6f) + hump (f, 4400.0f, 1.1f, 3.6f) + highCut (f, 15000.0f, 2);
            case MicModel::large87:    // flat and extended, a little air
                return lowCut (f, 35.0f, 2) + hump (f, 180.0f, 1.2f, 0.8f) - hump (f, 3000.0f, 0.7f, 0.6f) + hump (f, 10000.0f, 0.6f, 3.0f)
                     + highCut (f, 20000.0f, 2);
            case MicModel::small84:    // bright and tight
                return lowCut (f, 85.0f, 2) + step (f, 3600.0f, 0.8f, 2.0f) + hump (f, 9500.0f, 0.6f, 3.0f) + highCut (f, 22000.0f, 3);
            case MicModel::count:
            default:
                return 0.0f;
        }
    }

    MicModel micOf (MicModel m) noexcept { return (MicModel) juce::jlimit (0, (int) MicModel::count - 1, (int) m); }

    float micDb (MicModel m, float hz) noexcept
    {
        using PerMic = std::array<float, (size_t) MicModel::count>;
        static const PerMic at1k = [] { PerMic a {}; for (size_t i = 0; i < a.size(); ++i) a[i] = micRaw ((MicModel) i, 1000.0f); return a; }();
        return micRaw (m, hz) - at1k[(size_t) m];
    }

    /** Bass a pressure-gradient mic gains near a speaker (dB). A 12-inch cone is no point: this close it is a disc. Below
        70 Hz it grows no further (the cab gives little down there anyway). */
    float proximityDb (float gradient, float cm, float hz) noexcept
    {
        constexpr float sourceCm = 10.0f;
        const float r = std::sqrt (cm * cm + sourceCm * sourceCm) * 0.01f;
        const float kr = twoPi * juce::jmax (70.0f, hz) / speedOfSound * r;
        return 10.0f * std::log10 (1.0f + sq (gradient / kr));
    }

    /** Further from a closed-back cab every mic hears less bass (dB). */
    float distanceBassDb (float cm, float hz) noexcept
    {
        const float loss = -1.2f * std::log2 (1.0f + cm / 5.0f);
        return loss - step (hz, 160.0f, 0.6f, loss);
    }

    float clampedCm (const CabDesignInput& in) noexcept { return juce::jlimit (0.0f, limits::maxMicDistanceCm, in.distanceCm); }

    /** The direct sound (dB, before the loudness scaling). */
    float directDb (const CabDesignInput& in, float hz) noexcept
    {
        const float cm = clampedCm (in), pos = juce::jlimit (0.0f, 1.0f, in.position), near = nearness (cm);
        const auto mic = micOf (in.mic);
        const float g = gradientOf (mic);
        float v = cabDb (in.cab, speakerOf (in.speaker), hz, topAt (pos, near)) + modesDb (in.speaker, pos, near, hz) + placeDb (pos, near, hz) + micDb (mic, hz)
                + proximityDb (g, cm, hz) - proximityDb (g, 100.0f, hz) + distanceBassDb (cm, hz);
        if (hz > 20000.0f) v -= 24.0f * std::log2 (hz / 20000.0f);                            // nothing up there, at any rate
        return juce::jmax (-80.0f, v);
    }

    //==============================================================================
    /** An early reflection, relative to the direct sound: later by `seconds`, `gain` (negative from a figure of eight's back),
        duller above `cornerHz` (a speaker beams: what leaves it far off its axis has little top). */
    struct Echo { float seconds, gain, cornerHz; };
    constexpr int maxEchoes = 7;

    /** What the mic hears next to the direct sound. First the cab itself: the two speakers beside this one and the one across,
        round their cones' edges and so with nothing but lows and low mids, a millisecond late; and the wave that leaves the
        baffle's edge. Then the room around it: the floor, the ceiling, a side wall and the wall behind the mic. A closed-back
        cab sends nothing backwards. The further the mic, the louder they are against the
        direct sound, and the less a directional mic turns them away. */
    int echoes (const CabDesignInput& in, Echo* e) noexcept
    {
        const float d = clampedCm (in) * 0.01f;
        const float direct = 1.0f / std::sqrt (d * d + 0.12f * 0.12f);                       // in front of a cone the level stops growing
        const float g = gradientOf (micOf (in.mic));
        const float height = speakerOf (in.speaker).upper ? 0.78f : 0.42f;                    // above the floor
        constexpr float ceiling = 2.6f, wall = 1.5f, behind = 2.4f, livelier = 1.6f;          // metres from the speaker
        int n = 0;
        auto add = [&] (float path, float angle, float kept, float corner)
        {
            const float pattern = (1.0f - g) + g * std::cos (angle);                          // angle from the mic's axis
            e[n++] = { (path - d) / speedOfSound, livelier * kept * pattern / (path * direct), corner };
        };
        const float beside = 0.345f * (1.0f + 0.03f * (speakerOf (in.speaker).resonance - 1.0f) / 0.035f), across = 0.49f, rim = 0.23f;
        e[n++] = { (std::hypot (d, beside) - d) / speedOfSound, 2.0f * ((1.0f - g) + g * d / std::hypot (d, beside)) / (std::hypot (d, beside) * direct) * 0.75f, 650.0f };
        e[n++] = { (std::hypot (d, across) - d) / speedOfSound, ((1.0f - g) + g * d / std::hypot (d, across)) / (std::hypot (d, across) * direct) * 0.75f, 550.0f };
        e[n++] = { (rim + std::hypot (d, rim) - d) / speedOfSound, -0.5f * ((1.0f - g) + g * d / std::hypot (d, rim)) / ((rim + std::hypot (d, rim)) * direct), 2200.0f };
        add (std::hypot (d, 2.0f * height), std::atan2 (2.0f * height, d), 0.7f, 900.0f);
        add (std::hypot (d, 2.0f * (ceiling - height)), std::atan2 (2.0f * (ceiling - height), d), 0.5f, 900.0f);
        add (std::hypot (d, 2.0f * wall), std::atan2 (2.0f * wall, d), 0.5f, 700.0f);
        add (2.0f * behind - d, pi, 0.55f, 4000.0f);                                          // straight off the cone, past the mic and back
        return n;
    }

    Cpx echoAt (const Echo& e, float hz) noexcept { return e.gain / Cpx (1.0f, hz / e.cornerHz); }

    //==============================================================================
    /** levelDb is asked often by displays: recent answers are kept, lock-free (key and value in one word each). */
    std::array<std::atomic<uint64_t>, 8> lastLevels {};

    uint32_t keyOf (const CabDesignInput& in) noexcept
    {
        uint32_t h = 2166136261u;
        auto mix = [&h] (uint32_t v) { for (int i = 0; i < 4; ++i) { h ^= (v >> (8 * i)) & 0xffu; h *= 16777619u; } };
        mix ((uint32_t) in.cab);
        mix ((uint32_t) in.speaker);
        mix ((uint32_t) in.mic);
        mix (std::bit_cast<uint32_t> (in.position));
        mix (std::bit_cast<uint32_t> (in.distanceCm));
        return h | 1u;
    }

    // the curves live on a grid of even steps in log frequency, the same at every sample rate
    constexpr int perOctave = 96, octaves = 14, gridSize = perOctave * octaves;
    constexpr float gridLowest = 10.0f;
}

//==============================================================================
float CabDesign::loudnessWeight (float hz) noexcept
{
    // a driven amp before its cab, per octave: full from 100 Hz, falling slowly above 5 kHz; the ear: less below 60 Hz,
    // 4 dB more above 2 kHz
    const float amp = lowCut (hz, 90.0f, 2) + highCut (hz, 5000.0f, 1);
    const float ear = lowCut (hz, 45.0f, 2) + step (hz, 1700.0f, 0.7f, 4.0f);
    return std::pow (10.0f, 0.1f * (amp + ear));
}

float CabDesign::headDb (AmpModel head, float hz) noexcept
{
    switch (head)
    {
        case AmpModel::tight:      // less of the closed box's thump, more of the mids that carry the note
            return hump (hz, 85.0f, 0.42f, -5.0f) + hump (hz, 325.0f, 0.35f, 2.5f) + hump (hz, 830.0f, 0.5f, 4.5f) + hump (hz, 7000.0f, 0.5f, -2.2f);
        case AmpModel::reaper:     // the body the head itself leaves out, and none of the mics' presence on top of its own
            return hump (hz, 275.0f, 0.85f, 6.5f) + hump (hz, 6440.0f, 0.3f, -7.3f);
        case AmpModel::count:
        default:
            return 0.0f;
    }
}

float CabDesign::levelDb (const CabDesignInput& in) noexcept
{
    const uint32_t key = keyOf (in);
    auto& kept = lastLevels[key & 7u];
    if (const auto v = kept.load (std::memory_order_relaxed); (uint32_t) (v >> 32) == key)
        return std::bit_cast<float> ((uint32_t) (v & 0xffffffffu));

    // the weighted power of the direct sound and its reflections (as power: their combs average out), 1/12 octave apart
    Echo e[maxEchoes];
    const int n = echoes (in, e);
    double power = 0.0, weights = 0.0;
    for (int i = 0; i <= 120; ++i)
    {
        const float hz = 20.0f * std::exp2 ((float) i / 12.0f), w = loudnessWeight (hz);
        float late = 1.0f;
        for (int k = 0; k < n; ++k) late += std::norm (echoAt (e[k], hz));
        power += (double) w * std::pow (10.0, 0.1 * (double) directDb (in, hz)) * (double) late;
        weights += (double) w;
    }
    const float farther = -0.05f * clampedCm (in);                                           // a little softer from afar: 1.5 dB at 30 cm
    const float db = farther - (float) (10.0 * std::log10 (juce::jmax (1.0e-12, power / weights)));
    kept.store (((uint64_t) key << 32) | std::bit_cast<uint32_t> (db), std::memory_order_relaxed);
    return db;
}

float CabDesign::magnitudeDb (const CabDesignInput& in, float hz) noexcept
{
    Echo e[maxEchoes];
    const int n = echoes (in, e);
    Cpx h (1.0f, 0.0f);
    for (int k = 0; k < n; ++k) h += echoAt (e[k], hz) * std::polar (1.0f, -twoPi * hz * e[k].seconds);
    return directDb (in, hz) + 20.0f * std::log10 (juce::jmax (1.0e-6f, std::abs (h))) + levelDb (in) + headDb (in.head, hz);
}

std::vector<float> CabDesign::design (const CabDesignInput& in, double sampleRate, int maxLength)
{
    CabDesigner d;
    d.prepare (sampleRate, juce::jlimit (1, (int) std::ceil (responseSeconds * sampleRate), maxLength));
    std::vector<float> ir ((size_t) d.getLength(), 0.0f);
    d.design (in, ir.data());
    return ir;
}

//==============================================================================
CabDesigner::CabDesigner() = default;
CabDesigner::~CabDesigner() = default;

void CabDesigner::prepare (double sampleRate, int responseLength)
{
    fs = sampleRate;
    length = juce::jmax (1, responseLength);
    size = juce::nextPowerOfTwo (juce::jmax (2 * length, (int) std::ceil (fs * 0.25)));
    bins = size / 2 + 1;
    fft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 ((double) size)));

    // The minimum phase depends on the whole band up to half the rate: it is made once at a high rate for every session, so
    // that 44.1 and 192 kHz get the same phase as well as the same magnitude
    refRate = juce::jmax (192000.0, fs);
    refSize = juce::nextPowerOfTwo ((int) std::ceil (refRate * 0.25));
    refBins = refSize / 2 + 1;
    refFft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 ((double) refSize)));
    work.assign ((size_t) juce::jmax (size, refSize) * 2, 0.0f);
    logMag.assign ((size_t) refBins, 0.0f);
    phase.assign ((size_t) refBins, 0.0f);
    spectrum.assign ((size_t) bins, Cpx {});

    gridHz.resize ((size_t) gridSize);
    curve.resize ((size_t) gridSize);
    for (int i = 0; i < gridSize; ++i) gridHz[(size_t) i] = gridLowest * std::exp2 ((float) i / (float) perOctave);
    binAt.resize ((size_t) refBins);
    binPart.resize ((size_t) refBins);
    for (int k = 0; k < refBins; ++k)
    {
        const double hz = juce::jmax ((double) gridLowest, k * refRate / refSize);
        const double at = juce::jlimit (0.0, gridSize - 1.001, std::log2 (hz / gridLowest) * perOctave);
        binAt[(size_t) k] = (int) at;
        binPart[(size_t) k] = (float) (at - (int) at);
    }
    refAt.resize ((size_t) bins);
    for (int k = 0; k < bins; ++k) refAt[(size_t) k] = juce::jlimit (0.0, refBins - 1.001, (double) k * (fs / size) / (refRate / refSize));

    // the end fades out (by then the cab has rung out and the reflections are in)
    fadeOut.assign ((size_t) length, 1.0f);
    const int fade = length * 3 / 10;
    for (int i = 0; i < fade; ++i) fadeOut[(size_t) (length - fade + i)] = 0.5f + 0.5f * std::cos (pi * (float) (i + 1) / (float) fade);
}

void CabDesigner::design (const CabDesignInput& in, float* ir)
{
    jassert (fft != nullptr);
    for (int i = 0; i < gridSize; ++i) curve[(size_t) i] = directDb (in, gridHz[(size_t) i]) + CabDesign::headDb (in.head, gridHz[(size_t) i]);

    // curve (dB over the grid) -> log magnitude per bin -> cepstrum, folded onto the causal side -> magnitude and phase
    constexpr float toLog = 0.11512925464970228f;                                             // ln (10) / 20
    auto* w = work.data();
    for (int k = 0; k < refBins; ++k)
    {
        const auto i = (size_t) binAt[(size_t) k];
        w[2 * k] = toLog * (curve[i] + binPart[(size_t) k] * (curve[i + 1] - curve[i]));
        w[2 * k + 1] = 0.0f;
    }
    for (int k = 1; k < refSize / 2; ++k) { w[2 * (refSize - k)] = w[2 * k]; w[2 * (refSize - k) + 1] = 0.0f; }
    refFft->performRealOnlyInverseTransform (w);
    for (int i = 1; i < refSize / 2; ++i) w[i] *= 2.0f;
    std::fill (w + refSize / 2 + 1, w + 2 * refSize, 0.0f);
    refFft->performRealOnlyForwardTransform (w, true);
    for (int k = 0; k < refBins; ++k) { logMag[(size_t) k] = w[2 * k]; phase[(size_t) k] = w[2 * k + 1]; }   // the phase comes unwrapped

    // ... read at this rate's bins
    for (int k = 0; k < bins; ++k)
    {
        const double at = refAt[(size_t) k];
        const auto i = (size_t) at;
        const float t = (float) (at - (double) i);
        spectrum[(size_t) k] = std::polar (std::exp (logMag[i] + t * (logMag[i + 1] - logMag[i])), phase[i] + t * (phase[i + 1] - phase[i]));
    }

    // the way through the air, and the reflections behind it
    Echo e[maxEchoes];
    const int n = echoes (in, e);
    const float gain = st::dsp::dbToGain (CabDesign::levelDb (in));
    const double binHz = fs / size, arrival = (double) CabDesign::arrivalSeconds (clampedCm (in));
    using Phasor = std::complex<double>;
    Phasor direct (1.0, 0.0);
    const Phasor directTurn = std::polar (1.0, -st::dsp::kTwoPi * binHz * arrival);
    std::array<Phasor, maxEchoes> late, lateTurn;
    for (int r = 0; r < n; ++r)
    {
        late[(size_t) r] = Phasor (1.0, 0.0);
        lateTurn[(size_t) r] = std::polar (1.0, -st::dsp::kTwoPi * binHz * (arrival + (double) e[r].seconds));
    }
    for (int k = 0; k < bins; ++k)
    {
        const float hz = (float) (k * binHz);
        Cpx sum ((float) direct.real(), (float) direct.imag());
        for (int r = 0; r < n; ++r) sum += echoAt (e[r], hz) * Cpx ((float) late[(size_t) r].real(), (float) late[(size_t) r].imag());
        spectrum[(size_t) k] *= gain * sum;
        direct *= directTurn;
        for (int r = 0; r < n; ++r) late[(size_t) r] *= lateTurn[(size_t) r];
    }

    for (int k = 0; k < bins; ++k) { w[2 * k] = spectrum[(size_t) k].real(); w[2 * k + 1] = spectrum[(size_t) k].imag(); }
    w[1] = w[size + 1] = 0.0f;
    for (int k = 1; k < size / 2; ++k) { w[2 * (size - k)] = w[2 * k]; w[2 * (size - k) + 1] = -w[2 * k + 1]; }
    fft->performRealOnlyInverseTransform (w);
    for (int i = 0; i < length; ++i) ir[i] = w[i] * fadeOut[(size_t) i];
}

void CabDesigner::normalise (float* ir, int n) const
{
    if (n <= 0) return;
    const int order = juce::jmax (10, (int) std::ceil (std::log2 ((double) n)));
    const int fftSize = 1 << order;
    juce::dsp::FFT f (order);
    std::vector<float> w ((size_t) fftSize * 2, 0.0f);
    std::copy_n (ir, n, w.begin());
    f.performRealOnlyForwardTransform (w.data(), true);

    // as levelDb weighs the designs: per octave there, per bin here (bins are even in Hz)
    double power = 0.0, weights = 0.0;
    for (int k = 1; k <= fftSize / 2; ++k)
    {
        const double hz = k * fs / fftSize;
        if (hz < 20.0 || hz > 20000.0) continue;
        const double weight = CabDesign::loudnessWeight ((float) hz) / hz;
        power += weight * (sq (w[(size_t) (2 * k)]) + sq (w[(size_t) (2 * k + 1)]));
        weights += weight;
    }
    if (! (power > 1.0e-20) || weights <= 0.0) return;
    const float scale = (float) (1.0 / std::sqrt (power / weights));
    for (int i = 0; i < n; ++i) ir[i] *= scale;
}

} // namespace stg
