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
    b (os, ids::oversampling);      b (bypass, ids::bypass);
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
    b (revOn, ids::reverbOn);       b (revType, ids::reverbType);     b (revPre, ids::reverbPre);        b (revSize, ids::reverbSize);
    b (revDecay, ids::reverbDecay); b (revDamp, ids::reverbDamp);     b (revMix, ids::reverbMix);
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
    syncChain();
    syncImpulseResponses();
    presets.loadPreset (1);                        // a new instance starts on the first preset (Heavy Rhythm), not on Init
    startTimerHz (20);
}

StGuitarProcessor::~StGuitarProcessor()
{
    stopTimer();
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
    double tail = 0.3;                                         // the room
    if (refs.revOn.getBool()) tail += (double) refs.revDecay.get() * 1.5 + refs.revPre.get() * 0.001;
    if (refs.dlyOn.getBool()) tail += Delay::kMaxSeconds * 4.0;
    return tail;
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
    undoManager.beginNewTransaction (undoName);
    chainTree().setProperty (pedalsProperty, toText (order), &undoManager);
}

void StGuitarProcessor::setRack (const RackOrder& order, const juce::String& undoName)
{
    if (order == getRack()) return;
    undoManager.beginNewTransaction (undoName);
    chainTree().setProperty (rackProperty, toText (order), &undoManager);
}

void StGuitarProcessor::syncChain()
{
    const auto t = apvts.state.getChildWithName (chainType);
    const auto pedals = t.isValid() && t.hasProperty (pedalsProperty) ? t[pedalsProperty].toString() : defaultBoard;
    const auto rack = t.isValid() && t.hasProperty (rackProperty) ? t[rackProperty].toString() : defaultRack;
    boardCode.store (boardFromText (pedals).pack(), std::memory_order_relaxed);
    rackCode.store (rackFromText (rack).pack(), std::memory_order_relaxed);
}

juce::ValueTree StGuitarProcessor::irTree (int side) const
{
    const auto irs = apvts.state.getChildWithName (irsType);
    for (auto c : irs)
        if (c.hasType (irType) && (int) c[irSide] == side) return c;
    return {};
}

bool StGuitarProcessor::hasImpulseResponse (int side) const { return irTree (side).isValid(); }
juce::String StGuitarProcessor::getImpulseResponseName (int side) const { return irTree (side)[irName].toString(); }

bool StGuitarProcessor::loadImpulseResponse (int side, const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0 || reader->numChannels == 0) return false;
    const int length = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) std::ceil (reader->sampleRate * limits::maxIrSeconds));
    juce::AudioBuffer<float> buffer ((int) reader->numChannels, length);
    if (! reader->read (&buffer, 0, length, 0, true, true)) return false;
    std::vector<float> mono ((size_t) length, 0.0f);
    const float share = 1.0f / (float) buffer.getNumChannels();
    for (int c = 0; c < buffer.getNumChannels(); ++c)
        for (int i = 0; i < length; ++i)
        {
            const float v = buffer.getSample (c, i);
            mono[(size_t) i] += std::isfinite (v) ? v * share : 0.0f;
        }
    setImpulseResponse (side, file.getFileNameWithoutExtension(), reader->sampleRate, mono);
    return true;
}

void StGuitarProcessor::setImpulseResponse (int side, const juce::String& name, double sampleRate, const std::vector<float>& samples)
{
    side = juce::jlimit (0, limits::numSides - 1, side);
    const size_t length = juce::jmin (samples.size(), (size_t) std::ceil (sampleRate * limits::maxIrSeconds));
    juce::MemoryBlock data (samples.data(), length * sizeof (float));
    undoManager.beginNewTransaction ("Impulse response");
    auto irs = apvts.state.getChildWithName (irsType);
    if (! irs.isValid())
    {
        irs = juce::ValueTree (irsType);
        apvts.state.appendChild (irs, &undoManager);
    }
    if (auto old = irTree (side); old.isValid()) irs.removeChild (old, &undoManager);
    juce::ValueTree ir (irType);
    ir.setProperty (irSide, side, nullptr);
    ir.setProperty (irName, name, nullptr);
    ir.setProperty (irRate, sampleRate, nullptr);
    ir.setProperty (irSamples, data.toBase64Encoding(), nullptr);
    irs.appendChild (ir, &undoManager);
}

void StGuitarProcessor::clearImpulseResponse (int side, bool ownUndoStep)
{
    auto old = irTree (side);
    if (! old.isValid()) return;
    if (ownUndoStep) undoManager.beginNewTransaction ("Impulse response");
    old.getParent().removeChild (old, &undoManager);
}

void StGuitarProcessor::syncImpulseResponses()
{
    for (int side = 0; side < limits::numSides; ++side)
    {
        const auto t = irTree (side);
        const auto& text = t[irSamples].toString();
        const auto key = t.isValid() ? t[irName].toString() + "|" + t[irRate].toString() + "|" + juce::String (text.length()) + "|" + juce::String (text.hashCode64())
                                     : juce::String();
        if (key == irKeys[(size_t) side]) continue;
        irKeys[(size_t) side] = key;
        if (! t.isValid()) { engine.cab.setImpulseResponse (side, nullptr); continue; }

        juce::MemoryBlock data;
        auto ir = std::make_shared<ImpulseResponse>();
        ir->name = t[irName].toString();
        ir->sampleRate = juce::jlimit (8000.0, 768000.0, (double) t.getProperty (irRate, 48000.0));
        if (data.fromBase64Encoding (text))
        {
            ir->samples.resize (data.getSize() / sizeof (float));
            std::memcpy (ir->samples.data(), data.getData(), ir->samples.size() * sizeof (float));
            for (auto& v : ir->samples) if (! std::isfinite (v)) v = 0.0f;
        }
        engine.cab.setImpulseResponse (side, std::move (ir));
    }
}

void StGuitarProcessor::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&)
{
    if (t.hasType (chainType)) syncChain();
    else if (t.hasType (irType)) syncImpulseResponses();
}

void StGuitarProcessor::valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child)
{
    if (child.hasType (chainType)) syncChain();
    else if (child.hasType (irsType) || child.hasType (irType)) syncImpulseResponses();
}

void StGuitarProcessor::valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& child, int)
{
    if (child.hasType (chainType)) syncChain();
    else if (child.hasType (irsType) || child.hasType (irType)) syncImpulseResponses();
}

void StGuitarProcessor::valueTreeRedirected (juce::ValueTree&)
{
    syncChain();
    syncImpulseResponses();
}

//==============================================================================
void StGuitarProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    uiState.setProperty (gateProfile, engine.gate.getProfile(), nullptr);
    ProcessorBase::getStateInformation (dest);
}

void StGuitarProcessor::setStateInformation (const void* data, int size)
{
    ProcessorBase::setStateInformation (data, size);
    if (const auto profile = uiState.getProperty (gateProfile).toString(); profile.isNotEmpty()) engine.gate.setProfile (profile);
    // a host may restore a session and bounce right away, so nothing of this waits for the message loop
    repairParameters();
    turnOldPhasesBack();
    syncChain();
    syncImpulseResponses();
    if (juce::MessageManager::existsAndIsCurrentThread()) applyPendingChanges();
}

void StGuitarProcessor::stateRestored()
{
    repairParameters();                            // presets, too, are files that can be broken
    turnOldPhasesBack();
    syncChain();
    syncImpulseResponses();
    applyPendingChanges();
}

void StGuitarProcessor::repairParameters()
{
    for (auto* p : getParameters())
        if (! std::isfinite (p->getValue())) p->setValueNotifyingHost (p->getDefaultValue());
}

/** Until the cab lined its mics up, Phase was there (and on in the presets) against the later mic's delay. Without that delay it
    would take the lows away, so what was saved back then starts with it off; what is saved since keeps it as it is. */
void StGuitarProcessor::turnOldPhasesBack()
{
    static const juce::Identifier type ("MICS"), aligned ("aligned");
    if (apvts.state.getChildWithName (type).isValid()) return;
    for (int side = 0; side < limits::numSides; ++side)
        if (auto& p = param (ids::mic (side, "phase")); p.getValue() > 0.5f) p.setValueNotifyingHost (0.0f);
    juce::ValueTree mark (type);
    mark.setProperty (aligned, true, nullptr);
    apvts.state.appendChild (mark, nullptr);
}

void StGuitarProcessor::applyPendingChanges()
{
    int latency = 0;
    {
        const juce::ScopedLock sl (configLock);
        if (! prepared) return;
        const auto s = readSettings();
        const bool spectral = s.eq.needsSpectral();
        if (s.oversampling != engine.getOversampling() || spectral != engine.eq.isSpectral())
        {
            // new rates and buffers for the oversampled parts, or a new stage of the EQ: never while audio runs
            suspendProcessing (true);
            engine.setOversampling (s.oversampling);
            engine.setSpectral (spectral);
            suspendProcessing (false);
        }
        latency = engine.getLatencySamples();
    }
    if (latency != getLatencySamples()) setLatencySamples (latency);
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

    s.reverb.on = refs.revOn.getBool();
    s.reverb.type = pick<ReverbType> (refs.revType, reverbTypeNames.size());
    s.reverb.preDelayMs = refs.revPre.get();
    s.reverb.size = refs.revSize.get();
    s.reverb.decaySeconds = refs.revDecay.get();
    s.reverb.damping = refs.revDamp.get();
    s.reverb.mix = pct (refs.revMix);
    return s;
}

//==============================================================================
void StGuitarProcessor::prepareToPlay (double sampleRate, int)
{
    const juce::ScopedLock sl (configLock);
    prepareShell (sampleRate);
    engine.prepare (sampleRate, readSettings());
    prepared.store (true, std::memory_order_release);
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

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto b = position->getBpm(); b.hasValue() && *b > 0.0) bpm.store (*b, std::memory_order_relaxed);

    for (int start = 0; start < total; start += kMaxChunk)
    {
        const int n = juce::jmin (kMaxChunk, total - start);
        const auto settings = readSettings();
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
