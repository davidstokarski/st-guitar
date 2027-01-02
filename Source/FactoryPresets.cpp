#include "FactoryPresets.h"
#include "Params.h"

namespace stg
{

namespace
{
    using Values = std::vector<std::pair<juce::String, float>>;

    /** A part of a preset; parts are put together with +. */
    Values operator+ (Values a, const Values& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
    template <typename E> float index (E e) { return (float) (int) e; }
    float on (bool b) { return b ? 1.0f : 0.0f; }

    Values drive (bool isOn, float amount, float tone, float level)
    {
        return { { ids::driveOn, on (isOn) }, { ids::driveDrive, amount }, { ids::driveTone, tone }, { ids::driveLevel, level } };
    }
    Values growl (float amount, float level = 5.0f) { return { { ids::growlOn, 1.0f }, { ids::growlAmount, amount }, { ids::growlLevel, level } }; }
    Values chug (float amount, float hz) { return { { ids::chugOn, 1.0f }, { ids::chugAmount, amount }, { ids::chugFreq, hz } }; }
    Values transpose (int semitones) { return { { ids::transposeOn, 1.0f }, { ids::transposeSemitones, (float) semitones } }; }
    Values thicken (float amount, float hz) { return { { ids::thickenOn, 1.0f }, { ids::thickenAmount, amount }, { ids::thickenCut, hz } }; }
    Values bend (int range, float position) { return { { ids::bendOn, 1.0f }, { ids::bendRange, (float) range }, { ids::bendPosition, position } }; }
    Values amp (float gain, float low, float mid, float high, float presence, float resonance, float master, bool bright = false, bool crunch = false)
    {
        return { { ids::ampGain, gain }, { ids::ampLow, low }, { ids::ampMid, mid }, { ids::ampHigh, high }, { ids::ampPresence, presence },
                 { ids::ampResonance, resonance }, { ids::ampMaster, master }, { ids::ampBright, on (bright) }, { ids::ampCrunch, on (crunch) } };
    }
    /** A head on the cab that was made for it. */
    Values withCab (AmpModel m)
    {
        return { { ids::ampModel, index (m) }, { ids::cab (0), index (matchingCab (m)) }, { ids::cab (1), index (matchingCab (m)) } };
    }
    Values reaper (float driveKnob, float low, float mid, float high, float presence, float volume)
    {
        return withCab (AmpModel::reaper) + Values { { ids::reaperDrive, driveKnob }, { ids::reaperLow, low }, { ids::reaperMid, mid },
                 { ids::reaperHigh, high }, { ids::reaperPresence, presence }, { ids::reaperVolume, volume } };
    }
    Values chime (float normal, float brilliant, float low, float high, float cut, float volume)
    {
        return withCab (AmpModel::chime) + Values { { ids::chimeNormal, normal }, { ids::chimeBrilliant, brilliant }, { ids::chimeLow, low },
                 { ids::chimeHigh, high }, { ids::chimeCut, cut }, { ids::chimeVolume, volume } };
    }
    Values glass (float gain, bool bright, float low, float mid, float high, float springs, float volume, float speed = 4.0f, float depth = 0.0f)
    {
        return withCab (AmpModel::glass) + Values { { ids::glassGain, gain }, { ids::glassBright, on (bright) }, { ids::glassLow, low }, { ids::glassMid, mid },
                 { ids::glassHigh, high }, { ids::glassReverb, springs }, { ids::glassSpeed, speed }, { ids::glassDepth, depth }, { ids::glassVolume, volume } };
    }
    Values storm (float gain, float low, float mid, float high, float presence, float master)
    {
        return withCab (AmpModel::brit) + Values { { ids::britInput, 0.0f }, { ids::britGain, gain }, { ids::britLow, low }, { ids::britMid, mid },
                 { ids::britHigh, high }, { ids::britPresence, presence }, { ids::britMaster, master } };
    }
    Values ember (bool isOn, float gain, float tone, float volume)
    {
        return { { ids::softOn, on (isOn) }, { ids::softGain, gain }, { ids::softTone, tone }, { ids::softVolume, volume } };
    }
    Values squeeze (float input, float output, float ratio, float attack, float release, float dry)
    {
        return { { ids::squeezeOn, 1.0f }, { ids::squeezeInput, input }, { ids::squeezeOutput, output }, { ids::squeezeRatio, ratio },
                 { ids::squeezeAttack, attack }, { ids::squeezeRelease, release }, { ids::squeezeDry, dry } };
    }
    Values mic (int side, MicModel m, int speaker, float pos, float cm, float level, float pan, float room)
    {
        return { { ids::mic (side, "model"), index (m) }, { ids::mic (side, "speaker"), (float) speaker }, { ids::mic (side, "pos"), pos },
                 { ids::mic (side, "dist"), cm }, { ids::mic (side, "level"), level }, { ids::mic (side, "pan"), pan },
                 { ids::mic (side, "room"), room } };
    }
    /** What one mic is louder than the other is taken from it and given to the other: the image stands in the middle (tests/ImageTests.cpp). */
    Values lean (float db) { return { { ids::mic (0, "level"), -0.5f * db }, { ids::mic (1, "level"), 0.5f * db } }; }
    /** The phaser in front of the amp: one turn of it takes 5 s at Speed 1, 2 s at 3. */
    Values swirl (float speed, bool edge = false) { return { { ids::phaserOn, 1.0f }, { ids::phaserSpeed, speed }, { ids::phaserFeedback, on (edge) } }; }
    /** The part played twice, one take a side. */
    Values doubled (float ms) { return { { ids::doublerOn, 1.0f }, { ids::doublerTime, ms }, { ids::doublerWidth, 100.0f }, { ids::doublerLoose, 50.0f } }; }
    Values gate (float threshold, float release = 15.0f) { return { { ids::gateOn, 1.0f }, { ids::gateThreshold, threshold }, { ids::gateRelease, release } }; }
    /** What makes a preset as loud as the others (tests/PresetSoundTests.cpp measures it). */
    Values output (float db) { return { { ids::outputGain, db } }; }

    // The rack. Every preset says what each unit does, so none plays because it is on in a new session; one that only waits
    // is set to something that suits the sound. `makeup` gives back what the compressor takes from the preset's own part, so that
    // switching it or the whole rack off changes the feel and hardly the level.
    Values comp (bool isOn, float thr, float ratio, float attack, float release, float makeup, float mix = 100.0f)
    {
        return { { ids::compOn, on (isOn) }, { ids::compThresh, thr }, { ids::compRatio, ratio }, { ids::compAttack, attack },
                 { ids::compRelease, release }, { ids::compMakeup, makeup }, { ids::compMix, mix } };
    }
    Values noComp() { return comp (false, -18.0f, 4.0f, 10.0f, 120.0f, 0.0f); }
    /** A delay in time with the song. `mod` is the machine's movement (what that is depends on the type), `duck` how far the
        repeats step back while the guitar plays. */
    Values delay (bool isOn, DelayType t, const char* note, float fb, float tone, float mix, bool pingPong = false, float mod = 3.0f, float duck = 0.0f)
    {
        return { { ids::delayOn, on (isOn) }, { ids::delayType, index (t) }, { ids::delaySync, 1.0f },
                 { ids::delayNote, (float) juce::jmax (0, getNoteValueNames().indexOf (note)) }, { ids::delayFeedback, fb }, { ids::delayTone, tone },
                 { ids::delayMix, mix }, { ids::delayPingPong, on (pingPong) }, { ids::delayMod, mod }, { ids::delayDuck, duck } };
    }
    Values delay (bool isOn, const char* note, float fb, float tone, float mix, bool pingPong = false) { return delay (isOn, DelayType::clean, note, fb, tone, mix, pingPong); }
    /** For rhythm: a delay that waits. */
    Values noDelay() { return delay (false, "1/8 dotted", 30.0f, 5.0f, 15.0f); }
    /** One time in milliseconds, whatever the song's tempo (after a delay()). */
    Values freeTime (float ms) { return { { ids::delaySync, 0.0f }, { ids::delayTime, ms } }; }
    Values chorus (ChorusMode m, float hz, float depth, float tone, float mix)
    {
        return { { ids::chorusOn, 1.0f }, { ids::chorusMode, index (m) }, { ids::chorusRate, hz }, { ids::chorusDepth, depth }, { ids::chorusTone, tone },
                 { ids::chorusWidth, 100.0f }, { ids::chorusMix, mix } };
    }
    Values reverb (bool isOn, ReverbType t, float pre, float size, float decay, float damp, float mix, float mod = 4.0f, float low = 5.0f, float duck = 0.0f)
    {
        return { { ids::reverbOn, on (isOn) }, { ids::reverbType, index (t) }, { ids::reverbPre, pre }, { ids::reverbSize, size },
                 { ids::reverbDecay, decay }, { ids::reverbDamp, damp }, { ids::reverbMix, mix }, { ids::reverbMod, mod }, { ids::reverbLow, low },
                 { ids::reverbDuck, duck }, { ids::reverbHold, 0.0f } };
    }
    Values noReverb() { return reverb (false, ReverbType::hall, 20.0f, 6.0f, 2.4f, 4.4f, 20.0f); }
    /** What only some types have (after a reverb()). */
    Values diffusion (float amount) { return { { ids::reverbDiffusion, amount } }; }
    Values shimmer (float amount) { return { { ids::reverbShimmer, amount } }; }
    Values dwell (float amount) { return { { ids::reverbDwell, amount } }; }
    /** For tight rhythm: no echo, and just enough of a short room that the amp doesn't stand in a void. Palm mutes stay apart: the
        gaps between them are about 30 dB down. */
    Values dryRack (float makeup)
    {
        return comp (true, -18.0f, 4.0f, 10.0f, 120.0f, makeup) + noDelay() + reverb (true, ReverbType::room, 8.0f, 3.0f, 0.7f, 5.5f, 7.0f)
             + Values { { ids::mic (0, "room"), -18.0f } };
    }
    /** A band of the EQ: slot, shape, frequency, gain, Q (and a dynamic range). */
    Values band (int b, Shape shape, float hz, float gain, float q, float range = 0.0f)
    {
        return { { ids::band (b, "used"), 1.0f }, { ids::band (b, "shape"), index (shape) }, { ids::band (b, "freq"), hz },
                 { ids::band (b, "gain"), gain }, { ids::band (b, "q"), q }, { ids::band (b, "dyn_range"), range } };
    }
    std::function<void (juce::ValueTree&)> chain (const juce::String& pedals, const juce::String& rack)
    {
        return [p = pedals, r = rack] (juce::ValueTree& state)
        {
            juce::ValueTree t ("CHAIN");
            t.setProperty ("pedals", p, nullptr);
            t.setProperty ("rack", r, nullptr);
            state.appendChild (t, nullptr);
            markGains (state);
            markFlat (state);
        };
    }

    void markWith (juce::ValueTree state, const juce::Identifier& type, const char* property)
    {
        if (state.getChildWithName (type).isValid()) return;
        juce::ValueTree mark (type);
        mark.setProperty (property, true, nullptr);
        state.appendChild (mark, nullptr);
    }
}

void markGains (juce::ValueTree state) { markWith (state, gainsType, "spread"); }
void markFlat (juce::ValueTree state)  { markWith (state, flatType, "bells"); }

void registerFactoryPresets (st::PresetManager& p)
{
    const Values steep { { ids::band (0, "slope"), 3.0f }, { ids::band (5, "slope"), 3.0f } };          // the EQ's cuts at 24 dB/oct
    const Values open = gate (-74.0f);                                                                  // for what is played softly
    const juce::String usual = "comp,delay,reverb";
    // The cabs need no help: every preset starts on a flat EQ, a gentle low cut under the guitar, its bells ready where they are wanted most.
    const Values flat = band (0, Shape::lowCut, 58.0f, 0.0f, 0.75f) + band (1, Shape::bell, 155.0f, 0.0f, 2.0f) + band (2, Shape::bell, 400.0f, 0.0f, 0.7f)
                      + band (3, Shape::bell, 2350.0f, 0.0f, 1.8f) + band (4, Shape::bell, 3850.0f, 0.0f, 1.5f) + band (5, Shape::highCut, 12000.0f, 0.0f, 0.75f);
    const auto add = [&] (const juce::String& name, const juce::String& category, const Values& values, std::function<void (juce::ValueTree&)> order)
    {
        p.addFactoryPreset (name, category, flat + values, std::move (order));
    };
    // The more gain an amp has, the more of the pickup's hum it lifts: the leads with the most shut at -58 dB. That costs a held
    // note a third of a second.

    // What a new instance starts on: Tight with little gain on its own cab, nothing on the floor, two cuts in the EQ, and in the rack
    // only a compressor that waits (its Ratio brings it in).
    add ("Just the Amp", "Rhythm",
        gate (-70.0f) + output (0.3f) + amp (2.0f, 4.8f, 5.0f, 7.5f, 8.0f, 5.0f, 4.5f) + withCab (AmpModel::tight)
        + mic (0, MicModel::dynamic57, 0, 0.22f, 2.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.48f, 15.0f, 0.0f, 30.0f, limits::roomOffDb)
        + comp (true, -18.0f, 1.0f, 10.0f, 120.0f, 0.0f) + noDelay() + noReverb()
        + Values { { ids::band (0, "freq"), 80.0f }, { ids::band (5, "freq"), 14000.0f }, { ids::band (1, "used"), 0.0f }, { ids::band (2, "used"), 0.0f },
                   { ids::band (3, "used"), 0.0f }, { ids::band (4, "used"), 0.0f } },
        chain ("", "comp"));

    // The amp saturated and no more than that, weight below and air above, the drive only tightens what goes in. Dry.
    add ("Heavy Rhythm", "Rhythm",
        steep + output (-1.8f) + drive (true, 0.8f, 7.0f, 6.2f) + amp (4.6f, 6.0f, 3.9f, 6.4f, 7.6f, 6.2f, 4.2f) + dryRack (4.0f),
        chain ("drive", usual));

    // Tighter and doubled: a harder gate, the drive as a clean boost, a second take on the other side.
    add ("Tight Doubled", "Rhythm",
        gate (-56.0f) + doubled (8.0f) + output (-2.5f)
        + drive (true, 0.8f, 7.0f, 6.6f) + amp (4.0f, 5.6f, 4.4f, 6.6f, 7.4f, 6.0f, 4.2f)
        + mic (0, MicModel::dynamic57, 0, 0.18f, 1.0f, 0.0f, -35.0f, limits::roomOffDb)
        + mic (1, MicModel::dynamic421, 1, 0.34f, 3.0f, 0.0f, 35.0f, limits::roomOffDb)
        + comp (true, -18.0f, 4.0f, 10.0f, 120.0f, 5.3f) + noDelay() + reverb (true, ReverbType::room, 8.0f, 3.5f, 0.8f, 5.0f, 8.0f),
        chain ("drive", usual));

    // Two stages less in the amp, its bright voice: it crunches when the pick digs in. The mics hear the room.
    add ("Crunch Room", "Rhythm",
        gate (-68.0f) + output (0.3f)
        + drive (false, 3.8f, 6.2f, 7.4f) + amp (3.6f, 4.8f, 5.4f, 6.8f, 7.0f, 5.0f, 5.0f, true, true)
        + mic (0, MicModel::dynamic57, 0, 0.2f, 4.0f, -0.6f, -35.0f, -12.0f)
        + mic (1, MicModel::large87, 2, 0.34f, 25.0f, 0.6f, 35.0f, -6.0f)
        + comp (true, -10.0f, 3.0f, 4.0f, 140.0f, 0.6f) + noDelay() + reverb (true, ReverbType::room, 12.0f, 4.0f, 0.9f, 5.5f, 10.0f),
        chain ("drive", usual));

    // The low input, two stages less and hardly any gain: as clean as this amp gets. The pedal and a quick compressor hold the picks
    // down; the delay and the plate carry it.
    add ("Clean Space", "Clean",
        Values { { ids::gateOn, 0.0f }, { ids::eqOn, 1.0f } } + output (0.4f)
        + squeeze (5.0f, 5.2f, 4.0f, 0.1f, 220.0f, 1.5f) + drive (false, 3.8f, 6.2f, 7.4f) + amp (0.6f, 4.0f, 5.6f, 6.6f, 6.4f, 4.4f, 5.0f, false, true) + Values { { ids::ampInput, 1.0f } }
        + mic (0, MicModel::small84, 0, 0.26f, 12.0f, 0.0f, -35.0f, -8.0f)
        + mic (1, MicModel::ribbon121, 3, 0.4f, 18.0f, 0.0f, 35.0f, -8.0f)
        + comp (true, -26.0f, 3.0f, 0.3f, 180.0f, 8.5f)
        + delay (true, "1/4 dotted", 28.0f, 4.5f, 18.0f, true)
        + reverb (true, ReverbType::plate, 24.0f, 7.0f, 3.0f, 3.6f, 22.0f)
       ,
        chain ("squeeze,drive", usual));

    // A singing lead: the drive pushes the amp, echoes after the reverb.
    add ("Lead Echo", "Lead",
        gate (-58.0f) + output (-5.3f)
        + drive (true, 2.0f, 5.8f, 7.0f) + amp (5.0f, 5.4f, 6.4f, 6.0f, 6.4f, 5.4f, 4.6f)
        + mic (0, MicModel::dynamic57, 0, 0.26f, 2.0f, 0.0f, -20.0f, -12.0f)
        + mic (1, MicModel::ribbon121, 3, 0.48f, 15.0f, 0.0f, 20.0f, limits::roomOffDb)
        + comp (true, -18.0f, 4.0f, 10.0f, 120.0f, 4.9f) + delay (true, "1/4", 40.0f, 5.0f, 26.0f, true)
        + reverb (true, ReverbType::hall, 30.0f, 7.5f, 3.2f, 4.8f, 22.0f)
        + band (2, Shape::bell, 900.0f, 2.0f, 0.7f),
        chain ("drive", "comp,reverb,delay"));

    // A round, vocal lead through the ribbon; every echo comes back darker than the last and sinks under the playing.
    add ("Dark Repeats", "Lead",
        gate (-59.0f) + output (-0.5f)
        + drive (true, 2.0f, 5.0f, 6.6f) + amp (3.6f, 5.0f, 7.4f, 4.6f, 4.6f, 5.0f, 4.0f)
        + mic (0, MicModel::ribbon121, 0, 0.3f, 4.0f, 0.0f, -25.0f, -14.0f)
        + mic (1, MicModel::dynamic421, 1, 0.42f, 5.0f, 0.0f, 25.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::bucket, "1/4", 38.0f, 4.2f, 27.0f, false, 4.0f, 25.0f)
        + reverb (true, ReverbType::plate, 20.0f, 5.0f, 1.8f, 5.4f, 10.0f),
        chain ("drive", usual));

    // Bright and close: the ribbon on the edge of the cone, a dynamic at the cap, the drive on top of an amp with little gain.
    add ("Ribbon Edge", "Rhythm",
        gate (-62.0f) + output (-1.6f)
        + drive (true, 2.4f, 6.0f, 5.4f) + amp (2.2f, 4.8f, 5.2f, 7.4f, 7.8f, 5.0f, 4.8f)
        + dryRack (4.5f)
        + mic (0, MicModel::ribbon121, 1, 0.52f, 6.0f, 0.7f, -30.0f, -16.0f)
        + mic (1, MicModel::dynamic57, 2, 0.12f, 1.0f, 0.0f, 30.0f, limits::roomOffDb),
        chain ("drive", usual));

    // Five semitones down without new strings; the picks lose their boom, so fast mutes stay apart. Few mids, a lot of edge.
    add ("Low Tuned", "Rhythm",
        gate (-58.0f, 9.0f) + output (-2.8f)
        + transpose (-5) + chug (5.5f, 260.0f) + drive (true, 0.8f, 7.0f, 6.6f) + amp (4.4f, 5.8f, 2.6f, 6.8f, 7.8f, 6.2f, 4.4f)
        + mic (0, MicModel::dynamic57, 0, 0.22f, 2.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::dynamic421, 1, 0.3f, 3.0f, 0.0f, 30.0f, limits::roomOffDb)
        + dryRack (4.8f) + Values { { ids::band (0, "freq"), 66.0f } },
        chain ("transpose,chug,drive", usual));

    // The dirt under everything, slow and wide; the drive behind it keeps the picks clear, the EQ makes room for a bass.
    add ("Growl Wall", "Rhythm",
        gate (-60.0f) + doubled (9.0f) + output (-4.7f)
        + transpose (-7) + growl (2.5f) + chug (3.5f, 180.0f) + drive (true, 0.8f, 7.0f, 6.6f) + amp (3.8f, 4.6f, 5.0f, 7.0f, 7.4f, 5.0f, 4.4f)
        + dryRack (7.5f) + Values { { ids::band (0, "freq"), 75.0f }, { ids::band (1, "gain"), -2.0f } },
        chain ("transpose,chug,growl,drive", usual));

    // A riff with its octave below, like a second player: the amp leaner in the lows, more of it in the mids.
    add ("Octave Below", "Rhythm",
        gate (-62.0f) + output (-5.9f)
        + thicken (4.5f, 260.0f) + drive (true, 0.8f, 6.8f, 6.6f) + amp (3.8f, 4.2f, 6.0f, 6.8f, 7.2f, 4.6f, 4.6f)
        + dryRack (7.2f)
        + mic (0, MicModel::dynamic421, 0, 0.24f, 2.0f, 0.0f, -30.0f, -18.0f)
        + mic (1, MicModel::ribbon121, 3, 0.44f, 8.0f, 0.0f, 30.0f, limits::roomOffDb),
        chain ("thicken,drive", usual));

    // The treadle on a singing lead, all mids: heel down as played, toe down an octave up. Map its position to a pedal or automate it.
    add ("Treadle Lead", "Lead",
        gate (-58.0f) + output (-5.1f)
        + bend (12, 0.0f) + drive (true, 2.0f, 5.8f, 7.0f) + amp (5.0f, 4.4f, 9.0f, 5.6f, 6.0f, 5.2f, 4.6f)
        + mic (0, MicModel::dynamic421, 0, 0.34f, 4.0f, 0.0f, -30.0f, -16.0f)
        + mic (1, MicModel::ribbon121, 3, 0.44f, 8.0f, 0.0f, 30.0f, limits::roomOffDb)
        + comp (true, -18.0f, 4.0f, 10.0f, 120.0f, 4.9f) + delay (true, "1/4", 36.0f, 5.0f, 22.0f, true)
        + reverb (true, ReverbType::hall, 28.0f, 7.0f, 2.8f, 4.8f, 18.0f)
        + band (2, Shape::bell, 900.0f, 4.0f, 0.7f),
        chain ("bend,drive", usual));

    // The green head: it is tight by itself, so the pedal waits; the EQ as in Heavy Rhythm.
    add ("Reaper Rhythm", "Rhythm",
        steep + gate (-62.0f) + output (-0.1f) + drive (false, 1.2f, 6.2f, 7.4f) + reaper (7.2f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f) + dryRack (2.9f),
        chain ("drive", usual));

    // Two takes, hard left and right, each through both cabs. No effects: it stands in a mix as it is.
    add ("Reaper Wide", "Rhythm",
        steep + gate (-60.0f, 10.0f) + doubled (9.0f) + output (-2.8f)
        + drive (true, 1.0f, 6.4f, 7.6f) + reaper (6.34f, 5.2f, 5.8f, 5.2f, 5.2f, 5.0f) + Values { { ids::cab (1), index (CabModel::modern4x12) } }
        + mic (0, MicModel::dynamic57, 0, 0.24f, 1.5f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::dynamic421, 1, 0.4f, 3.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + noDelay() + reverb (false, ReverbType::room, 8.0f, 3.0f, 0.7f, 5.5f, 7.0f),
        chain ("drive", usual));

    // The same head for a guitar tuned far down: seven semitones lower, doubled, the picks without their boom.
    add ("Reaper Drop", "Rhythm",
        steep + gate (-58.0f, 9.0f) + doubled (8.5f) + output (-1.7f)
        + transpose (-7) + chug (4.0f, 220.0f) + drive (false, 1.2f, 6.2f, 7.4f) + reaper (8.64f, 4.6f, 5.4f, 5.4f, 5.0f, 5.0f) + dryRack (3.8f),
        chain ("transpose,chug,drive", usual));

    // The green head's lead. The echoes wait: far down while the notes run, up again as soon as one is held or the line stops.
    add ("Ducked Lead", "Lead",
        gate (-58.0f) + output (-3.5f)
        + drive (true, 1.6f, 5.6f, 7.8f) + reaper (6.62f, 4.4f, 7.0f, 4.8f, 5.0f, 5.0f)
        + mic (0, MicModel::dynamic57, 0, 0.28f, 2.0f, 0.0f, -20.0f, -14.0f)
        + mic (1, MicModel::ribbon121, 3, 0.45f, 10.0f, 0.0f, 20.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::tape, "1/4", 30.0f, 5.4f, 34.0f, true, 3.0f, 60.0f)
        + reverb (true, ReverbType::hall, 30.0f, 6.0f, 2.0f, 5.0f, 12.0f, 4.0f, 5.0f, 30.0f),
        chain ("drive", usual));

    // The copper head as it is played most: open chords that ring, a hard pick just breaks up.
    add ("Chime Jangle", "Clean",
        open + output (-6.9f) + drive (false, 2.0f, 6.2f, 7.4f) + chime (1.5f, 3.2f, 5.4f, 6.2f, 3.0f, 5.0f) + lean (2.0f)
        + noComp() + noDelay() + reverb (true, ReverbType::room, 10.0f, 4.5f, 1.3f, 4.4f, 16.0f),
        chain ("drive", usual));

    // The phaser at its slowest under clean chords: one turn in more than four seconds.
    add ("Slow Swirl", "Clean",
        open + output (-7.4f) + swirl (1.2f) + chime (1.6f, 2.6f, 5.4f, 5.8f, 3.4f, 5.0f)
        + mic (0, MicModel::dynamic57, 0, 0.26f, 5.0f, 0.0f, -30.0f, -12.0f)
        + mic (1, MicModel::large87, 3, 0.44f, 14.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + noDelay() + reverb (true, ReverbType::plate, 16.0f, 5.5f, 2.0f, 4.4f, 18.0f),
        chain ("phaser", usual));

    // Turned up until the power tubes sing, the drive in front of it, dotted echoes.
    add ("Chime Pushed", "Lead",
        gate (-66.0f) + output (-4.1f) + drive (true, 1.6f, 5.8f, 6.8f) + chime (2.0f, 5.6f, 5.2f, 5.8f, 4.4f, 4.6f)
        + noComp() + delay (true, "1/8 dotted", 36.0f, 5.4f, 20.0f)
        + reverb (true, ReverbType::plate, 18.0f, 5.5f, 2.0f, 4.6f, 16.0f),
        chain ("drive", usual));

    // Every chord opens into a cloud that comes up behind it and stays for six seconds; the notes themselves stay clear.
    add ("Chime Cloud", "Ambient",
        open + output (-7.6f) + squeeze (4.4f, 5.0f, 4.0f, 0.3f, 240.0f, 3.0f) + chime (1.6f, 2.4f, 5.4f, 5.6f, 3.4f, 5.0f)
        + mic (0, MicModel::small84, 0, 0.3f, 8.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.44f, 12.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::clean, "1/8 dotted", 34.0f, 4.6f, 16.0f, true, 4.0f, 30.0f)
        + reverb (true, ReverbType::cloud, 20.0f, 7.0f, 6.0f, 4.6f, 38.0f, 5.0f, 3.6f) + diffusion (8.0f),
        chain ("squeeze", usual));

    // The ice-blue head, clean, its own springs, every note as loud as the last.
    add ("Glass Clean", "Clean",
        open + output (-7.5f) + squeeze (4.6f, 5.2f, 4.0f, 0.4f, 180.0f, 3.0f) + drive (false, 2.0f, 6.2f, 7.4f) + glass (3.4f, true, 4.0f, 5.4f, 6.4f, 3.4f, 5.0f) + lean (2.0f)
        + noComp() + noDelay() + noReverb(),
        chain ("squeeze,drive", usual));

    // Picked chords in a wide, slow chorus: bright, even, a plate behind it.
    add ("Glass Chorus", "Clean",
        open + output (-7.4f) + squeeze (5.0f, 5.2f, 5.0f, 0.4f, 180.0f, 3.0f) + glass (3.0f, true, 3.8f, 5.0f, 6.4f, 0.0f, 5.0f)
        + mic (0, MicModel::dynamic57, 0, 0.24f, 4.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::small84, 3, 0.4f, 10.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + chorus (ChorusMode::classic, 0.45f, 5.5f, 6.4f, 50.0f) + noDelay()
        + reverb (true, ReverbType::plate, 22.0f, 5.5f, 2.0f, 4.0f, 16.0f),
        chain ("squeeze", "comp,chorus,delay,reverb"));

    // Slow and deep: the amp's tremolo, plenty of springs.
    add ("Glass Tremolo", "Clean",
        open + output (-3.9f) + drive (false, 2.0f, 6.2f, 7.4f) + glass (4.0f, false, 4.2f, 5.8f, 6.6f, 5.2f, 5.0f, 3.4f, 5.2f)
        + noComp() + noDelay() + noReverb(),
        chain ("drive", usual));

    // A quick tremolo into a long tank that is driven hard, so it drips; the amp's own springs rest.
    add ("Surf Springs", "Clean",
        open + output (-5.1f) + drive (false, 2.0f, 6.2f, 7.4f) + glass (4.2f, true, 4.2f, 4.8f, 6.5f, 0.0f, 5.4f, 6.6f, 4.4f)
        + mic (0, MicModel::dynamic57, 0, 0.22f, 3.0f, -1.5f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.46f, 12.0f, 1.5f, 30.0f, limits::roomOffDb)
        + noComp() + noDelay() + reverb (true, ReverbType::spring, 6.0f, 6.5f, 3.0f, 3.0f, 30.0f, 3.0f, 4.0f) + dwell (6.5f),
        chain ("drive", usual));

    // On the edge: clean under the fingers, grinding under the pick, the drive as a push.
    add ("Glass Edge", "Lead",
        gate (-66.0f) + output (-4.8f) + squeeze (5.0f, 5.4f, 4.0f, 0.5f, 200.0f, 4.0f) + drive (true, 2.4f, 5.6f, 7.0f) + glass (6.6f, false, 3.6f, 7.0f, 6.2f, 3.2f, 4.2f)
        + noComp() + delay (true, "1/4", 26.0f, 4.6f, 14.0f) + noReverb(),
        chain ("squeeze,drive", usual));

    // Clean notes with an octave above growing out of their tail, the repeats dissolved into it.
    add ("Glass Shimmer", "Ambient",
        open + output (-5.6f) + squeeze (4.6f, 5.2f, 4.0f, 0.3f, 260.0f, 2.6f) + glass (3.2f, false, 4.0f, 5.4f, 6.3f, 0.0f, 5.0f)
        + mic (0, MicModel::small84, 0, 0.3f, 8.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.46f, 12.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::smear, "1/4 dotted", 34.0f, 4.6f, 16.0f, true, 5.0f, 35.0f)
        + reverb (true, ReverbType::shimmer, 30.0f, 7.0f, 6.0f, 5.4f, 36.0f, 5.0f, 3.4f, 20.0f) + diffusion (8.0f) + shimmer (5.0f),
        chain ("squeeze", usual));

    // Hardly a pick left: a chord comes up over half a second and drifts away, its lows thin so that several can lie over each
    // other. Hold keeps it; with less Mix there is more of the guitar to play over it.
    add ("Swell Pad", "Ambient",
        open + output (-2.7f) + squeeze (6.4f, 4.4f, 8.0f, 0.05f, 500.0f, 0.0f) + glass (3.0f, false, 3.6f, 5.4f, 6.2f, 0.0f, 5.0f)
        + mic (0, MicModel::ribbon121, 0, 0.36f, 8.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::large87, 3, 0.44f, 16.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + chorus (ChorusMode::ensemble, 0.3f, 5.0f, 5.6f, 45.0f)
        + delay (true, DelayType::smear, "1/4", 40.0f, 4.6f, 26.0f, false, 8.0f)
        + reverb (true, ReverbType::cloud, 40.0f, 8.5f, 9.0f, 4.8f, 76.0f, 6.0f, 0.0f) + diffusion (9.0f),
        chain ("squeeze", "comp,chorus,delay,reverb"));

    // The violet head by itself: a barking crunch that answers the pick, both mics close.
    add ("Storm Crunch", "Rhythm",
        gate (-68.0f) + output (1.2f) + drive (false, 1.2f, 6.2f, 7.4f) + storm (3.2f, 5.2f, 6.0f, 5.4f, 5.0f, 3.0f) + lean (2.0f)
        + noComp() + noDelay() + reverb (true, ReverbType::room, 10.0f, 4.0f, 0.9f, 5.0f, 10.0f),
        chain ("drive", usual));

    // The drive as a boost in front, a singing lead.
    add ("Storm Lead", "Lead",
        gate (-64.0f) + output (-4.6f) + drive (true, 1.4f, 5.6f, 7.0f) + storm (4.0f, 5.0f, 7.0f, 5.0f, 4.6f, 3.0f)
        + noComp() + delay (true, "1/4", 34.0f, 4.8f, 20.0f)
        + reverb (true, ReverbType::hall, 24.0f, 6.0f, 2.4f, 4.8f, 16.0f),
        chain ("drive", usual));

    // The phaser in front of a cranked amp: the dirt chews on the sweep, slow enough for riffs, quick enough for a solo.
    add ("Storm Swirl", "Lead",
        gate (-66.0f) + output (-2.1f) + swirl (2.6f) + drive (false, 1.4f, 5.8f, 7.8f) + storm (3.8f, 5.2f, 6.6f, 5.4f, 4.8f, 3.0f)
        + mic (0, MicModel::dynamic57, 0, 0.24f, 2.0f, -1.4f, -30.0f, -14.0f)
        + mic (1, MicModel::ribbon121, 3, 0.46f, 8.0f, 1.4f, 30.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::tape, "1/8 dotted", 28.0f, 5.0f, 16.0f, false, 3.0f, 30.0f)
        + reverb (true, ReverbType::plate, 18.0f, 5.0f, 1.8f, 4.8f, 12.0f),
        chain ("phaser,drive", usual));

    // Little gain: clean under soft fingers, it breaks up when the pick digs in.
    add ("Storm Breaks", "Clean",
        open + output (0.7f) + drive (false, 2.0f, 6.2f, 7.4f) + storm (1.8f, 5.2f, 6.0f, 5.0f, 4.6f, 3.0f) + lean (2.0f)
        + noComp() + noDelay() + reverb (true, ReverbType::plate, 16.0f, 5.0f, 1.8f, 4.6f, 14.0f),
        chain ("drive", usual));

    // One quick echo from a tape right behind the note, whatever the tempo, and a little of the springs: for walking lines and
    // country picking.
    add ("Tape Slap", "Clean",
        open + output (0.3f) + ember (true, 3.0f, 5.6f, 5.4f) + storm (1.6f, 5.0f, 6.0f, 5.2f, 4.8f, 3.0f)
        + mic (0, MicModel::dynamic57, 0, 0.22f, 3.0f, -1.2f, -28.0f, -10.0f)
        + mic (1, MicModel::ribbon121, 3, 0.44f, 10.0f, 1.2f, 28.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::tape, "1/16 dotted", 8.0f, 6.0f, 24.0f, false, 4.0f) + freeTime (125.0f)
        + reverb (true, ReverbType::spring, 0.0f, 4.0f, 1.2f, 4.0f, 8.2f, 2.0f, 4.0f) + dwell (4.0f),
        chain ("soft", usual));

    // The guitar answers itself backwards, a beat at a time, out of a cloud. Play little and leave gaps.
    add ("Reverse Tide", "Ambient",
        gate (-70.0f) + output (-3.7f) + ember (true, 4.6f, 5.0f, 5.6f) + storm (1.8f, 5.0f, 6.4f, 5.0f, 4.6f, 3.0f)
        + mic (0, MicModel::dynamic57, 0, 0.28f, 4.0f, -0.8f, -28.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.46f, 10.0f, 0.8f, 28.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::reverse, "1/4", 30.0f, 5.2f, 46.0f, true, 6.0f)
        + reverb (true, ReverbType::cloud, 0.0f, 6.0f, 4.0f, 5.0f, 26.0f, 5.0f, 3.6f) + diffusion (7.0f),
        chain ("soft", usual));

    // The soft pedal into the violet head on the edge: it sings when the string is hit, and cleans up under soft fingers.
    add ("Ember Blues", "Lead",
        gate (-66.0f) + output (-3.9f) + ember (true, 5.4f, 5.2f, 6.0f) + storm (2.2f, 5.2f, 6.8f, 5.0f, 4.6f, 3.0f) + lean (1.6f)
        + noComp() + delay (true, "1/4", 24.0f, 4.4f, 12.0f)
        + reverb (true, ReverbType::plate, 18.0f, 5.5f, 2.0f, 4.6f, 16.0f),
        chain ("soft", usual));

    // Only a glow around a clean sound: the soft pedal low, the ice-blue head and its springs behind it.
    add ("Ember Glow", "Clean",
        open + output (-4.7f) + ember (true, 2.6f, 5.6f, 5.4f) + glass (3.8f, false, 4.2f, 6.0f, 6.4f, 3.4f, 4.6f)
        + noComp() + noDelay() + noReverb(),
        chain ("soft", usual));

    // Single notes that smear into long, soft trails between the sides and step back while the next one is played.
    add ("Smear Drift", "Ambient",
        open + output (2.3f) + squeeze (4.6f, 5.0f, 4.0f, 0.2f, 260.0f, 2.0f) + amp (0.6f, 4.0f, 5.6f, 6.4f, 6.2f, 4.4f, 5.0f, false, true) + Values { { ids::ampInput, 1.0f } }
        + mic (0, MicModel::large87, 0, 0.3f, 8.0f, 0.0f, -30.0f, limits::roomOffDb)
        + mic (1, MicModel::ribbon121, 3, 0.42f, 14.0f, 0.0f, 30.0f, limits::roomOffDb)
        + noComp() + delay (true, DelayType::smear, "1/4 dotted", 58.0f, 4.8f, 44.0f, true, 7.0f, 35.0f)
        + reverb (true, ReverbType::hall, 24.0f, 7.0f, 3.4f, 4.8f, 18.0f),
        chain ("squeeze", usual));
}

} // namespace stg
