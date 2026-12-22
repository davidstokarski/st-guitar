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
    Values amp (float gain, float low, float mid, float high, float presence, float resonance, float master, bool bright = false, bool crunch = false)
    {
        return { { ids::ampGain, gain }, { ids::ampLow, low }, { ids::ampMid, mid }, { ids::ampHigh, high }, { ids::ampPresence, presence },
                 { ids::ampResonance, resonance }, { ids::ampMaster, master }, { ids::ampBright, on (bright) }, { ids::ampCrunch, on (crunch) } };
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
    // The approved pictures: the defaults, with the right mic's phase turned round.
    p.addFactoryPreset ("Heavy Rhythm", "Rhythm",
        Values { { ids::mic (1, "phase"), 1.0f }, { ids::band (0, "slope"), 3.0f }, { ids::band (5, "slope"), 3.0f } },   // 24 dB/oct cuts, as pictured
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
        + drive (false, 3.8f, 6.2f, 7.4f) + amp (6.2f, 4.8f, 5.6f, 7.0f, 6.4f, 4.6f, 6.0f, true, true)
        + mic (0, MicModel::dynamic57, 0, 0.2f, 4.0f, 0.0f, -45.0f, -10.0f)
        + mic (1, MicModel::large87, 2, 0.34f, 25.0f, -5.0f, 45.0f, -4.0f)
        + reverb (true, ReverbType::room, 12.0f, 4.5f, 1.4f, 5.5f, 16.0f),
        chain ("drive", "comp,delay,reverb"));

    // The amp barely driven, the delay and the plate carry it.
    p.addFactoryPreset ("Clean Space", "Clean",
        Values { { ids::gateOn, 0.0f }, { ids::eqOn, 1.0f } }
        + drive (false, 3.8f, 6.2f, 7.4f) + amp (2.6f, 4.6f, 5.4f, 7.6f, 6.6f, 4.0f, 8.0f, true)
        + mic (0, MicModel::small84, 0, 0.26f, 12.0f, 0.0f, -70.0f, -8.0f)
        + mic (1, MicModel::ribbon121, 3, 0.4f, 18.0f, 1.0f, 70.0f, -8.0f)
        + comp (true, -26.0f, 3.0f, 18.0f, 180.0f, 3.0f)
        + delay (true, "1/4 dotted", 34.0f, 4.5f, 22.0f, true)
        + reverb (true, ReverbType::plate, 24.0f, 7.0f, 3.2f, 3.6f, 26.0f)
        + band (3, Shape::bell, 2600.0f, 1.2f, 0.9f),
        chain ("drive", "comp,delay,reverb"));

    // A singing lead: the drive pushes the amp, echoes after the reverb.
    p.addFactoryPreset ("Lead Echo", "Lead",
        Values { { ids::gateThreshold, -66.0f } }
        + drive (true, 2.6f, 6.0f, 8.6f) + amp (8.0f, 5.0f, 6.2f, 6.0f, 6.4f, 5.4f, 5.0f)
        + mic (0, MicModel::dynamic57, 0, 0.26f, 2.0f, 0.0f, -20.0f, -12.0f)
        + mic (1, MicModel::ribbon121, 3, 0.48f, 15.0f, -4.0f, 20.0f, limits::roomOffDb, true)
        + delay (true, "1/4", 42.0f, 5.0f, 28.0f, true)
        + reverb (true, ReverbType::hall, 30.0f, 7.5f, 3.6f, 4.8f, 24.0f)
        + band (2, Shape::bell, 420.0f, -2.0f, 1.3f) + band (3, Shape::bell, 1800.0f, 2.4f, 0.8f, -2.0f),
        chain ("drive", "comp,reverb,delay"));

    // Bright and close: the ribbon on the edge of the cone, the drive on top of a cleaner amp.
    p.addFactoryPreset ("Ribbon Edge", "Rhythm",
        drive (true, 5.2f, 5.6f, 6.4f) + amp (5.4f, 4.4f, 5.0f, 6.6f, 6.4f, 5.0f, 5.2f, false, true)
        + mic (0, MicModel::ribbon121, 1, 0.52f, 6.0f, 0.0f, -35.0f, -14.0f)
        + mic (1, MicModel::dynamic57, 2, 0.12f, 1.0f, -3.0f, 35.0f, limits::roomOffDb)
        + reverb (true, ReverbType::room, 10.0f, 4.0f, 1.1f, 5.0f, 12.0f),
        chain ("drive", "comp,delay,reverb"));
}

} // namespace stg
