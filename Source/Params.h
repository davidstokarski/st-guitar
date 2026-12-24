#pragma once
#include <st_shell/st_shell.h>

namespace stg
{

/** Parameter IDs. Permanent: never rename them once they are on main (sessions and presets depend on them). */
namespace ids
{
    // Global
    inline const juce::String inputChannel = "in_channel";     // which side of the input the guitar is on
    inline const juce::String inputGain     = "in_gain";
    inline const juce::String gateOn        = "gate_on";
    inline const juce::String gateThreshold = "gate_thr";
    inline const juce::String gateStrength  = "gate_str";
    inline const juce::String gateRelease   = "gate_rel";
    inline const juce::String gateListen    = "gate_listen";  // hear only what the gate takes away
    inline const juce::String doublerOn     = "dbl_on";
    inline const juce::String doublerTime   = "dbl_time";
    inline const juce::String doublerWidth  = "dbl_width";      // the two takes: 100 % = one a side, 0 = both in the middle
    inline const juce::String doublerLoose  = "dbl_loose";      // how much each note of the second take differs
    inline const juce::String outputGain    = "out_gain";
    inline const juce::String oversampling  = "os";           // 1x, 2x, 4x
    inline const juce::String bypass        = "bypass";

    // Sections that the notch turns off with a double-click (the sound passes them by). The amp's is ampPower, the EQ's eqOn.
    inline const juce::String pedalsOn = "pedals_on";
    inline const juce::String cabOn    = "cab_on";
    inline const juce::String rackOn   = "rack_on";

    // Drive pedal
    inline const juce::String driveOn    = "drv_on";
    inline const juce::String driveDrive = "drv_drive";
    inline const juce::String driveTone  = "drv_tone";
    inline const juce::String driveLevel = "drv_level";

    // Growl pedal: a wall of low dirt under the guitar
    inline const juce::String growlOn     = "grl_on";
    inline const juce::String growlAmount = "grl_amount";
    inline const juce::String growlLevel  = "grl_level";

    // Chug pedal: takes the lows out of each pick attack
    inline const juce::String chugOn     = "chg_on";
    inline const juce::String chugAmount = "chg_amount";
    inline const juce::String chugFreq   = "chg_freq";

    // Squeeze pedal: a fast compressor
    inline const juce::String squeezeOn      = "sqz_on";
    inline const juce::String squeezeInput   = "sqz_input";
    inline const juce::String squeezeOutput  = "sqz_output";
    inline const juce::String squeezeRatio   = "sqz_ratio";
    inline const juce::String squeezeAttack  = "sqz_attack";
    inline const juce::String squeezeRelease = "sqz_release";
    inline const juce::String squeezeDry     = "sqz_dry";
    // Ember pedal: a soft overdrive with little gain
    inline const juce::String softOn         = "sft_on";
    inline const juce::String softGain       = "sft_gain";
    inline const juce::String softTone       = "sft_tone";
    inline const juce::String softVolume     = "sft_volume";

    // Transpose pedal: the whole guitar up or down by semitones
    inline const juce::String transposeOn        = "trn_on";
    inline const juce::String transposeSemitones = "trn_semi";

    // Thicken pedal: an octave below, low-passed, mixed in
    inline const juce::String thickenOn     = "thk_on";
    inline const juce::String thickenAmount = "thk_amount";
    inline const juce::String thickenCut    = "thk_cut";

    // Swirl pedal: a phaser
    inline const juce::String phaserOn       = "phs_on";
    inline const juce::String phaserSpeed    = "phs_speed";
    inline const juce::String phaserFeedback = "phs_fb";      // a switch: the last stage feeds the second one

    // Bend pedal: the treadle sweeps the pitch from the guitar's own (heel) to the range (toe)
    inline const juce::String bendOn       = "bnd_on";
    inline const juce::String bendRange    = "bnd_range";
    inline const juce::String bendPosition = "bnd_pos";

    // Amp
    inline const juce::String ampModel     = "amp_model";
    inline const juce::String ampPower     = "amp_power";
    inline const juce::String ampStandby   = "amp_standby";
    inline const juce::String ampInput     = "amp_input";     // High, Low
    inline const juce::String ampGain      = "amp_gain";
    inline const juce::String ampBright    = "amp_bright";
    inline const juce::String ampCrunch    = "amp_crunch";
    inline const juce::String ampLow       = "amp_low";
    inline const juce::String ampMid       = "amp_mid";
    inline const juce::String ampHigh      = "amp_high";
    inline const juce::String ampPresence  = "amp_presence";
    inline const juce::String ampResonance = "amp_resonance";
    inline const juce::String ampMaster    = "amp_master";
    // Reaper's own knobs: every head keeps its settings while another one plays
    inline const juce::String reaperDrive    = "reaper_drive";
    inline const juce::String reaperLow      = "reaper_low";
    inline const juce::String reaperMid      = "reaper_mid";
    inline const juce::String reaperHigh     = "reaper_high";
    inline const juce::String reaperPresence = "reaper_presence";
    inline const juce::String reaperVolume   = "reaper_volume";
    // Chime's
    inline const juce::String chimeNormal    = "chime_normal";      // the volumes of its two channels
    inline const juce::String chimeBrilliant = "chime_brilliant";
    inline const juce::String chimeLow       = "chime_low";
    inline const juce::String chimeHigh      = "chime_high";
    inline const juce::String chimeCut       = "chime_cut";
    inline const juce::String chimeVolume    = "chime_volume";
    // Glass's
    inline const juce::String glassGain      = "glass_gain";
    inline const juce::String glassBright    = "glass_bright";
    inline const juce::String glassLow       = "glass_low";
    inline const juce::String glassMid       = "glass_mid";
    inline const juce::String glassHigh      = "glass_high";
    inline const juce::String glassReverb    = "glass_reverb";
    inline const juce::String glassSpeed     = "glass_speed";       // the tremolo
    inline const juce::String glassDepth     = "glass_depth";
    inline const juce::String glassVolume    = "glass_volume";
    // Storm's
    inline const juce::String britInput      = "brit_input";        // High, Low
    inline const juce::String britGain       = "brit_gain";
    inline const juce::String britLow        = "brit_low";
    inline const juce::String britMid        = "brit_mid";
    inline const juce::String britHigh       = "brit_high";
    inline const juce::String britPresence   = "brit_presence";
    inline const juce::String britMaster     = "brit_master";

    /** A mic side: 0 = left ("micl_"), 1 = right ("micr_"). Suffixes: on, model, speaker, pos, dist, level, pan, room, phase. */
    inline juce::String mic (int side, const char* suffix) { return juce::String (side == 0 ? "micl_" : "micr_") + suffix; }
    /** The cab of a side: "cabl_model", "cabr_model". */
    inline juce::String cab (int side) { return side == 0 ? "cabl_model" : "cabr_model"; }
    inline const juce::StringArray micSuffixes { "on", "model", "speaker", "pos", "dist", "level", "pan", "room", "phase" };

    // EQ: ST AG's manual bands with the prefix "eq_": "eq_b1_freq" .. "eq_b8_dyn_tilt"
    inline const juce::String eqOn = "eq_on";
    inline const juce::StringArray bandSuffixes { "used", "on", "shape", "freq", "gain", "q", "slope", "place", "depth",
                                                  "dyn_on", "dyn_range", "dyn_auto", "dyn_thresh", "dyn_attack", "dyn_release",
                                                  "dyn_spectral", "dyn_density", "dyn_tilt" };
    inline juce::String band (int band, const juce::String& suffix) { return "eq_b" + juce::String (band + 1) + "_" + suffix; }

    // Compressor
    inline const juce::String compOn      = "cmp_on";
    inline const juce::String compThresh  = "cmp_thr";
    inline const juce::String compRatio   = "cmp_ratio";
    inline const juce::String compAttack  = "cmp_attack";
    inline const juce::String compRelease = "cmp_release";
    inline const juce::String compMakeup  = "cmp_makeup";
    inline const juce::String compMix     = "cmp_mix";

    // Delay
    inline const juce::String delayOn       = "dly_on";
    inline const juce::String delayTime     = "dly_time";
    inline const juce::String delaySync     = "dly_sync";
    inline const juce::String delayNote     = "dly_note";
    inline const juce::String delayFeedback = "dly_fb";
    inline const juce::String delayTone     = "dly_tone";
    inline const juce::String delayMix      = "dly_mix";
    inline const juce::String delayPingPong = "dly_pp";
    inline const juce::String delayType     = "dly_type";
    inline const juce::String delayMod      = "dly_mod";      // how much the machine moves (what that is depends on the type)
    inline const juce::String delayDuck     = "dly_duck";     // the repeats step back while the guitar plays

    // Reverb
    inline const juce::String reverbOn    = "rev_on";
    inline const juce::String reverbType  = "rev_type";
    inline const juce::String reverbPre   = "rev_pre";
    inline const juce::String reverbSize  = "rev_size";
    inline const juce::String reverbDecay = "rev_decay";
    inline const juce::String reverbDamp  = "rev_damp";
    inline const juce::String reverbMix   = "rev_mix";
    inline const juce::String reverbMod   = "rev_mod";
    inline const juce::String reverbDuck  = "rev_duck";
    inline const juce::String reverbLow   = "rev_low";        // the lows: how long they ring, and the low cut
    inline const juce::String reverbDiffusion = "rev_diffusion";    // Cloud
    inline const juce::String reverbShimmer = "rev_shimmer";  // Shimmer: how much of the octave comes back
    inline const juce::String reverbDwell = "rev_dwell";      // Spring: how hard the tank is driven
    inline const juce::String reverbHold  = "rev_hold";       // the tail stays for good

    // Chorus
    inline const juce::String chorusOn    = "cho_on";
    inline const juce::String chorusMode  = "cho_mode";
    inline const juce::String chorusRate  = "cho_rate";
    inline const juce::String chorusDepth = "cho_depth";
    inline const juce::String chorusTone  = "cho_tone";
    inline const juce::String chorusWidth = "cho_width";
    inline const juce::String chorusMix   = "cho_mix";
}

namespace limits
{
    constexpr int numSides = 2;                 // mic sides: 0 = left, 1 = right
    constexpr int numSpeakers = 4;              // the places on a cab: 0 = upper left, 1 = upper right, 2 = lower left, 3 = lower right
    constexpr int numBands = 8;
    constexpr int maxPedals = 12, maxRackUnits = 8;
    constexpr float roomOffDb = -60.0f;         // a room send at its minimum is off
    constexpr float maxIrSeconds = 1.0f;
    constexpr float maxMicDistanceCm = 30.0f;
}

// The order of each choice is permanent (it is what a session stores).
enum class MicModel   { dynamic57, ribbon121, dynamic421, large87, small84, count };
enum class CabModel   { modern4x12, reaper4x12, chime2x12, glass2x12, brit4x12, count };
enum class AmpModel   { tight, reaper, chime, glass, brit, count };
enum class AmpInput   { high, low };
enum class ReverbType { room, hall, plate, cloud, spring, shimmer, count };
enum class DelayType  { clean, tape, bucket, smear, reverse, count };
enum class ChorusMode { classic, ensemble, wide, count };
enum class InputChannel { automatic, left, right, stereo, count };
enum class Placement  { stereo, left, right, mid, side };
using Shape = st::dsp::EqShape;

inline const juce::StringArray shapeNames { "Bell", "Low Shelf", "Low Cut", "High Shelf", "High Cut", "Notch", "Band Pass", "Tilt Shelf" };
inline const juce::StringArray slopeNames { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "30 dB/oct", "36 dB/oct", "48 dB/oct" };
inline const juce::StringArray placementNames { "Stereo", "Left", "Right", "Mid", "Side" };
inline const juce::StringArray oversamplingNames { "1x", "2x", "4x" };
inline const juce::StringArray ampInputNames { "High", "Low" };
inline const juce::StringArray reverbTypeNames { "Room", "Hall", "Plate", "Cloud", "Spring", "Shimmer" };
inline const juce::StringArray delayTypeNames { "Clean", "Tape", "Analog", "Smear", "Reverse" };
inline const juce::StringArray inputChannelNames { "Auto", "Left", "Right", "Stereo" };
inline const juce::StringArray chorusModeNames { "Classic", "Ensemble", "Wide" };

/** Microphones are named by type and number only. */
const char* micName (MicModel);
juce::StringArray micNames();
const char* cabName (CabModel);
juce::StringArray cabNames();
/** Which of the four places on the front (0 .. 3) a mic set to `speaker` stands at. A 4x12 has a speaker at each; a 2x12 has
    two, one to a column (and to a row, when it stands on its side), and a mic set to a column's other place stands at the same speaker. */
int cabPlace (CabModel, int speaker) noexcept;
inline bool cabHasSpeaker (CabModel c, int place) noexcept { return cabPlace (c, place) == place; }
const char* ampName (AmpModel);
juce::StringArray ampNames();
/** The cab that was made for a head. */
CabModel matchingCab (AmpModel) noexcept;
/** Where a mic points, 0 = cap centre .. 1 = cone edge: "Cap centre", "Cap edge", "Cone", "Cone edge". */
juce::String positionName (float position);

/** Slope index -> filter order (6 dB/oct per order). */
inline int slopeToOrder (int slopeIndex) noexcept
{
    static constexpr int orders[] = { 1, 2, 3, 4, 5, 6, 8 };
    return orders[juce::jlimit (0, 6, slopeIndex)];
}

/** Note values of the delay (`dly_note`): name and length in quarter notes. */
struct NoteValue { const char* name; float quarters; };
const std::vector<NoteValue>& getNoteValues();
juce::StringArray getNoteValueNames();

//==============================================================================
/** The pedals there are, and the units of the rack. Their keys are what `apvts.state` stores ("drive", "comp,delay,reverb"). */
enum class PedalId { drive, growl, chug, transpose, thicken, bend, squeeze, soft, phaser, count };
enum class RackId  { comp, delay, reverb, chorus, count };
const char* pedalKey (PedalId);
const char* pedalName (PedalId);
const char* rackKey (RackId);
const char* rackName (RackId);
/** The switch of a pedal or unit (its on/off parameter). */
juce::String pedalSwitch (PedalId);
/** What a pedal does, in a few words (the board's menu). */
const char* pedalPurpose (PedalId);
/** Where a pedal belongs in the signal, 0 = first: what shifts the pitch wants the clean guitar, dirt comes after it. */
int pedalRank (PedalId) noexcept;
juce::String rackSwitch (RackId);

/** The pedals on the board (left to right = signal order) or the units in the rack (top to bottom). Each kind at most once.
    pack() makes one number of it for the audio thread: four bits per place, the kind + 1, 0 = end. */
template <typename Id, int MaxSlots>
struct ChainOrder
{
    static_assert (MaxSlots * 4 <= 64 && (int) Id::count < 15 && MaxSlots >= (int) Id::count);
    std::array<Id, (size_t) MaxSlots> slots {};
    int size = 0;

    bool contains (Id id) const noexcept { return placeOf (id) >= 0; }
    int placeOf (Id id) const noexcept
    {
        for (int i = 0; i < size; ++i) if (slots[(size_t) i] == id) return i;
        return -1;
    }
    /** Adds a kind at a place (-1 = at the end); nothing if it is there already. */
    void add (Id id, int place = -1) noexcept
    {
        if (contains (id) || size >= MaxSlots || (int) id < 0 || id >= Id::count) return;
        place = place < 0 ? size : juce::jlimit (0, size, place);
        for (int i = size; i > place; --i) slots[(size_t) i] = slots[(size_t) i - 1];
        slots[(size_t) place] = id;
        ++size;
    }
    void remove (Id id) noexcept
    {
        const int at = placeOf (id);
        if (at < 0) return;
        for (int i = at; i + 1 < size; ++i) slots[(size_t) i] = slots[(size_t) i + 1];
        --size;
    }
    /** Moves a kind to a place (0 = first); the others close up. */
    void move (Id id, int place) noexcept
    {
        int at = placeOf (id);
        if (at < 0) return;
        place = juce::jlimit (0, size - 1, place);
        for (; at < place; ++at) std::swap (slots[(size_t) at], slots[(size_t) at + 1]);
        for (; at > place; --at) std::swap (slots[(size_t) at], slots[(size_t) at - 1]);
    }
    uint64_t pack() const noexcept
    {
        uint64_t code = 0;
        for (int i = 0; i < size; ++i) code |= (uint64_t) ((int) slots[(size_t) i] + 1) << (4 * i);
        return code;
    }
    static ChainOrder unpack (uint64_t code) noexcept
    {
        ChainOrder o;
        for (int i = 0; i < MaxSlots; ++i)
        {
            const int kind = (int) ((code >> (4 * i)) & 15u) - 1;
            if (kind < 0) break;
            o.add ((Id) kind);
        }
        return o;
    }
    bool operator== (const ChainOrder& other) const noexcept { return pack() == other.pack(); }
};

using BoardOrder = ChainOrder<PedalId, limits::maxPedals>;
using RackOrder  = ChainOrder<RackId, limits::maxRackUnits>;

/** "drive" / "comp,delay,reverb". Unknown keys and repeats are left out. */
juce::String toText (const BoardOrder&);
juce::String toText (const RackOrder&);
BoardOrder boardFromText (const juce::String&);
RackOrder rackFromText (const juce::String&);
inline const juce::String defaultBoard = "drive";
inline const juce::String defaultRack = "comp,delay,reverb";

//==============================================================================
/** Text helpers of the window: values as they are written on screen. */
/** With a real minus sign: "−3.0 dB". What is typed may use either. */
juce::String withMinus (const juce::String&);
/** A number from typed text (a real minus sign counts as one). */
float parseNumber (const juce::String&);

/** Parameters that belong to the session, never to a preset or an A/B slot: bypass, oversampling, what comes in (its gain, its
    channel), and what belongs to a moment: listening to the gate, the reverb's Hold. */
juce::StringArray getSessionParameters();

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace stg
