#pragma once
#include "Settings.h"

namespace stg
{

/** Listens to one ringing string and says how fast its first partial swings: 27 Hz (below a five-string bass's low B) to 1.4 kHz.
    The engine feeds it the input (after the input gain) while the tuner is open. It knows no notes: what is shown, and against
    which reference pitch, is TunerNeedle's part. Chords, hiss and mains hum show nothing. */
class Tuner
{
public:
    static constexpr double kLowestHz = 26.0, kHighestHz = 1450.0;

    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Listens only. Two channels, n <= kMaxChunk. */
    void process (const float* const* x, int n) noexcept;

    struct Reading { float hz = 0.0f, level = -100.0f; };                // 0 Hz = nothing to read; the level in dBFS
    /** Any thread: both values of one moment. */
    Reading read() const noexcept
    {
        const uint64_t bits = shared.load (std::memory_order_relaxed);
        return { std::bit_cast<float> ((uint32_t) bits), std::bit_cast<float> ((uint32_t) (bits >> 32)) };
    }

private:
    /*  How it listens. The middle of the input, without its rumble, is taken down to about 8 kHz into a ring; a second ring holds it
        low-passed at 1 kHz. Every 8 ms (16 ms once it follows a note) an analysis starts; its steps are spread over the audio
        chunks by the work they are, so no chunk carries much:
          1..2  the period, from the soft ring: for every lag the likeness (normalised square difference) of the last stretch of
                sound with what was one lag before. The stretch grows with the lag, so a high string is read from its last few
                milliseconds and a low one as soon as two of its periods are there.
          3     the shortest lag that is as good as the best; its partials tell octaves, and chords (whose common root nobody plays)
          4..5  the partials one by one: each is turned down to standstill and its phase followed through 2 to 7 windows over up to a
                third of a second (never across a pick)
          6     all partials' frequencies agree on one first partial and one stiffness (least squares)
          7     how much of all that sounds these partials explain: nearly everything for one string, less for a chord. A note
                counts once it has been heard twice in a row. */
    static constexpr int kRing = 8192, kFrame = 2816, kPartials = 8, kWindows = 7;
    double fs = 48000.0, rate = 8000.0;
    int factor = 6, phase = 0;
    st::dsp::Biquad highPass, guard[3], softer[2], bright;
    std::vector<float> ring, softRing, frame, soft, window, turned[2];
    std::vector<double> squares;
    int64_t written = 0, noteStart = 0, trackedStart = 0;
    int sinceHop = 0, stage = 0, minLag = 4, maxLag = 310, longest = 2560;
    double credit = 0.0, workRate = 0.0;           // the work it may do: about 200 000 products an analysis, spread evenly

    // picks: the energy above 2 kHz in 4 ms pieces
    static constexpr int kPieces = 12;
    std::array<double, kPieces> pieces {};
    double piece = 0.0;
    int pieceLength = 192, pieceCount = 0, pieceAt = 0;

    // one analysis
    std::vector<float> like;
    int available = 0, lagsDone = 0, lagsKnown = 0, windows = 0, windowLength = 0, windowHop = 0, partial = 0, partialsUsed = 0;
    float clarity = 0.0f;
    double coarse = 0.0, level = 0.0, start = 0.0;
    struct Partial { double hz = 0.0, size = 0.0, spread = 0.0; } partials[kPartials + 1];
    double found = 0.0, share = 1.0, shareScale = 0.0;
    int sharePeriods = 0, sharePartial = 0, shareLast = 0, shareLength = 0;
    // the note that is followed
    double stiffness = 8.0e-5, stiffnessSure = 0.0, tracked = 0.0, candidate = 0.0;
    int agreed = 0, missed = 0, doubtful = 0;
    // picks and hum
    double sincePick = 1.0e6, loudestSince = 0.0;  // seconds; the loudest level since then
    double sinceClear = 1.0e6;                     // seconds since a string was read beyond doubt
    double mains = 0.0, mainsLevel = 0.0;          // 50 or 60 once its hum was heard with nothing picked
    int64_t lastAnalysis = 0;

    std::atomic<uint64_t> shared { 0 };

    /** One step; returns the work it took (products). */
    int analyseStep() noexcept;
    void compareLags (int from, int to) noexcept;
    double placeOf (int lag) const noexcept;
    double rooted (double period) noexcept;
    bool choosePeriod() noexcept;
    void preparePartials() noexcept;
    void followPartial (int n) noexcept;
    double fit() noexcept;
    void prepareShare() noexcept;
    int shareStep() noexcept;
    void decide (double hz) noexcept;
    double mainsOf (double hz) const noexcept;
    double sizeAt (double hz, int length) noexcept;
    void turn (double hz, int from, int length) noexcept;
    void publish (double hz) noexcept;
};

} // namespace stg
