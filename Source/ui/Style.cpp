#include "Style.h"

namespace stg::style
{

void applyTheme()
{
    auto& t = st::Theme::get();
    t.style = st::Theme::Style::silk;
    t.displayTop  = juce::Colour (0xff242229);
    t.displayGlow = juce::Colour (0xff3b3a43);
    t.bg0 = juce::Colour (0xff111013);
    t.bg1 = juce::Colour (0xff17161a);
    t.bg2 = juce::Colour (0xff1f1e23);
    t.bg3 = juce::Colour (0xff29282e);
    t.bg4 = juce::Colour (0xff36353c);
    t.stroke = juce::Colour (0xff36353b);
    t.strokeSoft = juce::Colour (0xff201f24);
    t.highlight = juce::Colour (0x12ffffff);
    t.glassPanel = juce::Colour (0xa8292830);
    t.text = juce::Colour (0xffeeedf1);
    t.textDim = juce::Colour (0xffa9a7b1);
    t.textFaint = juce::Colour (0xff8f8d97);
    t.spectrum = juce::Colour (0xffd9d7e0);
    t.curve = juce::Colour (0xfff4f1f8);
    t.accent = red();
    t.accent2 = red();
    t.danger = juce::Colour (0xffe9857c);
    t.positive = juce::Colour (0xff5b9bf0);
    t.warning = juce::Colour (0xffd8d04f);
}

juce::Colour lines()        { return juce::Colour (0xffbdbac6); }
juce::Colour red()          { return juce::Colour (0xfff2605d); }
juce::Colour reaperColour() { return juce::Colour (0xff1f9a5e); }
juce::Colour chimeColour()  { return juce::Colour (0xffdc8c5e); }
juce::Colour glassColour()  { return juce::Colour (0xffa6dcf0); }
juce::Colour britColour()   { return juce::Colour (0xffc07bff); }
juce::Colour driveColour()  { return juce::Colour (0xff4fca7f); }
juce::Colour inTune()       { return juce::Colour (0xff57d68a); }
juce::Colour inTarget()     { return inTune(); }
juce::Colour clipped()      { return juce::Colour (0xffff4a43); }
juce::Colour growlColour()  { return juce::Colour (0xffe9c84a); }
juce::Colour chugColour()   { return juce::Colour (0xff3fc6c4); }
juce::Colour transposeColour() { return juce::Colour (0xfff07ab2); }
juce::Colour thickenColour() { return juce::Colour (0xff8593f7); }
juce::Colour bendColour()   { return juce::Colour (0xffaad651); }
juce::Colour squeezeColour() { return juce::Colour (0xffe0cfa8); }
juce::Colour emberColour()   { return juce::Colour (0xffff7f3f); }
juce::Colour swirlColour()   { return juce::Colour (0xffd884f2); }
juce::Colour compColour()   { return juce::Colour (0xfff3a14b); }
juce::Colour delayColour()  { return juce::Colour (0xff62a6f5); }
juce::Colour reverbColour() { return juce::Colour (0xffa873f2); }
juce::Colour chorusColour() { return juce::Colour (0xff52d3b4); }
juce::Colour grey()         { return juce::Colour (0xff8f8d98); }

juce::Colour ampColour (AmpModel m)
{
    return m == AmpModel::reaper ? reaperColour() : m == AmpModel::chime ? chimeColour() : m == AmpModel::glass ? glassColour() : m == AmpModel::brit ? britColour() : red();
}
juce::Colour ampFace (AmpModel m)
{
    return m == AmpModel::reaper ? juce::Colour (0xff0b1c14) : m == AmpModel::chime ? juce::Colour (0xff1d1310) : m == AmpModel::glass ? juce::Colour (0xff10171c)
         : m == AmpModel::brit ? juce::Colour (0xff17111f) : hardwareFace();
}
juce::Colour cabColour (CabModel c)
{
    return c == CabModel::reaper4x12 ? reaperColour() : c == CabModel::chime2x12 ? chimeColour() : c == CabModel::glass2x12 ? glassColour() : c == CabModel::brit4x12 ? britColour() : red();
}
juce::Colour cabFace (CabModel c)
{
    return c == CabModel::reaper4x12 ? ampFace (AmpModel::reaper) : c == CabModel::chime2x12 ? ampFace (AmpModel::chime) : c == CabModel::glass2x12 ? ampFace (AmpModel::glass)
         : c == CabModel::brit4x12 ? ampFace (AmpModel::brit) : hardwareFace();
}
juce::Colour pedalColour (PedalId p) { return partColour (pedalPart (p)); }
juce::Colour rackColour (RackId r)  { return partColour (rackPart (r)); }
juce::Colour sideColour (CabModel c, bool ir) { return ir ? grey() : cabColour (c); }

juce::Colour partColour (Part p)
{
    switch (p)
    {
        case Part::drive:  return driveColour();
        case Part::growl:  return growlColour();
        case Part::chug:   return chugColour();
        case Part::transpose: return transposeColour();
        case Part::thicken: return thickenColour();
        case Part::bend:   return bendColour();
        case Part::squeeze: return squeezeColour();
        case Part::soft:   return emberColour();
        case Part::phaser: return swirlColour();
        case Part::comp:   return compColour();
        case Part::delay:  return delayColour();
        case Part::reverb: return reverbColour();
        case Part::chorus: return chorusColour();
        case Part::amp: case Part::cabLeft: case Part::cabRight: case Part::eq: case Part::count:
        default: return red();
    }
}

juce::Colour hot (juce::Colour c, float amount) { return c.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 1.0f, amount)); }
juce::Colour rest (juce::Colour part) { return part == grey() ? lines() : lines().interpolatedWith (part, 0.3f); }
juce::Colour ink (juce::Colour part, float level)
{
    const float atRest = part == grey() ? 0.0f : 0.14f;
    return juce::Colour (0xffb6b3bf).interpolatedWith (part, atRest).interpolatedWith (part, juce::jlimit (0.0f, 1.0f, inkGrowth * level));
}

juce::Colour text()          { return juce::Colour (0xffeeedf1); }
juce::Colour textDim()       { return juce::Colour (0xffa9a7b1); }
juce::Colour textFaint()     { return juce::Colour (0xff8f8d97); }
juce::Colour textFooter()    { return juce::Colour (0xffb4b2bb); }
juce::Colour white()         { return juce::Colour (0xfff4f1f8); }
juce::Colour well()          { return juce::Colour (0xff0a090c); }
juce::Colour notchTop()      { return juce::Colour (0xff161518); }
juce::Colour notchBottom()   { return juce::Colour (0xff131216); }
juce::Colour meterTop()      { return juce::Colour (0xffe8e6ee).withAlpha (0.9f); }
juce::Colour meterBottom()   { return juce::Colour (0xff8d8b96).withAlpha (0.45f); }
juce::Colour switchOffKnob() { return juce::Colour (0xff6d6b75); }
juce::Colour hardwareFace()  { return juce::Colour (0xff100f13); }
juce::Colour hardwareBox()   { return juce::Colour (0xff0d0c10); }
juce::Colour pointer()       { return juce::Colour (0xffece9f2); }
juce::Colour shadow()        { return juce::Colours::black; }
juce::Colour offVeil()      { return juce::Colours::black.withAlpha (0.55f); }

void paintBackdrop (juce::Graphics& g, juce::Rectangle<float> r)
{
    // as the pictures: #242229 under the header, #17161a at 40 %, #111013 at 75 %, #0f0e11 at the footer
    juce::ColourGradient base (juce::Colour (0xff242229), 0.0f, r.getY() + 41.0f, juce::Colour (0xff0f0e11), 0.0f, r.getBottom() - 32.0f, false);
    base.addColour (0.4, juce::Colour (0xff17161a));
    base.addColour (0.75, juce::Colour (0xff111013));
    g.setGradientFill (base);
    g.fillRect (r);
}

void paintHeader (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1a1e), 0.0f, r.getY(), notchTop(), 0.0f, r.getBottom(), false));
    g.fillRect (r);
}

void paintTray (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (notchTop());
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRect (r.withHeight (0.7f));
}

} // namespace stg::style
