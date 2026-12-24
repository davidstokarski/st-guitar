#include "CabFile.h"
#include "Cab.h"
#include "Shared.h"

namespace stg
{

namespace
{
    using Cpx = std::complex<float>;
    constexpr double readRate = 48000.0;
    constexpr int order = 16, count = 1 << order;               // a second at 48 kHz, and room behind it

    bool toEnd() { return juce::Thread::currentThreadShouldExit(); }

    /** A windowed sinc as a table. */
    struct Sinc
    {
        static constexpr int zeros = 24, steps = 512;
        std::vector<float> table;

        Sinc()
        {
            auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 40; ++k) { term *= (x * 0.5 / k) * (x * 0.5 / k); sum += term; } return sum; };
            constexpr double beta = 9.0;
            const double norm = bessel (beta);
            table.resize ((size_t) (zeros * steps + 2));
            for (size_t i = 0; i < table.size(); ++i)
            {
                const double x = (double) i / steps, r = juce::jmin (1.0, x / zeros);
                const double sinc = i == 0 ? 1.0 : std::sin (st::dsp::kPi * x) / (st::dsp::kPi * x);
                table[i] = (float) (sinc * bessel (beta * std::sqrt (1.0 - r * r)) / norm);
            }
        }

        float at (double x) const noexcept
        {
            x = std::abs (x) * steps;
            const auto i = (size_t) x;
            if (i >= (size_t) (zeros * steps)) return 0.0f;
            const float t = (float) (x - (double) i);
            return table[i] + t * (table[i + 1] - table[i]);
        }
    };

    /** Samples at another rate (band-limited to the lower of the two), from `start` seconds on. Returns how many it wrote. */
    int resample (const std::vector<float>& in, double from, double to, double start, float scale, float* out, int capacity)
    {
        static const Sinc sinc;
        const int n = (int) in.size();
        const double ratio = to / from, first = start * from, cut = juce::jmin (1.0, ratio), reach = Sinc::zeros / cut;
        const int length = juce::jlimit (0, capacity, (int) std::ceil ((n - first) * ratio));
        for (int o = 0; o < length; ++o)
        {
            if ((o & 4095) == 0 && toEnd()) return -1;
            const double t = first + o / ratio;
            const int a = juce::jmax (0, (int) std::ceil (t - reach)), b = juce::jmin (n - 1, (int) std::floor (t + reach));
            double sum = 0.0;
            for (int k = a; k <= b; ++k) sum += (double) in[(size_t) k] * sinc.at (cut * (t - k));
            out[o] = scale * (float) (cut * sum);
        }
        return length;
    }

    double rateOf (const ImpulseResponse& f) noexcept { return juce::jlimit (8000.0, 768000.0, f.sampleRate); }

    /** Spectra of `count` points in one buffer. */
    struct Transform
    {
        SharedFft fft = sharedFft (order);
        std::vector<float> w = std::vector<float> ((size_t) count * 2);

        std::vector<Cpx> forward (const float* x, int n)
        {
            std::fill (w.begin(), w.end(), 0.0f);
            std::copy_n (x, juce::jmin (n, count), w.begin());
            fft->performRealOnlyForwardTransform (w.data(), true);
            std::vector<Cpx> to ((size_t) count / 2 + 1);
            for (size_t k = 0; k < to.size(); ++k) to[k] = { w[2 * k], w[2 * k + 1] };
            return to;
        }
        /** The spectrum that value (bin) describes, back in time: w[0 .. count - 1]. */
        template <typename Value>
        void inverse (Value&& value)
        {
            for (int k = 0; k <= count / 2; ++k)
            {
                const Cpx v = value (k);
                w[(size_t) (2 * k)] = v.real();
                w[(size_t) (2 * k + 1)] = v.imag();
                if (k > 0 && k < count / 2) { w[(size_t) (2 * (count - k))] = v.real(); w[(size_t) (2 * (count - k) + 1)] = -v.imag(); }
            }
            fft->performRealOnlyInverseTransform (w.data());
        }
        /** The same size of every partial tone with nothing before or beside the direct sound. */
        std::vector<Cpx> minimumPhase (const std::vector<Cpx>& x)
        {
            float most = 0.0f;
            for (auto& v : x) most = juce::jmax (most, std::abs (v));
            inverse ([&] (int k) { return Cpx (std::log (juce::jmax (1.0e-5f * most, std::abs (x[(size_t) k])))); });
            for (int i = 1; i < count / 2; ++i) w[(size_t) i] *= 2.0f;
            std::fill (w.begin() + count / 2 + 1, w.end(), 0.0f);
            fft->performRealOnlyForwardTransform (w.data(), true);
            std::vector<Cpx> to (x.size());
            for (size_t k = 0; k < to.size(); ++k) to[k] = std::polar (std::exp (w[2 * k]), w[2 * k + 1]);
            return to;
        }
        double at (int i) const noexcept { return w[(size_t) (i & (count - 1))]; }
        int strongest (int from, int to) const noexcept
        {
            int most = from;
            for (int i = from; i < to; ++i) if (std::abs (at (i)) > std::abs (at (most))) most = i;
            return most;
        }
    };

    float hertz (int bin) noexcept { return (float) (bin * readRate / count); }
    float weight (float hz) noexcept { return CabDesign::loudnessWeight (hz) / hz; }     // per octave there, per bin here (bins are even in Hz)
}

bool CabFile::read (std::shared_ptr<const ImpulseResponse> f)
{
    clear();
    start = 0.0;
    scale = 1.0f;
    const double fileRate = rateOf (*f);
    std::vector<float> x ((size_t) count);
    const int n = resample (f->samples, fileRate, readRate, 0.0, 1.0f, x.data(), count);
    if (n < 0) return false;

    // where to look: the direct sound is the loudest sample or not far before it, and what the room adds later says nothing
    int loudest = 0;
    for (int i = 0; i < n; ++i) if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) loudest])) loudest = i;
    if (n == 0 || ! (std::abs (x[(size_t) loudest]) > 1.0e-12f)) { file = std::move (f); return true; }
    const auto samples = [] (double seconds) { return juce::roundToInt (seconds * readRate); };
    const int from = juce::jmax (0, loudest - samples (0.06)), to = juce::jmin (n, from + samples (0.2));
    std::vector<float> direct (x.begin() + from, x.begin() + to);
    if (from > 0) for (int i = 0, m = samples (0.005); i < m; ++i) direct[(size_t) i] *= (float) i / (float) m;
    if (to < n)   for (int i = 0, m = samples (0.05); i < m; ++i) direct[direct.size() - 1 - (size_t) i] *= (float) i / (float) m;

    Transform t;
    const auto sound = t.forward (direct.data(), (int) direct.size());
    const auto least = t.minimumPhase (sound);
    if (toEnd()) return false;

    // when, and which way round, it is most like the same response with nothing before its direct sound: there that starts
    // (weighted as the ear hears it)
    double power = 0.0;
    t.inverse ([&] (int k)
    {
        const float hz = hertz (k);
        if (hz < 40.0f || hz > 8000.0f) return Cpx();
        power += 2.0 * (double) (weight (hz) * std::norm (sound[(size_t) k])) / count;
        return weight (hz) * sound[(size_t) k] * std::conj (least[(size_t) k]);
    });
    int begins = t.strongest (0, (int) direct.size());
    if (std::abs (t.at (begins)) < 0.5 * power)
    {
        // more room than direct sound: look only where it begins
        const float peak = std::abs (x[(size_t) loudest]);
        int onset = 0;
        while (std::abs (direct[(size_t) onset]) < 0.1f * peak) ++onset;
        begins = t.strongest (juce::jmax (0, onset - samples (0.001)), juce::jmin ((int) direct.size(), onset + samples (0.002)));
    }
    const float sign = t.at (begins) < 0.0 ? -1.0f : 1.0f;

    // that moment goes to `leadSeconds`, as in every design; exactly where, and between the samples, the reference of all
    // designs says (a pair of mics notices half a sample in its top octave)
    const auto reference = CabDesign::reference (readRate);
    const auto ours = t.forward (reference.data(), (int) reference.size());
    t.inverse ([&] (int k)
    {
        const float hz = hertz (k);
        return hz < 200.0f || hz > 8000.0f ? Cpx() : sign * weight (hz) * sound[(size_t) k] * std::conj (ours[(size_t) k]);
    });
    const int coarse = (int) std::lround (begins - (double) CabDesign::leadSeconds * readRate), reach = samples (0.00015);
    int best = coarse;
    for (int i = coarse - reach; i <= coarse + reach; ++i) if (t.at (i) > t.at (best)) best = i;
    const double left = t.at (best - 1), right = t.at (best + 1), bend = left - 2.0 * t.at (best) + right;
    const double cut = best + (bend < 0.0 ? juce::jlimit (-0.5, 0.5, 0.5 * (left - right) / bend) : 0.0);
    if (toEnd()) return false;

    const auto whole = t.forward (x.data(), n);
    double loud = 0.0, weights = 0.0;
    for (int k = 1; k <= count / 2; ++k)
    {
        const float hz = hertz (k);
        if (hz < 20.0f || hz > 20000.0f) continue;
        loud += (double) (weight (hz) * std::norm (whole[(size_t) k]));
        weights += (double) weight (hz);
    }
    if (loud > 1.0e-20) scale = (float) std::sqrt (weights / loud);

    double before = 0.0, energy = 0.0;
    for (int i = 0; i < n; ++i) { const double e = (double) x[(size_t) i] * x[(size_t) i]; energy += e; if (i < from + cut) before += e; }
    if (before > 1.0e-3 * energy)
    {
        // it rings before its sound (linear phase), so it can't start on time as it is: its minimum phase, the same tone
        const auto quiet = t.minimumPhase (whole);
        t.inverse ([&] (int k) { return k == count / 2 ? Cpx (std::abs (quiet[(size_t) k])) : quiet[(size_t) k]; });
        even.assign (t.w.begin(), t.w.begin() + n);
        start = (cut - begins) / readRate;
    }
    else
    {
        start = (from + cut) / readRate;
        scale *= sign;
    }
    file = std::move (f);
    return true;
}

int CabFile::write (double sampleRate, float* out, int capacity) const
{
    if (file == nullptr) return 0;
    const float gain = scale * (float) (readRate / sampleRate);         // more samples of the same wave are louder
    return even.empty() ? resample (file->samples, rateOf (*file), sampleRate, start, gain, out, capacity)
                        : resample (even, readRate, sampleRate, start, gain, out, capacity);
}

} // namespace stg
