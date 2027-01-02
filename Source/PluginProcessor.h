#pragma once
#include "Params.h"
#include "dsp/Engine.h"

/** ST Guitar. Everything that belongs to a preset lives in apvts.state: the parameters, the board and the rack (child CHAIN,
    properties `pedals` and `rack`) and the impulse responses loaded from files (child IRS, an IR child per side). The view and
    the EQ's chosen band live in uiState (ui/ViewState.h). */
class StGuitarProcessor : public st::ProcessorBase, private juce::Timer, private juce::ValueTree::Listener, private st::SessionListener,
                          private juce::AudioProcessorValueTreeState::Listener, private juce::AudioProcessorListener
{
public:
    StGuitarProcessor();
    ~StGuitarProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { reset(); }
    /** Any thread: all that rings is gone with the next block (hosts call this when they stop or jump). */
    void reset() override { resetWanted.store (true, std::memory_order_release); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    /** What plays rings on for so long after the last note (to about -60 dB), at least 0.3 s; infinite while the
        reverb holds a tail and while a delay sings by itself. Any thread. */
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

    /** Starts an undo step for something the plug-in does itself (a menu, a switch of the window, the board). Message thread.
        The parameters reach the undo history a moment late, or when a gesture ends: what is still on its way is written first, into
        the step it belongs to. */
    void beginUndoStep (const juce::String& name);

    // The board and the rack. Message thread; each change is one undo step.
    stg::BoardOrder getBoard() const noexcept { return stg::BoardOrder::unpack (boardCode.load (std::memory_order_relaxed)); }
    stg::RackOrder getRack() const noexcept { return stg::RackOrder::unpack (rackCode.load (std::memory_order_relaxed)); }
    void setBoard (const stg::BoardOrder&, const juce::String& undoName = "Pedal board");
    void setRack (const stg::RackOrder&, const juce::String& undoName = "Rack");

    // Impulse responses from files, per side (0 = left, 1 = right). Message thread; each change is one undo step.
    /** Reads a wav / aiff file into the state: a second from where its sound starts, channels mixed. What fails says why, in
        a sentence for the user, and leaves the side as it was. Without ownUndoStep it joins the step that is under way. */
    juce::Result loadImpulseResponse (int side, const juce::File&, bool ownUndoStep = true);
    /** Puts an impulse response into the state (what loadImpulseResponse does once the file is read). */
    void setImpulseResponse (int side, const juce::String& name, double sampleRate, const std::vector<float>& samples, bool ownUndoStep = true);
    void clearImpulseResponse (int side, bool ownUndoStep = true);
    bool hasImpulseResponse (int side) const;
    juce::String getImpulseResponseName (int side) const;

    // The reverb's Hold belongs to the moment, like a finger on a key: sessions, presets, A/B and undo never bring it back, and what
    // can't hold any more (a kind of space without it, the unit off or taken out) lets go of it, the parameter included. The host
    // may automate it, and is never argued with: what it switches on where nothing can be held stays on, and does nothing.
    /** The reverb plays, as a kind of space that has Hold. Any thread. */
    bool canHoldTail() const noexcept;
    /** A tail is held right now, which the parameter alone does not say. Any thread. */
    bool isTailHeld() const noexcept;
    /** For a press while the parameter is on: when nothing is held (nothing rang, or something has let go) it holds what rings now;
        false: a tail is held, or the parameter is off, and the press turns it over. */
    bool holdAfresh() noexcept;

    /** The gate's panel is open. Delta is only heard there: undo and redo leave it off while the panel is closed. Message thread. */
    bool gatePanelOpen = false;

    /** Applies a pending change of oversampling or of the EQ's spectral stage (normally done by a 20 Hz timer) and tells the
        host the latency. Message thread, which waits some milliseconds for the audio thread; or a rendering thread between two blocks. */
    void applyPendingChanges();

    // Hosts save and restore on any thread, and may render the moment a session is restored. So setStateInformation gives all of
    // it to the sound (the parameters, the board, the rack, the impulse responses, the gate's noise) before it returns, on
    // whatever thread. The trees follow as the shell does it (st::ProcessorBase).
    void setStateInformation (const void*, int) override;
    void prepareState (juce::ValueTree& state, const juce::ValueTree& saved, Origin) const override;
    void prepareWindow (juce::ValueTree& window) const override;
    void stateRestored() override;
    void addToSession (juce::ValueTree& window) const override;
    void takeFromSession (const juce::ValueTree& window) override;

    // Names in apvts.state
    static inline const juce::Identifier chainType { "CHAIN" }, pedalsProperty { "pedals" }, rackProperty { "rack" };
    static inline const juce::Identifier irsType { "IRS" }, irType { "IR" }, irSide { "side" }, irName { "name" }, irRate { "rate" }, irSamples { "samples" };
    static inline const juce::Identifier gateProfile { "gateProfile" };      // saved with uiState: the noise the gate has learned (the session's)

private:
    stg::Engine engine;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    struct Refs
    {
        using Ref = st::params::Ref;
        Ref inGain, gateOn, gateThr, gateStr, gateRel, gateListen, dblOn, dblTime, dblWidth, dblLoose, outGain, os, bypass, inChannel;
        Ref pedalsOn, cabOn, rackOn;
        Ref drvOn, drvDrive, drvTone, drvLevel;
        Ref grlOn, grlAmount, grlLevel, chgOn, chgAmount, chgFreq, trnOn, trnSemi, thkOn, thkAmount, thkCut, bndOn, bndRange, bndPos;
        Ref ampModel, ampPower, ampStandby, ampInput, ampGain, ampBright, ampCrunch, ampLow, ampMid, ampHigh, ampPresence, ampResonance, ampMaster;
        Ref reaperDrive, reaperLow, reaperMid, reaperHigh, reaperPresence, reaperVolume;
        Ref chimeNormal, chimeBrilliant, chimeLow, chimeHigh, chimeCut, chimeVolume;
        Ref glassGain, glassBright, glassLow, glassMid, glassHigh, glassReverb, glassSpeed, glassDepth, glassVolume;
        Ref britInput, britGain, britLow, britMid, britHigh, britPresence, britMaster;
        Ref sqzOn, sqzInput, sqzOutput, sqzRatio, sqzAttack, sqzRelease, sqzDry;
        Ref sftOn, sftGain, sftTone, sftVolume, phsOn, phsSpeed, phsFb;
        struct Mic { Ref on, model, cab, speaker, pos, dist, level, pan, room, phase; };
        std::array<Mic, stg::limits::numSides> mics;
        Ref eqOn;
        struct Band { Ref used, on, shape, freq, gain, q, slope, place, depth, dynOn, dynRange, dynAuto, dynThresh, dynAttack, dynRelease, dynSpectral, dynDensity, dynTilt; };
        std::array<Band, stg::limits::numBands> bands;
        Ref cmpOn, cmpThr, cmpRatio, cmpAttack, cmpRelease, cmpMakeup, cmpMix;
        Ref dlyOn, dlyTime, dlySync, dlyNote, dlyFb, dlyTone, dlyMix, dlyPp, dlyType, dlyMod, dlyDuck;
        Ref revOn, revType, revPre, revSize, revDecay, revDamp, revMix, revMod, revDuck, revHold, revLow, revDiffusion, revShimmer, revDwell;
        Ref choOn, choMode, choRate, choDepth, choTone, choWidth, choMix;
        void bind (juce::AudioProcessorValueTreeState&);
    } refs;

    std::atomic<uint64_t> boardCode { 0 }, rackCode { 0 };
    juce::CriticalSection chainLock;                           // while the sound is given the board and the rack
    juce::CriticalSection irLock;                              // for irKeys and what goes with them to the cab
    std::array<juce::String, stg::limits::numSides> irKeys;    // what the cab has been given, to skip decoding it again
    std::array<std::atomic<float>, stg::limits::numSides> irSeconds {};      // how long they are, for the tail
    // prepareToPlay against applyPendingChanges. Hosts prepare with the callback lock held: with this one held, never ask for that one.
    juce::CriticalSection configLock;
    std::atomic<bool> prepared { false }, resetWanted { false };
    std::atomic<double> bpm { 120.0 };
    // the last block, so that applyPendingChanges knows whether there is an audio thread to wait for
    std::atomic<juce::Thread::ThreadID> audioThread { nullptr };
    std::atomic<uint32_t> blockAt { 0 };
    std::atomic<int> blockMs { 0 };

    /** On the thread that restores: the board, the rack and the impulse responses of a session, before the trees have them. */
    void sessionArrived (const juce::ValueTree& state) override;
    /** Message thread: gives the sound the board and the rack, and the impulse responses, that are in the trees; but while a session
        waits, the sound keeps those of that one. */
    void syncWithTrees (bool chain = true, bool irs = true);

    // These work on any state: one of their own on any thread, or apvts.state on the message thread (its parameters follow).
    static inline const juce::Identifier paramType { "PARAM" }, idProperty { "id" }, valueProperty { "value" };
    /** The parameter whose value a child of the state holds, or null. */
    juce::RangedAudioParameter* parameterOf (const juce::ValueTree& child) const;
    static juce::ValueTree irTree (const juce::ValueTree& state, int side);
    void syncChain (const juce::ValueTree& state);
    void syncImpulseResponses (const juce::ValueTree& state);
    /** Sets a parameter (a plain value) and leaves no trace in the undo history. */
    static void setIn (juce::ValueTree state, const juce::String& id, float value);
    /** A value that can't be one becomes the default. */
    void repair (juce::ValueTree state) const;
    static void turnOldPhasesBack (juce::ValueTree state);
    /** Puts what was saved while Tight's Gain and the Reaper's Drive had other scales on today's, with the sound it had. */
    void rescaleOldGains (juce::ValueTree state, const juce::ValueTree& saved) const;
    /** What a session, a preset or Init still has of the bells that made up for the first cabs goes flat; what was set by hand stays. */
    void flattenOldEq (juce::ValueTree state) const;
    /** What was saved before a parameter existed: gives that the value that keeps the sound. */
    void fillIn (juce::ValueTree state, const juce::ValueTree& saved, bool isSession) const;

    juce::ValueTree chainTree();
    std::atomic<bool> couldHold { false };       // when the timer last looked
    std::atomic<float> holdNow { 0.0f };         // as set by anything but undo and redo
    void letGoOfHold();
    bool audioRuns() const noexcept;
    void timerCallback() override { applyPendingChanges(); letGoOfHold(); }

    void treeChanged (const juce::ValueTree& part);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override { treeChanged (child); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& child, int) override { treeChanged (child); }
    void valueTreeRedirected (juce::ValueTree&) override { syncWithTrees(); }
    void parameterChanged (const juce::String&, float) override;
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails&) override {}

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StGuitarProcessor)
};
