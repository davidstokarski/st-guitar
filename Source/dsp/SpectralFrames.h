#pragma once
#include "Shared.h"
#include <complex>

namespace stg
{

/** Frames for work on spectra: N samples each, a quarter of that apart, square-root Hann windows both ways, so that spectra
    nobody touches give back the input. What goes into the bands is heard as well (its spectra are only read).

    A frame is a lot of work at once: at 192 kHz, with its 8192 samples, more than a third of the time of a buffer of 32. So
    at high rates it is done in pieces, one every 32 samples, and the sound comes 320 samples later (2 to 4 ms); at 44.1 and
    48 kHz it costs little and the latency stays N. Audio thread after prepare(), nothing allocates. */
class SpectralFrames
{
public:
    using Cpx = std::complex<float>;
    /** What the user of the frames does in pieces: work (0) .. work (own - 1), in this order, once the spectra are there. */
    static constexpr int own = 5;

    void prepare (int order, bool inPieces);
    void release();
    void reset() noexcept;
    bool isPrepared() const noexcept { return N > 0; }
    int getFftSize() const noexcept { return N; }
    int getHopSize() const noexcept { return N / 4; }
    int getNumBins() const noexcept { return N / 2 + 1; }
    int getLatencySamples() const noexcept { return N + (spread ? (pieces - 1) * step : 0); }
    /** |X| x this = the amplitude of a sine in the middle of a bin. */
    float getSineNormalisation() const noexcept { return sineNorm; }

    Cpx* getSpectrum (int channel) noexcept { return reinterpret_cast<Cpx*> (spectra[(size_t) channel].data()); }
    const Cpx* getHeardSpectrum (int channel) const noexcept { return reinterpret_cast<const Cpx*> (spectra[(size_t) (same ? channel : 2 + channel)].data()); }

    /** In place, two channels each. */
    template <typename Work>
    void process (float* const* x, const float* const* heard, int n, Work&& work) noexcept
    {
        for (int pos = 0; pos < n;)
        {
            const int m = juce::jmin (n - pos, step - filled % step);
            pass (x, heard, pos, m);
            pos += m;
            if (filled == getHopSize())
            {
                filled = 0;
                piece = 0;
                end = at;
                same = alike >= N;
            }
            if (filled % step != 0) continue;
            for (bool more = true; more && piece < pieces; more = ! spread, ++piece)
            {
                if (piece < 2) analyse (piece, piece);
                else if (piece < 4) { if (! same) analyse (piece, piece); }
                else if (piece < 4 + own) work (piece - 4);
                else synthesise (piece - 4 - own);
            }
        }
    }

private:
    static constexpr int step = 32, pieces = 4 + own + 2;       // four spectra, the user's work, two channels back

    int N = 0, mask = 0, at = 0, end = 0, filled = 0, piece = pieces, alike = 0;
    bool spread = false, same = false;
    float sineNorm = 1.0f;
    std::shared_ptr<st::dsp::RealFft> fft;
    std::vector<float> window;
    std::array<std::vector<float>, 4> in;                       // rings of 2 N: the two channels, then what is heard of them
    std::array<std::vector<float>, 2> out;
    std::array<std::vector<float>, 4> spectra;

    void pass (float* const* x, const float* const* heard, int pos, int n) noexcept;
    void analyse (int ring, int spectrum) noexcept;
    void synthesise (int channel) noexcept;
};

} // namespace stg
