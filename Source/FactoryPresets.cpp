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
    Values reaper (float driveKnob, float low, float mid, float high, float presence, float volume)
    {
        return { { ids::ampModel, index (AmpModel::reaper) }, { ids::reaperDrive, driveKnob }, { ids::reaperLow, low }, { ids::reaperMid, mid },
                 { ids::reaperHigh, high }, { ids::reaperPresence, presence }, { ids::reaperVolume, volume } };
    }
    Values mic (int side, MicModel m, int speaker, float pos, float cm, float level, float pan, float room, bool phase = false)
    {
        return { { ids::mic (side, "model"), index (m) }, { ids::mic (side, "speaker"), (float) speaker }, { ids::mic (side, "pos"), pos },
                 { ids::mic (side, "dist"), cm }, { ids::mic (side, "level"), level }, { ids::mic (side, "pan"), pan },
                 { ids::mic (side, "room"), room }, { ids::mic (side, "phase"), on (phase) } };
    }
    Values comp (bool isOn, float thr, float ratio, float attack, float release, float makeup, float mix = 100.0f)
    {
        return { { ids::compOn, on (isOn) }, { ids::compThresh, thr }, { ids::compRatio, ratio }, { ids::compAttack, attack },
                 { ids::compRelease, release }, { ids::compMakeup, makeup }, { ids::compMix, mix } };
    }
    Values delay (bool isOn, const char* note, float fb, float tone, float mix, bool pingPong = false)
    {
        return { { ids::delayOn, on (isOn) }, { ids::delaySync, 1.0f }, { ids::delayNote, (float) juce::jmax (0, getNoteValueNames().indexOf (note)) },
                 { ids::delayFeedback, fb }, { ids::delayTone, tone }, { ids::delayMix, mix }, { ids::delayPingPong, on (pingPong) } };
    }
    Values reverb (bool isOn, ReverbType t, float pre, float size, float decay, float damp, float mix)
    {
        return { { ids::reverbOn, on (isOn) }, { ids::reverbType, index (t) }, { ids::reverbPre, pre }, { ids::reverbSize, size },
                 { ids::reverbDecay, decay }, { ids::reverbDamp, damp }, { ids::reverbMix, mix } };
    }
    /** A band of the EQ: slot, shape, frequency, gain, Q (and a dynamic range). */
    Values band (int b, Shape shape, float hz, float gain, float q, float range = 0.0f)
    {
        return { { ids::band (b, "used"), 1.0f }, { ids::band (b, "shape"), index (shape) }, { ids::band (b, "freq"), hz },
                 { ids::band (b, "gain"), gain }, { ids::band (b, "q"), q }, { ids::band (b, "dyn_range"), range } };
    }
    std::function<void (juce::ValueTree&)> chain (const char* pedals, const char* rack)
    {
        return [p = juce::String (pedals), r = juce::String (rack)] (juce::ValueTree& state)
        {
            juce::ValueTree t ("CHAIN");
            t.setProperty ("pedals", p, nullptr);
            t.setProperty ("rack", r, nullptr);
            state.appendChild (t, nullptr);
        };
    }
}

void registerFactoryPresets (st::PresetManager& p)
{
    // The defaults, with the right mic's phase turned round and steeper cuts.
    p.addFactoryPreset ("Heavy Rhythm", "Rhythm",
        Values { { ids::mic (1, "phase"), 1.0f }, { ids::band (0, "slope"), 3.0f }, { ids::band (5, "slope"), 3.0f } },   // 24 dB/oct
        chain ("drive", "comp,delay,reverb"));

    // Tighter and doubled: a harder gate, the drive as a clean boost, the second take wide.
    p.addFactoryPreset ("Tight Doubled", "Rhythm",
        Values { { ids::gateThreshold, -56.0f }, { ids::doublerOn, 1.0f }, { ids::doublerTime, 12.0f } }
        + drive (true, 1.2f, 6.8f, 8.2f) + amp (6.6f, 5.0f, 4.4f, 6.2f, 6.0f, 5.6f, 4.2f)
        + mic (0, MicModel::dynamic57, 0, 0.18f, 1.0f, 0.0f, -100.0f, limits::roomOffDb)
        + mic (1, MicModel::dynamic421, 1, 0.34f, 3.0f, -2.0f, 100.0f, limits::roomOffDb)
        + delay (false, "1/8 dotted", 30.0f, 5.0f, 15.0f) + reverb (true, ReverbType::room, 8.0f, 3.5f, 0.9f, 5.0f, 10.0f),
        chain ("drive", "comp,delay,reverb"));

    // One stage less in the amp, no pedal, a little more room.
    p.addFactoryPreset ("Crunch Room", "Rhythm",
        Values { { ids::gateThreshold, -70.0f } }
        + drive (false, 3.8f, 6.2f, 7.4f) + amp (6.2f, 4.8f, 5.6f, 7.0f, 6.4f, 4.6f, 7.0f, true, true)
        + mic (0, MicModel::dynamic57, 0, 0.2f, 4.0f, 0.0f, -45.0f, -10.0f)
        + mic (1, MicModel::large87, 2, 0.34f, 25.0f, -5.0f, 45.0f, -4.0f)
        + reverb (true, ReverbType::room, 12.0f, 4.5f, 1.4f, 5.5f, 16.0f),
        chain ("drive", "comp,delay,reverb"));

    // The amp barely driven, the delay and the plate carry it.
    p.addFactoryPreset ("Clean Space", "Clean",
        Values { { ids::gateOn, 0.0f }, { ids::eqOn, 1.0f } }
        + drive (false, 3.8f, 6.2f, 7.4f) + amp (2.6f, 4.6f, 5.4f, 7.6f, 6.6f, 4.0f, 9.0f, true)
        + mic (0, MicModel::small84, 0, 0.26f, 12.0f, 0.0f, -70.0f, -8.0f)
        + mic (1, MicModel::ribbon121, 3, 0.4f, 18.0f, 1.0f, 70.0f, -8.0f)
        + comp (true, -26.0f, 3.0f, 18.0f, 180.0f, 3.0f)
        + delay (true, "1/4 dotted", 34.0f, 4.5f, 22.0f, true)
        + reverb (true, ReverbType::plate, 24.0f, 7.0f, 3.2f, 3.6f, 26.0f)
        + band (2, Shape::bell, 400.0f, 3.0f, 0.7f) + band (3, Shape::bell, 2600.0f, 1.2f, 0.9f),
        chain ("drive", "comp,delay,reverb"));

    // A singing lead: the drive pushes the amp, echoes after the reverb.
    p.addFactoryPreset ("Lead Echo", "Lead",
        Values { { ids::gateThreshold, -66.0f } }
        + drive (true, 2.6f, 6.0f, 8.6f) + amp (8.0f, 5.0f, 6.2f, 6.0f, 6.4f, 5.4f, 5.0f)
        + mic (0, MicModel::dynamic57, 0, 0.26f, 2.0f, 0.0f, -20.0f, -12.0f)
        + mic (1, MicModel::ribbon121, 3, 0.48f, 15.0f, -4.0f, 20.0f, limits::roomOffDb, true)
        + delay (true, "1/4", 42.0f, 5.0f, 28.0f, true)
        + reverb (true, ReverbType::hall, 30.0f, 7.5f, 3.6f, 4.8f, 24.0f)
        + band (2, Shape::bell, 400.0f, 6.0f, 0.7f) + band (3, Shape::bell, 1800.0f, 2.8f, 0.8f, -2.0f),
        chain ("drive", "comp,reverb,delay"));

    // Bright and close: the ribbon on the edge of the cone, the drive on top of a cleaner amp.
    p.addFactoryPreset ("Ribbon Edge", "Rhythm",
        drive (true, 5.2f, 5.6f, 6.4f) + amp (5.4f, 4.4f, 5.0f, 6.6f, 6.4f, 5.0f, 6.4f, false, true)
        + mic (0, MicModel::ribbon121, 1, 0.52f, 6.0f, 0.0f, -35.0f, -14.0f)
        + mic (1, MicModel::dynamic57, 2, 0.12f, 1.0f, -3.0f, 35.0f, limits::roomOffDb)
        + reverb (true, ReverbType::room, 10.0f, 4.0f, 1.1f, 5.0f, 12.0f),
        chain ("drive", "comp,delay,reverb"));

    // Five semitones down without new strings; the picks lose their boom, so fast mutes stay apart.
    p.addFactoryPreset ("Low Tuned", "Rhythm",
        Values { { ids::gateThreshold, -58.0f }, { ids::gateRelease, 9.0f } }
        + transpose (-5) + chug (5.5f, 260.0f) + drive (true, 1.6f, 6.6f, 8.0f) + amp (6.8f, 5.0f, 4.2f, 6.4f, 5.8f, 5.0f, 4.4f),
        chain ("transpose,chug,drive", "comp,delay,reverb"));

    // The dirt under everything: slow, wide, heavy.
    p.addFactoryPreset ("Growl Wall", "Rhythm",
        Values { { ids::gateThreshold, -60.0f }, { ids::doublerOn, 1.0f }, { ids::doublerTime, 14.0f }, { ids::outputGain, -3.0f } }
        + transpose (-7) + growl (4.0f) + chug (3.5f, 180.0f) + amp (5.8f, 5.2f, 4.6f, 6.2f, 5.6f, 5.4f, 4.6f),
        chain ("transpose,chug,growl", "comp,delay,reverb"));

    // A riff with its octave below, like a second player.
    p.addFactoryPreset ("Octave Below", "Rhythm",
        thicken (4.5f, 260.0f) + drive (true, 2.4f, 6.2f, 7.6f) + amp (6.4f, 4.6f, 4.8f, 6.4f, 5.8f, 4.6f, 4.6f),
        chain ("thicken,drive", "comp,delay,reverb"));

    // The treadle on a singing lead: heel down as played, toe down an octave up. Map its position to a pedal or automate it.
    p.addFactoryPreset ("Treadle Lead", "Lead",
        Values { { ids::gateThreshold, -66.0f } }
        + bend (12, 0.0f) + drive (true, 2.6f, 6.0f, 8.4f) + amp (7.8f, 5.0f, 6.0f, 6.0f, 6.2f, 5.2f, 5.0f)
        + delay (true, "1/4", 38.0f, 5.0f, 24.0f, true)
        + reverb (true, ReverbType::hall, 28.0f, 7.0f, 3.2f, 4.8f, 20.0f),
        chain ("bend,drive", "comp,delay,reverb"));

    // The green head: it is tight by itself, so the pedal waits; the EQ gives the low mids their body back and calms the top.
    const auto reaperEq = band (0, Shape::lowCut, 45.0f, 0.0f, 0.75f) + band (1, Shape::bell, 100.0f, 0.0f, 1.0f) + band (2, Shape::bell, 280.0f, 8.0f, 0.55f)
        + band (3, Shape::bell, 1000.0f, -3.5f, 2.2f) + band (4, Shape::bell, 4900.0f, -8.0f, 1.9f) + band (5, Shape::highCut, 10000.0f, 0.0f, 0.75f);
    p.addFactoryPreset ("Reaper Rhythm", "Rhythm",
        Values { { ids::mic (1, "phase"), 1.0f } } + drive (false, 1.2f, 6.2f, 7.4f) + reaper (5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f) + reaperEq,
        chain ("drive", "comp,delay,reverb"));

    // The same head for a guitar tuned far down: seven semitones lower, doubled, the picks without their boom.
    p.addFactoryPreset ("Reaper Drop", "Rhythm",
        Values { { ids::mic (1, "phase"), 1.0f }, { ids::gateThreshold, -58.0f }, { ids::gateRelease, 9.0f }, { ids::doublerOn, 1.0f }, { ids::doublerTime, 12.0f } }
        + transpose (-7) + chug (4.0f, 220.0f) + drive (false, 1.2f, 6.2f, 7.4f) + reaper (6.0f, 4.6f, 5.4f, 5.4f, 5.0f, 5.0f) + reaperEq,
        chain ("transpose,chug,drive", "comp,delay,reverb"));
}

} // namespace stg
