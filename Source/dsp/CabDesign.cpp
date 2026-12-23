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
    /** The speakers of a cab are never quite alike (0 = upper left .. 3 = lower right): their resonance, where the cone
        breaks up, where the top ends. */
    struct Speaker { float resonance, breakup, top; bool upper; };
    constexpr Speaker speakers[limits::numSpeakers] {
        { 1.000f, 1.000f, 1.000f, true },
        { 0.965f, 1.030f, 0.985f, true },
        { 1.035f, 0.975f, 1.020f, false },
        { 0.985f, 1.050f, 0.970f, false } };
    int indexOf (int i) noexcept { return juce::jlimit (0, limits::numSpeakers - 1, i); }
    CabModel cabOf (CabModel c) noexcept { return (CabModel) juce::jlimit (0, (int) CabModel::count - 1, (int) c); }
    /** Two speakers in a box without a back, instead of four in a closed one. */
    bool isOpen (CabModel c) noexcept { return c == CabModel::chime2x12 || c == CabModel::glass2x12; }
    int placeOf (const CabDesignInput& in) noexcept { return cabPlace (cabOf (in.cab), in.speaker); }
    const Speaker& speakerOf (const CabDesignInput& in) noexcept { return speakers[(size_t) placeOf (in)]; }

    /** The cone doesn't move as one above a few hundred hertz: it breaks into rings and sectors, each a small narrow peak or
        dip of its own. They are what a real speaker's curve is made of (a smooth one sounds like a filter). Fixed per cab and speaker;
        each fades in and out along the cone, so moving the mic changes the grain as well as the balance. */
    constexpr int numModes = 26;
    float modesDb (CabModel cab, int speaker, float pos, float near, float hz) noexcept
    {
        struct Mode { float hz, width, db, turns, phase; };
        using PerSpeaker = std::array<std::array<Mode, (size_t) numModes>, (size_t) limits::numSpeakers>;
        auto make = [] (uint32_t seed, float grain)
        {
            PerSpeaker all {};
            auto next = [&seed] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffu) / 65535.0f; };
            std::array<Mode, (size_t) numModes> cone {};                                      // what the four have in common
            for (int i = 0; i < numModes; ++i)
            {
                const float f = 520.0f * std::exp2 (4.1f * ((float) i + 0.7f * (next() - 0.5f)) / (float) (numModes - 1));
                const float size = grain * (0.7f + 2.0f * smoothstep (600.0f, 3000.0f, f));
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
        };
        // (the lighter the cone, the livelier it breaks up)
        static const std::array<PerSpeaker, (size_t) CabModel::count> modes { make (0x2f6e2b1u, 1.0f), make (0x51c3a97u, 0.85f), make (0x1b87d35u, 1.15f), make (0x6d2f41bu, 0.8f), make (0x1d5b9c3u, 1.0f) };
        float v = 0.0f;
        for (auto& m : modes[(size_t) cabOf (cab)][(size_t) indexOf (speaker)])
            v += hump (hz, m.hz, m.width, m.db * (0.55f + 0.45f * std::cos (twoPi * (m.turns * near * pos + m.phase))));
        return v;
    }

    /** What a cone gives above its steep roll-off: a little rattle, far below. */
    float withRattle (float edge, float hz) noexcept
    {
        const float rest = -31.0f + highCut (hz, 9500.0f, 3);
        return 10.0f * std::log10 (std::pow (10.0f, 0.1f * edge) + std::pow (10.0f, 0.1f * rest));
    }

    /** The oversized straight 4x12: a large closed box of birch with four modern 60-watt speakers (dB). `top`: where its steep
        roll-off starts. */
    float modernDb (const Speaker& s, float hz, float top) noexcept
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
        return low + cone + withRattle (edge, hz);
    }

    /** The compact 4x12 for low tunings: a smaller closed box, stiff and tight, with four heavy high-power speakers. Its thump
        sits higher and is shorter, its low mids stay, its upper mids are one broad shelf instead of a spike, its top ends early. */
    float reaperDb (const Speaker& s, float hz, float top) noexcept
    {
        const float res = 122.0f * s.resonance, b = s.breakup;
        const float low = lowCut (hz, 0.72f * res, 2) + hump (hz, res, 0.48f, 3.4f) + hump (hz, 1.06f * res, 0.2f, 1.2f)
             + hump (hz, 235.0f, 0.45f, 1.6f) - hump (hz, 520.0f, 0.5f, 1.6f)
             - hump (hz, 276.0f, 0.07f, 1.7f) + hump (hz, 312.0f, 0.09f, 1.1f) - hump (hz, 580.0f, 0.06f, 1.3f);
        const float cone = hump (hz, 1420.0f * b, 0.30f, 3.6f) + hump (hz, 2150.0f * b, 0.28f, 1.8f) + hump (hz, 3250.0f * b, 0.26f, 4.4f)
             + hump (hz, 4500.0f * b, 0.14f, 1.0f) - hump (hz, 960.0f * b, 0.20f, 1.0f) - hump (hz, 2650.0f * b, 0.09f, 1.3f);
        const float edge = highCut (hz, 0.94f * top * s.top, 5) - hump (hz, 6300.0f * s.top, 0.10f, 6.0f);
        return low + cone + withRattle (edge, hz);
    }

    /** The 2x12 for bright, early breakup: open at the back, thin wood, two light 15-watt speakers with a bell-shaped magnet.
        Hardly any thump (what leaves the back takes the lows away), warm low mids, then the bark and a tall, glassy double
        peak that is the sound of it. */
    float chimeDb (const Speaker& s, float hz, float top) noexcept
    {
        const float res = 84.0f * s.resonance, b = s.breakup;
        const float low = lowCut (hz, 0.95f * res, 1) + lowCut (hz, 165.0f, 1) + hump (hz, res, 0.3f, 1.5f)
             - hump (hz, 405.0f, 0.30f, 1.6f) + hump (hz, 317.0f, 0.08f, 1.2f) - hump (hz, 462.0f, 0.07f, 1.5f);
        const float cone = hump (hz, 870.0f, 0.65f, 4.4f) - hump (hz, 1330.0f * b, 0.18f, 1.6f) + hump (hz, 2250.0f * b, 0.28f, 5.4f)
             + hump (hz, 3500.0f * b, 0.30f, 7.2f) + hump (hz, 4900.0f * b, 0.16f, 2.6f) - hump (hz, 2850.0f * b, 0.09f, 2.0f);
        const float edge = highCut (hz, 1.06f * top * s.top, 4) - hump (hz, 7300.0f * s.top, 0.10f, 5.0f);
        return low + cone + withRattle (edge, hz);
    }

    /** The 2x12 for clean headroom: open at the back too, but deep, with two 100-watt speakers that hardly break up. Firmer
        lows than the other open one, scooped low mids, one smooth rise into the treble. */
    float glassDb (const Speaker& s, float hz, float top) noexcept
    {
        const float res = 92.0f * s.resonance, b = s.breakup;
        const float low = lowCut (hz, 0.78f * res, 1) + lowCut (hz, 88.0f, 1) + hump (hz, res, 0.35f, 1.8f)
             - hump (hz, 440.0f, 0.45f, 1.6f) + hump (hz, 292.0f, 0.08f, 0.9f) - hump (hz, 535.0f, 0.07f, 1.1f);
        const float cone = hump (hz, 700.0f, 0.5f, 1.6f) + hump (hz, 1750.0f * b, 0.35f, 1.6f) + hump (hz, 2700.0f * b, 0.42f, 4.6f)
             + hump (hz, 4100.0f * b, 0.22f, 1.8f) - hump (hz, 1180.0f * b, 0.20f, 0.9f) - hump (hz, 3350.0f * b, 0.09f, 1.2f);
        const float edge = highCut (hz, top * s.top, 4) - hump (hz, 7000.0f * s.top, 0.10f, 5.0f);
        return low + cone + withRattle (edge, hz);
    }

    /** The straight 4x12 for crunch: a closed box of birch, less tall than the oversized one, with four light 25-watt speakers of the old
        kind. A soft, round thump, warm low mids that stay, a bark around 1.4 kHz, one broad peak at 3 kHz, and a
        top that leaves gently. */
    float britDb (const Speaker& s, float hz, float top) noexcept
    {
        const float res = 96.0f * s.resonance, b = s.breakup;
        const float low = lowCut (hz, 0.80f * res, 2) + hump (hz, res, 0.50f, 1.4f) + hump (hz, 210.0f, 0.55f, 1.8f)
             + hump (hz, 720.0f, 0.45f, 1.4f)
             - hump (hz, 256.0f, 0.07f, 1.5f) + hump (hz, 290.0f, 0.09f, 1.0f) - hump (hz, 540.0f, 0.06f, 1.2f);
        const float cone = hump (hz, 1450.0f * b, 0.32f, 3.0f) - hump (hz, 1980.0f * b, 0.13f, 1.6f) + hump (hz, 2950.0f * b, 0.36f, 5.0f)
             + hump (hz, 4300.0f * b, 0.20f, 2.8f) - hump (hz, 3450.0f * b, 0.09f, 1.4f);
        const float edge = highCut (hz, 0.97f * top * s.top, 4) - hump (hz, 6600.0f * s.top, 0.11f, 5.0f);
        return low + cone + withRattle (edge, hz);
    }

    float cabDb (CabModel cab, const Speaker& s, float hz, float top) noexcept
    {
        switch (cab)
        {
            case CabModel::reaper4x12: return reaperDb (s, hz, top);
            case CabModel::chime2x12:  return chimeDb (s, hz, top);
            case CabModel::glass2x12:  return glassDb (s, hz, top);
            case CabModel::brit4x12:   return britDb (s, hz, top);
            case CabModel::modern4x12:
            case CabModel::count:
            default:                   return modernDb (s, hz, top);
        }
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

    /** What the mic and its place make of the cab's sound, without the cone's fine grain (dB). */
    float voicingDb (const CabDesignInput& in, float hz) noexcept
    {
        const float cm = clampedCm (in), pos = juce::jlimit (0.0f, 1.0f, in.position), near = nearness (cm);
        const auto mic = micOf (in.mic);
        const float g = gradientOf (mic);
        return cabDb (in.cab, speakerOf (in), hz, topAt (pos, near)) + placeDb (pos, near, hz) + micDb (mic, hz)
             + proximityDb (g, cm, hz) - proximityDb (g, 100.0f, hz) + distanceBassDb (cm, hz);
    }

    /** The direct sound (dB, before the loudness scaling). */
    float directDb (const CabDesignInput& in, float hz) noexcept
    {
        float v = voicingDb (in, hz) + modesDb (in.cab, placeOf (in), juce::jlimit (0.0f, 1.0f, in.position), nearness (clampedCm (in)), hz);
        if (hz > 20000.0f) v -= 24.0f * std::log2 (hz / 20000.0f);                            // nothing up there, at any rate
        return juce::jmax (-80.0f, v);
    }

    //==============================================================================
    /** An early reflection, relative to the direct sound: later by `seconds`, `gain` (negative from a figure of eight's back),
        duller above `cornerHz` (a speaker beams: what leaves it far off its axis has little top), nothing below `floorHz`. */
    struct Echo { float seconds, gain, cornerHz, floorHz = 0.0f; };
    constexpr int maxEchoes = 9;

    /** What the mic hears next to the direct sound. First the cab itself: the two speakers beside this one and the one across,
        round their cones' edges and so with nothing but lows and low mids, a millisecond late; and the wave that leaves the
        baffle's edge. Then the room around it: the floor, the ceiling, a side wall and the wall behind the mic. A closed-back
        cab sends nothing backwards; from an open one the back of the cone is heard too, the other way round: past the sides of
        the box, and off the wall behind it. The further the mic, the louder they are against the
        direct sound, and the less a directional mic turns them away. */
    int echoes (const CabDesignInput& in, Echo* e) noexcept
    {
        const float d = clampedCm (in) * 0.01f;
        const float direct = 1.0f / std::sqrt (d * d + 0.12f * 0.12f);                       // in front of a cone the level stops growing
        const float g = gradientOf (micOf (in.mic));
        const float height = speakerOf (in).upper ? 0.78f : 0.42f;                    // above the floor
        constexpr float ceiling = 2.6f, wall = 1.5f, behind = 2.4f, livelier = 1.6f;          // metres from the speaker
        int n = 0;
        auto add = [&] (float path, float angle, float kept, float corner)
        {
            const float pattern = (1.0f - g) + g * std::cos (angle);                          // angle from the mic's axis
            e[n++] = { (path - d) / speedOfSound, livelier * kept * pattern / (path * direct), corner };
        };
        const float beside = 0.345f * (1.0f + 0.03f * (speakerOf (in).resonance - 1.0f) / 0.035f), across = 0.49f, rim = 0.23f;
        const bool open = isOpen (cabOf (in.cab));                                            // two speakers: only the one across
        // (from the Storm's own less: its light cones beam early, and its bark would drown in what they take from a far mic)
        const float near = cabOf (in.cab) == CabModel::brit4x12 ? 0.5f : 0.75f;
        if (! open) e[n++] = { (std::hypot (d, beside) - d) / speedOfSound, 2.0f * ((1.0f - g) + g * d / std::hypot (d, beside)) / (std::hypot (d, beside) * direct) * near, 650.0f };
        e[n++] = { (std::hypot (d, across) - d) / speedOfSound, ((1.0f - g) + g * d / std::hypot (d, across)) / (std::hypot (d, across) * direct) * near, 550.0f };
        e[n++] = { (rim + std::hypot (d, rim) - d) / speedOfSound, -0.5f * ((1.0f - g) + g * d / std::hypot (d, rim)) / ((rim + std::hypot (d, rim)) * direct), 2200.0f };
        add (std::hypot (d, 2.0f * height), std::atan2 (2.0f * height, d), 0.7f, 900.0f);
        add (std::hypot (d, 2.0f * (ceiling - height)), std::atan2 (2.0f * (ceiling - height), d), 0.5f, 900.0f);
        add (std::hypot (d, 2.0f * wall), std::atan2 (2.0f * wall, d), 0.5f, 700.0f);
        add (2.0f * behind - d, pi, 0.55f, 4000.0f);                                          // straight off the cone, past the mic and back
        if (open)
        {
            constexpr float round = 0.62f, toWall = 0.5f;                                      // metres: round the side of the box; from its back to the wall
            add (std::hypot (round + d, 0.3f), 0.9f, -0.5f, 650.0f);
            add (2.0f * toWall + 0.55f + d, 0.0f, -0.5f, 1600.0f);
            for (int i = n - 2; i < n; ++i) e[i].floorHz = 220.0f;                             // (what it takes from the lows is in the cab's curve)
        }
        return n;
    }

    Cpx echoAt (const Echo& e, float hz) noexcept
    {
        const auto v = e.gain / Cpx (1.0f, hz / e.cornerHz);
        return e.floorHz > 0.0f ? v * Cpx (0.0f, hz / e.floorHz) / Cpx (1.0f, hz / e.floorHz) : v;
    }

    //==============================================================================
    /** levelDb is asked often by displays: recent answers are kept, lock-free (key and value in one word each). */
    std::array<std::atomic<uint64_t>, 8> lastLevels {};

    uint32_t keyOf (const CabDesignInput& in) noexcept
    {
        uint32_t h = 2166136261u;
        auto mix = [&h] (uint32_t v) { for (int i = 0; i < 4; ++i) { h ^= (v >> (8 * i)) & 0xffu; h *= 16777619u; } };
        mix ((uint32_t) in.cab);
        mix ((uint32_t) placeOf (in));
        mix ((uint32_t) in.mic);
        mix (std::bit_cast<uint32_t> (in.position));
        mix (std::bit_cast<uint32_t> (in.distanceCm));
        return h | 1u;
    }

    /** The setting whose phase all designs share. */
    constexpr CabDesignInput middle { CabModel::modern4x12, 0, MicModel::dynamic421, 0.3f, 6.0f };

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

float CabDesign::headDb (AmpModel head, CabModel cab, float hz) noexcept
{
    // so that a head is as loud on every cab as on the first, in the whole plug-in (dB; Tight, Reaper, Chime, Glass, Storm across)
    static constexpr float even[(size_t) CabModel::count][(size_t) AmpModel::count] {
        { -1.9f, -1.2f, 0.0f, 0.0f, 0.0f },                     // 4x12 Modern
        { -1.7f, -2.9f, 0.3f, 0.1f, 0.8f },                     // 4x12 Reaper
        { -1.6f, -0.8f, 2.7f, -2.7f, -1.1f },                     // 2x12 Chime
        { -1.2f, -0.7f, 3.4f, -2.3f, -0.7f },                    // 2x12 Glass
        { -1.8f, -1.8f, 0.1f, 0.1f, 0.3f } };                  // 4x12 Storm
    if ((int) head < 0 || head >= AmpModel::count) return 0.0f;
    cab = cabOf (cab);
    const float level = even[(size_t) cab][(size_t) head];
    const bool open = isOpen (cab);
    switch (head)
    {
        case AmpModel::tight:      // less of a closed box's thump, more of the mids that carry the note
            if (open) return hump (hz, 330.0f, 0.3f, 2.0f) + hump (hz, 860.0f, 0.6f, 2.5f) + hump (hz, 3500.0f, 0.4f, -2.0f) + level;
            return hump (hz, 80.0f, 0.35f, -6.5f) + hump (hz, 330.0f, 0.3f, 2.5f) + hump (hz, 860.0f, 0.6f, 6.5f) + hump (hz, 2400.0f, 0.3f, -1.5f)
                 + hump (hz, 3500.0f, 0.35f, 2.5f) + level;
        case AmpModel::reaper:     // a little of the body the head itself leaves out, and none of the mics' presence on top of its own
            if (open) return hump (hz, 760.0f, 0.5f, -3.0f) + hump (hz, 2800.0f, 0.6f, -5.0f) + hump (hz, 6430.0f, 0.3f, -6.6f) + level;
            if (cab == CabModel::reaper4x12) return hump (hz, 345.0f, 0.76f, 3.0f) + hump (hz, 6430.0f, 0.3f, -2.5f) + level;
            return hump (hz, 86.0f, 0.41f, -3.8f) + hump (hz, 345.0f, 0.76f, 2.9f) + hump (hz, 2250.0f, 0.25f, -5.3f) + hump (hz, 6430.0f, 0.3f, -6.6f) + level;
        case AmpModel::chime:      // in a closed box as if it were open at the back: hardly any thump, the voice forward, and its own sparkle
            if (open) return hump (hz, 190.0f, 0.9f, cab == CabModel::chime2x12 ? -3.2f : -6.5f) + level;
            return hump (hz, 118.0f, 0.65f, -12.5f) + hump (hz, 870.0f, 0.75f, 6.0f) + hump (hz, 3550.0f, 0.48f, 5.5f) + level;
        case AmpModel::glass:      // the same, and smoother on top
            if (open) return level;
            return hump (hz, 118.0f, 0.55f, -6.5f) + hump (hz, 620.0f, 0.5f, 3.0f) + hump (hz, 2500.0f, 0.35f, -2.5f) + hump (hz, 5200.0f, 0.4f, -3.0f) + level;
        case AmpModel::brit:       // its own top is enough for a mic with a presence peak
            return hump (hz, 118.0f, 0.5f, open ? 0.0f : -1.5f) + hump (hz, 760.0f, 0.75f, 4.5f) + hump (hz, 2700.0f, 0.4f, -2.0f) + hump (hz, 6200.0f, 0.4f, -2.0f) + level;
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
    return directDb (in, hz) + 20.0f * std::log10 (juce::jmax (1.0e-6f, std::abs (h))) + levelDb (in) + headDb (in.head, in.cab, hz);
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
    lows.assign ((size_t) (120.0 / (refRate / refSize)) + 1, Cpx {});
    lowsWanted = lows;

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

    // the phase all mics share is that of a mic with little character of its own, a hand's breadth away
    makeReferences();
    shared.resize ((size_t) refBins);
    wanted.resize ((size_t) refBins);
    for (int k = 0; k < refBins; ++k) shared[(size_t) k] = 0.4f + 0.6f * smoothstep (-1.0f, 1.0f, octavesFrom ((float) (k * refRate / refSize), 500.0f));

    // the end fades out (by then the cab has rung out and the reflections are in)
    fadeOut.assign ((size_t) length, 1.0f);
    const int fade = length * 3 / 10;
    for (int i = 0; i < fade; ++i) fadeOut[(size_t) (length - fade + i)] = 0.5f + 0.5f * std::cos (pi * (float) (i + 1) / (float) fade);
}

void CabDesigner::makeReferences()
{
    for (int c = 0; c < (int) CabModel::count; ++c)
    {
        auto& r = references[(size_t) c];
        auto in = middle;
        in.cab = (CabModel) c;
        r.curve.resize ((size_t) gridSize);
        for (int i = 0; i < gridSize; ++i) r.curve[(size_t) i] = juce::jmax (-80.0f, voicingDb (in, gridHz[(size_t) i]));
        for (int i = 0; i < gridSize; ++i) curve[(size_t) i] = r.curve[(size_t) i] - references[(size_t) middle.cab].curve[(size_t) i];
        minimumPhase();
        r.phase.resize ((size_t) refBins);
        for (int k = 0; k < refBins; ++k) r.phase[(size_t) k] = work[(size_t) (2 * k + 1)];
    }
}

void CabDesigner::design (const CabDesignInput& in, float* ir)
{
    jassert (fft != nullptr);
    for (int i = 0; i < gridSize; ++i) curve[(size_t) i] = directDb (in, gridHz[(size_t) i]) + CabDesign::headDb (in.head, in.cab, gridHz[(size_t) i]);

    minimumPhase();
    auto* w = work.data();
    for (int k = 0; k < refBins; ++k) { logMag[(size_t) k] = w[2 * k]; phase[(size_t) k] = w[2 * k + 1]; }   // the phase comes unwrapped

    // One phase for all: what the mic and its place do to the phase is measured against one reference and taken out again,
    // all of it in the mids and highs, a part of it in the lows (more would cost tone). What sets the cab apart from the first
    // one is taken out whole, so that two sides with different cabs agree down to the lowest note. `leadSeconds` is the room this
    // needs in front: what would sound before the sound itself fits in there, or is too little to matter.
    const auto& reference = references[(size_t) cabOf (in.cab)];
    for (int i = 0; i < gridSize; ++i) curve[(size_t) i] = juce::jmax (-80.0f, voicingDb (in, gridHz[(size_t) i])) - reference.curve[(size_t) i];
    minimumPhase();
    for (int k = 0; k < refBins; ++k) phase[(size_t) k] -= shared[(size_t) k] * w[2 * k + 1] + reference.phase[(size_t) k] + twoPi * (float) (k * refRate / refSize) * CabDesign::leadSeconds;

    // What still falls in front of the start is cut off; the curve makes up for what that takes, so each mic keeps its tone.
    // The later cabs have so little left in their lowest octave that the cut could drown it: there the wave itself is put
    // right, not only its size. (The first cab stays as sessions know it.)
    wanted = logMag;
    const int lowBins = in.cab == CabModel::modern4x12 ? 0 : (int) lows.size(), rounds = lowBins > 0 ? 4 : 2;
    for (int k = 0; k < lowBins; ++k) { lowsWanted[(size_t) k] = std::polar (std::exp (logMag[(size_t) k]), phase[(size_t) k]); lows[(size_t) k] = {}; }
    const float rise = 0.7f * CabDesign::leadSeconds * (float) refRate;
    for (int round = 0; round < rounds; ++round)
    {
        for (int k = 0; k < refBins; ++k)
        {
            auto v = std::polar (std::exp (logMag[(size_t) k]), phase[(size_t) k]);
            if (k < lowBins) v += lows[(size_t) k];
            w[2 * k] = v.real();
            w[2 * k + 1] = v.imag();
        }
        w[1] = w[refSize + 1] = 0.0f;
        for (int k = 1; k < refSize / 2; ++k) { w[2 * (refSize - k)] = w[2 * k]; w[2 * (refSize - k) + 1] = -w[2 * k + 1]; }
        refFft->performRealOnlyInverseTransform (w);
        for (int i = 0; (float) i < rise; ++i) w[i] *= 0.5f - 0.5f * std::cos (pi * (float) i / rise);
        std::fill (w + refSize / 2, w + 2 * refSize, 0.0f);
        refFft->performRealOnlyForwardTransform (w, true);
        for (int k = 0; k < refBins; ++k)
        {
            const float hz = (float) (k * refRate / refSize), low = k < lowBins ? 1.0f - smoothstep (60.0f, 120.0f, hz) : 0.0f;
            const float part = smoothstep (25.0f, 45.0f, hz) * (1.0f - smoothstep (7000.0f, 11000.0f, hz)) * (1.0f - low);
            if (low > 0.0f) lows[(size_t) k] += low * (lowsWanted[(size_t) k] - Cpx (w[2 * k], w[2 * k + 1]));
            const float got = std::log (juce::jmax (1.0e-9f, std::hypot (w[2 * k], w[2 * k + 1])));
            logMag[(size_t) k] += part * juce::jlimit (-0.35f, 0.35f, 0.7f * (wanted[(size_t) k] - got));
        }
    }

    // ... read at this rate's bins
    for (int k = 0; k < lowBins; ++k)
    {
        const auto v = std::polar (std::exp (logMag[(size_t) k]), phase[(size_t) k]) + lows[(size_t) k];
        logMag[(size_t) k] = std::log (juce::jmax (1.0e-9f, std::abs (v)));
        const float turn = std::arg (v) - phase[(size_t) k];
        phase[(size_t) k] += turn - twoPi * std::round (turn / twoPi);
    }
    for (int k = 0; k < bins; ++k)
    {
        const double at = refAt[(size_t) k];
        const auto i = (size_t) at;
        const float t = (float) (at - (double) i);
        spectrum[(size_t) k] = std::polar (std::exp (logMag[i] + t * (logMag[i + 1] - logMag[i])), phase[i] + t * (phase[i + 1] - phase[i]));
    }

    // the direct sound, and the reflections behind it
    Echo e[maxEchoes];
    const int n = echoes (in, e);
    const float gain = st::dsp::dbToGain (CabDesign::levelDb (in));
    const double binHz = fs / size;
    using Phasor = std::complex<double>;
    std::array<Phasor, maxEchoes> late, lateTurn;
    for (int r = 0; r < n; ++r)
    {
        late[(size_t) r] = Phasor (1.0, 0.0);
        lateTurn[(size_t) r] = std::polar (1.0, -st::dsp::kTwoPi * binHz * (double) e[r].seconds);
    }
    for (int k = 0; k < bins; ++k)
    {
        const float hz = (float) (k * binHz);
        Cpx sum (1.0f, 0.0f);
        for (int r = 0; r < n; ++r) sum += echoAt (e[r], hz) * Cpx ((float) late[(size_t) r].real(), (float) late[(size_t) r].imag());
        spectrum[(size_t) k] *= gain * sum;
        for (int r = 0; r < n; ++r) late[(size_t) r] *= lateTurn[(size_t) r];
    }

    for (int k = 0; k < bins; ++k) { w[2 * k] = spectrum[(size_t) k].real(); w[2 * k + 1] = spectrum[(size_t) k].imag(); }
    w[1] = w[size + 1] = 0.0f;
    for (int k = 1; k < size / 2; ++k) { w[2 * (size - k)] = w[2 * k]; w[2 * (size - k) + 1] = -w[2 * k + 1]; }
    fft->performRealOnlyInverseTransform (w);
    for (int i = 0; i < length; ++i) ir[i] = w[i] * fadeOut[(size_t) i];
    const float soft = 0.7f * CabDesign::leadSeconds * (float) fs;                                     // what is left in front begins softly
    for (int i = 0; i < length && (float) i < soft; ++i) ir[i] *= 0.5f - 0.5f * std::cos (pi * (float) i / soft);
}

/** `curve` (dB over the grid) -> log magnitude per bin -> cepstrum, folded onto the causal side -> log magnitude and phase in `work`. */
void CabDesigner::minimumPhase()
{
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

int CabDesigner::align (float* ir, int n, int capacity)
{
    n = juce::jmin (n, capacity);
    if (n <= 0) return 0;
    const int order = juce::jmax (12, (int) std::ceil (std::log2 ((double) n)) + 2), count = 1 << order;
    juce::dsp::FFT f (order);
    std::vector<float> w ((size_t) count * 2, 0.0f);
    std::copy_n (ir, n, w.begin());
    f.performRealOnlyForwardTransform (w.data(), true);
    std::vector<Cpx> file ((size_t) count / 2 + 1), least (file.size());
    float most = 0.0f;
    for (size_t k = 0; k < file.size(); ++k) { file[k] = { w[2 * k], w[2 * k + 1] }; most = juce::jmax (most, std::abs (file[k])); }
    if (! (most > 1.0e-12f)) return n;

    // the same response with nothing before or beside its direct sound: minimum phase
    std::fill (w.begin(), w.end(), 0.0f);
    auto spread = [&w, count] (int k, Cpx v) { w[(size_t) (2 * k)] = v.real(); w[(size_t) (2 * k + 1)] = v.imag(); if (k > 0 && k < count / 2) { w[(size_t) (2 * (count - k))] = v.real(); w[(size_t) (2 * (count - k) + 1)] = -v.imag(); } };
    for (int k = 0; k <= count / 2; ++k) spread (k, std::log (juce::jmax (1.0e-5f * most, std::abs (file[(size_t) k]))));
    f.performRealOnlyInverseTransform (w.data());
    for (int i = 1; i < count / 2; ++i) w[(size_t) i] *= 2.0f;
    std::fill (w.begin() + count / 2 + 1, w.end(), 0.0f);
    f.performRealOnlyForwardTransform (w.data(), true);
    for (size_t k = 0; k < least.size(); ++k) least[k] = std::polar (std::exp (w[2 * k]), w[2 * k + 1]);

    // where, and which way round, the file is most like it: there its direct sound starts (weighted as the ear hears it)
    double power = 0.0;
    std::fill (w.begin(), w.end(), 0.0f);
    for (int k = 1; k <= count / 2; ++k)
    {
        const float hz = (float) (k * fs / count);
        if (hz < 40.0f || hz > 8000.0f) continue;
        const float weight = CabDesign::loudnessWeight (hz) / hz;
        spread (k, weight * file[(size_t) k] * std::conj (least[(size_t) k]));
        power += 2.0 * (double) weight * std::norm (file[(size_t) k]) / count;
    }
    f.performRealOnlyInverseTransform (w.data());
    auto strongest = [&w, count] (int from, int to)
    {
        int at = from;
        for (int i = from; i < to; ++i) if (std::abs (w[(size_t) (i & (count - 1))]) > std::abs (w[(size_t) (at & (count - 1))])) at = i;
        return at;
    };
    int start = strongest (0, n);
    if (std::abs (w[(size_t) start]) < 0.5 * power)
    {
        // more room than direct sound: look only where it begins
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (ir[i]));
        int onset = 0;
        while (std::abs (ir[onset]) < 0.1f * peak) ++onset;
        start = strongest (juce::jmax (0, onset - juce::roundToInt (0.001 * fs)), juce::jmin (n, onset + juce::roundToInt (0.002 * fs)));
    }
    const float sign = w[(size_t) start] < 0.0f ? -1.0f : 1.0f;

    // that moment goes to `leadSeconds`, as in every design; exactly where, and between the samples, the reference of all
    // designs says (a pair of mics notices half a sample in its top octave)
    std::vector<float> middleIr ((size_t) length);
    design (middle, middleIr.data());
    std::fill (w.begin(), w.end(), 0.0f);
    std::copy_n (middleIr.begin(), juce::jmin (length, count), w.begin());
    f.performRealOnlyForwardTransform (w.data(), true);
    std::vector<Cpx> ours (file.size());
    for (size_t k = 0; k < ours.size(); ++k) ours[k] = { w[2 * k], w[2 * k + 1] };
    std::fill (w.begin(), w.end(), 0.0f);
    for (int k = 1; k <= count / 2; ++k)
    {
        const float hz = (float) (k * fs / count);
        if (hz < 200.0f || hz > 8000.0f) continue;
        spread (k, sign * CabDesign::loudnessWeight (hz) / hz * file[(size_t) k] * std::conj (ours[(size_t) k]));
    }
    f.performRealOnlyInverseTransform (w.data());
    auto alike = [&w, count] (int i) { return (double) w[(size_t) (i & (count - 1))]; };
    const double coarse = start - (double) CabDesign::leadSeconds * fs;
    const int reach = juce::jmax (1, juce::roundToInt (0.00015 * fs));
    int best = (int) std::lround (coarse);
    for (int i = (int) std::lround (coarse) - reach; i <= (int) std::lround (coarse) + reach; ++i) if (alike (i) > alike (best)) best = i;
    const double left = alike (best - 1), right = alike (best + 1), bend = left - 2.0 * alike (best) + right;
    const double cut = best + (bend < 0.0 ? juce::jlimit (-0.5, 0.5, 0.5 * (left - right) / bend) : 0.0);
    const int now = juce::jlimit (1, capacity, (int) std::ceil (n - cut) + 1);
    double before = 0.0, whole = 0.0;
    for (int i = 0; i < n; ++i) { const double e = (double) ir[i] * ir[i]; whole += e; if (i < cut) before += e; }
    // a file that rings before its sound (linear phase) can't start on time as it is: its minimum phase, the same tone
    const bool rings = before > 1.0e-3 * whole;
    const double shift = (rings ? cut - start : cut) * st::dsp::kTwoPi / count;
    std::fill (w.begin(), w.end(), 0.0f);
    for (int k = 0; k <= count / 2; ++k)
    {
        const auto v = (rings ? least[(size_t) k] : sign * file[(size_t) k]) * Cpx (std::polar (1.0, shift * k));
        spread (k, k == count / 2 ? Cpx (v.real(), 0.0f) : v);
    }
    f.performRealOnlyInverseTransform (w.data());
    const std::vector<float> out (w.begin(), w.begin() + now);
    std::copy (out.begin(), out.end(), ir);
    return now;
}

} // namespace stg
