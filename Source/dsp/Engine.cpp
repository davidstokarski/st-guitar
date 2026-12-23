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

    gate.prepare (fs);
    cab.prepare (fs, now.cab);                      // the responses for the settings it starts with, before the first chunk
    room.prepare (fs);
    eq.prepare (fs, now.eq.needsSpectral());
    doubler.prepare (fs);
    comp.prepare (fs);
    delay.prepare (fs);
    reverb.prepare (fs);
    tuner.prepare (fs);

    for (auto* s : { &gateSwitch, &eqSwitch, &doublerSwitch }) s->prepare (fs);
    cabSwitch.prepare (fs, 20.0);                   // as long as a mic side's own fade
    for (auto& s : rackSwitches) s.prepare (fs);
    dryDelay.prepare (2, oversampler.getLatencySamples (kMaxOversamplingIndex) + (int) std::ceil (fs * 0.25) + 8192);
    inputGain.prepare (fs, 20.0);
    outputGain.prepare (fs, 20.0);
    bypass.prepare (fs, 10.0);
    mute.prepare (fs, 10.0);

    board.code = now.board;
    rack.code = now.rack;
    takeBoard (now.board);
    takeRack (now.rack);
    updateLatency();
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
    transpose.prepare (rate, most);
    thicken.prepare (rate, most);
    bend.prepare (rate, most);
    amp.prepare (rate, most);
    ampSwitch.prepare (rate);
    for (auto& s : pedalSwitches) s.prepare (rate);
}

void Engine::setOversampling (int index)
{
    index = juce::jlimit (0, kMaxOversamplingIndex, index);
    if (index == osIndex) return;
    osIndex = index;
    prepareOversampled();
    updateLatency();
}

void Engine::setSpectral (bool spectral)
{
    if (spectral == eq.isSpectral()) return;
    eq.prepare (fs, spectral);
    updateLatency();
}

void Engine::updateLatency()
{
    const int factor = 1 << osIndex;
    totalLatency = oversampler.getLatencySamples (osIndex) + (drive.latencySamples() + amp.latencySamples()) / factor
                 + cab.latencySamples() + eq.latencySamples();
    dryDelay.setDelay (totalLatency);
    reset();
}

void Engine::reset() noexcept
{
    oversampler.reset();
    gate.reset();
    drive.reset();
    growl.reset();
    chug.reset();
    squeeze.reset();
    soft.reset();
    transpose.reset();
    thicken.reset();
    bend.reset();
    amp.reset();
    cab.reset();
    room.reset();
    eq.reset();
    doubler.reset();
    comp.reset();
    delay.reset();
    reverb.reset();
    tuner.reset();
    dryDelay.reset();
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
void Engine::takeBoard (uint32_t code) noexcept
{
    boardOrder = BoardOrder::unpack (code);
    for (int i = 0; i < (int) PedalId::count; ++i)
        if (! boardOrder.contains ((PedalId) i)) pedalSwitches[(size_t) i].snap (false);   // put back on: fades in from a reset
    boardPlaying.store (code, std::memory_order_relaxed);
}

void Engine::takeRack (uint32_t code) noexcept
{
    rackOrder = RackOrder::unpack (code);
    for (int i = 0; i < (int) RackId::count; ++i)
        if (! rackOrder.contains ((RackId) i)) rackSwitches[(size_t) i].snap (false);
    rackPlaying.store (code, std::memory_order_relaxed);
}

bool Engine::fadeSection (Section& s, uint32_t wanted, float* const* x, int n) noexcept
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
        case PedalId::transpose: return s.transpose.on;
        case PedalId::thicken:   return s.thicken.on;
        case PedalId::bend:      return s.bend.on;
        case PedalId::count: default: return false;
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

    for (int i = 0; i < boardOrder.size; ++i)
    {
        const auto id = boardOrder.slots[(size_t) i];
        measure (pedalPart (id), ox, m, runPedal (id, ox, m, s, os));
    }
    for (int i = 0; i < (int) PedalId::count; ++i)
        if (! boardOrder.contains ((PedalId) i)) setGlow (pedalPart ((PedalId) i), 0.0f, false);

    const bool ampRan = ampSwitch.run (amp, s.amp.power, ox, m, s.amp, os);
    measure (Part::amp, ox, m, ampRan);

    juce::dsp::AudioBlock<float> out (x, 2, (size_t) n);
    oversampler.processDown (out);
    if (fadeSection (board, s.board, x, n)) takeBoard (board.code);
}

void Engine::runRack (float* const* x, int n, const EngineSettings& s) noexcept
{
    float* sc[2] { scratch[0], scratch[1] };
    std::array<bool, (size_t) RackId::count> present {};
    for (int i = 0; i < rackOrder.size; ++i)
    {
        const auto id = rackOrder.slots[(size_t) i];
        auto& sw = rackSwitches[(size_t) id];
        bool r = false;
        switch (id)
        {
            case RackId::comp:   r = sw.run (comp, s.rackOn && s.comp.on, x, n, s.comp, sc); break;
            case RackId::delay:  r = sw.run (delay, s.rackOn && s.delay.on, x, n, s.delay, sc); break;
            case RackId::reverb: r = sw.run (reverb, s.rackOn && s.reverb.on, x, n, s.reverb, sc); break;
            case RackId::count:
            default: break;
        }
        present[(size_t) id] = true;
        measure (rackPart (id), x, n, r);
    }
    for (int i = 0; i < (int) RackId::count; ++i)
        if (! present[(size_t) i]) setGlow (rackPart ((RackId) i), 0.0f, false);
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
    dryDelay.processChannel (0, dryL, n);
    dryDelay.processChannel (1, dryR, n);
    dryDelay.advance (n);

    const bool tuning = tunerOpen.load (std::memory_order_relaxed);
    if (fresh)
    {
        fresh = false;
        inputGain.setCurrentAndTarget (dbToGain (s.inputDb));
        outputGain.setCurrentAndTarget (dbToGain (s.outputDb));
        bypass.setCurrentAndTarget (s.bypass ? 1.0f : 0.0f);
        mute.setCurrentAndTarget (tuning ? 0.0f : 1.0f);
        gateSwitch.snap (s.gate.on);
        ampSwitch.snap (s.amp.power);
        cabSwitch.snap (s.cab.plays());
        eqSwitch.snap (s.eq.on);
        doublerSwitch.snap (s.doubler.on);
        for (int i = 0; i < (int) PedalId::count; ++i) pedalSwitches[(size_t) i].snap (pedalOn ((PedalId) i, s));
        rackSwitches[(size_t) RackId::comp].snap (s.rackOn && s.comp.on);
        rackSwitches[(size_t) RackId::delay].snap (s.rackOn && s.delay.on);
        rackSwitches[(size_t) RackId::reverb].snap (s.rackOn && s.reverb.on);
        board.code = s.board;
        rack.code = s.rack;
        board.fade = rack.fade = 1.0f;
        takeBoard (s.board);
        takeRack (s.rack);
    }

    inputGain.setTarget (dbToGain (s.inputDb));
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain.getNext();
        left[i] *= g;
        right[i] *= g;
    }
    float* x[2] { left, right };
    float* sc[2] { scratch[0], scratch[1] };
    if (inputMeter != nullptr) inputMeter->push (x, 2, n);
    if (tuning) tuner.process (x, n, s.refPitch);

    if (! gateSwitch.run (gate, s.gate.on, x, n, s.gate, sc)) gate.watch (x, n);
    runOversampled (x, n, s);

    float* sends[2] { send[0], send[1] };
    {
        // the cab and its mics, or (section off, both mics off) the amp's sound as it is
        struct CabRun
        {
            Cab& cab;
            float* const* sends;
            void process (float* const* io, int count, const CabParams& p) noexcept { cab.process (io, count, p, sends); }
            void reset() noexcept { cab.reset(); }
        } run { cab, sends };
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
    room.process (sends, x, n);

    if (preAnalyzer != nullptr) preAnalyzer->push (x, 2, n);
    measure (Part::eq, x, n, eqSwitch.run (eq, s.eq.on, x, n, s.eq, sc));
    if (postAnalyzer != nullptr) postAnalyzer->push (x, 2, n);

    doublerSwitch.run (doubler, s.doubler.on, x, n, s.doubler, sc);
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

    outputGain.setTarget (dbToGain (s.outputDb));
    bypass.setTarget (s.bypass ? 1.0f : 0.0f);
    mute.setTarget (tuning ? 0.0f : 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const float g = outputGain.getNext(), b = bypass.getNext(), quiet = mute.getNext();
        const float l = left[i] * g, r = right[i] * g;
        left[i]  = (l + b * (dryL[i] - l)) * quiet;
        right[i] = (r + b * (dryR[i] - r)) * quiet;
    }
}

} // namespace stg
