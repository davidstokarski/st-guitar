#pragma once
#include "../Params.h"

namespace stg
{

/** Everything the engine is told, as plain values. The processor fills it from the parameters before every chunk (at most
    kMaxChunk samples); the views use the same structs for their curves. Knobs of the hardware keep their 0..10; amounts are
    0..1 unless a unit is named. */
constexpr int kMaxChunk = 64;
/** Oversampling of the pedals and the amp: index 0..2 = 1x, 2x, 4x (the `os` parameter). */
constexpr int kMaxOversamplingIndex = 2;
constexpr int kMaxOversampledChunk = kMaxChunk << kMaxOversamplingIndex;

// The comparisons below are meant exactly: they tell whether anything at all changed (e.g. for a new design of a cab side).
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

struct GateParams
{
    bool on = true;
    float thresholdDb = -62.0f;
    float strength = 1.0f;                                      // 0..1: how far the noise is turned down
    float releaseMs = 15.0f;                                    // how fast, once a note has faded
    bool listen = false;                                        // hear only what is taken away
};

struct DriveParams
{
    bool on = true;
    float drive = 3.8f, tone = 6.2f, level = 7.4f;              // 0..10
};

struct GrowlParams
{
    bool on = true;
    float amount = 3.0f, level = 5.0f;                          // 0..10; level 5 = as loud as the dirt comes
};

struct ChugParams
{
    bool on = true;
    float amount = 5.0f;                                        // 0..10
    float frequency = 250.0f;
};

struct SqueezeParams
{
    bool on = true;
    float input = 5.0f, output = 5.0f, dry = 0.0f;              // 0..10
    float ratio = 4.0f;                                         // 4..20
    float attackMs = 0.2f, releaseMs = 160.0f;
};

struct SoftParams
{
    bool on = true;
    float gain = 4.0f, tone = 5.0f, volume = 5.0f;              // 0..10
};

/** Swirl: 0..10. */
struct PhaserParams
{
    bool on = true;
    float speed = 3.0f;
    bool feedback = false;
};

struct TransposeParams
{
    bool on = true;
    float semitones = 0.0f;                                     // -24..24
};

struct ThickenParams
{
    bool on = true;
    float amount = 5.0f;                                        // 0..10: the guitar .. the octave alone
    float highCut = 200.0f;
};

struct BendParams
{
    bool on = true;
    float range = 12.0f;                                        // semitones at the toe, -24..24
    float position = 0.0f;                                      // the treadle, 0 = heel .. 1 = toe
};

/** The Reaper head's knobs, 0..10: 5 is flat for the four tone knobs, Volume is 6 dB a step. */
struct ReaperParams
{
    float drive = 5.0f, low = 5.0f, mid = 5.0f, high = 5.0f, presence = 5.0f, volume = 5.0f;
    bool operator== (const ReaperParams&) const = default;
};

/** The Chime head's knobs, 0..10: Volume is 6 dB a step. */
struct ChimeParams
{
    float normal = 0.0f, brilliant = 5.0f, low = 5.0f, high = 5.0f, cut = 3.0f, volume = 5.0f;
    bool operator== (const ChimeParams&) const = default;
};

/** The Glass head's knobs, 0..10: Volume is 6 dB a step. */
struct GlassParams
{
    float gain = 4.0f, low = 4.0f, mid = 5.0f, high = 6.0f, reverb = 2.5f, speed = 4.0f, depth = 0.0f, volume = 5.0f;
    bool bright = false;
    bool operator== (const GlassParams&) const = default;
};

/** The Storm head's knobs, 0..10: Master is a part of the circuit, in front of the power amp. */
struct BritParams
{
    AmpInput input = AmpInput::high;
    float gain = 6.0f, low = 5.0f, mid = 6.0f, high = 6.0f, presence = 5.0f, master = 4.0f;
    bool operator== (const BritParams&) const = default;
};

struct AmpParams
{
    AmpModel model = AmpModel::tight;
    bool power = true, standby = false;
    AmpInput input = AmpInput::high;
    float gain = 7.2f;                                          // 0..10, also the tone stack and the power amp below
    bool bright = false, crunch = false;
    float low = 5.5f, mid = 3.8f, high = 6.4f, presence = 5.8f, resonance = 5.0f, master = 4.5f;
    ReaperParams reaper;                                        // power and standby above are every head's, the other knobs Tight's
    ChimeParams chime;
    GlassParams glass;
    BritParams brit;
    bool operator== (const AmpParams&) const = default;
};

/** One side of the cab: its cab, and the mic on it. */
struct MicParams
{
    bool on = true;
    MicModel model = MicModel::dynamic57;
    CabModel cab = CabModel::modern4x12;
    int speaker = 0;                                            // 0..3
    float position = 0.22f;                                     // 0 = cap centre .. 1 = cone edge
    float distanceCm = 2.0f;
    float levelDb = 0.0f;
    float pan = -0.3f;                                          // -1..1
    float roomDb = -6.0f;                                       // room send
    bool roomOn = true;                                         // false at the send's minimum ("Off")
    bool phase = false;                                         // polarity inverted

    /** What the design of the side's impulse response depends on (a change here means a new design). */
    bool sameDesign (const MicParams& o) const noexcept
    {
        return model == o.model && cab == o.cab && speaker == o.speaker && position == o.position && distanceCm == o.distanceCm;
    }
    bool operator== (const MicParams&) const = default;
};

struct CabParams
{
    bool on = true;                                             // the section (the notch); off = the amp's sound passes by
    std::array<MicParams, limits::numSides> mics;
    AmpModel head = AmpModel::tight;                            // the head that drives it (amp.model; count = none, the amp is off)
    /** Whether the cab plays at all: off (section off, or both mics off), the amp's sound goes on without a cab. */
    bool plays() const noexcept { return on && (mics[0].on || mics[1].on); }
};

/** One EQ band (ST AG's manual band). */
struct BandParams
{
    bool used = false, on = true;
    Shape shape = Shape::bell;
    float freq = 1000.0f, gain = 0.0f, q = 1.0f;
    int slope = 1;
    Placement place = Placement::stereo;
    float depth = 0.0f;                                         // %, like the 3D mode of ST EQ
    bool dynOn = true, dynAuto = true, spectral = false, tilt = true;
    float dynRange = 0.0f, threshold = -30.0f, attackMs = 10.0f, releaseMs = 150.0f, density = 50.0f;

    bool isActive() const noexcept { return used && on; }
    bool isDynamic() const noexcept { return used && dynOn && std::abs (dynRange) > 0.05f && st::dsp::eq::hasGain (shape); }
    bool isSpectral() const noexcept { return spectral && isDynamic(); }
    bool operator== (const BandParams&) const = default;
};

struct EqParams
{
    bool on = true;
    std::array<BandParams, limits::numBands> bands;
    bool aids = true;                                           // the editor's listening aids (Eq::soloBand) are heard; not while rendering
    /** Whether a band is set to spectral dynamics. Whatever else is off: turning the EQ, a band or its dynamics on and off
        must not re-time the track. */
    bool needsSpectral() const noexcept { for (auto& b : bands) if (b.used && b.spectral) return true; return false; }
};

struct DoublerParams
{
    bool on = false;
    float timeMs = 8.0f;
    float width = 1.0f, loose = 0.5f;                           // 0..1
};

struct CompParams
{
    bool on = true;
    float thresholdDb = -18.0f, ratio = 4.0f, attackMs = 10.0f, releaseMs = 120.0f, makeupDb = 0.0f, mix = 1.0f;
};

struct DelayParams
{
    bool on = true, pingPong = false;
    float seconds = 0.38f;                                      // the time, or the note at the host's tempo (Sync)
    float feedback = 0.38f, tone = 6.0f /* 0..10 */, mix = 0.24f;
    DelayType type = DelayType::clean;
    float mod = 0.0f /* 0..10 */, duck = 0.0f;
    float playing = 0.0f;                                       // the engine's: how much the guitar is played right now, 0..1 (fx::Listener)
};

struct ReverbParams
{
    bool on = true;
    ReverbType type = ReverbType::hall;
    float preDelayMs = 20.0f, size = 6.0f /* 0..10 */, decaySeconds = 2.4f, damping = 4.4f /* 0..10 */, mix = 0.2f;
    float mod = 4.0f, low = 5.0f, diffusion = 7.0f, shimmer = 5.0f, dwell = 3.0f;      // 0..10
    float duck = 0.0f;
    float playing = 0.0f;                                       // as in DelayParams
    bool hold = false;                                          // the tail stays, nothing new goes in
};

struct ChorusParams
{
    bool on = true;
    ChorusMode mode = ChorusMode::classic;
    float rateHz = 0.5f, depth = 5.0f /* 0..10 */, tone = 6.0f /* 0..10 */, width = 1.0f, mix = 0.5f;
};

struct EngineSettings
{
    float inputDb = 0.0f, outputDb = 0.0f;
    bool bypass = false;
    InputChannel input = InputChannel::automatic;
    int oversampling = 1;                                       // 0..2: what `os` asks for (applied on the message thread)
    uint64_t board = 0, rack = 0;                               // BoardOrder / RackOrder, packed
    bool offline = false;                                       // rendering, nobody is tuning: the tuner neither listens nor mutes
    bool ceiling = false;                                       // the app: nothing comes after it, so the output stays below full scale
    bool pedalsOn = true, rackOn = true;                        // the sections (the notch): off = their units are passed by

    GateParams gate;
    DriveParams drive;
    GrowlParams growl;
    ChugParams chug;
    TransposeParams transpose;
    ThickenParams thicken;
    BendParams bend;
    SqueezeParams squeeze;
    SoftParams soft;
    PhaserParams phaser;
    AmpParams amp;
    CabParams cab;
    EqParams eq;
    DoublerParams doubler;
    CompParams comp;
    DelayParams delay;
    ReverbParams reverb;
    ChorusParams chorus;
};

JUCE_END_IGNORE_WARNINGS_GCC_LIKE

/** The parts whose output makes the hardware glow (Engine::level). */
enum class Part { drive, amp, cabLeft, cabRight, eq, comp, delay, reverb, growl, chug, transpose, thicken, bend, squeeze, soft, phaser, chorus, count };
constexpr int kNumParts = (int) Part::count;
inline Part cabPart (int side) noexcept { return side == 0 ? Part::cabLeft : Part::cabRight; }
inline Part rackPart (RackId r) noexcept
{
    switch (r)
    {
        case RackId::delay:  return Part::delay;
        case RackId::reverb: return Part::reverb;
        case RackId::chorus: return Part::chorus;
        case RackId::comp: case RackId::count: default: return Part::comp;
    }
}
inline Part pedalPart (PedalId p) noexcept
{
    switch (p)
    {
        case PedalId::growl:     return Part::growl;
        case PedalId::chug:      return Part::chug;
        case PedalId::transpose: return Part::transpose;
        case PedalId::thicken:   return Part::thicken;
        case PedalId::bend:      return Part::bend;
        case PedalId::squeeze:   return Part::squeeze;
        case PedalId::soft:      return Part::soft;
        case PedalId::phaser:    return Part::phaser;
        case PedalId::drive: case PedalId::count: default: return Part::drive;
    }
}

} // namespace stg
