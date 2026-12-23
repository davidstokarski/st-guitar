#include "Params.h"
#include "dsp/Settings.h"

namespace stg
{

using namespace st::params;

//==============================================================================
const char* micName (MicModel m)
{
    static const char* names[] = { "Dynamic 57", "Ribbon 121", "Dynamic 421", "Large 87", "Small 84" };
    return names[juce::jlimit (0, (int) MicModel::count - 1, (int) m)];
}

juce::StringArray micNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) MicModel::count; ++i) a.add (micName ((MicModel) i));
    return a;
}

const char* cabName (CabModel c)
{
    static const char* names[] = { "4x12 Modern", "4x12 Reaper", "2x12 Chime", "2x12 Glass", "4x12 Storm" };
    return names[juce::jlimit (0, (int) CabModel::count - 1, (int) c)];
}

juce::StringArray cabNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) CabModel::count; ++i) a.add (cabName ((CabModel) i));
    return a;
}

int cabPlace (CabModel c, int speaker) noexcept
{
    const int s = juce::jlimit (0, limits::numSpeakers - 1, speaker);
    if (c == CabModel::chime2x12) return s % 2 == 0 ? 0 : 3;     // left, right (which place of the column stands for the speaker is part of its sound)
    if (c == CabModel::glass2x12) return s % 2 == 0 ? 2 : 1;
    return s;
}

CabModel matchingCab (AmpModel m) noexcept
{
    switch (m)
    {
        case AmpModel::reaper: return CabModel::reaper4x12;
        case AmpModel::chime:  return CabModel::chime2x12;
        case AmpModel::glass:  return CabModel::glass2x12;
        case AmpModel::brit:   return CabModel::brit4x12;
        case AmpModel::tight:
        case AmpModel::count:
        default:               return CabModel::modern4x12;
    }
}

const char* ampName (AmpModel m)
{
    static const char* names[] = { "Tight", "Reaper", "Chime", "Glass", "Storm" };
    return names[juce::jlimit (0, (int) AmpModel::count - 1, (int) m)];
}

juce::StringArray ampNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) AmpModel::count; ++i) a.add (ampName ((AmpModel) i));
    return a;
}

juce::String positionName (float p)
{
    if (p < 0.1f)  return "Cap centre";
    if (p < 0.32f) return "Cap edge";
    if (p < 0.8f)  return "Cone";
    return "Cone edge";
}

const std::vector<NoteValue>& getNoteValues()
{
    // 1/32 .. 1/2, each plain, dotted and as a triplet, from short to long
    static const std::vector<NoteValue> values {
        { "1/32 triplet", 1.0f / 12.0f }, { "1/32", 0.125f },        { "1/32 dotted", 0.1875f },
        { "1/16 triplet", 1.0f / 6.0f },  { "1/16", 0.25f },         { "1/16 dotted", 0.375f },
        { "1/8 triplet", 1.0f / 3.0f },   { "1/8", 0.5f },           { "1/8 dotted", 0.75f },
        { "1/4 triplet", 2.0f / 3.0f },   { "1/4", 1.0f },           { "1/4 dotted", 1.5f },
        { "1/2 triplet", 4.0f / 3.0f },   { "1/2", 2.0f },           { "1/2 dotted", 3.0f } };
    return values;
}

juce::StringArray getNoteValueNames()
{
    juce::StringArray names;
    for (auto& v : getNoteValues()) names.add (v.name);
    return names;
}

//==============================================================================
namespace
{
    struct PedalInfo { const char* key; const char* name; const char* purpose; int rank; };
    constexpr PedalInfo pedalInfos[] = {
        { "drive",     "Drive",     "overdrive",                    7 },
        { "growl",     "Growl",     "low dirt under the guitar",    5 },
        { "chug",      "Chug",      "tightens the pick attack",     4 },
        { "transpose", "Transpose", "the whole guitar up or down",  0 },
        { "thicken",   "Thicken",   "an octave below",              2 },
        { "bend",      "Bend",      "pitch under your foot",        1 },
        { "squeeze",   "Squeeze",   "evens out the picking",        3 },
        { "soft",      "Ember",     "soft, open overdrive",         6 } };
    static_assert (std::size (pedalInfos) == (size_t) PedalId::count);
    const PedalInfo& infoOf (PedalId p) noexcept { return pedalInfos[(size_t) juce::jlimit (0, (int) PedalId::count - 1, (int) p)]; }
}

const char* pedalKey (PedalId p)      { return infoOf (p).key; }
const char* pedalName (PedalId p)     { return infoOf (p).name; }
const char* pedalPurpose (PedalId p)  { return infoOf (p).purpose; }
int pedalRank (PedalId p) noexcept    { return infoOf (p).rank; }

const char* rackKey (RackId r)    { static const char* k[] = { "comp", "delay", "reverb" }; return k[juce::jlimit (0, (int) RackId::count - 1, (int) r)]; }
const char* rackName (RackId r)   { static const char* k[] = { "Compressor", "Delay", "Reverb" }; return k[juce::jlimit (0, (int) RackId::count - 1, (int) r)]; }
juce::String pedalSwitch (PedalId p)
{
    const juce::String all[] = { ids::driveOn, ids::growlOn, ids::chugOn, ids::transposeOn, ids::thickenOn, ids::bendOn, ids::squeezeOn, ids::softOn };
    return all[juce::jlimit (0, (int) PedalId::count - 1, (int) p)];
}

juce::String rackSwitch (RackId r)
{
    const juce::String all[] = { ids::compOn, ids::delayOn, ids::reverbOn };
    return all[juce::jlimit (0, (int) RackId::count - 1, (int) r)];
}

namespace
{
    template <typename Order, typename Id>
    juce::String orderText (const Order& o, const char* (*key) (Id))
    {
        juce::StringArray keys;
        for (int i = 0; i < o.size; ++i) keys.add (key (o.slots[(size_t) i]));
        return keys.joinIntoString (",");
    }

    template <typename Order, typename Id>
    Order orderFromText (const juce::String& text, const char* (*key) (Id))
    {
        Order o;
        for (auto& token : juce::StringArray::fromTokens (text, ",", {}))
            for (int k = 0; k < (int) Id::count; ++k)
                if (token.trim() == key ((Id) k)) o.add ((Id) k);
        return o;
    }
}

juce::String toText (const BoardOrder& o)           { return orderText (o, pedalKey); }
juce::String toText (const RackOrder& o)            { return orderText (o, rackKey); }
BoardOrder boardFromText (const juce::String& t)    { return orderFromText<BoardOrder> (t, pedalKey); }
RackOrder rackFromText (const juce::String& t)      { return orderFromText<RackOrder> (t, rackKey); }

//==============================================================================
juce::String withMinus (const juce::String& text)
{
    return text.startsWithChar ('-') && text.length() > 1 ? juce::String::charToString (0x2212) + text.substring (1) : text;
}

float parseNumber (const juce::String& s)
{
    return s.replace (juce::String::charToString (0x2212), "-").retainCharacters ("-+.0123456789").getFloatValue();
}

juce::StringArray getSessionParameters() { return { ids::bypass, ids::oversampling, ids::gateListen }; }

//==============================================================================
namespace
{
    juce::String plain (const juce::String& s) { return s.replace (juce::String::charToString (0x2212), "-"); }

    /** The choice of a model (amp, cab). While there is only one model its range would be a single point, which hosts can't
        take (an AU reads it back as NaN): the range is then 0..1 and both ends are the one model. With two models or more it
        is an ordinary choice. */
    class ModelChoice : public juce::AudioParameterChoice
    {
    public:
        ModelChoice (const juce::String& id, const juce::String& title, const juce::StringArray& models, int def)
            : AudioParameterChoice (juce::ParameterID { id, 1 }, title, models, def),
              single (models.size() < 2), defaultIndex (def)
        {
        }

        const juce::NormalisableRange<float>& getNormalisableRange() const override { return single ? point : AudioParameterChoice::getNormalisableRange(); }

    private:
        const bool single;
        const int defaultIndex;
        const juce::NormalisableRange<float> point { 0.0f, 1.0f, 1.0f };

        int getNumSteps() const override { return juce::jmax (2, choices.size()); }
        float getDefaultValue() const override { return convertTo0to1 ((float) defaultIndex); }
        juce::String getText (float v, int length) const override
        {
            return choices[juce::jlimit (0, choices.size() - 1, (int) convertFrom0to1 (v))].substring (0, length);
        }
        float getValueForText (const juce::String& text) const override { return convertTo0to1 ((float) juce::jmax (0, choices.indexOf (text.trim(), true))); }
    };

    /** "0.0 dB", "−3.0 dB", "+2.5 dB"; `decimals` 0: "−62 dB". */
    juce::AudioParameterFloatAttributes decibels (int decimals, bool plus = true)
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([decimals, plus] (float v, int)
            {
                auto text = juce::String (v, decimals);
                if (decimals == 0) text = juce::String (juce::roundToInt (v));
                if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                return withMinus ((plus && text.getFloatValue() > 0.0f ? "+" : "") + text) + " dB";
            })
            .withValueFromStringFunction ([] (const juce::String& s) { return parseDb (plain (s)); })
            .withLabel ("dB");
    }

    /** A room send: "Off" at its minimum. */
    juce::AudioParameterFloatAttributes roomSend()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                if (v <= limits::roomOffDb + 0.05f) return juce::String ("Off");
                auto text = juce::String (v, 1);
                if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                return withMinus (text) + " dB";
            })
            .withValueFromStringFunction ([] (const juce::String& s)
            {
                return s.containsIgnoreCase ("off") ? limits::roomOffDb : parseDb (plain (s));
            })
            .withLabel ("dB");
    }

    /** Knobs of the hardware: 0..10 with one decimal ("3.8"). */
    juce::AudioParameterFloatAttributes dial()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
            .withValueFromStringFunction ([] (const juce::String& s) { return parseNumber (s); });
    }

    /** "8.0 ms" (one decimal below 100 ms), "380 ms", "1.20 s". */
    juce::AudioParameterFloatAttributes millis()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " s";
                if (v >= 100.0f) return juce::String (juce::roundToInt (v)) + " ms";
                return juce::String (v, v < 1.0f ? 2 : 1) + " ms";
            })
            .withValueFromStringFunction ([] (const juce::String& s)
            {
                const auto t = s.trim().toLowerCase();
                float v = parseNumber (t);
                if (t.endsWith ("s") && ! t.endsWith ("ms")) v *= 1000.0f;
                return v;
            })
            .withLabel ("ms");
    }

    juce::AudioParameterFloatAttributes seconds()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; })
            .withValueFromStringFunction ([] (const juce::String& s) { return s.trim().endsWithIgnoreCase ("ms") ? parseNumber (s) * 0.001f : parseNumber (s); })
            .withLabel ("s");
    }

    /** "2 cm", "2.5 cm", "15 cm". */
    juce::AudioParameterFloatAttributes centimetres()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                const float r = std::round (v * 10.0f) / 10.0f;
                const bool whole = std::abs (r - std::round (r)) < 0.05f || r >= 10.0f;
                return (whole ? juce::String (juce::roundToInt (r)) : juce::String (r, 1)) + " cm";
            })
            .withValueFromStringFunction ([] (const juce::String& s) { return parseNumber (s); })
            .withLabel ("cm");
    }

    /** "60 L", "C", "60 R". */
    juce::AudioParameterFloatAttributes pan()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                const int p = juce::roundToInt (v);
                return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R");
            })
            .withValueFromStringFunction ([] (const juce::String& s)
            {
                const auto t = s.trim().toLowerCase();
                if (t.startsWithChar ('c')) return 0.0f;
                const float v = parseNumber (t);
                return t.endsWithChar ('l') ? -std::abs (v) : v;
            });
    }

    juce::AudioParameterFloatAttributes position()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return positionName (v); })
            .withValueFromStringFunction ([] (const juce::String& s)
            {
                const auto t = s.trim().toLowerCase();
                if (t == "cap centre" || t == "cap center") return 0.0f;
                if (t == "cap edge") return 0.22f;
                if (t == "cone") return 0.5f;
                if (t == "cone edge") return 1.0f;
                const float v = parseNumber (t);
                return t.endsWithChar ('%') ? v * 0.01f : v;
            });
    }

    juce::AudioParameterFloatAttributes whole (const juce::String& unit, bool plus = true, int decimals = 0)
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([unit, plus, decimals] (float v, int)
            {
                auto text = decimals > 0 ? juce::String (v, decimals) : juce::String (juce::roundToInt (v));
                if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                return withMinus ((plus && text.getFloatValue() > 0.0f ? "+" : "") + text) + (unit.isNotEmpty() ? " " + unit : juce::String());
            })
            .withValueFromStringFunction ([] (const juce::String& s) { return parseNumber (s); })
            .withLabel (unit);
    }

    juce::AudioParameterFloatAttributes ratio()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return formatRatio (v); })
            .withValueFromStringFunction ([] (const juce::String& s) { return parseNumber (s.upToFirstOccurrenceOf (":", false, false)); });
    }

    using Group = juce::AudioProcessorParameterGroup;
    std::unique_ptr<Group> group (const char* id, const char* name) { return std::make_unique<Group> (id, name, " | "); }

    std::unique_ptr<juce::AudioParameterFloat> percent (const juce::String& id, const juce::String& name, float top, float def)
    {
        return makeFloat (id, name, linear (0.0f, top, 0.1f), def, percentAttributes (false));
    }

    std::unique_ptr<juce::AudioParameterFloat> tenth (const juce::String& id, const juce::String& name, float def)
    {
        return makeFloat (id, name, linear (0.0f, 10.0f, 0.01f), def, dial());
    }

    /** Six bands, chosen together with the amp and the cab's two microphones at their defaults; the last two slots are free. */
    struct BandDefault { bool used; Shape shape; float hz, gain, q, range; };
    constexpr BandDefault bandDefaults[limits::numBands] = {
        { true,  Shape::lowCut,  58.0f,    0.0f,  0.75f, 0.0f },
        { true,  Shape::bell,    155.0f,   1.8f,  2.0f,  0.0f },
        { true,  Shape::bell,    400.0f,   4.5f,  0.7f,  0.0f },
        { true,  Shape::bell,    2350.0f,  5.0f,  1.8f, -3.0f },
        { true,  Shape::bell,    3850.0f, -4.5f,  1.5f,  0.0f },
        { true,  Shape::highCut, 10000.0f, 0.0f,  0.75f, 0.0f },
        { false, Shape::bell,    1000.0f,  0.0f,  1.0f,  0.0f },
        { false, Shape::bell,    1000.0f,  0.0f,  1.0f,  0.0f } };
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    {
        auto g = group ("global", "Global");
        g->addChild (makeFloat (ids::inputGain, "Input", linear (-24.0f, 24.0f, 0.01f), 0.0f, decibels (1)));
        g->addChild (makeBool (ids::gateOn, "Gate", true));
        g->addChild (makeFloat (ids::gateThreshold, "Gate Threshold", linear (-90.0f, -20.0f, 0.1f), -62.0f, decibels (0, false)));
        g->addChild (percent (ids::gateStrength, "Gate Strength", 100.0f, 100.0f));
        g->addChild (makeFloat (ids::gateRelease, "Gate Release", logarithmic (1.0f, 300.0f), 15.0f, millis()));
        g->addChild (makeBool (ids::gateListen, "Gate Listen to Removed", false));
        g->addChild (makeBool (ids::doublerOn, "Doubler", false));
        g->addChild (makeFloat (ids::doublerTime, "Doubler Time", skewed (2.0f, 30.0f, 12.0f, 0.01f), 8.0f, millis()));
        g->addChild (makeFloat (ids::outputGain, "Output", linear (-24.0f, 24.0f, 0.01f), 0.0f, decibels (1)));
        g->addChild (makeChoice (ids::oversampling, "Oversampling", oversamplingNames, 1));
        g->addChild (makeBool (ids::bypass, "Bypass", false));
        layout.add (std::move (g));
    }
    {
        auto g = group ("drive", "Drive");
        g->addChild (makeBool (ids::driveOn, "Drive", true));
        g->addChild (tenth (ids::driveDrive, "Drive Amount", 3.8f));
        g->addChild (tenth (ids::driveTone, "Drive Tone", 6.2f));
        g->addChild (tenth (ids::driveLevel, "Drive Level", 7.4f));
        layout.add (std::move (g));
    }
    {
        auto g = group ("growl", "Growl");
        g->addChild (makeBool (ids::growlOn, "Growl", true));
        g->addChild (tenth (ids::growlAmount, "Growl Amount", 3.0f));
        g->addChild (tenth (ids::growlLevel, "Growl Level", 5.0f));
        layout.add (std::move (g));
    }
    {
        auto g = group ("chug", "Chug");
        g->addChild (makeBool (ids::chugOn, "Chug", true));
        g->addChild (tenth (ids::chugAmount, "Chug Amount", 5.0f));
        g->addChild (makeFloat (ids::chugFreq, "Chug Frequency", logarithmic (20.0f, 2500.0f), 250.0f, hzAttributes()));
        layout.add (std::move (g));
    }
    {
        auto g = group ("transpose", "Transpose");
        g->addChild (makeBool (ids::transposeOn, "Transpose", true));
        g->addChild (makeFloat (ids::transposeSemitones, "Transpose Semitones", linear (-24.0f, 24.0f, 1.0f), 0.0f, whole ("st")));
        layout.add (std::move (g));
    }
    {
        auto g = group ("thicken", "Thicken");
        g->addChild (makeBool (ids::thickenOn, "Thicken", true));
        g->addChild (tenth (ids::thickenAmount, "Thicken Amount", 5.0f));
        g->addChild (makeFloat (ids::thickenCut, "Thicken High Cut", logarithmic (20.0f, 20000.0f), 200.0f, hzAttributes()));
        layout.add (std::move (g));
    }
    {
        auto g = group ("bend", "Bend");
        g->addChild (makeBool (ids::bendOn, "Bend", true));
        g->addChild (makeFloat (ids::bendRange, "Bend Range", linear (-24.0f, 24.0f, 1.0f), 12.0f, whole ("st")));
        g->addChild (makeFloat (ids::bendPosition, "Bend Position", linear (0.0f, 100.0f, 0.01f), 0.0f, percentAttributes (false)));
        layout.add (std::move (g));
    }
    {
        auto g = group ("amp", "Amp");
        g->addChild (std::make_unique<ModelChoice> (ids::ampModel, "Amp", ampNames(), 0));
        g->addChild (makeBool (ids::ampPower, "Amp Power", true));
        g->addChild (makeBool (ids::ampStandby, "Amp Standby", false));
        g->addChild (makeChoice (ids::ampInput, "Amp Input", ampInputNames, 0));
        g->addChild (tenth (ids::ampGain, "Amp Gain", 7.2f));
        g->addChild (makeBool (ids::ampBright, "Amp Bright", false));
        g->addChild (makeBool (ids::ampCrunch, "Amp Crunch", false));
        g->addChild (tenth (ids::ampLow, "Amp Low", 5.5f));
        g->addChild (tenth (ids::ampMid, "Amp Mid", 3.8f));
        g->addChild (tenth (ids::ampHigh, "Amp High", 6.4f));
        g->addChild (tenth (ids::ampPresence, "Amp Presence", 5.8f));
        g->addChild (tenth (ids::ampResonance, "Amp Resonance", 5.0f));
        g->addChild (tenth (ids::ampMaster, "Amp Master", 4.5f));
        layout.add (std::move (g));
    }
    for (int side = 0; side < limits::numSides; ++side)
    {
        const bool l = side == 0;
        const juce::String n = l ? "Mic L " : "Mic R ";
        auto g = std::make_unique<Group> (l ? "micl" : "micr", l ? "Mic L" : "Mic R", " | ");
        g->addChild (makeBool (ids::mic (side, "on"), n + "On", true));
        g->addChild (makeChoice (ids::mic (side, "model"), n + "Model", micNames(), l ? (int) MicModel::dynamic57 : (int) MicModel::ribbon121));
        g->addChild (std::make_unique<ModelChoice> (ids::cab (side), (l ? "Cab L" : "Cab R"), cabNames(), 0));
        g->addChild (makeFloat (ids::mic (side, "speaker"), n + "Speaker", linear (0.0f, 3.0f, 1.0f), l ? 0.0f : 3.0f,
                                juce::AudioParameterFloatAttributes()
                                    .withStringFromValueFunction ([] (float v, int) { return "Speaker " + juce::String (juce::roundToInt (v) + 1); })
                                    .withValueFromStringFunction ([] (const juce::String& s) { return parseNumber (s) - 1.0f; })));
        g->addChild (makeFloat (ids::mic (side, "pos"), n + "Position", linear (0.0f, 1.0f, 0.001f), l ? 0.22f : 0.48f, position()));
        g->addChild (makeFloat (ids::mic (side, "dist"), n + "Distance", linear (0.0f, limits::maxMicDistanceCm, 0.1f), l ? 2.0f : 15.0f, centimetres()));
        g->addChild (makeFloat (ids::mic (side, "level"), n + "Level", linear (-24.0f, 12.0f, 0.01f), 0.0f, decibels (1)));
        g->addChild (makeFloat (ids::mic (side, "pan"), n + "Pan", linear (-100.0f, 100.0f, 1.0f), l ? -30.0f : 30.0f, pan()));
        g->addChild (makeFloat (ids::mic (side, "room"), n + "Room Send", linear (limits::roomOffDb, 0.0f, 0.1f), l ? -6.0f : limits::roomOffDb, roomSend()));
        g->addChild (makeBool (ids::mic (side, "phase"), n + "Phase", false));
        layout.add (std::move (g));
    }
    {
        auto g = group ("eq", "EQ");
        g->addChild (makeBool (ids::eqOn, "EQ", true));
        layout.add (std::move (g));
    }
    for (int b = 0; b < limits::numBands; ++b)
    {
        const auto& d = bandDefaults[b];
        const auto n = "EQ Band " + juce::String (b + 1) + " ";
        auto id = [b] (const char* s) { return ids::band (b, s); };
        auto g = std::make_unique<Group> ("eqb" + juce::String (b + 1), "EQ Band " + juce::String (b + 1), " | ");
        g->addChild (makeBool (id ("used"), n + "Used", d.used));
        g->addChild (makeBool (id ("on"), n + "On", true));
        g->addChild (makeChoice (id ("shape"), n + "Shape", shapeNames, (int) d.shape));
        g->addChild (makeFloat (id ("freq"), n + "Frequency", logarithmic (20.0f, 20000.0f), d.hz, hzAttributes()));
        g->addChild (makeFloat (id ("gain"), n + "Gain", linear (-24.0f, 24.0f, 0.01f), d.gain, decibels (1)));
        g->addChild (makeFloat (id ("q"), n + "Q", logarithmic (0.1f, 30.0f), d.q, whole ("", false, 2)));
        g->addChild (makeChoice (id ("slope"), n + "Slope", slopeNames, 1));
        g->addChild (makeChoice (id ("place"), n + "Stereo Placement", placementNames, 0));
        g->addChild (makeFloat (id ("depth"), n + "Depth", linear (0.0f, 100.0f, 0.1f), 0.0f, percentAttributes (false)));
        g->addChild (makeBool (id ("dyn_on"), n + "Dynamics", true));
        g->addChild (makeFloat (id ("dyn_range"), n + "Dynamic Range", linear (-24.0f, 24.0f, 0.01f), d.range, decibels (1)));
        g->addChild (makeBool (id ("dyn_auto"), n + "Auto Threshold", true));
        g->addChild (makeFloat (id ("dyn_thresh"), n + "Threshold", linear (-80.0f, 0.0f, 0.01f), -30.0f, decibels (1)));
        g->addChild (makeFloat (id ("dyn_attack"), n + "Attack", skewed (0.1f, 500.0f, 15.0f, 0.01f), 10.0f, msAttributes()));
        g->addChild (makeFloat (id ("dyn_release"), n + "Release", skewed (5.0f, 3000.0f, 200.0f, 0.1f), 150.0f, msAttributes()));
        g->addChild (makeBool (id ("dyn_spectral"), n + "Spectral Dynamics", false));
        g->addChild (makeFloat (id ("dyn_density"), n + "Spectral Density", linear (0.0f, 100.0f, 0.1f), 50.0f, percentAttributes (false)));
        g->addChild (makeBool (id ("dyn_tilt"), n + "Spectral Tilt", true));
        layout.add (std::move (g));
    }
    {
        auto g = group ("comp", "Compressor");
        g->addChild (makeBool (ids::compOn, "Compressor", true));
        g->addChild (makeFloat (ids::compThresh, "Compressor Threshold", linear (-60.0f, 0.0f, 0.1f), -18.0f, decibels (1)));
        g->addChild (makeFloat (ids::compRatio, "Compressor Ratio", skewed (1.0f, 20.0f, 4.0f, 0.01f), 4.0f, ratio()));
        g->addChild (makeFloat (ids::compAttack, "Compressor Attack", skewed (0.1f, 100.0f, 10.0f, 0.01f), 10.0f, millis()));
        g->addChild (makeFloat (ids::compRelease, "Compressor Release", skewed (10.0f, 1000.0f, 120.0f, 0.1f), 120.0f, millis()));
        g->addChild (makeFloat (ids::compMakeup, "Compressor Makeup", linear (0.0f, 24.0f, 0.01f), 0.0f, decibels (1)));
        g->addChild (percent (ids::compMix, "Compressor Mix", 100.0f, 100.0f));
        layout.add (std::move (g));
    }
    {
        auto g = group ("delay", "Delay");
        g->addChild (makeBool (ids::delayOn, "Delay", true));
        g->addChild (makeFloat (ids::delayTime, "Delay Time", skewed (1.0f, 2000.0f, 380.0f, 0.1f), 380.0f, millis()));
        g->addChild (makeBool (ids::delaySync, "Delay Sync", true));
        g->addChild (makeChoice (ids::delayNote, "Delay Note", getNoteValueNames(), getNoteValueNames().indexOf ("1/8 dotted")));
        g->addChild (percent (ids::delayFeedback, "Delay Feedback", 95.0f, 38.0f));
        g->addChild (tenth (ids::delayTone, "Delay Tone", 6.0f));
        g->addChild (percent (ids::delayMix, "Delay Mix", 100.0f, 24.0f));
        g->addChild (makeBool (ids::delayPingPong, "Delay Ping-Pong", false));
        layout.add (std::move (g));
    }
    {
        auto g = group ("reverb", "Reverb");
        g->addChild (makeBool (ids::reverbOn, "Reverb", true));
        g->addChild (makeChoice (ids::reverbType, "Reverb Type", reverbTypeNames, (int) ReverbType::hall));
        g->addChild (makeFloat (ids::reverbPre, "Reverb Pre-Delay", linear (0.0f, 200.0f, 0.1f), 20.0f, millis()));
        g->addChild (tenth (ids::reverbSize, "Reverb Size", 6.0f));
        g->addChild (makeFloat (ids::reverbDecay, "Reverb Decay", skewed (0.2f, 12.0f, 2.4f, 0.01f), 2.4f, seconds()));
        g->addChild (tenth (ids::reverbDamp, "Reverb Damping", 4.4f));
        g->addChild (percent (ids::reverbMix, "Reverb Mix", 100.0f, 20.0f));
        layout.add (std::move (g));
    }
    {
        auto g = group ("sections", "Sections");
        g->addChild (makeBool (ids::pedalsOn, "Pedals", true));
        g->addChild (makeBool (ids::cabOn, "Cab", true));
        g->addChild (makeBool (ids::rackOn, "Effects", true));
        layout.add (std::move (g));
    }
    {
        auto g = group ("reaper", "Reaper");
        g->addChild (tenth (ids::reaperDrive, "Reaper Drive", 5.0f));
        g->addChild (tenth (ids::reaperLow, "Reaper Low", 5.0f));
        g->addChild (tenth (ids::reaperMid, "Reaper Mid", 5.0f));
        g->addChild (tenth (ids::reaperHigh, "Reaper High", 5.0f));
        g->addChild (tenth (ids::reaperPresence, "Reaper Presence", 5.0f));
        g->addChild (tenth (ids::reaperVolume, "Reaper Volume", 5.0f));
        layout.add (std::move (g));
    }
    {
        const ChimeParams d;
        auto g = group ("chime", "Chime");
        g->addChild (tenth (ids::chimeNormal, "Chime Normal", d.normal));
        g->addChild (tenth (ids::chimeBrilliant, "Chime Brilliant", d.brilliant));
        g->addChild (tenth (ids::chimeLow, "Chime Low", d.low));
        g->addChild (tenth (ids::chimeHigh, "Chime High", d.high));
        g->addChild (tenth (ids::chimeCut, "Chime Cut", d.cut));
        g->addChild (tenth (ids::chimeVolume, "Chime Volume", d.volume));
        layout.add (std::move (g));
    }
    {
        const GlassParams d;
        auto g = group ("glass", "Glass");
        g->addChild (tenth (ids::glassGain, "Glass Gain", d.gain));
        g->addChild (makeBool (ids::glassBright, "Glass Bright", d.bright));
        g->addChild (tenth (ids::glassLow, "Glass Low", d.low));
        g->addChild (tenth (ids::glassMid, "Glass Mid", d.mid));
        g->addChild (tenth (ids::glassHigh, "Glass High", d.high));
        g->addChild (tenth (ids::glassReverb, "Glass Reverb", d.reverb));
        g->addChild (tenth (ids::glassSpeed, "Glass Tremolo Speed", d.speed));
        g->addChild (tenth (ids::glassDepth, "Glass Tremolo Depth", d.depth));
        g->addChild (tenth (ids::glassVolume, "Glass Volume", d.volume));
        layout.add (std::move (g));
    }
    {
        const SqueezeParams d;
        auto g = group ("squeeze", "Squeeze");
        g->addChild (makeBool (ids::squeezeOn, "Squeeze", true));
        g->addChild (tenth (ids::squeezeInput, "Squeeze Input", d.input));
        g->addChild (tenth (ids::squeezeOutput, "Squeeze Output", d.output));
        g->addChild (makeFloat (ids::squeezeRatio, "Squeeze Ratio", skewed (4.0f, 20.0f, 9.0f, 0.01f), d.ratio, ratio()));
        g->addChild (makeFloat (ids::squeezeAttack, "Squeeze Attack", skewed (0.02f, 0.8f, 0.2f, 0.001f), d.attackMs, millis()));
        g->addChild (makeFloat (ids::squeezeRelease, "Squeeze Release", skewed (50.0f, 1100.0f, 250.0f, 0.1f), d.releaseMs, millis()));
        g->addChild (tenth (ids::squeezeDry, "Squeeze Dry", d.dry));
        layout.add (std::move (g));
    }
    {
        const BritParams d;
        auto g = group ("brit", "Storm");
        g->addChild (makeChoice (ids::britInput, "Storm Input", ampInputNames, (int) d.input));
        g->addChild (tenth (ids::britGain, "Storm Gain", d.gain));
        g->addChild (tenth (ids::britLow, "Storm Low", d.low));
        g->addChild (tenth (ids::britMid, "Storm Mid", d.mid));
        g->addChild (tenth (ids::britHigh, "Storm High", d.high));
        g->addChild (tenth (ids::britPresence, "Storm Presence", d.presence));
        g->addChild (tenth (ids::britMaster, "Storm Master", d.master));
        layout.add (std::move (g));
    }
    {
        const SoftParams d;
        auto g = group ("soft", "Ember");
        g->addChild (makeBool (ids::softOn, "Ember", true));
        g->addChild (tenth (ids::softGain, "Ember Gain", d.gain));
        g->addChild (tenth (ids::softTone, "Ember Tone", d.tone));
        g->addChild (tenth (ids::softVolume, "Ember Volume", d.volume));
        layout.add (std::move (g));
    }
    return layout;
}

} // namespace stg
