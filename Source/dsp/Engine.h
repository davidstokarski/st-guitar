#pragma once
#include "Gate.h"
#include "Drive.h"
#include "SoftDrive.h"
#include "Pedals.h"
#include "Amps.h"
#include "Cab.h"
#include "Room.h"
#include "Eq.h"
#include "Doubler.h"
#include "Rack.h"
#include "Tuner.h"

namespace stg
{

/** A part's switch: fades the part in and out over a few milliseconds, so that a part that is off gives back its input bit
    for bit and isn't run at all. Audio thread. */
class PartSwitch
{
public:
    void prepare (double sampleRate, double fadeMs = 5.0) noexcept { step = (float) (1.0 / juce::jmax (1.0, sampleRate * fadeMs * 0.001)); }
    void snap (bool on) noexcept { gain = on ? 1.0f : 0.0f; }
    float getGain() const noexcept { return gain; }

    /** Runs part.process (x, n, params) in place with the switch's fade: nothing while it is off, reset() before it comes
        back on, a crossfade with the input while it fades. `scratch`: two channels of at least n samples. Returns whether the
        part ran. */
    template <typename PartType, typename Params>
    bool run (PartType& part, bool on, float* const* x, int n, const Params& p, float* const* scratch) noexcept
    {
        if (on && gain >= 1.0f) { part.process (x, n, p); return true; }
        if (! on && gain <= 0.0f) return false;
        if (gain <= 0.0f) part.reset();
        std::copy_n (x[0], n, scratch[0]);
        std::copy_n (x[1], n, scratch[1]);
        part.process (x, n, p);
        for (int i = 0; i < n; ++i)
        {
            gain = on ? juce::jmin (1.0f, gain + step) : juce::jmax (0.0f, gain - step);
            x[0][i] = scratch[0][i] + gain * (x[0][i] - scratch[0][i]);
            x[1][i] = scratch[1][i] + gain * (x[1][i] - scratch[1][i]);
        }
        return true;
    }

private:
    float gain = 1.0f, step = 0.004f;
};

//==============================================================================
/** The complete chain, independent of juce::AudioProcessor so it can be tested offline. Always two channels.

        in -> input gain -+-> Gate -> [ pedals in board order -> amp ] -> cab (two mics + room) -> EQ -> Doubler
                          |          (oversampled 1x / 2x / 4x)
                          |   -> rack units in rack order -> output gain -> out
                          +-> tuner (while open; the output is muted)

    The cab plays while its section is on and at least one of its mics is: otherwise the amp's sound goes on without a cab
    (20 ms crossfade) and the room gets nothing. A section turned off in the notch (pedals, rack) passes its units by.

    Latency: the oversampling of the pedals and the amp, plus the EQ's spectral stage while a band uses spectral dynamics.
    Bypass plays the input, delayed by as much. A part that is off is not run and gives back its input bit for bit (after
    a 5 ms fade). A new order of the board or the rack takes effect in a short gap: that section's output fades out (3 ms),
    the order changes, it fades in again, so nothing clicks. */
class Engine
{
public:
    /** Message thread. Allocates. `now`: the settings it starts with (its oversampling, the EQ's spectral stage, the orders). */
    void prepare (double sampleRate, const EngineSettings& now);
    /** Message thread with processing suspended: oversampling of the pedals and the amp, 0..2 = 1x, 2x, 4x. Prepares them
        again at the new rate and re-times the chain. */
    void setOversampling (int index);
    int getOversampling() const noexcept { return osIndex; }
    /** Message thread with processing suspended: re-times the chain for the EQ's spectral stage. */
    void setSpectral (bool);
    void reset() noexcept;

    int getLatencySamples() const noexcept { return totalLatency; }
    double getSampleRate() const noexcept { return fs; }

    /** In place, n <= kMaxChunk. */
    void process (float* left, float* right, int n, const EngineSettings&) noexcept;

    Gate gate;
    Drive drive;
    Growl growl;
    Chug chug;
    Squeeze squeeze;
    SoftDrive soft;
    Transpose transpose;
    Thicken thicken;
    Bend bend;
    Amps amp;
    Cab cab;
    Room room;
    Eq eq;
    Doubler doubler;
    Compressor comp;
    Delay delay;
    Reverb reverb;
    Tuner tuner;

    // Taps for the displays, set by the processor (the shell's meters and analysers it owns). The output meter is fed by the
    // processor after the engine.
    st::MeterSource* inputMeter = nullptr;          // after the input gain
    st::AnalyzerSource* preAnalyzer = nullptr;      // what goes into the EQ
    st::AnalyzerSource* postAnalyzer = nullptr;     // what comes out of it: the EQ display's analyser

    /** How much a part glows: its output level, smoothed (fast up, slow down); 0 = grey (off or silent), about 0.7 at a
        normal level, 1 at full scale. Any thread. */
    float level (Part) const noexcept;
    /** Tests and snapshots: when >= 0, every level() reads this instead. */
    std::atomic<float> levelOverride { -1.0f };
    /** While the tuner is open (the editor sets this) it listens, and the output is muted. */
    std::atomic<bool> tunerOpen { false };
    /** The orders the audio thread plays right now (after a change has faded through). Any thread. */
    BoardOrder playingBoard() const noexcept { return BoardOrder::unpack (boardPlaying.load (std::memory_order_relaxed)); }
    RackOrder playingRack() const noexcept { return RackOrder::unpack (rackPlaying.load (std::memory_order_relaxed)); }

private:
    double fs = 48000.0;
    int osIndex = 1, totalLatency = 0;
    bool fresh = true;                               // the first chunk after a reset starts at its settings instead of gliding

    st::dsp::Oversampler oversampler;
    st::dsp::DelayLine dryDelay;
    st::dsp::LinearSmoother inputGain { 1.0f }, outputGain { 1.0f }, bypass, mute;

    PartSwitch gateSwitch, ampSwitch, cabSwitch, eqSwitch, doublerSwitch;
    std::array<PartSwitch, (size_t) PedalId::count> pedalSwitches;
    std::array<PartSwitch, (size_t) RackId::count> rackSwitches;

    /** A section whose order can change (the board, the rack): what it plays and how far its output is faded. */
    struct Section
    {
        uint32_t code = 0;
        float fade = 1.0f;
    };
    Section board, rack;
    BoardOrder boardOrder;
    RackOrder rackOrder;
    std::atomic<uint32_t> boardPlaying { 0 }, rackPlaying { 0 };

    std::array<float, kNumParts> glow {};
    std::array<std::atomic<float>, kNumParts> levels {};

    float scratch[2][kMaxChunk] {}, send[2][kMaxChunk] {}, osScratch[2][kMaxOversampledChunk] {};

    void prepareOversampled();
    /** The switch of a pedal in the settings, its section's included. */
    static bool pedalOn (PedalId, const EngineSettings&) noexcept;
    bool runPedal (PedalId, float* const* x, int n, const EngineSettings&, float* const* spare) noexcept;
    void updateLatency();
    void runOversampled (float* const* x, int n, const EngineSettings&) noexcept;
    void runRack (float* const* x, int n, const EngineSettings&) noexcept;
    /** Fades a section's output while its order changes; true when the new order is to be taken now. */
    bool fadeSection (Section&, uint32_t wanted, float* const* x, int n) noexcept;
    void takeBoard (uint32_t) noexcept;
    void takeRack (uint32_t) noexcept;
    void measure (Part, const float* const* x, int n, bool ran) noexcept;
    void setGlow (Part, float rms, bool ran) noexcept;
};

} // namespace stg
