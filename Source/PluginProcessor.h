#pragma once
#include "Params.h"
#include "dsp/Engine.h"

/** ST Guitar. Everything that belongs to a preset lives in apvts.state: the parameters, the board and the rack (child CHAIN,
    properties `pedals` and `rack`) and the impulse responses loaded from files (child IRS, an IR child per side). The view and
    the EQ's chosen band live in uiState (ui/ViewState.h). */
class StGuitarProcessor : public st::ProcessorBase, private juce::Timer, private juce::ValueTree::Listener
{
public:
    StGuitarProcessor();
    ~StGuitarProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    double getTailLengthSeconds() const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    stg::Engine& getEngine() noexcept { return engine; }
    const stg::Engine& getEngine() const noexcept { return engine; }
    double getSampleRateOrDefault() const noexcept { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }
    double getBpm() const noexcept { return bpm.load (std::memory_order_relaxed); }

    /** The settings the parameters (and the board and rack) describe right now; the views use them too. Any thread. */
    stg::EngineSettings readSettings() const noexcept;
    stg::BandParams readBand (int band) const noexcept;
    stg::MicParams readMic (int side) const noexcept;

    // The board and the rack. Message thread; each change is one undo step.
    stg::BoardOrder getBoard() const noexcept { return stg::BoardOrder::unpack (boardCode.load (std::memory_order_relaxed)); }
    stg::RackOrder getRack() const noexcept { return stg::RackOrder::unpack (rackCode.load (std::memory_order_relaxed)); }
    void setBoard (const stg::BoardOrder&, const juce::String& undoName = "Pedal board");
    void setRack (const stg::RackOrder&, const juce::String& undoName = "Rack");

    // Impulse responses from files, per side (0 = left, 1 = right). Message thread; each change is one undo step.
    /** Reads a wav / aiff file (its first second, channels mixed) into the state; false if it can't be read. */
    bool loadImpulseResponse (int side, const juce::File&);
    /** Puts an impulse response into the state (what loadImpulseResponse does once the file is read). */
    void setImpulseResponse (int side, const juce::String& name, double sampleRate, const std::vector<float>& samples);
    void clearImpulseResponse (int side, bool ownUndoStep = true);
    bool hasImpulseResponse (int side) const;
    juce::String getImpulseResponseName (int side) const;

    /** Applies a pending change of oversampling or latency (normally done by a 20 Hz timer). Message thread. */
    void applyPendingChanges();
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void stateRestored() override;

    // Names in apvts.state
    static inline const juce::Identifier chainType { "CHAIN" }, pedalsProperty { "pedals" }, rackProperty { "rack" };
    static inline const juce::Identifier irsType { "IRS" }, irType { "IR" }, irSide { "side" }, irName { "name" }, irRate { "rate" }, irSamples { "samples" };
    static inline const juce::Identifier gateProfile { "gateProfile" };      // in uiState: the noise the gate has learned (the session's)

private:
    stg::Engine engine;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    struct Refs
    {
        using Ref = st::params::Ref;
        Ref inGain, gateOn, gateThr, gateStr, gateRel, gateListen, dblOn, dblTime, outGain, os, bypass;
        Ref pedalsOn, cabOn, rackOn;
        Ref drvOn, drvDrive, drvTone, drvLevel;
        Ref grlOn, grlAmount, grlLevel, chgOn, chgAmount, chgFreq, trnOn, trnSemi, thkOn, thkAmount, thkCut, bndOn, bndRange, bndPos;
        Ref ampModel, ampPower, ampStandby, ampInput, ampGain, ampBright, ampCrunch, ampLow, ampMid, ampHigh, ampPresence, ampResonance, ampMaster;
        Ref reaperDrive, reaperLow, reaperMid, reaperHigh, reaperPresence, reaperVolume;
        Ref chimeNormal, chimeBrilliant, chimeLow, chimeHigh, chimeCut, chimeVolume;
        Ref glassGain, glassBright, glassLow, glassMid, glassHigh, glassReverb, glassSpeed, glassDepth, glassVolume;
        Ref britInput, britGain, britLow, britMid, britHigh, britPresence, britMaster;
        Ref sqzOn, sqzInput, sqzOutput, sqzRatio, sqzAttack, sqzRelease, sqzDry;
        Ref sftOn, sftGain, sftTone, sftVolume;
        struct Mic { Ref on, model, cab, speaker, pos, dist, level, pan, room, phase; };
        std::array<Mic, stg::limits::numSides> mics;
        Ref eqOn;
        struct Band { Ref used, on, shape, freq, gain, q, slope, place, depth, dynOn, dynRange, dynAuto, dynThresh, dynAttack, dynRelease, dynSpectral, dynDensity, dynTilt; };
        std::array<Band, stg::limits::numBands> bands;
        Ref cmpOn, cmpThr, cmpRatio, cmpAttack, cmpRelease, cmpMakeup, cmpMix;
        Ref dlyOn, dlyTime, dlySync, dlyNote, dlyFb, dlyTone, dlyMix, dlyPp;
        Ref revOn, revType, revPre, revSize, revDecay, revDamp, revMix;
        void bind (juce::AudioProcessorValueTreeState&);
    } refs;

    std::atomic<uint32_t> boardCode { 0 }, rackCode { 0 };
    std::array<juce::String, stg::limits::numSides> irKeys;    // what the cab has been given, to skip decoding it again
    juce::CriticalSection configLock;                           // prepareToPlay against applyPendingChanges
    std::atomic<bool> prepared { false };
    std::atomic<double> bpm { 120.0 };

    juce::ValueTree chainTree();
    juce::ValueTree irTree (int side) const;
    void syncChain();
    void syncImpulseResponses();
    void repairParameters();
    void turnOldPhasesBack();
    void timerCallback() override { applyPendingChanges(); }

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeRedirected (juce::ValueTree&) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StGuitarProcessor)
};
