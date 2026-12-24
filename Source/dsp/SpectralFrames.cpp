#include "SpectralFrames.h"

namespace stg
{

void SpectralFrames::prepare (int order, bool inPieces)
{
    N = 1 << order;
    mask = 2 * N - 1;
    spread = inPieces;
    fft = fftForAudio (order);
    window.resize ((size_t) N);
    double sum = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double w = std::sin (st::dsp::kPi * i / N);       // squared: a Hann window, whose quarters add up to 2
        window[(size_t) i] = (float) w;
        sum += w;
    }
    sineNorm = (float) (2.0 / sum);
    for (auto* set : { &in[0], &in[1], &in[2], &in[3], &out[0], &out[1] }) set->resize ((size_t) (2 * N));
    for (auto& s : spectra) s.assign ((size_t) (2 * N), 0.0f);
    reset();
}

void SpectralFrames::release()
{
    N = mask = 0;
    fft = nullptr;
    window = {};
    in = {};
    out = {};
    spectra = {};
}

void SpectralFrames::reset() noexcept
{
    for (auto& r : in) std::fill (r.begin(), r.end(), 0.0f);
    for (auto& r : out) std::fill (r.begin(), r.end(), 0.0f);
    at = end = filled = 0;
    piece = pieces;
    alike = N;
}

void SpectralFrames::pass (float* const* x, const float* const* heard, int pos, int n) noexcept
{
    bool equal = true;
    for (size_t c = 0; c < 2; ++c)
    {
        float* io = x[c] + pos;
        const float* h = heard[c] + pos;
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) ((at + i) & mask);
            equal = equal && juce::exactlyEqual (io[i], h[i]);
            in[c][k] = io[i];
            in[2 + c][k] = h[i];
            io[i] = std::exchange (out[c][k], 0.0f);
        }
    }
    alike = equal ? juce::jmin (N, alike + n) : 0;
    at = (at + n) & mask;
    filled += n;
}

void SpectralFrames::analyse (int ring, int spectrum) noexcept
{
    float* w = spectra[(size_t) spectrum].data();
    const int from = (end - N) & mask, first = juce::jmin (N, 2 * N - from);
    juce::FloatVectorOperations::multiply (w, in[(size_t) ring].data() + from, window.data(), first);
    juce::FloatVectorOperations::multiply (w + first, in[(size_t) ring].data(), window.data() + first, N - first);
    // (the second half of the buffer is free: the parts, then together)
    float *re = w + N, *im = re + N / 2;
    fft->forwardUnscaled (w, re, im);
    const float scale = fft->forwardScale(), dc = scale * re[0], top = scale * im[0];
    for (int k = 0; k < N / 2; ++k) { w[2 * k] = scale * re[k]; w[2 * k + 1] = scale * im[k]; }
    w[0] = dc;
    w[N] = top;
    w[1] = w[N + 1] = 0.0f;
}

void SpectralFrames::synthesise (int channel) noexcept
{
    float* w = spectra[(size_t) channel].data();
    float *re = w + N, *im = re + N / 2;
    const float scale = 0.5f * fft->inverseScale(), top = scale * w[N];
    for (int k = 0; k < N / 2; ++k) { re[k] = scale * w[2 * k]; im[k] = scale * w[2 * k + 1]; }
    im[0] = top;
    fft->inverseUnscaled (re, im, w);
    const int from = (end + getLatencySamples() - N) & mask, first = juce::jmin (N, 2 * N - from);
    float* o = out[(size_t) channel].data();
    juce::FloatVectorOperations::addWithMultiply (o + from, w, window.data(), first);
    juce::FloatVectorOperations::addWithMultiply (o, w + first, window.data() + first, N - first);
}

} // namespace stg
