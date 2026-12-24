#pragma once
#include "Channels.h"
#include "Gate.h"
#include "Drive.h"
#include "SoftDrive.h"
#include "Pedals.h"
#include "Phaser.h"
#include "Amps.h"
#include "Cab.h"
#include "Room.h"
#include "Eq.h"
#include "Doubler.h"
#include "Rack.h"
#include "Ducker.h"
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

/** Keeps the peaks of what goes out at -0.3 dBFS: one gain for both sides, which drops at once and comes back within a few
    tenths of a second. While nothing goes over, the sound passes bit for bit. No latency. Audio thread. */
class Ceiling
{
public:
    static constexpr float level = 0.966051f;            // -0.3 dBFS
    void prepare (double sampleRate) noexcept { stay = (float) std::exp (-1.0 / (0.15 * sampleRate)); }
    void reset() noexcept { less = 0.0f; }
    /** The gain for the next sample. */
    float next (float left, float right) noexcept
    {
        less = less > 1.0e-6f ? less * stay : 0.0f;
        const float peak = juce::jmax (std::abs (left), std::abs (right));
        if (peak * (1.0f - less) > level) less = 1.0f - level / peak;
        return 1.0f - less;
    }

private:
    float stay = 0.9998f, less = 0.0f;                   // `less`: how far the gain is below 1
};

//==============================================================================
/** The complete chain, independent of juce::AudioProcessor so it can be tested offline. Always two channels.

        in -> input side -> input gain -+-> Gate -> Doubler: two takes -> [ pedals in board order -> amp ] -> cab (two mics)
                                        |                                  (oversampled 1x / 2x / 4x)
                                        |   -> Doubler: left and right -> room -> EQ -> rack units in rack order -> output gain -> out
                                        +-> tuner (while open; the output is muted, if it is to be)

    The cab plays while its section is on and at least one of its mics is: otherwise the amp's sound goes on without a cab
    (20 ms crossfade) and the room gets nothing. A section turned off in the notch (pedals, rack) passes its units by. In the app
    a Ceiling comes after the output gain.

    Latency: the oversampling of the pedals and the amp, plus the EQ's spectral stage while a band is set to spectral dynamics
    (also while the band or the EQ is off: a switch must not re-time the track). Bypass plays the input, delayed by as much. A part
    that is off is not run and gives back its input bit for bit (after a 5 ms fade). While the Doubler is on, each channel of the
    pedals, the amp and the cab is a take of its own; without it, and with one guitar in, one channel of them runs and the other is
    its copy. A new order of the board or the rack takes effect in a short gap: that section's output fades out (3 ms),
    the order changes, it fades in again, so nothing clicks. */
class Engine
{
public:
    /** Message thread. Allocates. `now`: the settings it starts with (its oversampling, the EQ's spectral stage, the orders). */
    void prepare (double sampleRate, const EngineSettings& now);
    int getOversampling() const noexcept { return osIndex; }
    /** Audio thread: forgets all sound. */
    void reset() noexcept;

    // Another oversampling, or the EQ's spectral stage coming or going, means new buffers for that part of the chain and another
    // latency. The rest plays on (cab, room and rack ring on) while the message thread makes the part anew. Whose turn it is:
    //
    //   playing   the audio thread has everything. The message thread asks for a part (askForChange) -> asked
    //   asked     the audio thread fades the part out and lets go of it -> free; until then the question can be taken back -> playing
    //   free      the message thread has the part, which is silent. It makes the part and gives it back (change) -> back. It always
    //             does, also when the settings have gone back to what they were: nobody else can end the silence
    //   back      the audio thread takes the part with its next chunk, silent until its sound has come through, and fades it in -> playing
    //
    // Which part it is about goes along in the same word, so nobody sees one without the other. While no chunk can run (no audio
    // thread, or a render between two blocks) change() needs no answer and works from any of these.
    /** Whether there is something to do: the settings ask for a change, or one that was begun isn't finished. */
    bool needsChange (const EngineSettings&) const noexcept;
    /** Message thread: asks the audio thread to let go of what has to change; it takes a chunk more than 5 ms. False when there is
        nothing to wait for (what came back last hasn't been taken yet). */
    bool askForChange (const EngineSettings&) noexcept;
    bool isFreeToChange() const noexcept { return handover.load (std::memory_order_acquire).turn == Turn::free; }
    /** Message thread: takes the question back; false when the audio thread has just let go. */
    bool takeBackChange() noexcept;
    /** Message thread, once it isFreeToChange(), or while no chunk can run. Allocates, re-times the chain and gives the part back. */
    void change (const EngineSettings&);

    int getLatencySamples() const noexcept { return totalLatency.load (std::memory_order_relaxed); }
    double getSampleRate() const noexcept { return fs; }

    /** In place, n <= kMaxChunk. */
    void process (float* left, float* right, int n, const EngineSettings&) noexcept;

    Gate gate;
    Drive drive;
    Growl growl;
    Chug chug;
    Squeeze squeeze;
    SoftDrive soft;
    Phaser phaser;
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
    Chorus chorus;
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
    /** While the tuner is open (its view sets this) it listens, and the output is muted unless tunerMutes is off. Never while
        rendering offline (EngineSettings::offline). */
    std::atomic<bool> tunerOpen { false }, tunerMutes { true };
    /** What the input channel comes down to right now: left, right or stereo, never automatic. Any thread. */
    InputChannel getInputPlaying() const noexcept { return inputPlaying.load (std::memory_order_relaxed); }
    /** The orders the audio thread plays right now (after a change has faded through). Any thread. */
    BoardOrder playingBoard() const noexcept { return BoardOrder::unpack (boardPlaying.load (std::memory_order_relaxed)); }
    RackOrder playingRack() const noexcept { return RackOrder::unpack (rackPlaying.load (std::memory_order_relaxed)); }
    /** The highest peak the ceiling has held back since the last call (a gain, 1 = 0 dBFS); 0 = none. For the output's clip
        light: one caller, on the message thread. */
    float takeHeldBack() noexcept { return heldBack.exchange (0.0f, std::memory_order_relaxed); }

private:
    std::atomic<InputChannel> inputPlaying { InputChannel::stereo };
    double fs = 48000.0;
    int osIndex = 1;
    std::atomic<int> totalLatency { 0 };
    bool fresh = true;                               // the first chunk after a reset starts at its settings instead of gliding
    bool tuning = false;                             // the tuner listened to the last chunk

    InputSide inputSide;
    Shadow gateShadow, ampShadow;                    // of the gate, and of everything that runs oversampled
    st::dsp::Oversampler oversampler;
    st::dsp::DelayLine dryDelay;
    st::dsp::LinearSmoother inputGain { 1.0f }, outputGain { 1.0f }, bypass, mute;
    Ceiling ceiling;
    std::atomic<float> heldBack { 0.0f };

    PartSwitch gateSwitch, ampSwitch, cabSwitch, eqSwitch;
    std::array<PartSwitch, (size_t) PedalId::count> pedalSwitches;
    std::array<PartSwitch, (size_t) RackId::count> rackSwitches;

    /** A section whose order can change (the board, the rack): what it plays and how far its output is faded. */
    struct Section
    {
        uint64_t code = 0;
        float fade = 1.0f;
    };
    Section board, rack;
    BoardOrder boardOrder;
    RackOrder rackOrder;
    std::atomic<uint64_t> boardPlaying { 0 }, rackPlaying { 0 };

    enum class Turn : uint8_t { playing, asked, free, back };
    struct Handover
    {
        Turn turn = Turn::playing;
        bool amp = false, eq = false;                // the part: all that runs oversampled, the EQ
        bool unused = false;                         // (all of the word has a value, so it can be compared)
    };
    std::atomic<Handover> handover { Handover() };
    static_assert (std::atomic<Handover>::is_always_lock_free);
    /** How far a part that changes is faded out, and how long it stays silent once it is back: until its sound has come through. */
    struct Break
    {
        float gain = 1.0f;
        int wait = 0;
        void start (int samples) noexcept { gain = 0.0f; wait = samples; }
        void run (bool leaving, float* const* x, int n, double sampleRate) noexcept;
    };
    Break ampBreak, eqBreak, dryBreak;

    fx::Listener listener;                           // how much the guitar is played, for the ducking of delay and reverb
    float playing = 0.0f;
    std::array<float, kNumParts> glow {};
    std::array<std::atomic<float>, kNumParts> levels {};

    float scratch[2][kMaxChunk] {}, send[2][kMaxChunk] {}, osScratch[2][kMaxOversampledChunk] {};

    void prepareOversampled();
    void resetOversampled() noexcept;
    /** What isn't as the settings want it. */
    Handover differences (const EngineSettings&, Turn) const noexcept;
    /** The switch of a pedal in the settings, its section's included. */
    static bool pedalOn (PedalId, const EngineSettings&) noexcept;
    /** Likewise of a unit in the rack. */
    static bool unitOn (RackId, const EngineSettings&) noexcept;
    bool runPedal (PedalId, float* const* x, int n, const EngineSettings&, float* const* spare) noexcept;
    void updateLatency();
    void runOversampled (float* const* x, int n, const EngineSettings&) noexcept;
    void runRack (float* const* x, int n, const EngineSettings&) noexcept;
    /** Fades a section's output while its order changes; true when the new order is to be taken now. */
    bool fadeSection (Section&, uint64_t wanted, float* const* x, int n) noexcept;
    void takeBoard (uint64_t) noexcept;
    void takeRack (uint64_t) noexcept;
    void measure (Part, const float* const* x, int n, bool ran) noexcept;
    void setGlow (Part, float rms, bool ran) noexcept;
};

} // namespace stg
