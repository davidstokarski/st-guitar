#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "ui/Editor.h"
#include "ui/Style.h"

using namespace stg;

namespace
{
    template <typename E> E pick (const st::params::Ref& r, int count) noexcept { return (E) juce::jlimit (0, count - 1, r.getInt()); }
}

void StGuitarProcessor::Refs::bind (juce::AudioProcessorValueTreeState& s)
{
    auto b = [&s] (Ref& r, const juce::String& id) { r.bind (s, id); };
    b (inGain, ids::inputGain);     b (gateOn, ids::gateOn);          b (gateThr, ids::gateThreshold);
    b (gateStr, ids::gateStrength); b (gateRel, ids::gateRelease);    b (gateListen, ids::gateListen);
    b (dblOn, ids::doublerOn);      b (dblTime, ids::doublerTime);    b (outGain, ids::outputGain);
    b (os, ids::oversampling);      b (bypass, ids::bypass);          b (inChannel, ids::inputChannel);
    b (dblWidth, ids::doublerWidth); b (dblLoose, ids::doublerLoose);
    b (pedalsOn, ids::pedalsOn);    b (cabOn, ids::cabOn);            b (rackOn, ids::rackOn);
    b (drvOn, ids::driveOn);        b (drvDrive, ids::driveDrive);    b (drvTone, ids::driveTone);       b (drvLevel, ids::driveLevel);
    b (grlOn, ids::growlOn);        b (grlAmount, ids::growlAmount);  b (grlLevel, ids::growlLevel);
    b (chgOn, ids::chugOn);         b (chgAmount, ids::chugAmount);   b (chgFreq, ids::chugFreq);
    b (trnOn, ids::transposeOn);    b (trnSemi, ids::transposeSemitones);
    b (thkOn, ids::thickenOn);      b (thkAmount, ids::thickenAmount); b (thkCut, ids::thickenCut);
    b (bndOn, ids::bendOn);         b (bndRange, ids::bendRange);     b (bndPos, ids::bendPosition);
    b (ampModel, ids::ampModel);    b (ampPower, ids::ampPower);      b (ampStandby, ids::ampStandby);   b (ampInput, ids::ampInput);
    b (ampGain, ids::ampGain);      b (ampBright, ids::ampBright);    b (ampCrunch, ids::ampCrunch);     b (ampLow, ids::ampLow);
    b (ampMid, ids::ampMid);        b (ampHigh, ids::ampHigh);        b (ampPresence, ids::ampPresence); b (ampResonance, ids::ampResonance);
    b (ampMaster, ids::ampMaster);
    b (reaperDrive, ids::reaperDrive); b (reaperLow, ids::reaperLow);    b (reaperMid, ids::reaperMid);     b (reaperHigh, ids::reaperHigh);
    b (reaperPresence, ids::reaperPresence); b (reaperVolume, ids::reaperVolume);
    b (chimeNormal, ids::chimeNormal); b (chimeBrilliant, ids::chimeBrilliant); b (chimeLow, ids::chimeLow); b (chimeHigh, ids::chimeHigh);
    b (chimeCut, ids::chimeCut);    b (chimeVolume, ids::chimeVolume);
    b (glassGain, ids::glassGain);  b (glassBright, ids::glassBright); b (glassLow, ids::glassLow);  b (glassMid, ids::glassMid);
    b (glassHigh, ids::glassHigh);  b (glassReverb, ids::glassReverb); b (glassSpeed, ids::glassSpeed); b (glassDepth, ids::glassDepth);
    b (glassVolume, ids::glassVolume);
    b (britInput, ids::britInput);  b (britGain, ids::britGain);      b (britLow, ids::britLow);         b (britMid, ids::britMid);
    b (britHigh, ids::britHigh);    b (britPresence, ids::britPresence); b (britMaster, ids::britMaster);
    b (sqzOn, ids::squeezeOn);      b (sqzInput, ids::squeezeInput);  b (sqzOutput, ids::squeezeOutput); b (sqzRatio, ids::squeezeRatio);
    b (sqzAttack, ids::squeezeAttack); b (sqzRelease, ids::squeezeRelease); b (sqzDry, ids::squeezeDry);
    b (sftOn, ids::softOn);         b (sftGain, ids::softGain);       b (sftTone, ids::softTone);       b (sftVolume, ids::softVolume);
    b (phsOn, ids::phaserOn);       b (phsSpeed, ids::phaserSpeed);   b (phsFb, ids::phaserFeedback);
    for (int i = 0; i < limits::numSides; ++i)
    {
        auto& m = mics[(size_t) i];
        b (m.on, ids::mic (i, "on"));       b (m.model, ids::mic (i, "model"));  b (m.cab, ids::cab (i));
        b (m.speaker, ids::mic (i, "speaker")); b (m.pos, ids::mic (i, "pos")); b (m.dist, ids::mic (i, "dist"));
        b (m.level, ids::mic (i, "level")); b (m.pan, ids::mic (i, "pan"));      b (m.room, ids::mic (i, "room"));
        b (m.phase, ids::mic (i, "phase"));
    }
    b (eqOn, ids::eqOn);
    for (int i = 0; i < limits::numBands; ++i)
    {
        auto& d = bands[(size_t) i];
        auto id = [i] (const char* x) { return ids::band (i, x); };
        b (d.used, id ("used"));          b (d.on, id ("on"));                    b (d.shape, id ("shape"));
        b (d.freq, id ("freq"));          b (d.gain, id ("gain"));                b (d.q, id ("q"));
        b (d.slope, id ("slope"));        b (d.place, id ("place"));              b (d.depth, id ("depth"));
        b (d.dynOn, id ("dyn_on"));       b (d.dynRange, id ("dyn_range"));       b (d.dynAuto, id ("dyn_auto"));
        b (d.dynThresh, id ("dyn_thresh")); b (d.dynAttack, id ("dyn_attack"));   b (d.dynRelease, id ("dyn_release"));
        b (d.dynSpectral, id ("dyn_spectral")); b (d.dynDensity, id ("dyn_density")); b (d.dynTilt, id ("dyn_tilt"));
    }
    b (cmpOn, ids::compOn);         b (cmpThr, ids::compThresh);      b (cmpRatio, ids::compRatio);      b (cmpAttack, ids::compAttack);
    b (cmpRelease, ids::compRelease); b (cmpMakeup, ids::compMakeup); b (cmpMix, ids::compMix);
    b (dlyOn, ids::delayOn);        b (dlyTime, ids::delayTime);      b (dlySync, ids::delaySync);       b (dlyNote, ids::delayNote);
    b (dlyFb, ids::delayFeedback);  b (dlyTone, ids::delayTone);      b (dlyMix, ids::delayMix);         b (dlyPp, ids::delayPingPong);
    b (dlyType, ids::delayType);    b (dlyMod, ids::delayMod);        b (dlyDuck, ids::delayDuck);
    b (revOn, ids::reverbOn);       b (revType, ids::reverbType);     b (revPre, ids::reverbPre);        b (revSize, ids::reverbSize);
    b (revDecay, ids::reverbDecay); b (revDamp, ids::reverbDamp);     b (revMix, ids::reverbMix);
    b (revMod, ids::reverbMod);     b (revDuck, ids::reverbDuck);     b (revHold, ids::reverbHold);
    b (revLow, ids::reverbLow);     b (revDiffusion, ids::reverbDiffusion); b (revShimmer, ids::reverbShimmer); b (revDwell, ids::reverbDwell);
    b (choOn, ids::chorusOn);       b (choMode, ids::chorusMode);     b (choRate, ids::chorusRate);     b (choDepth, ids::chorusDepth);
    b (choTone, ids::chorusTone);   b (choWidth, ids::chorusWidth);   b (choMix, ids::chorusMix);
}

//==============================================================================
StGuitarProcessor::StGuitarProcessor()
    : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout())
{
    refs.bind (apvts);
    bypassParam = &param (ids::bypass);
    registerFactoryPresets (presets);
    style::applyTheme();
    st::Knob::setDoubleClickEntersValue (true);    // double-click types a value, Cmd-click resets
    presets.keepParameters = getSessionParameters();
    ab.keepParameters = getSessionParameters();
    engine.inputMeter = &inputMeter;
    engine.preAnalyzer = &preAnalyzer;
    engine.postAnalyzer = &postAnalyzer;
    apvts.state.addListener (this);
    for (const auto& id : { ids::reverbHold, ids::gateListen }) apvts.addParameterListener (id, this);
    addListener (this);
    syncChain (apvts.state);
    syncImpulseResponses (apvts.state);
    presets.loadPreset (1);                        // a new instance starts on the first preset (Heavy Rhythm), not on Init
    presets.onPresetLoaded = [this, before = presets.onPresetLoaded]
    {
        const bool own = openOldPreset();
        if (before) before();
        if (own) presets.sessionRestored();        // this is how it was saved: nothing in it is modified
        presetLoaded.store (true);
        sessionCounts();                           // (once more, for one that was given while this went on)
    };
    restoring.store (false);
    startTimerHz (20);
}

StGuitarProcessor::~StGuitarProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    removeListener (this);
    for (const auto& id : { ids::reverbHold, ids::gateListen }) apvts.removeParameterListener (id, this);
    apvts.state.removeListener (this);
    unregisterInstance();
}

bool StGuitarProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return out == stereo && (in == mono || in == stereo);
}

double StGuitarProcessor::getTailLengthSeconds() const
{
    // what rings one after the other: the slowest decides, and the others hold it up a little (in the square: two that are
    // equally slow need 1.3 times as long as one)
    const auto s = readSettings();
    double squares = 0.0;
    auto rings = [&squares] (double seconds) { squares += seconds * seconds; };
    if (s.amp.power && s.amp.model == AmpModel::glass && s.amp.glass.reverb > 0.0f) rings (Spring::decaySeconds);
    if (s.cab.plays())
    {
        double response = 0.0, room = 0.0;
        for (size_t side = 0; side < s.cab.mics.size(); ++side)
        {
            const auto& m = s.cab.mics[side];
            if (! m.on) continue;
            response = juce::jmax (response, CabDesign::responseSeconds, (double) irSeconds[side].load (std::memory_order_relaxed));
            if (m.roomOn) room = Room::decaySeconds;
        }
        rings (response + room);
    }
    const auto rack = RackOrder::unpack (s.rack);
    if (s.rackOn && s.delay.on && s.delay.mix > 0.0f && rack.contains (RackId::delay)) rings (Delay::tailSeconds (s.delay));
    if (s.rackOn && s.reverb.on && s.reverb.mix > 0.0f && rack.contains (RackId::reverb))
        rings (isTailHeld() ? std::numeric_limits<double>::infinity() : Reverb::tailSeconds (s.reverb));
    return juce::jmax (0.3, std::sqrt (squares));
}

//==============================================================================
void StGuitarProcessor::beginUndoStep (const juce::String& name)
{
    apvts.copyState();
    undoManager.beginNewTransaction (name);
}

/** What a click, a menu or a turn of the wheel has set belongs to the history at once: undo may follow right after it. */
void StGuitarProcessor::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int)
{
    if (juce::MessageManager::existsAndIsCurrentThread()) apvts.copyState();
}

//==============================================================================
juce::ValueTree StGuitarProcessor::chainTree()
{
    auto t = apvts.state.getChildWithName (chainType);
    if (! t.isValid())
    {
        t = juce::ValueTree (chainType);
        t.setProperty (pedalsProperty, defaultBoard, nullptr);
        t.setProperty (rackProperty, defaultRack, nullptr);
        apvts.state.appendChild (t, nullptr);
    }
    return t;
}

void StGuitarProcessor::setBoard (const BoardOrder& order, const juce::String& undoName)
{
    if (order == getBoard()) return;
    beginUndoStep (undoName);
    chainTree().setProperty (pedalsProperty, toText (order), &undoManager);
}

void StGuitarProcessor::setRack (const RackOrder& order, const juce::String& undoName)
{
    if (order == getRack()) return;
    beginUndoStep (undoName);
    chainTree().setProperty (rackProperty, toText (order), &undoManager);
}

void StGuitarProcessor::syncChain (const juce::ValueTree& state)
{
    const auto t = state.getChildWithName (chainType);
    const auto pedals = t.isValid() && t.hasProperty (pedalsProperty) ? t[pedalsProperty].toString() : defaultBoard;
    const auto rack = t.isValid() && t.hasProperty (rackProperty) ? t[rackProperty].toString() : defaultRack;
    boardCode.store (boardFromText (pedals).pack(), std::memory_order_relaxed);
    rackCode.store (rackFromText (rack).pack(), std::memory_order_relaxed);
}

juce::ValueTree StGuitarProcessor::irTree (const juce::ValueTree& state, int side)
{
    const auto irs = state.getChildWithName (irsType);
    for (auto c : irs)
        if (c.hasType (irType) && (int) c[irSide] == side) return c;
    return {};
}

bool StGuitarProcessor::hasImpulseResponse (int side) const { return irTree (apvts.state, side).isValid(); }
juce::String StGuitarProcessor::getImpulseResponseName (int side) const { return irTree (apvts.state, side)[irName].toString(); }

juce::Result StGuitarProcessor::loadImpulseResponse (int side, const juce::File& file, bool ownUndoStep)
{
    auto refused = [&file] (const juce::String& why) { return juce::Result::fail (file.getFileName().quoted() + " " + why); };
    if (! file.existsAsFile()) return refused ("isn't there any more");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    const juce::String damaged = "can't be read: it is damaged, or no wav or aiff file of up to 32 bits";
    if (reader == nullptr || reader->numChannels == 0 || reader->lengthInSamples <= 0 || reader->bitsPerSample > 32
        || ! (reader->sampleRate >= 8000.0 && reader->sampleRate <= 768000.0))
        return refused (damaged);
    const double rate = reader->sampleRate;
    constexpr double longest = 30.0;                            // seconds; what is longer is a recording
    if ((double) reader->lengthInSamples > longest * rate) return refused ("is too long for an impulse response");

    const int total = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> buffer ((int) juce::jmin (2u, reader->numChannels), total);
    if (! reader->read (&buffer, 0, total, 0, true, true)) return refused (damaged);
    const int channels = buffer.getNumChannels();
    std::vector<float> sound ((size_t) total, 0.0f);
    std::array<double, 2> energy {};
    double mixed = 0.0;
    for (int i = 0; i < total; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            float& v = buffer.getWritePointer (c)[i];
            if (! std::isfinite (v)) v = 0.0f;
            sound[(size_t) i] += v / (float) channels;
            energy[(size_t) c] += (double) v * v;
        }
        mixed += (double) sound[(size_t) i] * sound[(size_t) i];
    }
    // two channels that take each other away (one the wrong way round) would leave a thin rest: the louder one plays then
    if (channels == 2 && mixed < 0.05 * (energy[0] + energy[1]))
        std::copy_n (buffer.getReadPointer (energy[0] >= energy[1] ? 0 : 1), total, sound.begin());

    float peak = 0.0f;
    for (float v : sound) peak = juce::jmax (peak, std::abs (v));
    if (peak < 1.0e-6f) return refused ("has no sound in it");
    auto above = [peak] (float part) { return [least = peak * part] (float v) { return std::abs (v) >= least; }; };

    // silence before and after doesn't count to the second there is room for; what goes on after it fades out
    const auto starts = (int) (std::find_if (sound.begin(), sound.end(), above (1.0e-3f)) - sound.begin()) - juce::roundToInt (0.01 * rate);
    sound.erase (sound.begin(), sound.begin() + juce::jmax (0, starts));
    sound.erase (std::find_if (sound.rbegin(), sound.rend(), above (1.0e-5f)).base(), sound.end());
    if (const auto room = (size_t) std::ceil (rate * limits::maxIrSeconds); sound.size() > room)
    {
        sound.resize (room);
        const int fade = juce::roundToInt (0.1 * rate);
        for (int i = 0; i < fade; ++i)
            sound[room - 1 - (size_t) i] *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fade);
    }
    setImpulseResponse (side, file.getFileNameWithoutExtension(), rate, sound, ownUndoStep);
    return juce::Result::ok();
}

void StGuitarProcessor::setImpulseResponse (int side, const juce::String& name, double sampleRate, const std::vector<float>& samples, bool ownUndoStep)
{
    side = juce::jlimit (0, limits::numSides - 1, side);
    const size_t length = juce::jmin (samples.size(), (size_t) std::ceil (sampleRate * limits::maxIrSeconds));
    juce::MemoryBlock data (samples.data(), length * sizeof (float));
    if (ownUndoStep) beginUndoStep ("Impulse response");
    auto irs = apvts.state.getChildWithName (irsType);
    if (! irs.isValid())
    {
        irs = juce::ValueTree (irsType);
        apvts.state.appendChild (irs, &undoManager);
    }
    if (auto old = irTree (apvts.state, side); old.isValid()) irs.removeChild (old, &undoManager);
    juce::ValueTree ir (irType);
    ir.setProperty (irSide, side, nullptr);
    ir.setProperty (irName, name, nullptr);
    ir.setProperty (irRate, sampleRate, nullptr);
    ir.setProperty (irSamples, data.toBase64Encoding(), nullptr);
    irs.appendChild (ir, &undoManager);
}

void StGuitarProcessor::clearImpulseResponse (int side, bool ownUndoStep)
{
    auto old = irTree (apvts.state, side);
    if (! old.isValid()) return;
    if (ownUndoStep) beginUndoStep ("Impulse response");
    old.getParent().removeChild (old, &undoManager);
}

void StGuitarProcessor::syncImpulseResponses (const juce::ValueTree& state)
{
    const juce::ScopedLock sl (irLock);
    for (int side = 0; side < limits::numSides; ++side)
    {
        const auto t = irTree (state, side);
        const auto& text = t[irSamples].toString();
        const auto key = t.isValid() ? t[irName].toString() + "|" + t[irRate].toString() + "|" + juce::String (text.length()) + "|" + juce::String (text.hashCode64())
                                     : juce::String();
        if (key == irKeys[(size_t) side]) continue;
        irKeys[(size_t) side] = key;
        irSeconds[(size_t) side].store (0.0f);
        if (! t.isValid()) { engine.cab.setImpulseResponse (side, nullptr); continue; }

        juce::MemoryBlock data;
        auto ir = std::make_shared<ImpulseResponse>();
        ir->name = t[irName].toString();
        const double saved = t.getProperty (irRate, 48000.0);
        ir->sampleRate = juce::jlimit (8000.0, 768000.0, std::isfinite (saved) ? saved : 48000.0);
        // (the text begins with the number of bytes, and is taken at its word: no more than fit into it)
        if (const auto bytes = text.getLargeIntValue(); bytes >= 0 && bytes <= (juce::int64) text.length() * 6 / 8 && data.fromBase64Encoding (text))
        {
            ir->samples.resize (data.getSize() / sizeof (float));
            std::memcpy (ir->samples.data(), data.getData(), ir->samples.size() * sizeof (float));
            for (auto& v : ir->samples) if (! (std::abs (v) < 1.0e12f)) v = 0.0f;       // (above that its loudness can't be worked out)
        }
        irSeconds[(size_t) side].store ((float) ((double) ir->samples.size() / ir->sampleRate));
        engine.cab.setImpulseResponse (side, std::move (ir));
    }
}

void StGuitarProcessor::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& property)
{
    // what the host automates gets into the history, too: Hold stays as it is now
    if (property == valueProperty && undoManager.isPerformingUndoRedo() && t[idProperty].toString() == ids::reverbHold) t.setProperty (valueProperty, holdNow.load(), nullptr);
    treeChanged (t);
}

void StGuitarProcessor::treeChanged (const juce::ValueTree& part)
{
    const bool chain = part.hasType (chainType), irs = part.hasType (irsType) || part.hasType (irType);
    syncWithTrees (chain, irs);
    if ((chain || irs) && ! restoring.load()) edited.store (true);
}

void StGuitarProcessor::valueTreeRedirected (juce::ValueTree&)
{
    if (! restoring.load())
    {
        // (Init is the shell's, and all instances share it: it can't carry the mark itself)
        const auto& all = presets.getPresets();
        const int now = apvts.state.getProperty ("stPresetIndex", -1);
        if (juce::isPositiveAndBelow (now, (int) all.size()) && all[(size_t) now].isFactory) markGains (apvts.state);
        sessionCounts();
        edited.store (true);
    }
    syncWithTrees();
}

void StGuitarProcessor::sessionCounts()
{
    const juce::ScopedLock sl (sessionLock);
    if (waiting != nullptr) waiting->mixed.store (true);
}

void StGuitarProcessor::syncWithTrees (bool chain, bool irs)
{
    // (each under a lock that a newer session needs before it can give its own to the sound: it always comes after this)
    if (chain)
    {
        const juce::ScopedLock sl (sessionLock);
        if (treesAreUpToDate()) syncChain (apvts.state);
    }
    if (irs)
    {
        const juce::ScopedLock sl (irLock);
        if (treesAreUpToDate()) syncImpulseResponses (apvts.state);
    }
}

/** What the host can't see in the parameters, so that it asks to save the project: not while it restores one itself, and
    several changes at once are told once. */
void StGuitarProcessor::tellHost()
{
    const bool preset = presetLoaded.exchange (false);
    if (! edited.exchange (false) && ! preset) return;
    // (the latency hasn't changed, but one kind of host only looks at the state again when it is named)
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true).withLatencyChanged (true).withProgramChanged (preset));
}

//==============================================================================
void StGuitarProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (juce::MessageManager::existsAndIsCurrentThread()) takeSession();
    if (const auto session = waitingSession(); session != nullptr)
    {
        copyXmlToBinary (*session, dest);
        return;
    }
    ProcessorBase::getStateInformation (dest);
}

void StGuitarProcessor::addToSession (juce::ValueTree& window) const
{
    window.setProperty (gateProfile, engine.gate.getProfile(), nullptr);
}

void StGuitarProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("STPluginState")) return;
    auto session = std::make_shared<Session>();
    if (auto* saved = xml->getChildByName (stateType))
    {
        auto& state = session->state = juce::ValueTree::fromXml (*saved);
        rescaleOldGains (state, state);
        markGains (state);
        fillIn (state, state, true);
        repair (state);
        turnOldPhasesBack (state);
        for (const auto& id : { ids::gateListen, ids::reverbHold }) setIn (state, id, 0.0f);    // they belong to an open panel and to a moment, not to a session
        xml->removeChildElement (saved, true);
    }
    const auto* window = xml->getChildByName (uiState.getType());
    const auto profile = window != nullptr ? window->getStringAttribute (gateProfile) : juce::String();
    session->window = std::move (xml);

    const bool here = juce::MessageManager::existsAndIsCurrentThread();
    {
        const juce::ScopedLock sl (sessionLock);
        ++giving;
        // what the message thread is taking just now would come in between: a moment's wait, and an end to it should that thread wait for this one
        for (int ms = 0; taken != nullptr && ! here && ms < 100; ++ms)
        {
            const juce::ScopedUnlock su (sessionLock);
            juce::Thread::sleep (1);
        }
        session->mixed = giving > 1 || taken != nullptr;
        waiting = session;
        engine.gate.setProfile (profile);
    }
    if (session->state.isValid())
    {
        for (const auto& child : session->state)
            if (auto* p = parameterOf (child))
                if (const float to = p->convertTo0to1 (child[valueProperty]); ! juce::approximatelyEqual (p->getValue(), to)) p->setValueNotifyingHost (to);
        syncChain (session->state);
        syncImpulseResponses (session->state);
    }
    {
        const juce::ScopedLock sl (sessionLock);
        --giving;
    }
    triggerAsyncUpdate();
    if (here) takeSession();
}

std::unique_ptr<juce::XmlElement> StGuitarProcessor::waitingSession() const
{
    std::shared_ptr<const Session> session;
    bool heard = false;
    {
        const juce::ScopedLock sl (sessionLock);
        session = waiting;
        heard = giving == 0;
    }
    if (session == nullptr) return nullptr;
    auto xml = std::make_unique<juce::XmlElement> (*session->window);
    if (session->state.isValid())
    {
        auto state = session->state.createCopy();
        if (heard && ! session->mixed) keepCurrentValues (state);
        xml->addChildElement (state.createXml().release());
    }
    if (auto* window = xml->getChildByName (uiState.getType())) window->setAttribute (gateProfile, engine.gate.getProfile());
    return xml;
}

void StGuitarProcessor::takeSession()
{
    std::shared_ptr<const Session> session;
    {
        const juce::ScopedLock sl (sessionLock);
        if (waiting == nullptr || giving > 0 || taken != nullptr) return;       // (who is giving one asks again when it is done)
        session = taken = waiting;
    }
    juce::MemoryBlock window;
    copyXmlToBinary (*session->window, window);
    restoring.store (true);
    if (session->state.isValid())
    {
        auto state = session->state.createCopy();
        if (! session->mixed) keepCurrentValues (state);        // (right before they are set, for the host may be automating)
        apvts.replaceState (state);
    }
    ProcessorBase::setStateInformation (window.getData(), (int) window.getSize());
    edited.store (false);
    presetLoaded.store (false);
    restoring.store (false);
    {
        const juce::ScopedLock sl (sessionLock);
        if (waiting == taken) waiting = nullptr;
        taken = nullptr;
    }
    applyPendingChanges();
}

bool StGuitarProcessor::treesAreUpToDate() const
{
    const juce::ScopedLock sl (sessionLock);
    return waiting == nullptr || waiting == taken;
}

void StGuitarProcessor::stateRestored()
{
    repair (apvts.state);                          // presets, too, are files that can be broken
    turnOldPhasesBack (apvts.state);
    markGains (apvts.state);
    syncWithTrees();
    applyPendingChanges();
}

//==============================================================================
void StGuitarProcessor::setIn (juce::ValueTree state, const juce::String& id, float value)
{
    auto child = state.getChildWithProperty (idProperty, id);
    if (! child.isValid())
    {
        child = juce::ValueTree (paramType);
        child.setProperty (idProperty, id, nullptr);
        child.setProperty (valueProperty, value, nullptr);
        state.appendChild (child, nullptr);
    }
    else child.setProperty (valueProperty, value, nullptr);
}

juce::RangedAudioParameter* StGuitarProcessor::parameterOf (const juce::ValueTree& child) const
{
    return child.hasType (paramType) ? apvts.getParameter (child[idProperty].toString()) : nullptr;
}

void StGuitarProcessor::repair (juce::ValueTree state) const
{
    for (auto child : state)
        if (const auto* p = parameterOf (child))
            if (! child.hasProperty (valueProperty) || ! std::isfinite (p->convertTo0to1 (child[valueProperty])))
                child.setProperty (valueProperty, p->convertFrom0to1 (p->getDefaultValue()), nullptr);
}

void StGuitarProcessor::keepCurrentValues (juce::ValueTree state) const
{
    for (auto child : state)
        if (const auto* p = parameterOf (child))
            if (std::abs (p->convertTo0to1 (child[valueProperty]) - p->getValue()) > 1.0e-6f)
                child.setProperty (valueProperty, p->convertFrom0to1 (p->getValue()), nullptr);
}

/** Until the cab lined its mics up, Phase was there (and on in the presets) against the later mic's delay. Without that delay it
    would take the lows away, so what was saved back then starts with it off; what is saved since keeps it as it is. */
void StGuitarProcessor::turnOldPhasesBack (juce::ValueTree state)
{
    static const juce::Identifier type ("MICS"), aligned ("aligned");
    if (state.getChildWithName (type).isValid()) return;
    for (int side = 0; side < limits::numSides; ++side) setIn (state, ids::mic (side, "phase"), 0.0f);
    juce::ValueTree mark (type);
    mark.setProperty (aligned, true, nullptr);
    state.appendChild (mark, nullptr);
}

void StGuitarProcessor::rescaleOldGains (juce::ValueTree state, const juce::ValueTree& saved) const
{
    if (saved.getChildWithName (gainsType).isValid()) return;
    const auto was = [&saved] (const juce::String& id, float otherwise)
    {
        const auto child = saved.getChildWithProperty (idProperty, id);
        const float v = child.hasProperty (valueProperty) ? (float) child[valueProperty] : NAN;
        return std::isfinite (v) ? v : otherwise;
    };
    // (on the parameter's own steps: a value between them would be corrected later, and that could be undone)
    const auto put = [this, &state] (const juce::String& id, float v)
    {
        const auto* p = apvts.getParameter (id);
        setIn (state, id, p->convertFrom0to1 (p->convertTo0to1 (v)));
    };
    const auto now = Amp::fromBarePot ({ was (ids::ampGain, 7.2f), was (ids::ampMaster, 4.5f) }, was (ids::ampBright, 0.0f) > 0.5f, was (ids::ampCrunch, 0.0f) > 0.5f);
    put (ids::ampGain, now.gain);
    put (ids::ampMaster, now.master);
    put (ids::reaperDrive, Reaper::fromWiderDrive (was (ids::reaperDrive, 5.0f)));
}

void StGuitarProcessor::fillIn (juce::ValueTree state, const juce::ValueTree& saved, bool isSession) const
{
    // The others have a default that changes nothing. (The Doubler is another one now: its old sound can't be had.)
    const std::pair<const juce::String&, float> asItWas[] { { ids::delayMod, 0.0f },                                        // the repeats stood still
                                                            { ids::inputChannel, (float) InputChannel::stereo } };          // the input went in as it came
    std::set<juce::String> known;
    for (const auto& child : saved) if (child.hasType (paramType)) known.insert (child[idProperty].toString());
    const auto ofTheSession = getSessionParameters();
    for (auto* parameter : getParameters())
    {
        const auto* p = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        if (p == nullptr || known.count (p->paramID) > 0 || (! isSession && ofTheSession.contains (p->paramID))) continue;
        const auto old = std::find_if (std::begin (asItWas), std::end (asItWas), [p] (const auto& a) { return a.first == p->paramID; });
        setIn (state, p->paramID, old != std::end (asItWas) ? old->second : p->convertFrom0to1 (p->getDefaultValue()));
    }
}

/** The user's own presets, from before a parameter existed or had today's scale. What is put right goes in all at once: a host
    that saves on another thread meanwhile gets the preset as it was or as it is now. */
bool StGuitarProcessor::openOldPreset()
{
    const auto& all = presets.getPresets();
    const int now = presets.getCurrentIndex();
    auto state = apvts.copyState();
    auto saved = state;                                             // (one from another folder isn't in the list)
    if (juce::isPositiveAndBelow (now, (int) all.size()))
    {
        if (all[(size_t) now].isFactory) return false;
        if (const auto xml = juce::XmlDocument::parse (all[(size_t) now].file); xml != nullptr && xml->getFirstChildElement() != nullptr)
            saved = juce::ValueTree::fromXml (*xml->getFirstChildElement());
    }
    saved = saved.createCopy();
    rescaleOldGains (state, saved);
    markGains (state);
    fillIn (state, saved, false);
    if (! state.isEquivalentTo (apvts.state)) apvts.replaceState (state);
    return true;
}

//==============================================================================
bool StGuitarProcessor::canHoldTail() const noexcept
{
    return refs.rackOn.getBool() && refs.revOn.getBool() && Reverb::canHold (pick<ReverbType> (refs.revType, (int) ReverbType::count))
        && RackOrder::unpack (rackCode.load (std::memory_order_relaxed)).contains (RackId::reverb);
}

bool StGuitarProcessor::isTailHeld() const noexcept { return refs.revHold.getBool() && engine.reverb.isHolding() && canHoldTail(); }

bool StGuitarProcessor::holdAfresh() noexcept
{
    if (! refs.revHold.getBool() || isTailHeld()) return false;
    engine.reverb.press();
    return true;
}

void StGuitarProcessor::letGoOfHold()
{
    // Once, at the moment it can't hold any more: switched on again by the host after that, it stays. In a render the engine alone
    // lets go: this timer runs at another speed there.
    const bool can = canHoldTail(), could = couldHold.exchange (can);
    if (could && ! can && refs.revHold.getBool() && ! isNonRealtime()) param (ids::reverbHold).setValueNotifyingHost (0.0f);
}

/** Hold's and Delta's changes go into the state before the state's own timer would write them into the undo history: they
    belong to a moment and to an open panel, and undo brings back neither. */
void StGuitarProcessor::parameterChanged (const juce::String& id, float value)
{
    const bool here = juce::MessageManager::existsAndIsCurrentThread();
    if (id == ids::reverbHold && (! here || ! undoManager.isPerformingUndoRedo())) holdNow.store (value);
    if (here) setIn (apvts.state, id, value);
}

//==============================================================================
bool StGuitarProcessor::audioRuns() const noexcept
{
    return prepared.load() && audioThread.load() != nullptr && audioThread.load() != juce::Thread::getCurrentThreadId()
        && juce::Time::getMillisecondCounter() - blockAt.load() < (uint32_t) (200 + 2 * blockMs.load());
}

void StGuitarProcessor::applyPendingChanges()
{
    const bool plays = ! isNonRealtime() && audioRuns();
    bool needed = false;
    {
        const juce::ScopedLock sl (configLock);
        if (! prepared.load()) return;
        const auto settings = readSettings();
        needed = engine.needsChange (settings);
        if (needed && plays && ! engine.askForChange (settings)) return;        // the timer comes back
    }
    if (needed && plays)
    {
        const auto end = juce::Time::getMillisecondCounter() + (uint32_t) (30 + 2 * blockMs.load());
        while (! engine.isFreeToChange() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (1);
        if (! engine.isFreeToChange() && engine.takeBackChange()) return;       // the audio has just stopped: likewise
        const juce::ScopedLock sl (configLock);
        if (engine.isFreeToChange()) engine.change (readSettings());            // (not when the host has prepared it anew meanwhile)
    }
    else if (needed)
    {
        // nobody plays, or a render that is between two blocks; one that is in the middle of a block changes it itself with the next.
        // Who starts just now waits these few milliseconds, and loses nothing
        const juce::ScopedTryLock audio (getCallbackLock());
        if (! audio.isLocked()) return;
        const juce::ScopedLock sl (configLock);
        if (const auto settings = readSettings(); engine.needsChange (settings)) engine.change (settings);
    }
    if (const int latency = engine.getLatencySamples(); latency != getLatencySamples()) setLatencySamples (latency);
}

//==============================================================================
BandParams StGuitarProcessor::readBand (int b) const noexcept
{
    const auto& r = refs.bands[(size_t) juce::jlimit (0, limits::numBands - 1, b)];
    BandParams p;
    p.used = r.used.getBool();
    p.on = r.on.getBool();
    p.shape = pick<Shape> (r.shape, shapeNames.size());
    p.freq = r.freq.get();
    p.gain = r.gain.get();
    p.q = r.q.get();
    p.slope = juce::jlimit (0, slopeNames.size() - 1, r.slope.getInt());
    p.place = pick<Placement> (r.place, placementNames.size());
    p.depth = r.depth.get();
    p.dynOn = r.dynOn.getBool();
    p.dynRange = r.dynRange.get();
    p.dynAuto = r.dynAuto.getBool();
    p.threshold = r.dynThresh.get();
    p.attackMs = r.dynAttack.get();
    p.releaseMs = r.dynRelease.get();
    p.spectral = r.dynSpectral.getBool();
    p.density = r.dynDensity.get();
    p.tilt = r.dynTilt.getBool();
    return p;
}

MicParams StGuitarProcessor::readMic (int side) const noexcept
{
    const auto& r = refs.mics[(size_t) juce::jlimit (0, limits::numSides - 1, side)];
    MicParams m;
    m.on = r.on.getBool();
    m.model = pick<MicModel> (r.model, (int) MicModel::count);
    m.cab = pick<CabModel> (r.cab, (int) CabModel::count);
    m.speaker = juce::jlimit (0, limits::numSpeakers - 1, r.speaker.getInt());
    m.position = r.pos.get();
    m.distanceCm = r.dist.get();
    m.levelDb = r.level.get();
    m.pan = r.pan.get() * 0.01f;
    m.roomDb = r.room.get();
    m.roomOn = m.roomDb > limits::roomOffDb + 0.05f;
    m.phase = r.phase.getBool();
    return m;
}

EngineSettings StGuitarProcessor::readSettings() const noexcept
{
    EngineSettings s;
    const auto pct = [] (const st::params::Ref& r) { return r.get() * 0.01f; };

    s.inputDb = refs.inGain.get();
    s.outputDb = refs.outGain.get();
    s.bypass = refs.bypass.getBool();
    s.input = pick<InputChannel> (refs.inChannel, (int) InputChannel::count);
    s.oversampling = juce::jlimit (0, kMaxOversamplingIndex, refs.os.getInt());
    s.board = boardCode.load (std::memory_order_relaxed);
    s.rack = rackCode.load (std::memory_order_relaxed);

    s.pedalsOn = refs.pedalsOn.getBool();
    s.rackOn = refs.rackOn.getBool();
    s.cab.on = refs.cabOn.getBool();

    s.gate.on = refs.gateOn.getBool();
    s.gate.thresholdDb = refs.gateThr.get();
    s.gate.strength = pct (refs.gateStr);
    s.gate.releaseMs = refs.gateRel.get();
    s.gate.listen = refs.gateListen.getBool();

    s.drive.on = refs.drvOn.getBool();
    s.drive.drive = refs.drvDrive.get();
    s.drive.tone = refs.drvTone.get();
    s.drive.level = refs.drvLevel.get();

    s.growl.on = refs.grlOn.getBool();
    s.growl.amount = refs.grlAmount.get();
    s.growl.level = refs.grlLevel.get();
    s.squeeze.on = refs.sqzOn.getBool();
    s.squeeze.input = refs.sqzInput.get();
    s.squeeze.output = refs.sqzOutput.get();
    s.squeeze.dry = refs.sqzDry.get();
    s.squeeze.ratio = refs.sqzRatio.get();
    s.squeeze.attackMs = refs.sqzAttack.get();
    s.squeeze.releaseMs = refs.sqzRelease.get();
    s.soft.on = refs.sftOn.getBool();
    s.soft.gain = refs.sftGain.get();
    s.soft.tone = refs.sftTone.get();
    s.soft.volume = refs.sftVolume.get();
    s.phaser.on = refs.phsOn.getBool();
    s.phaser.speed = refs.phsSpeed.get();
    s.phaser.feedback = refs.phsFb.getBool();
    s.chug.on = refs.chgOn.getBool();
    s.chug.amount = refs.chgAmount.get();
    s.chug.frequency = refs.chgFreq.get();
    s.transpose.on = refs.trnOn.getBool();
    s.transpose.semitones = refs.trnSemi.get();
    s.thicken.on = refs.thkOn.getBool();
    s.thicken.amount = refs.thkAmount.get();
    s.thicken.highCut = refs.thkCut.get();
    s.bend.on = refs.bndOn.getBool();
    s.bend.range = refs.bndRange.get();
    s.bend.position = pct (refs.bndPos);

    s.amp.model = pick<AmpModel> (refs.ampModel, (int) AmpModel::count);
    s.amp.power = refs.ampPower.getBool();
    s.cab.head = s.amp.power ? s.amp.model : AmpModel::count;
    s.amp.standby = refs.ampStandby.getBool();
    s.amp.input = pick<AmpInput> (refs.ampInput, 2);
    s.amp.gain = refs.ampGain.get();
    s.amp.bright = refs.ampBright.getBool();
    s.amp.crunch = refs.ampCrunch.getBool();
    s.amp.low = refs.ampLow.get();
    s.amp.mid = refs.ampMid.get();
    s.amp.high = refs.ampHigh.get();
    s.amp.presence = refs.ampPresence.get();
    s.amp.resonance = refs.ampResonance.get();
    s.amp.master = refs.ampMaster.get();
    s.amp.reaper.drive = refs.reaperDrive.get();
    s.amp.reaper.low = refs.reaperLow.get();
    s.amp.reaper.mid = refs.reaperMid.get();
    s.amp.reaper.high = refs.reaperHigh.get();
    s.amp.reaper.presence = refs.reaperPresence.get();
    s.amp.reaper.volume = refs.reaperVolume.get();
    s.amp.chime = { refs.chimeNormal.get(), refs.chimeBrilliant.get(), refs.chimeLow.get(), refs.chimeHigh.get(), refs.chimeCut.get(), refs.chimeVolume.get() };
    s.amp.glass = { refs.glassGain.get(), refs.glassLow.get(), refs.glassMid.get(), refs.glassHigh.get(), refs.glassReverb.get(), refs.glassSpeed.get(),
                    refs.glassDepth.get(), refs.glassVolume.get(), refs.glassBright.getBool() };
    s.amp.brit = { pick<AmpInput> (refs.britInput, 2), refs.britGain.get(), refs.britLow.get(), refs.britMid.get(), refs.britHigh.get(),
                   refs.britPresence.get(), refs.britMaster.get() };

    for (int side = 0; side < limits::numSides; ++side) s.cab.mics[(size_t) side] = readMic (side);

    s.eq.on = refs.eqOn.getBool();
    for (int b = 0; b < limits::numBands; ++b) s.eq.bands[(size_t) b] = readBand (b);

    s.doubler.on = refs.dblOn.getBool();
    s.doubler.timeMs = refs.dblTime.get();
    s.doubler.width = pct (refs.dblWidth);
    s.doubler.loose = pct (refs.dblLoose);

    s.comp.on = refs.cmpOn.getBool();
    s.comp.thresholdDb = refs.cmpThr.get();
    s.comp.ratio = refs.cmpRatio.get();
    s.comp.attackMs = refs.cmpAttack.get();
    s.comp.releaseMs = refs.cmpRelease.get();
    s.comp.makeupDb = refs.cmpMakeup.get();
    s.comp.mix = pct (refs.cmpMix);

    s.delay.on = refs.dlyOn.getBool();
    s.delay.seconds = refs.dlyTime.get() * 0.001f;
    if (refs.dlySync.getBool())
    {
        const double quarter = 60.0 / juce::jlimit (20.0, 400.0, bpm.load (std::memory_order_relaxed));
        const auto& values = getNoteValues();
        double t = quarter * values[(size_t) juce::jlimit (0, (int) values.size() - 1, refs.dlyNote.getInt())].quarters;
        while (t > Delay::kMaxSeconds) t *= 0.5;          // stays musical
        s.delay.seconds = (float) t;
    }
    s.delay.feedback = pct (refs.dlyFb);
    s.delay.tone = refs.dlyTone.get();
    s.delay.mix = pct (refs.dlyMix);
    s.delay.pingPong = refs.dlyPp.getBool();
    s.delay.type = pick<DelayType> (refs.dlyType, (int) DelayType::count);
    s.delay.mod = refs.dlyMod.get();
    s.delay.duck = pct (refs.dlyDuck);

    s.reverb.on = refs.revOn.getBool();
    s.reverb.type = pick<ReverbType> (refs.revType, (int) ReverbType::count);
    s.reverb.preDelayMs = refs.revPre.get();
    s.reverb.size = refs.revSize.get();
    s.reverb.decaySeconds = refs.revDecay.get();
    s.reverb.damping = refs.revDamp.get();
    s.reverb.mix = pct (refs.revMix);
    s.reverb.mod = refs.revMod.get();
    s.reverb.duck = pct (refs.revDuck);
    s.reverb.hold = refs.revHold.getBool();
    s.reverb.low = refs.revLow.get();
    s.reverb.diffusion = refs.revDiffusion.get();
    s.reverb.shimmer = refs.revShimmer.get();
    s.reverb.dwell = refs.revDwell.get();

    s.chorus.on = refs.choOn.getBool();
    s.chorus.mode = pick<ChorusMode> (refs.choMode, (int) ChorusMode::count);
    s.chorus.rateHz = refs.choRate.get();
    s.chorus.depth = refs.choDepth.get();
    s.chorus.tone = refs.choTone.get();
    s.chorus.width = pct (refs.choWidth);
    s.chorus.mix = pct (refs.choMix);
    return s;
}

//==============================================================================
void StGuitarProcessor::prepareToPlay (double sampleRate, int)
{
    {
        const juce::ScopedLock sl (configLock);
        prepareShell (sampleRate);
        engine.prepare (sampleRate, readSettings());
        prepared.store (true, std::memory_order_release);
    }
    setLatencySamples (engine.getLatencySamples());
}

void StGuitarProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
    if (buffer.getNumChannels() == 0 || outs == 0) return;
    if (! prepared.load (std::memory_order_acquire) || ins == 0)    // some hosts ask for sound before they prepare
    {
        buffer.clear();
        return;
    }

    const bool offline = isNonRealtime();
    if (offline) applyPendingChanges();
    audioThread.store (juce::Thread::getCurrentThreadId(), std::memory_order_relaxed);
    blockAt.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    blockMs.store ((int) (1000.0 * total / getSampleRateOrDefault()), std::memory_order_relaxed);
    if (resetWanted.exchange (false, std::memory_order_acquire)) engine.reset();

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto b = position->getBpm(); b.hasValue() && *b > 0.0) bpm.store (*b, std::memory_order_relaxed);

    for (int start = 0; start < total; start += kMaxChunk)
    {
        const int n = juce::jmin (kMaxChunk, total - start);
        auto settings = readSettings();
        settings.ceiling = wrapperType == wrapperType_Standalone;  // a host has its own headroom: there the level is the player's
        if (offline)                                               // nobody listens in: no tuner, no Delta, no band alone
        {
            settings.offline = true;
            settings.gate.listen = settings.eq.aids = false;
        }
        float l[kMaxChunk], r[kMaxChunk];
        std::copy_n (buffer.getReadPointer (0, start), n, l);
        std::copy_n (buffer.getReadPointer (ins > 1 && buffer.getNumChannels() > 1 ? 1 : 0, start), n, r);   // mono in: both sides
        // a broken number from the host must not stay in the filters
        for (int i = 0; i < n; ++i)
        {
            l[i] = std::isfinite (l[i]) ? juce::jlimit (-64.0f, 64.0f, l[i]) : 0.0f;
            r[i] = std::isfinite (r[i]) ? juce::jlimit (-64.0f, 64.0f, r[i]) : 0.0f;
        }
        engine.process (l, r, n, settings);
        if (buffer.getNumChannels() > 1)
        {
            buffer.copyFrom (0, start, l, n);
            buffer.copyFrom (1, start, r, n);
        }
        else
        {
            for (int i = 0; i < n; ++i) l[i] = 0.5f * (l[i] + r[i]);
            buffer.copyFrom (0, start, l, n);
        }
    }
    outputMeter.push (buffer.getArrayOfReadPointers(), juce::jmin (2, outs, buffer.getNumChannels()), total);
}

//==============================================================================
juce::AudioProcessorEditor* StGuitarProcessor::createEditor() { return new StGuitarEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StGuitarProcessor(); }
