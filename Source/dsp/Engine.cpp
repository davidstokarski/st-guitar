#include "Engine.h"

namespace stg
{

using namespace st::dsp;

void Engine::prepare (double sampleRate, const EngineSettings& now)
{
    fs = sampleRate;
    osIndex = juce::jlimit (0, kMaxOversamplingIndex, now.oversampling);
    oversampler.prepare (fs, kMaxChunk, 2, kMaxOversamplingIndex);
    prepareOversampled();

    inputSide.prepare (fs);
    gateShadow.prepare (fs);
    ampShadow.prepare (fs);
    gate.prepare (fs);
    cab.prepare (fs, now.cab);                      // the responses for the settings it starts with, before the first chunk
    room.prepare (fs);
    eq.prepare (fs, now.eq.needsSpectral());
    doubler.prepare (fs);
    comp.prepare (fs);
    delay.prepare (fs);
    reverb.prepare (fs);
    chorus.prepare (fs);
    listener.prepare (fs);
    tuner.prepare (fs);

    for (auto* s : { &gateSwitch, &eqSwitch }) s->prepare (fs);
    cabSwitch.prepare (fs, 20.0);                   // as long as a mic side's own fade
    for (auto& s : rackSwitches) s.prepare (fs);
    dryDelay.prepare (2, oversampler.getLatencySamples (kMaxOversamplingIndex) + (int) std::ceil (fs * 0.25) + 8192);
    inputGain.prepare (fs, 20.0);
    outputGain.prepare (fs, 20.0);
    ceiling.prepare (fs);
    bypass.prepare (fs, 10.0);
    mute.prepare (fs, 10.0);

    board.code = now.board;
    rack.code = now.rack;
    takeBoard (now.board);
    takeRack (now.rack);
    handover.store ({});
    updateLatency();
    dryDelay.setDelay (getLatencySamples());
    reset();
}

void Engine::prepareOversampled()
{
    oversampler.setFactorIndex (osIndex);
    const int factor = 1 << osIndex;
    const double rate = fs * factor;
    const int most = kMaxChunk * factor;
    drive.prepare (rate, most);
    growl.prepare (rate, most);
    chug.prepare (rate, most);
    squeeze.prepare (rate, most);
    soft.prepare (rate, most);
    phaser.prepare (rate, most);
    transpose.prepare (rate, most);
    thicken.prepare (rate, most);
    bend.prepare (rate, most);
    amp.prepare (rate, most);
    ampSwitch.prepare (rate);
    for (auto& s : pedalSwitches) s.prepare (rate);
}

//==============================================================================
Engine::Handover Engine::differences (const EngineSettings& s, Turn turn) const noexcept
{
    return { turn, juce::jlimit (0, kMaxOversamplingIndex, s.oversampling) != osIndex, s.eq.needsSpectral() != eq.isSpectral() };
}

bool Engine::needsChange (const EngineSettings& s) const noexcept
{
    const auto now = handover.load (std::memory_order_acquire);
    const auto d = differences (s, now.turn);
    return d.amp || d.eq || now.turn == Turn::asked || now.turn == Turn::free;
}

bool Engine::askForChange (const EngineSettings& s) noexcept
{
    const auto turn = handover.load (std::memory_order_acquire).turn;
    if (turn != Turn::playing) return turn != Turn::back;
    const auto wanted = differences (s, Turn::asked);
    if (wanted.amp || wanted.eq) handover.store (wanted, std::memory_order_release);
    return wanted.amp || wanted.eq;
}

bool Engine::takeBackChange() noexcept
{
    auto now = handover.load (std::memory_order_acquire);
    while (now.turn == Turn::asked)
        if (handover.compare_exchange_weak (now, {}, std::memory_order_acq_rel)) return true;
    return now.turn != Turn::free;
}

void Engine::change (const EngineSettings& s)
{
    const auto part = handover.load (std::memory_order_acquire);
    const auto todo = part.turn == Turn::free ? part : differences (s, part.turn);        // (no chunk can run: all that is to change)
    if (todo.amp)
    {
        osIndex = juce::jlimit (0, kMaxOversamplingIndex, s.oversampling);
        prepareOversampled();
        resetOversampled();
    }
    if (todo.eq) eq.prepare (fs, s.eq.needsSpectral());
    updateLatency();
    // what came back before and still waits to be taken goes along
    const bool waits = part.turn == Turn::back;
    handover.store ({ Turn::back, todo.amp || (waits && part.amp), todo.eq || (waits && part.eq) }, std::memory_order_release);
}

void Engine::updateLatency()
{
    totalLatency.store (oversampler.getLatencySamples (osIndex) + (drive.latencySamples() + amp.latencySamples()) / (1 << osIndex)
                        + cab.latencySamples() + eq.latencySamples(), std::memory_order_relaxed);
}

void Engine::Break::run (bool leaving, float* const* x, int n, double sampleRate) noexcept
{
    if (! leaving && gain >= 1.0f) return;
    const float step = (float) (1.0 / (sampleRate * 0.005));
    for (int i = 0; i < n; ++i)
    {
        if (leaving) gain = juce::jmax (0.0f, gain - step);
        else if (wait > 0) --wait;
        else gain = juce::jmin (1.0f, gain + step);
        const float g = gain * gain * (3.0f - 2.0f * gain);     // no corners at its ends
        x[0][i] *= g;
        x[1][i] *= g;
    }
}

//==============================================================================
void Engine::resetOversampled() noexcept
{
    ampShadow.reset();
    oversampler.reset();
    drive.reset();
    growl.reset();
    chug.reset();
    squeeze.reset();
    soft.reset();
    phaser.restart();
    transpose.reset();
    thicken.reset();
    bend.reset();
    amp.reset();
}

void Engine::reset() noexcept
{
    // (what the message thread is making anew comes back empty)
    const auto now = handover.load (std::memory_order_acquire);
    const bool away = now.turn == Turn::free;
    if (! (away && now.amp)) resetOversampled();
    if (! (away && now.eq)) eq.reset();
    inputSide.reset();
    gateShadow.reset();
    gate.reset();
    cab.reset();
    room.reset();
    doubler.reset();
    comp.reset();
    delay.reset();
    reverb.reset();
    chorus.restart();
    listener.reset();
    playing = 0.0f;
    tuner.reset();
    dryDelay.reset();
    ceiling.reset();
    glow.fill (0.0f);
    for (auto& l : levels) l.store (0.0f, std::memory_order_relaxed);
    board.fade = rack.fade = 1.0f;
    fresh = true;
}

float Engine::level (Part p) const noexcept
{
    if (const float o = levelOverride.load (std::memory_order_relaxed); o >= 0.0f) return o;
    return levels[(size_t) juce::jlimit (0, kNumParts - 1, (int) p)].load (std::memory_order_relaxed);
}

//==============================================================================
void Engine::takeBoard (uint64_t code) noexcept
{
    boardOrder = BoardOrder::unpack (code);
    for (int i = 0; i < (int) PedalId::count; ++i)
        if (! boardOrder.contains ((PedalId) i)) pedalSwitches[(size_t) i].snap (false);   // put back on: fades in from a reset
    boardPlaying.store (code, std::memory_order_relaxed);
}

void Engine::takeRack (uint64_t code) noexcept
{
    rackOrder = RackOrder::unpack (code);
    for (int i = 0; i < (int) RackId::count; ++i)
        if (! rackOrder.contains ((RackId) i)) rackSwitches[(size_t) i].snap (false);
    rackPlaying.store (code, std::memory_order_relaxed);
}

bool Engine::fadeSection (Section& s, uint64_t wanted, float* const* x, int n) noexcept
{
    if (wanted == s.code && s.fade >= 1.0f) return false;
    const bool leaving = wanted != s.code;
    const float step = (float) (1.0 / (fs * 0.003));
    for (int i = 0; i < n; ++i)
    {
        s.fade = leaving ? juce::jmax (0.0f, s.fade - step) : juce::jmin (1.0f, s.fade + step);
        x[0][i] *= s.fade;
        x[1][i] *= s.fade;
    }
    if (leaving && s.fade <= 0.0f)
    {
        s.code = wanted;
        return true;
    }
    return false;
}

void Engine::setGlow (Part p, float rms, bool ran) noexcept
{
    // level in dB -> glow: -60 dBFS (RMS) and below is grey, -18 dBFS about 0.7, full scale 1
    float target = 0.0f;
    if (ran && rms > 1.0e-6f) target = juce::jlimit (0.0f, 1.0f, (gainToDb (rms) + 60.0f) / 60.0f);
    auto& g = glow[(size_t) p];
    const float seconds = (float) kMaxChunk / (float) fs;     // roughly one chunk
    const float tau = target > g ? 0.03f : 0.3f;
    g += (target - g) * (1.0f - std::exp (-seconds / tau));
    if (g < 1.0e-4f) g = 0.0f;
    levels[(size_t) p].store (g, std::memory_order_relaxed);
}

void Engine::measure (Part p, const float* const* x, int n, bool ran) noexcept
{
    float sum = 0.0f;
    if (ran)
        for (int i = 0; i < n; ++i) sum += x[0][i] * x[0][i] + x[1][i] * x[1][i];
    setGlow (p, n > 0 ? std::sqrt (sum / (float) (2 * n)) : 0.0f, ran);
}

//==============================================================================
bool Engine::pedalOn (PedalId id, const EngineSettings& s) noexcept
{
    if (! s.pedalsOn) return false;
    switch (id)
    {
        case PedalId::drive:     return s.drive.on;
        case PedalId::growl:     return s.growl.on;
        case PedalId::chug:      return s.chug.on;
        case PedalId::squeeze:   return s.squeeze.on;
        case PedalId::soft:      return s.soft.on;
        case PedalId::phaser:    return s.phaser.on;
        case PedalId::transpose: return s.transpose.on;
        case PedalId::thicken:   return s.thicken.on;
        case PedalId::bend:      return s.bend.on;
        case PedalId::count: default: return false;
    }
}

bool Engine::unitOn (RackId id, const EngineSettings& s) noexcept
{
    if (! s.rackOn) return false;
    switch (id)
    {
        case RackId::comp:   return s.comp.on;
        case RackId::delay:  return s.delay.on;
        case RackId::reverb: return s.reverb.on;
        case RackId::chorus: return s.chorus.on;
        case RackId::count: default: return false;
    }
}

bool Engine::runPedal (PedalId id, float* const* x, int n, const EngineSettings& s, float* const* spare) noexcept
{
    auto& sw = pedalSwitches[(size_t) id];
    const bool on = pedalOn (id, s);
    switch (id)
    {
        case PedalId::drive:     return sw.run (drive, on, x, n, s.drive, spare);
        case PedalId::growl:     return sw.run (growl, on, x, n, s.growl, spare);
        case PedalId::chug:      return sw.run (chug, on, x, n, s.chug, spare);
        case PedalId::squeeze:   return sw.run (squeeze, on, x, n, s.squeeze, spare);
        case PedalId::soft:      return sw.run (soft, on, x, n, s.soft, spare);
        case PedalId::phaser:    return sw.run (phaser, on, x, n, s.phaser, spare);
        case PedalId::transpose: return sw.run (transpose, on, x, n, s.transpose, spare);
        case PedalId::thicken:   return sw.run (thicken, on, x, n, s.thicken, spare);
        case PedalId::bend:      return sw.run (bend, on, x, n, s.bend, spare);
        case PedalId::count: default: return false;
    }
}

void Engine::runOversampled (float* const* x, int n, const EngineSettings& s) noexcept
{
    const juce::dsp::AudioBlock<const float> in (x, 2, (size_t) n);
    auto up = oversampler.processUp (in);
    const int m = (int) up.getNumSamples();
    float* ox[2] { up.getChannelPointer (0), up.getChannelPointer (1) };
    float* os[2] { osScratch[0], osScratch[1] };

    const bool two = doubler.hasTwoTakes(), copy = ampShadow.settled();
    const auto same = [&] { if (copy) std::copy_n (ox[0], m, ox[1]); };
    chug.setTwoTakes (two);
    squeeze.setTwoTakes (two);
    for (auto* pitch : { &transpose.shifter, &thicken.shifter, &bend.shifter }) pitch->setTwoTakes (two, doubler.getDistance());

    same();
    for (int i = 0; i < boardOrder.size; ++i)
    {
        const auto id = boardOrder.slots[(size_t) i];
        const bool ran = runPedal (id, ox, m, s, os);
        same();
        measure (pedalPart (id), ox, m, ran);
    }
    for (int i = 0; i < (int) PedalId::count; ++i)
        if (! boardOrder.contains ((PedalId) i)) setGlow (pedalPart ((PedalId) i), 0.0f, false);

    const bool ampRan = ampSwitch.run (amp, s.amp.power, ox, m, s.amp, os);
    measure (Part::amp, ox, m, ampRan);

    juce::dsp::AudioBlock<float> out (x, 2, (size_t) n);
    oversampler.processDown (out);
    ampShadow.join (x, n);
    if (fadeSection (board, s.board, x, n)) takeBoard (board.code);
}

void Engine::runRack (float* const* x, int n, const EngineSettings& s) noexcept
{
    float* sc[2] { scratch[0], scratch[1] };
    auto delaying = s.delay;
    auto reverbing = s.reverb;
    delaying.playing = reverbing.playing = playing;
    chorus.setTakesWidth (doubler.hasTwoTakes() ? s.doubler.width : 0.0f);
    std::array<bool, (size_t) RackId::count> present {}, ran {};
    for (int i = 0; i < rackOrder.size; ++i)
    {
        const auto id = rackOrder.slots[(size_t) i];
        auto& sw = rackSwitches[(size_t) id];
        const bool on = unitOn (id, s);
        bool r = false;
        switch (id)
        {
            case RackId::comp:   r = sw.run (comp, on, x, n, s.comp, sc); break;
            case RackId::delay:  r = sw.run (delay, on, x, n, delaying, sc); break;
            case RackId::reverb: r = sw.run (reverb, on, x, n, reverbing, sc); break;
            case RackId::chorus: r = sw.run (chorus, on, x, n, s.chorus, sc); break;
            case RackId::count:
            default: break;
        }
        present[(size_t) id] = true;
        ran[(size_t) id] = r;
        measure (rackPart (id), x, n, r);
    }
    for (int i = 0; i < (int) RackId::count; ++i)
        if (! present[(size_t) i]) setGlow (rackPart ((RackId) i), 0.0f, false);
    if (! ran[(size_t) RackId::delay]) delay.idle();
    if (! ran[(size_t) RackId::reverb]) reverb.idle();
    if (fadeSection (rack, s.rack, x, n)) takeRack (rack.code);
}

void Engine::process (float* left, float* right, int n, const EngineSettings& s) noexcept
{
    jassert (n <= kMaxChunk);
    n = juce::jmin (n, kMaxChunk);
    {
        // what comes in broken (inf, NaN) is silence: it would stay in the delay lines, and 0 x NaN is NaN in the mix
        float in = 0.0f;
        for (int i = 0; i < n; ++i) in += std::abs (left[i]) + std::abs (right[i]);
        if (! std::isfinite (in))
        {
            std::fill_n (left, n, 0.0f);
            std::fill_n (right, n, 0.0f);
        }
    }
    float dryL[kMaxChunk], dryR[kMaxChunk];
    std::copy_n (left, n, dryL);
    std::copy_n (right, n, dryR);
    // what the message thread has made anew is back: silent until its sound has come through (and an amp has settled)
    auto now = handover.load (std::memory_order_acquire);
    if (now.turn == Turn::back)
    {
        if (now.amp) ampBreak.start (oversampler.getLatencySamples() + (int) (fs * 0.005));
        if (now.eq) eqBreak.start (eq.latencySamples());
        handover.store (now = {}, std::memory_order_release);
    }
    const bool leaving = now.turn == Turn::asked, away = now.turn == Turn::free;
    const bool ampChanges = (leaving || away) && now.amp, eqChanges = (leaving || away) && now.eq;
    if (fresh) ampBreak = eqBreak = dryBreak = {};

    // the dry sound of the bypass follows with a short gap of its own
    const int latency = getLatencySamples();
    if (fresh || dryBreak.gain <= 0.0f) dryDelay.setDelay (latency);
    dryDelay.processChannel (0, dryL, n);
    dryDelay.processChannel (1, dryR, n);
    dryDelay.advance (n);
    float* dry[2] { dryL, dryR };
    dryBreak.run (dryDelay.getDelay() != latency, dry, n, fs);

    // the tuner starts afresh each time it opens, and leaves no old note behind when it closes
    const bool open = tunerOpen.load (std::memory_order_relaxed) && ! s.offline;
    if (open != tuning) tuner.reset();
    tuning = open;
    const bool silent = tuning && tunerMutes.load (std::memory_order_relaxed);
    if (fresh)
    {
        fresh = false;
        inputGain.setCurrentAndTarget (dbToGain (s.inputDb));
        outputGain.setCurrentAndTarget (dbToGain (s.outputDb));
        bypass.setCurrentAndTarget (s.bypass ? 1.0f : 0.0f);
        mute.setCurrentAndTarget (silent ? 0.0f : 1.0f);
        gateSwitch.snap (s.gate.on);
        ampSwitch.snap (s.amp.power);
        cabSwitch.snap (s.cab.plays());
        eqSwitch.snap (s.eq.on || (! (eqChanges && away) && eq.isSpectral()));
        for (int i = 0; i < (int) PedalId::count; ++i) pedalSwitches[(size_t) i].snap (pedalOn ((PedalId) i, s));
        for (int i = 0; i < (int) RackId::count; ++i) rackSwitches[(size_t) i].snap (unitOn ((RackId) i, s));
        board.code = s.board;
        rack.code = s.rack;
        board.fade = rack.fade = 1.0f;
        takeBoard (s.board);
        takeRack (s.rack);
        comp.startOpen();
        delay.startOpen();
        reverb.startOpen();
    }

    float* x[2] { left, right };
    inputSide.process (x, n, s.input);
    inputPlaying.store (inputSide.playing(), std::memory_order_relaxed);
    inputGain.setTarget (dbToGain (s.inputDb));
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain.getNext();
        left[i] *= g;
        right[i] *= g;
    }
    float* sc[2] { scratch[0], scratch[1] };
    if (inputMeter != nullptr) inputMeter->push (x, 2, n);
    if (tuning) tuner.process (x, n);

    gateShadow.hear (x, n);
    if (! gateSwitch.run (gate, s.gate.on, x, n, s.gate, sc)) gate.watch (x, n);
    gateShadow.join (x, n);
    // the guitar itself: a driven amp keeps a note at one level until it is gone, so nothing after it can tell playing from ringing
    playing = listener.hear (x, n);
    doubler.split (x, n, s.doubler);
    auto silence = [&x, n] { for (auto* c : x) std::fill_n (c, n, 0.0f); };
    if (ampChanges && away) silence();
    else
    {
        ampShadow.hear (x, n);
        runOversampled (x, n, s);
        ampBreak.run (ampChanges, x, n, fs);
    }

    float* sends[2] { send[0], send[1] };
    {
        // the cab and its mics, or (section off, both mics off) the amp's sound as it is
        struct CabRun
        {
            Cab& cab;
            float* const* sends;
            bool twoTakes;
            void process (float* const* io, int count, const CabParams& p) noexcept { cab.process (io, count, p, sends, twoTakes); }
            void reset() noexcept { cab.reset(); }
        } run { cab, sends, s.doubler.on };
        cab.setOffline (s.offline);
        const bool ran = cabSwitch.run (run, s.cab.plays(), x, n, s.cab, sc);
        const float g = ran ? cabSwitch.getGain() : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            if (g <= 0.0f) std::fill_n (send[c], n, 0.0f);
            else if (g < 1.0f) for (int i = 0; i < n; ++i) send[c][i] *= g;
        }
        for (int side = 0; side < limits::numSides; ++side)
            setGlow (cabPart (side), ran ? cab.sideRms (side) : 0.0f, ran && s.cab.mics[(size_t) side].on);
    }
    doubler.place (x, sends, n);
    room.process (sends, x, n);

    if (preAnalyzer != nullptr) preAnalyzer->push (x, 2, n);
    if (eqChanges && away) silence();
    else
    {
        // (while it is off, the delay of its spectral stage stays: the EQ itself leaves the sound alone then)
        const bool ran = eqSwitch.run (eq, s.eq.on || eq.isSpectral(), x, n, s.eq, sc);
        measure (Part::eq, x, n, ran && s.eq.on);
        eqBreak.run (eqChanges, x, n, fs);
    }
    if (leaving && ! (ampChanges && ampBreak.gain > 0.0f) && ! (eqChanges && eqBreak.gain > 0.0f))
        handover.compare_exchange_strong (now, { Turn::free, now.amp, now.eq }, std::memory_order_acq_rel);     // (unless it was taken back)
    if (postAnalyzer != nullptr) postAnalyzer->push (x, 2, n);

    runRack (x, n, s);

    // the last line of defence: should a part ever break, it starts again instead of staying silent for good
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) sum += std::abs (left[i]) + std::abs (right[i]);
    if (! std::isfinite (sum))
    {
        std::fill_n (left, n, 0.0f);
        std::fill_n (right, n, 0.0f);
        reset();
    }

    // much quieter at once is another preset: Output has to be down before its louder amp and rack have faded in
    const float loudness = dbToGain (s.outputDb);
    outputGain.setRampLength ((int) (fs * (loudness < 0.8f * outputGain.getCurrent() ? 0.004 : 0.02)));
    outputGain.setTarget (loudness);
    bypass.setTarget (s.bypass ? 1.0f : 0.0f);
    mute.setTarget (silent ? 0.0f : 1.0f);
    float over = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = outputGain.getNext(), b = bypass.getNext(), quiet = mute.getNext();
        float l = left[i] * g, r = right[i] * g;
        if (s.ceiling)
        {
            const float held = ceiling.next (l, r);
            if (held < 1.0f && b < 1.0f && quiet > 0.0f) over = juce::jmax (over, std::abs (l), std::abs (r));
            l *= held;
            r *= held;
        }
        left[i]  = (l + b * (dryL[i] - l)) * quiet;
        right[i] = (r + b * (dryR[i] - r)) * quiet;
    }
    if (over > juce::jmax (Ceiling::level, heldBack.load (std::memory_order_relaxed))) heldBack.store (over, std::memory_order_relaxed);
}

} // namespace stg
