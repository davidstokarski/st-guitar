#include "Gate.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    constexpr float kSilenceDb = -100.0f;      // quieter than this is an empty region, not noise to learn from
    constexpr float kMaxOffsetDb = 45.0f;      // a stage's threshold never sits further below the user's
    constexpr int kLearnAfterMs = 120;         // below the threshold for this long = noise, not a gap between notes
    constexpr float kAttackRiseDb = 9.0f;      // this much louder than any moment of the last 25 ms = a pick attack
    constexpr int kAttackBuckets = 4;          // x 5 ms
    constexpr float kNew = 1.41f;              // 3 dB louder than any moment of the 200 ms before: a new note, however soft
    constexpr float kStop = 0.32f;             // 10 dB softer than those: a hand on the strings
    constexpr float kReopenDb = 4.0f;          // this far over the threshold a stage opens again, new note or not
    constexpr float kFadeDbPerSecond = 50.0f;  // a dying note's end
    constexpr double kCreepMs = 20.0;          // opening for a slow swell: at once would be a click
    constexpr float kClearDb = 7.0f;           // the threshold stands at least this far over the noise: past the knee
    constexpr int kBucketsPerSlot = 20;
    constexpr float kStillDb = 1.5f;           // what stands still moves no more than this
    // Used until something has been learned: typical single-coil buzz, erring towards removing less.
    constexpr std::array<float, Gate::numStages> kDefaultOffsetDb { 0.0f, 4.0f, 7.0f, 10.0f, 14.0f, 18.0f };

    template <typename Values> float largest (const Values& v) noexcept { return *std::max_element (v.begin(), v.end()); }
    template <typename Values> float smallest (const Values& v) noexcept { return *std::min_element (v.begin(), v.end()); }
}

void Gate::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;

    // The full-band detector only drops DC, first order: a steeper filter would ring on after a muted note (and hold the
    // noise open) and shift the phase of hum, so its peak would no longer be the one the display shows.
    auto onePole = [this] (double hz) { const double g = std::tan (kPi * hz / fs); return g / (1.0 + g); };
    blockerG = onePole (25.0);
    for (size_t k = 1; k < numStages; ++k)
    {
        // each detector hears what its shelf turns down
        const double hz = juce::jmin ((double) cornerHz[k], 0.4 * fs);
        const double q[2] = { 0.541196, 1.306563 };   // 4th-order Butterworth
        for (size_t s = 0; s < 2; ++s)
        {
            const auto c = BiquadCoeffs::design (BiquadType::highPass, fs, hz, q[s]);
            detectors[k][s] = { c.b0, c.a1, c.a2 };
        }
        lowG[k] = onePole (hz);
    }

    openCoeff = onePoleCoeff (0.1, fs);
    creepCoeff = onePoleCoeff (kCreepMs, fs);
    fade = (float) std::pow (10.0, -kFadeDbPerSecond / (20.0 * fs));
    closeCoeff = onePoleCoeff (settings.releaseMs, fs);
    downCoeff = onePoleCoeff (150.0, 1000.0);
    energyCoeff = onePoleCoeff (15.0, fs);
    bucketLength = juce::jmax (1, juce::roundToInt (fs * 0.005));
    tickLength = juce::jmax (1, juce::roundToInt (fs * 0.001));
    frameLength = juce::jmax (1, juce::roundToInt (fs * 0.004));
    history.setFrameRate (fs / (double) frameLength);
    listenAmount.prepare (fs, 10.0);
    twins.prepare (fs);
    reset();
}

void Gate::reset() noexcept
{
    bucketCount = bucketIndex = pastIndex = tickCount = frameCount = 0;
    frameIn = frameOut = frameDet = 0.0f;
    energyIn = energyOut = 0.0;
    twins.reset();
    for (auto& c : ch)
    {
        c.blocker = 0.0;
        for (auto& d : c.detector) d.fill (0.0);
        c.low.fill (0.0);
        for (auto& b : c.buckets) b.fill (0.0f);
        for (auto& b : c.past) b.fill (0.0f);
        for (auto* v : { &c.level, &c.lately, &c.shut, &c.slotSum }) v->fill (0.0f);
        c.stopped.fill (false);
        c.creeping.fill (false);
        c.slotIndex = c.slotCount = c.bucketsInSlot = 0;
        c.recentDb.fill (kMinusInfDb);
        c.quietMs = 0;
        c.attackBuckets = 0;
        updateThresholds (c);
        c.gain = c.target;      // start closed: no burst of noise when playback starts
    }
    both = ! agree();           // in what they have learned
    listenAmount.setCurrentAndTarget (settings.listen ? 1.0f : 0.0f);
    open.store (ch[0].gain[0], std::memory_order_relaxed);
}

void Gate::take (const GateParams& p) noexcept
{
    const bool gainsChanged = ! juce::exactlyEqual (p.thresholdDb, settings.thresholdDb) || ! juce::exactlyEqual (p.strength, settings.strength);
    if (! juce::exactlyEqual (p.releaseMs, settings.releaseMs)) closeCoeff = onePoleCoeff (p.releaseMs, fs);
    settings = p;
    listenAmount.setTarget (p.listen ? 1.0f : 0.0f);
    if (gainsChanged)
        for (auto& c : ch)
        {
            c.shut.fill (0.0f);      // it makes up its mind anew
            updateThresholds (c);
        }

    uint8_t was = waits;
    if (! restored.compare_exchange_strong (was, beingTaken, std::memory_order_acquire)) return;
    for (size_t i = 0; i < numChannels; ++i)
    {
        for (size_t k = 0; k < numStages; ++k) ch[i].noiseDb[k] = restoredNoise[i][k].load (std::memory_order_relaxed);
        ch[i].learned = restoredLearned[i].load (std::memory_order_relaxed);
        updateThresholds (ch[i]);
        publish ((int) i);
    }
    was = beingTaken;
    restored.compare_exchange_strong (was, nothing, std::memory_order_release);        // (if a newer one has come meanwhile, that is next)
    both = both || ! agree();
}

//==============================================================================
void Gate::updateThresholds (Channel& c) noexcept
{
    const float lift = c.learned ? juce::jlimit (0.0f, mostLiftDb, c.noiseDb[0] + kClearDb - settings.thresholdDb) : 0.0f;
    c.shown = fastDbToGain (-lift);
    for (size_t k = 0; k < numStages; ++k)
    {
        const float offset = c.learned ? juce::jlimit (0.0f, kMaxOffsetDb, c.noiseDb[0] - c.noiseDb[k]) : kDefaultOffsetDb[k];
        c.thresholdDb[k] = settings.thresholdDb + lift - offset;
        updateTarget (c, (int) k);
    }
}

void Gate::updateTarget (Channel& c, int stage) noexcept
{
    const auto k = (size_t) stage;
    if (c.attackBuckets > 0) return;                              // held open
    const float level = c.level[k], lately = c.lately[k];
    const bool stops = level < kStop * lately, isNew = level > kNew * lately;
    const float over = fastGainToDb (stops ? level : juce::jmax (level, lately)) - c.thresholdDb[k];
    float shut = juce::jlimit (0.0f, 1.0f, -over / kneeDb);
    if (! isNew && over < kReopenDb) shut = juce::jmax (shut, c.shut[k]);
    c.shut[k] = shut;
    c.stopped[k] = shut > 0.0f && (stops || c.stopped[k]);
    c.creeping[k] = ! isNew;

    const float range = shut < 1.0f || k > 0 ? rangeDb[k] * shut * shut * (3.0f - 2.0f * shut) : closedDb;
    const float down = range * settings.strength;
    c.target[k] = down > 0.0f ? fastDbToGain (-down) : 1.0f;
}

void Gate::openAll (Channel& c) noexcept
{
    c.shut.fill (0.0f);
    c.stopped.fill (false);
    c.creeping.fill (false);
    c.target.fill (1.0f);
    c.gain.fill (1.0f);
}

void Gate::detectAttack (Channel& c) noexcept
{
    const float now = fastGainToDb (c.level[0]);
    if (now < c.thresholdDb[0] || now < smallest (c.recentDb) + kAttackRiseDb) return;
    c.attackBuckets = kAttackBuckets;
    openAll (c);         // at once: the signal is only as loud as the threshold here, so the step is inaudible
}

/** Every millisecond: what is quieter than the noise it knows, and stays there, is the noise now. */
void Gate::learnDown (int channel) noexcept
{
    auto& c = ch[(size_t) channel];
    const float full = fastGainToDb (c.level[0]);
    if (! c.learned || full >= settings.thresholdDb || full < kSilenceDb) { c.quietMs = 0; return; }
    // a steep fall is the edge of an empty region (or a hand on the strings), not noise
    if (full < largest (c.recentDb) - 4.0f) { c.quietMs = juce::jmin (c.quietMs, kLearnAfterMs - 30); return; }
    if (++c.quietMs < kLearnAfterMs) return;

    bool changed = false;
    for (size_t k = 0; k < numStages; ++k)
        if (const float now = fastGainToDb (c.level[k]); now < c.noiseDb[k])
        {
            c.noiseDb[k] += downCoeff * (now - c.noiseDb[k]);
            changed = true;
        }
    if (! changed) return;
    updateThresholds (c);
    publish (channel);
}

/** At the end of 100 ms: what has stood still for a second in every stage is the noise, even a little over the threshold. A
    string dies away faster, or its highs do. */
void Gate::learnSteady (int channel) noexcept
{
    auto& c = ch[(size_t) channel];
    auto& now = c.slots[(size_t) c.slotIndex];
    for (size_t k = 0; k < numStages; ++k) now[k] = c.slotSum[k] / (float) kBucketsPerSlot;
    c.slotSum.fill (0.0f);
    c.bucketsInSlot = 0;
    c.slotIndex = (c.slotIndex + 1) % numSlots;
    c.slotCount = juce::jmin (numSlots, c.slotCount + 1);
    if (c.slotCount < numSlots || now[0] < kSilenceDb || now[0] > settings.thresholdDb + mostLiftDb) return;
    Stages mean {};
    for (size_t k = 0; k < numStages; ++k)
    {
        float low = 0.0f, high = kMinusInfDb;
        for (auto& s : c.slots)
        {
            low = juce::jmin (low, s[k]);
            high = juce::jmax (high, s[k]);
            mean[k] += s[k] / (float) numSlots;
        }
        if (high - low > (k == 0 ? kStillDb : 1.5f * kStillDb)) return;
    }
    c.noiseDb = mean;
    c.learned = true;
    updateThresholds (c);
    publish (channel);
}

void Gate::publish (int channel) noexcept
{
    const auto i = (size_t) channel;
    for (size_t k = 0; k < numStages; ++k) sharedNoise[i][k].store (ch[i].noiseDb[k], std::memory_order_relaxed);
    sharedLearned[i].store (ch[i].learned, std::memory_order_release);
}

//==============================================================================
/** One sample through one channel's six stages. */
float Gate::run (Channel& c, float x) noexcept
{
    double y = x;
    for (size_t k = 0; k < numStages; ++k)
    {
        // detector: peak of this stage's range, current bucket + the held maximum of the earlier ones
        float d;
        if (k == 0)
        {
            const double v = (x - c.blocker) * blockerG, low = v + c.blocker;
            c.blocker = low + v;
            d = (float) std::abs (x - low);
        }
        else
        {
            auto& z = c.detector[k];
            double s = x;
            for (size_t i = 0; i < 2; ++i)
            {
                const auto& f = detectors[k][i];
                const double b = f.b0 * s, o = b + z[2 * i];
                z[2 * i] = z[2 * i + 1] - 2.0 * b - f.a1 * o;
                z[2 * i + 1] = b - f.a2 * o;
                s = o;
            }
            d = (float) std::abs (s);
        }
        auto& bucket = c.buckets[k][(size_t) bucketIndex];
        if (d > bucket)
        {
            bucket = d;
            if (d > c.level[k])
            {
                c.level[k] = d;
                updateTarget (c, (int) k);
                if (k == 0) detectAttack (c);
            }
        }

        float& g = c.gain[k];
        const float t = c.target[k];
        if (t > g) g += (t - g) * (c.creeping[k] ? creepCoeff : openCoeff);
        else g = juce::jmax (g + (t - g) * closeCoeff, c.stopped[k] ? 0.0f : g * fade);
        if (std::abs (t - g) < 1.0e-5f) g = t;   // lands exactly, so an open stage is exactly transparent

        if (k == 0) { y *= (double) g; continue; }
        const double v = (y - c.low[k]) * lowG[k], low = v + c.low[k];
        c.low[k] = low + v;
        y += ((double) g - 1.0) * (y - low);
    }
    return (float) y;
}

void Gate::endBucket (int channels) noexcept
{
    bucketCount = 0;
    bucketIndex = (bucketIndex + 1) % numBuckets;
    pastIndex = (pastIndex + 1) % numPast;
    for (int n = 0; n < channels; ++n)
    {
        auto& c = ch[(size_t) n];
        c.recentDb[(size_t) bucketIndex] = fastGainToDb (c.level[0]);
        if (c.attackBuckets > 0 && --c.attackBuckets == 0) updateThresholds (c);
        for (size_t k = 0; k < numStages; ++k)
        {
            c.past[k][(size_t) pastIndex] = c.buckets[k][(size_t) bucketIndex];
            c.lately[k] = largest (c.past[k]);
            c.buckets[k][(size_t) bucketIndex] = 0.0f;
            c.level[k] = largest (c.buckets[k]);
            updateTarget (c, (int) k);
            c.slotSum[k] += fastGainToDb (c.level[k]);
        }
        if (++c.bucketsInSlot >= kBucketsPerSlot) learnSteady (n);
    }
}

void Gate::endFrame() noexcept
{
    st::LevelHistory::Frame f;
    f.inDb = gainToDb (frameIn);
    f.outDb = gainToDb (frameOut);
    f.detDb = gainToDb (frameDet);
    f.grDb = energyIn > 1.0e-12 ? juce::jlimit (-96.0f, 0.0f, powerToDb ((float) (energyOut / energyIn))) : 0.0f;
    history.push (f);
    frameCount = 0;
    frameIn = frameOut = frameDet = 0.0f;
}

/** Whether the second channel has nothing of its own left. The same input alone does not tell: in a pause both sides of a
    stereo guitar are silent, and shut, but each has learned its own noise. */
bool Gate::agree() const noexcept
{
    if (ch[0].learned != ch[1].learned) return false;
    for (size_t k = 0; k < numStages; ++k)
        if (std::abs (ch[0].gain[k] - ch[1].gain[k]) > 0.001f || std::abs (ch[0].noiseDb[k] - ch[1].noiseDb[k]) > 0.1f) return false;
    return true;
}

void Gate::process (float* const* x, int count, const GateParams& p) noexcept
{
    take (p);
    if (twins.part (x, count) && ! both) ch[1] = ch[0];
    both = ! twins.linked() || (both && ! agree());
    const int nc = both ? 2 : 1;
    for (int i = 0; i < count; ++i)
    {
        const float listen = listenAmount.getNext();
        for (int n = 0; n < nc; ++n)
        {
            auto& c = ch[(size_t) n];
            const float in = std::isfinite (x[n][i]) ? x[n][i] : 0.0f;   // never let a broken sample into the filters
            const float wet = run (c, in);
            x[n][i] = listen > 0.0f ? wet + listen * ((in - wet) - wet) : wet;

            frameIn = juce::jmax (frameIn, std::abs (in));               // the display shows the gated level, also while listening
            frameOut = juce::jmax (frameOut, std::abs (wet));
            frameDet = juce::jmax (frameDet, c.shown * c.level[0]);
            energyIn += energyCoeff * ((double) in * in - energyIn);
            energyOut += energyCoeff * ((double) wet * wet - energyOut);
        }
        if (++bucketCount >= bucketLength) endBucket (nc);
        if (++tickCount >= tickLength)
        {
            tickCount = 0;
            for (int n = 0; n < nc; ++n) learnDown (n);
            if (! both && ch[0].learned)
            {
                ch[1].noiseDb = ch[0].noiseDb;
                ch[1].learned = true;
                publish (1);
            }
        }
        if (++frameCount >= frameLength)
        {
            endFrame();
            for (size_t k = 0; k < numStages; ++k)
                sharedGain[k].store (nc > 1 ? juce::jmax (ch[0].gain[k], ch[1].gain[k]) : ch[0].gain[k], std::memory_order_relaxed);
        }
    }
    if (! both) std::copy_n (x[0], count, x[1]);
    // the filters' tails (an idle track feeds exact zeros)
    for (auto& c : ch)
    {
        c.blocker = flushDenormal (c.blocker);
        for (auto& s : c.low) s = flushDenormal (s);
        for (auto& d : c.detector) for (auto& s : d) s = flushDenormal (s);
    }
    open.store (nc > 1 ? juce::jmax (ch[0].gain[0], ch[1].gain[0]) : ch[0].gain[0], std::memory_order_relaxed);
}

void Gate::watch (const float* const* x, int count) noexcept
{
    for (int i = 0; i < count; ++i)
    {
        const float a = juce::jmax (std::abs (x[0][i]), std::abs (x[1][i]));
        if (a < 1.0e6f) frameIn = juce::jmax (frameIn, a);
        if (++frameCount < frameLength) continue;
        frameOut = frameDet = frameIn;
        energyIn = energyOut = 0.0;
        endFrame();
    }
    if (open.load (std::memory_order_relaxed) < 1.0f)
    {
        open.store (1.0f, std::memory_order_relaxed);
        for (auto& g : sharedGain) g.store (1.0f, std::memory_order_relaxed);
    }
}

//==============================================================================
juce::String Gate::getProfile() const
{
    // a restored profile the audio thread hasn't picked up yet (no playback since the session opened) is still the profile
    const bool pending = restored.load (std::memory_order_acquire) != nothing;
    const auto& noise = pending ? restoredNoise : sharedNoise;
    const auto& learned = pending ? restoredLearned : sharedLearned;
    juce::StringArray rows;
    bool any = false;
    for (size_t i = 0; i < numChannels; ++i)
    {
        juce::StringArray row;
        if (learned[i].load (std::memory_order_acquire))
        {
            any = true;
            for (const auto& n : noise[i]) row.add (juce::String (n.load (std::memory_order_relaxed), 1));
        }
        rows.add (row.joinIntoString (" "));
    }
    return any ? rows.joinIntoString ("|") : juce::String();
}

void Gate::setProfile (const juce::String& text)
{
    const auto rows = juce::StringArray::fromTokens (text, "|", {});
    for (size_t i = 0; i < numChannels; ++i)
    {
        const auto values = juce::StringArray::fromTokens (rows[(int) i], " ", {});
        const bool valid = values.size() == numStages;
        for (size_t k = 0; k < numStages; ++k)
        {
            const float db = valid ? values[(int) k].getFloatValue() : kMinusInfDb;
            restoredNoise[i][k].store (std::isfinite (db) ? juce::jlimit (-120.0f, 0.0f, db) : kMinusInfDb, std::memory_order_relaxed);
        }
        restoredLearned[i].store (valid, std::memory_order_relaxed);
    }
    restored.store (waits, std::memory_order_release);
}

float Gate::getNoiseFloorDb() const noexcept
{
    float db = kMinusInfDb;
    for (size_t i = 0; i < numChannels; ++i)
        if (sharedLearned[i].load (std::memory_order_acquire)) db = juce::jmax (db, sharedNoise[i][0].load (std::memory_order_relaxed));
    return db;
}

float Gate::getResponseDb (float hz) const noexcept
{
    float db = gainToDb (sharedGain[0].load (std::memory_order_relaxed));
    for (size_t k = 1; k < numStages; ++k)
    {
        // first-order high shelf: |1 + (g - 1) HP|
        const float g = sharedGain[k].load (std::memory_order_relaxed), r = hz / cornerHz[k];
        db += powerToDb ((1.0f + g * g * r * r) / (1.0f + r * r));
    }
    return db;
}

} // namespace stg
