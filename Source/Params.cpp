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
        { "drive",     "Drive",     "overdrive",                    8 },
        { "growl",     "Growl",     "low dirt under the guitar",    6 },
        { "chug",      "Chug",      "tightens the pick attack",     5 },
        { "transpose", "Transpose", "the whole guitar up or down",  0 },
        { "thicken",   "Thicken",   "an octave below",              2 },
        { "bend",      "Bend",      "pitch under your foot",        1 },
        { "squeeze",   "Squeeze",   "evens out the picking",        3 },
        { "soft",      "Ember",     "soft, open overdrive",         7 },
        { "phaser",    "Swirl",     "a slow turn through the sound", 4 } };
    static_assert (std::size (pedalInfos) == (size_t) PedalId::count);
    const PedalInfo& infoOf (PedalId p) noexcept { return pedalInfos[(size_t) juce::jlimit (0, (int) PedalId::count - 1, (int) p)]; }
}

const char* pedalKey (PedalId p)      { return infoOf (p).key; }
const char* pedalName (PedalId p)     { return infoOf (p).name; }
const char* pedalPurpose (PedalId p)  { return infoOf (p).purpose; }
int pedalRank (PedalId p) noexcept    { return infoOf (p).rank; }

const char* rackKey (RackId r)    { static const char* k[] = { "comp", "delay", "reverb", "chorus" }; return k[juce::jlimit (0, (int) RackId::count - 1, (int) r)]; }
const char* rackName (RackId r)   { static const char* k[] = { "Compressor", "Delay", "Reverb", "Chorus" }; return k[juce::jlimit (0, (int) RackId::count - 1, (int) r)]; }
juce::String pedalSwitch (PedalId p)
{
    const juce::String all[] = { ids::driveOn, ids::growlOn, ids::chugOn, ids::transposeOn, ids::thickenOn, ids::bendOn, ids::squeezeOn, ids::softOn, ids::phaserOn };
    return all[juce::jlimit (0, (int) PedalId::count - 1, (int) p)];
}

juce::String rackSwitch (RackId r)
{
    const juce::String all[] = { ids::compOn, ids::delayOn, ids::reverbOn, ids::chorusOn };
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

//==============================================================================
namespace
{
    constexpr float nothing = std::numeric_limits<float>::quiet_NaN();

    /** A text typed by hand: lower case, without spaces, with one kind of minus. */
    juce::String packed (const juce::String& s)
    {
        juce::String t;
        for (auto p = s.getCharPointer(); ! p.isEmpty();)
        {
            const auto c = p.getAndAdvance();
            if (juce::CharacterFunctions::isWhitespace (c) || c == 0x00a0 || c == 0x2009 || c == 0x202f) continue;
            t << juce::String::charToString (c == 0x2212 || c == 0x2013 ? (juce::juce_wchar) '-' : juce::CharacterFunctions::toLowerCase (c));
        }
        return t;
    }

    /** The first number in a packed text, read the way people write it: "1,5" and "1.5", "1.234,5" and "1,234.5", "1'234", "2k5".
        One mark before exactly three digits can mean either ("1,234"): `value` is the likelier reading, `other` the second. */
    struct TypedNumber
    {
        float value = nothing, other = nothing;
        juce::String before, after;                 // what stands round it (its sign is not in there)

        explicit TypedNumber (const juce::String& t)
        {
            const auto bare = t.trimCharactersAtStart ("+-");
            if (bare.startsWith ("inf") || bare.startsWithChar (0x221e))
            {
                value = (t.startsWithChar ('-') ? -1.0f : 1.0f) * std::numeric_limits<float>::infinity();
                return;
            }
            const int length = t.length();
            auto digit = [&t, length] (int i) { return i >= 0 && i < length && t[i] >= '0' && t[i] <= '9'; };
            auto mark = [&t, length] (int i) { return i >= 0 && i < length && (t[i] == '.' || t[i] == ',' || t[i] == '\''); };
            int begin = 0;
            while (begin < length && ! digit (begin)) ++begin;
            if (begin == length) return;
            int end = begin;
            while (digit (end) || (mark (end) && digit (end + 1))) ++end;
            if (mark (begin - 1) && t[begin - 1] != '\'') --begin;                 // ".5"
            auto digits = t.substring (begin, end).removeCharacters ("'");
            if (end < length && t[end] == 'k' && digit (end + 1) && ! digits.containsAnyOf (".,"))
            {
                int last = end + 1;
                while (digit (last)) ++last;
                digits << "." << t.substring (end + 1, last);                    // "2k5": the k stands where the point would
                after = "k" + t.substring (last);
            }
            else after = t.substring (end).trimCharactersAtStart (".,");
            read (digits);
            const bool minus = begin > 0 && t[begin - 1] == '-';
            if (minus) { value = -value; other = -other; }
            before = t.substring (0, begin - (minus ? 1 : 0));
        }

    private:
        void read (const juce::String& digits)
        {
            const int last = juce::jmax (digits.lastIndexOfChar ('.'), digits.lastIndexOfChar (','));
            if (last < 0) { value = digits.getFloatValue(); return; }
            const auto mark = digits.substring (last, last + 1), rest = digits.substring (0, last);
            const auto whole = digits.removeCharacters (".,").getFloatValue();
            const auto decimal = (rest.removeCharacters (".,") + "." + digits.substring (last + 1)).getFloatValue();
            if (rest.containsAnyOf (".,"))
            {
                // more than one mark: the same one groups thousands, of two different ones the last is the decimal mark
                if (! rest.contains (mark)) { value = decimal; return; }
                const auto groups = juce::StringArray::fromTokens (digits, ".,", {});
                bool grouped = rest.retainCharacters (".,").containsOnly (mark) && groups[0].isNotEmpty();
                for (int i = 1; i < groups.size(); ++i) grouped = grouped && groups[i].length() == 3;
                if (grouped) value = whole;
                return;
            }
            value = decimal;
            if (digits.length() - last != 4 || last < 1 || last > 3 || digits.startsWithChar ('0')) return;
            other = whole;
            if (mark == ",") std::swap (value, other);
        }
    };
}

float parseNumber (const juce::String& s)
{
    const TypedNumber n (packed (s));
    return std::isfinite (n.value) ? n.value : 0.0f;
}

juce::StringArray getSessionParameters() { return { ids::bypass, ids::oversampling, ids::gateListen, ids::inputGain, ids::inputChannel, ids::reverbHold }; }

//==============================================================================
namespace
{
    /** What was typed into a control, and what it needs to know to understand it. */
    struct Typed
    {
        juce::String text;                          // packed
        float number = nothing;
        juce::String before, after;                 // what stands round the number: the unit, a name
        juce::String shown;                         // what the control shows now, packed
        float low = 0.0f, high = 1.0f;              // its range
    };
    /** The plain value that is meant; `nothing` when the text says nothing to this control. */
    using Reading = std::function<float (const Typed&)>;

    /** How a parameter shows its value and reads one. */
    struct Shown
    {
        std::function<juce::String (float, int)> text;
        Reading reading;
        juce::String unit;
    };

    /** A parameter that understands what people type. What it can't read leaves it where it is, whoever asks (a field in the
        window, the host's own list of parameters). */
    class TypedFloat : public juce::AudioParameterFloat
    {
    public:
        TypedFloat (const juce::String& id, const juce::String& title, juce::NormalisableRange<float> r, float def, const Shown& s)
            : AudioParameterFloat (juce::ParameterID { id, 1 }, title, r, def,
                                   juce::AudioParameterFloatAttributes().withStringFromValueFunction (s.text).withLabel (s.unit)),
              reading (s.reading)
        {
        }

    private:
        const Reading reading;

        float getValueForText (const juce::String& text) const override
        {
            Typed t;
            t.text = packed (text);
            const TypedNumber n (t.text);
            t.number = n.value;
            t.before = n.before;
            t.after = n.after;
            t.shown = packed (getCurrentValueAsText());
            t.low = range.start;
            t.high = range.end;
            auto fits = [&t] (float v) { return v >= t.low && v <= t.high; };
            float v = reading (t);
            if (! fits (v) && std::isfinite (n.other))
            {
                t.number = n.other;
                if (const float second = reading (t); fits (second)) v = second;
            }
            return convertTo0to1 (std::isnan (v) ? get() : juce::jlimit (t.low, t.high, v));
        }
    };

    std::unique_ptr<juce::AudioParameterFloat> makeFloat (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> range, float def, const Shown& s)
    {
        return std::make_unique<TypedFloat> (id, name, range, def, s);
    }

    /** The entry that is meant: its name in any case, or the start of one name only. What is chosen now when it is none. */
    int entryFor (const juce::StringArray& entries, const juce::String& typed, int now)
    {
        const auto text = packed (typed);
        if (text.isEmpty()) return now;
        int found = -1, matches = 0;
        for (int i = 0; i < entries.size(); ++i)
        {
            const auto entry = packed (entries[i]);
            if (entry == text) return i;
            if (entry.startsWith (text)) { found = i; ++matches; }
        }
        return matches == 1 ? found : now;
    }

    class TypedChoice : public juce::AudioParameterChoice
    {
    public:
        using AudioParameterChoice::AudioParameterChoice;

    private:
        float getValueForText (const juce::String& text) const override { return convertTo0to1 ((float) entryFor (choices, text, getIndex())); }
    };

    std::unique_ptr<juce::AudioParameterChoice> makeChoice (const juce::String& id, const juce::String& name, const juce::StringArray& entries, int def)
    {
        return std::make_unique<TypedChoice> (juce::ParameterID { id, 1 }, name, entries, def);
    }

    /** A choice whose list may still grow (amps, cabs, microphones, kinds of reverb, delay and chorus). Hosts store automation
        as a place between 0 and 1: with a step for each entry, one more entry would move all of them, and a song that was
        automated would play another amp. So it always has kSteps steps; the ones past the last entry are the last entry. */
    class GrowingChoice : public juce::AudioParameterChoice
    {
    public:
        static constexpr int kSteps = 16;
        GrowingChoice (const juce::String& id, const juce::String& title, const juce::StringArray& entries, int def)
            : AudioParameterChoice (juce::ParameterID { id, 1 }, title, entries, def), defaultIndex (def),
              steps (0.0f, (float) (kSteps - 1),
                     [last = (float) (entries.size() - 1)] (float, float end, float v) { return juce::jmin (last, std::round (juce::jlimit (0.0f, 1.0f, v) * end)); },
                     [] (float, float end, float v) { return v / end; },
                     [last = (float) (entries.size() - 1)] (float, float, float v) { return juce::jlimit (0.0f, last, std::round (v)); })
        {
            jassert (entries.size() <= kSteps);
        }

        const juce::NormalisableRange<float>& getNormalisableRange() const override { return steps; }

    private:
        const int defaultIndex;
        const juce::NormalisableRange<float> steps;

        int getNumSteps() const override { return kSteps; }
        float getDefaultValue() const override { return convertTo0to1 ((float) defaultIndex); }
        juce::String getText (float v, int length) const override
        {
            return choices[juce::jlimit (0, choices.size() - 1, juce::roundToInt (convertFrom0to1 (v)))].substring (0, length);
        }
        float getValueForText (const juce::String& text) const override { return convertTo0to1 ((float) entryFor (choices, text, getIndex())); }
    };

    /** The number alone, whatever stands round it. */
    float numberOf (const Typed& t) { return t.number; }

    /** Decibels, or what a level is multiplied by: "2x" is +6 dB, "50%" −6 dB. */
    float decibelsOf (const Typed& t)
    {
        const bool percent = t.after.startsWithChar ('%');
        if (percent || t.after.startsWithChar ('x'))
        {
            const float gain = percent ? t.number * 0.01f : t.number;
            return gain > 0.0f ? 20.0f * std::log10 (gain) : t.low;
        }
        // on a control that only goes down from 0 dB the minus is understood
        return t.high <= 0.0f && t.number > 0.0f && ! t.before.endsWithChar ('+') ? -t.number : t.number;
    }

    /** A number without a unit, on a control that shows a small unit or a thousand of them (Hz and kHz, ms and s): it is meant in
        the one that is shown, unless only the other one makes sense ("200" typed over "2.35 kHz" is 200 Hz). All in the small unit. */
    float withoutUnit (float number, float low, float high, bool showsThousands)
    {
        const float thousands = number * 1000.0f;
        const bool fits = number >= low && number <= high;
        return showsThousands && (thousands <= high || number < 10.0f || ! fits) ? thousands : number;
    }

    /** "250", "250 Hz", "2k", "2.35 kHz", "2k5", and a note: "E2", "C#3", "Bb2-20" (cents). */
    float hertzOf (const Typed& t)
    {
        if (t.after.startsWithChar ('k')) return t.number * 1000.0f;
        if (t.before.isNotEmpty() && t.before[0] >= 'a' && t.before[0] <= 'g' && t.before.length() <= 2) return parseHz (t.text);
        if (t.after.isNotEmpty()) return t.number;
        const float hz = withoutUnit (t.number, t.low, t.high, t.shown.contains ("khz"));
        return hz < t.low && hz * 1000.0f >= t.low && hz * 1000.0f <= t.high ? hz * 1000.0f : hz;      // "3" over "155 Hz"
    }

    /** "350", "350ms", "0.35 s", "200 us". */
    float millisecondsOf (const Typed& t, float low, float high)
    {
        if (t.after.startsWithChar ('s')) return t.number * 1000.0f;
        if (t.after.startsWithChar ('u') || t.after.startsWithChar (0x00b5) || t.after.startsWithChar (0x03bc)) return t.number * 0.001f;
        if (t.after.isNotEmpty()) return t.number;
        return withoutUnit (t.number, low, high, ! t.shown.endsWith ("ms"));
    }

    Shown hzAttributes() { return { [] (float v, int) { return formatHz (v); }, hertzOf, "Hz" }; }
    Shown percentAttributes (bool bipolar) { return { [bipolar] (float v, int) { return formatPercent (v, bipolar); }, numberOf, "%" }; }
    Shown msAttributes() { return { [] (float v, int) { return formatMs (v); }, [] (const Typed& t) { return millisecondsOf (t, t.low, t.high); }, "ms" }; }

    /** "0.0 dB", "−3.0 dB", "+2.5 dB"; `decimals` 0: "−62 dB". */
    Shown decibels (int decimals, bool plus = true)
    {
        return { [decimals, plus] (float v, int)
                 {
                     auto text = juce::String (v, decimals);
                     if (decimals == 0) text = juce::String (juce::roundToInt (v));
                     if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                     return withMinus ((plus && text.getFloatValue() > 0.0f ? "+" : "") + text) + " dB";
                 },
                 decibelsOf, "dB" };
    }

    /** A room send: "Off" at its minimum. */
    Shown roomSend()
    {
        return { [] (float v, int)
                 {
                     if (v <= limits::roomOffDb + 0.05f) return juce::String ("Off");
                     auto text = juce::String (v, 1);
                     if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                     return withMinus (text) + " dB";
                 },
                 [] (const Typed& t) { return t.text.contains ("off") ? t.low : decibelsOf (t); }, "dB" };
    }

    /** Knobs of the hardware: 0..10 with one decimal ("3.8"). */
    Shown dial()
    {
        return { [] (float v, int) { return juce::String (v, 1); },
                 [] (const Typed& t) { return t.after.startsWithChar ('%') ? t.number * 0.1f : t.number; }, {} };
    }

    /** "8.0 ms" (one decimal below 100 ms), "380 ms", "1.20 s". */
    Shown millis()
    {
        return { [] (float v, int)
                 {
                     if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " s";
                     if (v >= 100.0f) return juce::String (juce::roundToInt (v)) + " ms";
                     return juce::String (v, v < 1.0f ? 2 : 1) + " ms";
                 },
                 [] (const Typed& t) { return millisecondsOf (t, t.low, t.high); }, "ms" };
    }

    Shown seconds()
    {
        return { [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; },
                 [] (const Typed& t) { return 0.001f * millisecondsOf (t, t.low * 1000.0f, t.high * 1000.0f); }, "s" };
    }

    /** "2 cm", "2.5 cm", "15 cm". */
    Shown centimetres()
    {
        return { [] (float v, int)
                 {
                     const float r = std::round (v * 10.0f) / 10.0f;
                     const bool whole = std::abs (r - std::round (r)) < 0.05f || r >= 10.0f;
                     return (whole ? juce::String (juce::roundToInt (r)) : juce::String (r, 1)) + " cm";
                 },
                 [] (const Typed& t)
                 {
                     const float unit = t.after.startsWith ("mm") ? 0.1f : t.after.startsWith ("in") || t.after.startsWithChar ('"') ? 2.54f : 1.0f;
                     return t.number * unit;
                 },
                 "cm" };
    }

    /** "60 L", "C", "60 R"; typed also "L60", "−60", "left". */
    Shown pan()
    {
        return { [] (float v, int)
                 {
                     const int p = juce::roundToInt (v);
                     return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R");
                 },
                 [] (const Typed& t)
                 {
                     const auto side = std::isnan (t.number) ? t.text : t.before + t.after.trimCharactersAtStart ("%");
                     const float amount = std::isnan (t.number) ? t.high : std::abs (t.number);
                     if (side.startsWithChar ('c') || side.startsWith ("mid")) return 0.0f;
                     if (side.startsWithChar ('l')) return -amount;
                     if (side.startsWithChar ('r')) return amount;
                     return t.number;
                 },
                 {} };
    }

    Shown position()
    {
        return { [] (float v, int) { return positionName (v); },
                 [] (const Typed& t)
                 {
                     if (t.text == "capcentre" || t.text == "capcenter" || t.text == "centre" || t.text == "center") return 0.0f;
                     if (t.text == "capedge") return 0.22f;
                     if (t.text == "cone") return 0.5f;
                     if (t.text == "coneedge" || t.text == "edge") return 1.0f;
                     return t.after.startsWithChar ('%') || t.number > 1.0f ? t.number * 0.01f : t.number;
                 },
                 {} };
    }

    Shown whole (const juce::String& unit, bool plus = true, int decimals = 0)
    {
        return { [unit, plus, decimals] (float v, int)
                 {
                     auto text = decimals > 0 ? juce::String (v, decimals) : juce::String (juce::roundToInt (v));
                     if (text.getFloatValue() == 0.0f) text = text.trimCharactersAtStart ("-");
                     return withMinus ((plus && text.getFloatValue() > 0.0f ? "+" : "") + text) + (unit.isNotEmpty() ? " " + unit : juce::String());
                 },
                 numberOf, unit };
    }

    Shown ratio() { return { [] (float v, int) { return formatRatio (v); }, numberOf, {} }; }

    Shown speaker()
    {
        return { [] (float v, int) { return "Speaker " + juce::String (juce::roundToInt (v) + 1); }, [] (const Typed& t) { return t.number - 1.0f; }, {} };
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
        g->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::gateListen, 1 }, "Gate Listen to Removed", false, juce::AudioParameterBoolAttributes().withAutomatable (false)));
        g->addChild (makeBool (ids::doublerOn, "Doubler", false));
        g->addChild (makeFloat (ids::doublerTime, "Doubler Time", skewed (2.0f, 30.0f, 12.0f, 0.01f), 8.0f, millis()));
        g->addChild (makeFloat (ids::outputGain, "Output", linear (-24.0f, 24.0f, 0.01f), 0.0f, decibels (1)));
        g->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::oversampling, 1 }, "Oversampling", oversamplingNames, 1, juce::AudioParameterChoiceAttributes().withAutomatable (false)));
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
        g->addChild (std::make_unique<GrowingChoice> (ids::ampModel, "Amp", ampNames(), 0));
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
        g->addChild (std::make_unique<GrowingChoice> (ids::mic (side, "model"), n + "Model", micNames(), l ? (int) MicModel::dynamic57 : (int) MicModel::ribbon121));
        g->addChild (std::make_unique<GrowingChoice> (ids::cab (side), (l ? "Cab L" : "Cab R"), cabNames(), 0));
        g->addChild (makeFloat (ids::mic (side, "speaker"), n + "Speaker", linear (0.0f, 3.0f, 1.0f), l ? 0.0f : 3.0f, speaker()));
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
        g->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id ("dyn_spectral"), 1 }, n + "Spectral Dynamics", false, juce::AudioParameterBoolAttributes().withAutomatable (false)));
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
        g->addChild (std::make_unique<GrowingChoice> (ids::reverbType, "Reverb Type", reverbTypeNames, (int) ReverbType::hall));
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
    {
        const PhaserParams d;
        auto g = group ("swirl", "Swirl");
        g->addChild (makeBool (ids::phaserOn, "Swirl", true));
        g->addChild (tenth (ids::phaserSpeed, "Swirl Speed", d.speed));
        g->addChild (makeBool (ids::phaserFeedback, "Swirl Edge", d.feedback));
        layout.add (std::move (g));
    }
    {
        const DelayParams d;
        auto g = group ("delay2", "Delay Type");
        g->addChild (std::make_unique<GrowingChoice> (ids::delayType, "Delay Type", delayTypeNames, (int) d.type));
        g->addChild (tenth (ids::delayMod, "Delay Modulation", 3.0f));      // a new delay moves a little; in DelayParams 0 is none
        g->addChild (percent (ids::delayDuck, "Delay Ducking", 100.0f, d.duck));
        layout.add (std::move (g));
    }
    {
        const ReverbParams d;
        auto g = group ("reverb2", "Reverb Motion");
        g->addChild (tenth (ids::reverbMod, "Reverb Modulation", d.mod));
        g->addChild (percent (ids::reverbDuck, "Reverb Ducking", 100.0f, d.duck));
        g->addChild (makeBool (ids::reverbHold, "Reverb Hold", d.hold));
        g->addChild (tenth (ids::reverbLow, "Reverb Low", d.low));
        g->addChild (tenth (ids::reverbDiffusion, "Reverb Diffusion", d.diffusion));
        g->addChild (tenth (ids::reverbShimmer, "Reverb Shimmer", d.shimmer));
        g->addChild (tenth (ids::reverbDwell, "Reverb Dwell", d.dwell));
        layout.add (std::move (g));
    }
    {
        const ChorusParams d;
        auto g = group ("chorus", "Chorus");
        g->addChild (makeBool (ids::chorusOn, "Chorus", true));
        g->addChild (std::make_unique<GrowingChoice> (ids::chorusMode, "Chorus Mode", chorusModeNames, (int) d.mode));
        g->addChild (makeFloat (ids::chorusRate, "Chorus Rate", logarithmic (0.05f, 8.0f), d.rateHz, whole ("Hz", false, 2)));
        g->addChild (tenth (ids::chorusDepth, "Chorus Depth", d.depth));
        g->addChild (tenth (ids::chorusTone, "Chorus Tone", d.tone));
        g->addChild (percent (ids::chorusWidth, "Chorus Width", 100.0f, 100.0f * d.width));
        g->addChild (percent (ids::chorusMix, "Chorus Mix", 100.0f, 100.0f * d.mix));
        layout.add (std::move (g));
    }
    {
        const DoublerParams d;
        auto g = group ("doubler", "Doubler");
        g->addChild (percent (ids::doublerWidth, "Doubler Width", 100.0f, 100.0f * d.width));
        g->addChild (percent (ids::doublerLoose, "Doubler Loose", 100.0f, 100.0f * d.loose));
        layout.add (std::move (g));
    }
    {
        auto g = group ("input", "Input");
        g->addChild (makeChoice (ids::inputChannel, "Input Channel", inputChannelNames, (int) InputChannel::automatic));
        layout.add (std::move (g));
    }
    return layout;
}

} // namespace stg
