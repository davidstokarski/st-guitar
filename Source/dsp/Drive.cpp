#include "Drive.h"

namespace stg
{

/*  The pedal, as its circuit does it (values of a classic green mid-hump overdrive, in our own units: 1.0 = full scale):

      in -> buffer (DC blocked) -+-> high-pass 720 Hz (4.7k into 47 nF) -> x gain (1 + Rf / 4.7k, Rf = 51k + Drive 500k)
                                 |     -> low-pass of the feedback cap (51 pF across Rf) -> diodes (soft, symmetric) -+
                                 +---------------------------------------------- clean -------------------------------+-> sum
      sum -> low-pass 723 Hz (1k, 220 nF) -> treble shelf (Tone) -> Level -> out (DC blocked)

    The diodes sit in the op-amp's feedback, so only the amplified mids clip and the clean signal is added back: the low end
    stays as it came, the mids get louder and rounder. In front of the amp that tightens it (the mids drive its stages, the
    bass doesn't). The clipping is antialiased (first-order antiderivative). */

namespace
{
    constexpr int kBlock = 8;                        // knobs ease and coefficients follow per block of this many samples
    constexpr double kMidsHz = 720.0;                // 4.7k with 47 nF
    constexpr double kPassiveHz = 723.0;             // 1k with 220 nF
    constexpr double kShelfZeroHz = 1000.0;          // the tone control's treble shelf starts here
    constexpr double kGroundR = 4.7e3, kFeedbackR = 51.0e3, kDriveR = 500.0e3, kFeedbackC = 51.0e-12;
    constexpr double kDiodeCeiling = 0.3;            // where the diodes hold the clipped part (full scale = 1)
    constexpr double kLevelMax = 2.7;                // Level 10; Level 5 is about unity at Drive 0

    double feedbackR (double drive) noexcept { return kFeedbackR + kDriveR * circuit::audioTaper (drive / 10.0); }
}

void Drive::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    maxBlockSize = maxBlock;
    diodeCurve.pos = diodeCurve.neg = { kDiodeCeiling, 0.0 };
    gDcIn = circuit::onePoleGain (10.0, fs);
    gMids = circuit::onePoleGain (kMidsHz, fs);
    gPassive = circuit::onePoleGain (kPassiveHz, fs);
    gDcOut = circuit::onePoleGain (15.0, fs);
    ease = circuit::follow (0.025, fs / kBlock);
    reset();
}

void Drive::reset() noexcept
{
    for (auto& c : channels)
    {
        c = {};
        c.diodes.reset (diodeCurve);
    }
    fresh = true;
}

void Drive::update() noexcept
{
    const double rf = feedbackR (drive.value);
    gain = rf / kGroundR;                                                  // the clipping branch: Rf / Rg above the mids' corner
    gFeedback = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * rf * kFeedbackC), fs);
    shelfGain = std::pow (10.0, (-4.0 + 2.0 * tone.value) / 20.0);         // Tone 0: -4 dB (dark) .. 10: +16 dB
    gShelf = circuit::onePoleGain (kShelfZeroHz * shelfGain, fs);
    outGain = kLevelMax * circuit::audioTaper (level.value / 10.0);
}

void Drive::process (float* const* x, int n, const DriveParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    drive.target = juce::jlimit (0.0, 10.0, (double) p.drive);
    tone.target = juce::jlimit (0.0, 10.0, (double) p.tone);
    level.target = juce::jlimit (0.0, 10.0, (double) p.level);
    if (fresh)
    {
        fresh = false;
        drive.snap (drive.target);
        tone.snap (tone.target);
        level.snap (level.target);
        update();
    }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double fromGain = gain, fromShelf = shelfGain, fromOut = outGain;
        bool moved = drive.step (ease);
        moved = tone.step (ease) || moved;
        moved = level.step (ease) || moved;
        if (moved) update();
        // gains glide sample by sample (a step per block would buzz); the filters' corners follow per block
        const double inv = 1.0 / (double) (end - start);
        const double dGain = (gain - fromGain) * inv, dShelf = (shelfGain - fromShelf) * inv, dOut = (outGain - fromOut) * inv;

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& c = channels[(size_t) ch];
            float* d = x[ch];
            double g = fromGain, sg = fromShelf, og = fromOut;
            for (int i = start; i < end; ++i)
            {
                g += dGain;
                sg += dShelf;
                og += dOut;
                const double in = c.dcIn.hp ((double) d[i], gDcIn);
                const double v = c.feedback.lp (g * c.mids.hp (in, gMids), gFeedback);
                double o = in + c.diodes.run (v, diodeCurve);
                o = c.shelf.highShelf (c.passive.lp (o, gPassive), gShelf, sg);
                d[i] = (float) c.dcOut.hp (og * o, gDcOut);
            }
        }
    }
    for (auto& c : channels)
        for (auto* f : { &c.dcIn, &c.mids, &c.feedback, &c.passive, &c.shelf, &c.dcOut }) f->flush();
}

} // namespace stg
