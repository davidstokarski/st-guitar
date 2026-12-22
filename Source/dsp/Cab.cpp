#include "Cab.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    constexpr int kFresh = 4;

    /** The latest of something, from one thread to another, without locks (three slots: one written, one read, one between). */
    template <typename T>
    struct Mailbox
    {
        void clear() noexcept { shared.store (1); writing = 0; reading = 2; }
        void put (const T& v) noexcept
        {
            slots[(size_t) writing] = v;
            writing = shared.exchange (writing | kFresh, std::memory_order_acq_rel) & 3;
        }
        bool take (T& v) noexcept
        {
            if (! hasNews()) return false;
            reading = shared.exchange (reading, std::memory_order_acq_rel) & 3;
            v = slots[(size_t) reading];
            return true;
        }
        bool hasNews() const noexcept { return (shared.load (std::memory_order_acquire) & kFresh) != 0; }

        std::array<T, 3> slots {};
        std::atomic<int> shared { 1 };
        int writing = 0, reading = 2;
    };

    //==============================================================================
    /** One input, one impulse response, no latency. The first P samples of the response run as a plain filter, the samples
        up to Q in partitions of P through the FFT, everything after Q in partitions of Q (long responses of files cost little
        that way). New responses come from one other thread without locks and are faded in over the old one; both hear the
        same past, so nothing drops out while they change. */
    class Convolution
    {
    public:
        /** P and Q powers of two, Q a multiple of P. maxLength: of the responses. Allocates. */
        void prepare (int partition, int bigPartition, int maxLength, int fadeSamples)
        {
            P = partition;
            Q = juce::jmax (2 * P, bigPartition);
            midMax = Q / P - 1;
            lateMax = juce::jmax (0, (maxLength + Q - 1) / Q - 1);
            strideP = 2 * (P + 1);
            strideQ = 2 * (Q + 1);
            fadeLength = juce::jmax (1, (fadeSamples + P - 1) / P) * P;
            const auto order = [] (int n) { return juce::roundToInt (std::log2 ((double) n)); };
            fftP = std::make_unique<juce::dsp::FFT> (order (2 * P));
            fftQ = std::make_unique<juce::dsp::FFT> (order (2 * Q));
            writerP = std::make_unique<juce::dsp::FFT> (order (2 * P));
            writerQ = std::make_unique<juce::dsp::FFT> (order (2 * Q));
            for (auto& s : slots)
            {
                s.head.assign ((size_t) P, 0.0f);
                s.mid.assign ((size_t) (midMax * strideP), 0.0f);
                s.late.assign ((size_t) juce::jmax (1, lateMax * strideQ), 0.0f);
                s.midParts = s.lateParts = 0;
            }
            shared.store (2);
            writerSlot = 3; active = 0; previous = 1;
            histP.assign ((size_t) (2 * P), 0.0f);
            histQ.assign ((size_t) (2 * Q), 0.0f);
            pastP.assign ((size_t) (midMax * strideP), 0.0f);
            pastQ.assign ((size_t) juce::jmax (1, lateMax * strideQ), 0.0f);
            for (auto* v : { &midOut, &midBefore }) v->assign ((size_t) P, 0.0f);
            for (auto* v : { &lateOut, &lateBefore }) v->assign ((size_t) Q, 0.0f);
            workP.assign ((size_t) (4 * P), 0.0f);
            workQ.assign ((size_t) (4 * Q), 0.0f);
            sumP.assign ((size_t) strideP, 0.0f);
            sumQ.assign ((size_t) strideQ, 0.0f);
            writerWork.assign ((size_t) (4 * Q), 0.0f);
            clearPast();
        }

        int capacity() const noexcept { return (lateMax + 1) * Q; }

        /** Audio thread: forgets the past and any fade; a response that waits is taken over at once. */
        void reset() noexcept
        {
            clearPast();
            if ((shared.load (std::memory_order_acquire) & kFresh) != 0)
                active = shared.exchange (active, std::memory_order_acq_rel) & 3;
        }

        /** One other thread at a time: hands over a new response (cut to capacity()). */
        void write (const float* ir, int length)
        {
            auto& s = slots[(size_t) writerSlot];
            length = juce::jlimit (0, capacity(), length);
            for (int i = 0; i < P; ++i) s.head[(size_t) i] = i < length ? ir[i] : 0.0f;

            auto spectra = [this] (const float* from, int count, int size, juce::dsp::FFT& f, float* to)
            {
                std::fill (writerWork.begin(), writerWork.begin() + 4 * size, 0.0f);
                std::copy_n (from, count, writerWork.begin());
                f.performRealOnlyForwardTransform (writerWork.data(), true);
                for (int k = 0; k <= size; ++k) { to[k] = writerWork[(size_t) (2 * k)]; to[size + 1 + k] = writerWork[(size_t) (2 * k + 1)]; }
            };
            s.midParts = juce::jlimit (0, midMax, (length - P + P - 1) / P);
            for (int p = 0; p < s.midParts; ++p)
            {
                const int start = (p + 1) * P;
                spectra (ir + start, juce::jmin (P, length - start), P, *writerP, s.mid.data() + p * strideP);
            }
            s.lateParts = juce::jlimit (0, lateMax, (length - Q + Q - 1) / Q);
            for (int p = 0; p < s.lateParts; ++p)
            {
                const int start = (p + 1) * Q;
                spectra (ir + start, juce::jmin (Q, length - start), Q, *writerQ, s.late.data() + p * strideQ);
            }
            writerSlot = shared.exchange (writerSlot | kFresh, std::memory_order_acq_rel) & 3;
        }

        /** Audio thread, n <= kMaxChunk: out = in convolved (overwritten). */
        void process (const float* in, float* out, int n) noexcept
        {
            for (int pos = 0; pos < n;)
            {
                // a new response starts with a partition, so that the plain filter and the partitions always belong together
                if (fillP == 0 && fadeLeft == 0 && (shared.load (std::memory_order_acquire) & kFresh) != 0)
                {
                    const int fresh = shared.exchange (previous, std::memory_order_acq_rel) & 3;
                    previous = active;
                    active = fresh;
                    fadeLeft = fadeLength;
                    std::swap (midOut, midBefore);
                    std::swap (lateOut, lateBefore);
                    makeMid (slots[(size_t) active], midOut);
                    makeLate (slots[(size_t) active], lateOut);
                }

                const int m = juce::jmin (n - pos, P - fillP);
                float* now = histP.data() + P + fillP;
                std::copy_n (in + pos, m, now);
                std::copy_n (in + pos, m, histQ.data() + Q + fillQ);

                float* d = out + pos;
                render (slots[(size_t) active], midOut, lateOut, now, d, m);
                if (fadeLeft > 0)
                {
                    float before[kMaxChunk];
                    render (slots[(size_t) previous], midBefore, lateBefore, now, before, m);
                    const float stepAngle = 0.5f * juce::MathConstants<float>::pi / (float) fadeLength;
                    for (int i = 0; i < m; ++i)
                    {
                        const float s = std::sin (stepAngle * (float) (fadeLeft - i - 1));      // weight of the old one
                        d[i] += s * s * (before[i] - d[i]);
                    }
                    fadeLeft -= m;
                }
                fillP += m;
                fillQ += m;
                pos += m;
                if (fillP == P) { fillP = 0; nextP(); }
                if (fillQ == Q) { fillQ = 0; nextQ(); }
            }
        }

        bool isFading() const noexcept { return fadeLeft > 0 || (shared.load (std::memory_order_acquire) & kFresh) != 0; }

    private:
        struct Slot
        {
            std::vector<float> head;                 // the first P samples
            std::vector<float> mid;                  // [partition][re: P + 1, im: P + 1]: from P to Q
            std::vector<float> late;                 // [partition][re: Q + 1, im: Q + 1]: from Q on
            int midParts = 0, lateParts = 0;         // in use
        };
        int P = 64, Q = 1024, midMax = 0, lateMax = 0, strideP = 0, strideQ = 0, fadeLength = 1;
        std::unique_ptr<juce::dsp::FFT> fftP, fftQ, writerP, writerQ;
        std::array<Slot, 4> slots;
        std::atomic<int> shared { 2 };
        int writerSlot = 3, active = 0, previous = 1;

        // audio thread
        std::vector<float> histP, histQ;             // the last block and the one being filled
        std::vector<float> pastP, pastQ;             // rings of the input's spectra
        int newestP = 0, newestQ = 0, knownP = 0, knownQ = 0, fillP = 0, fillQ = 0, fadeLeft = 0;
        std::vector<float> midOut, midBefore;        // what the partitions add to the current block of P (new and old response)
        std::vector<float> lateOut, lateBefore;      // ... and to the current block of Q
        std::vector<float> workP, workQ, sumP, sumQ;

        // writer
        std::vector<float> writerWork;

        void clearPast() noexcept
        {
            std::fill (histP.begin(), histP.end(), 0.0f);
            std::fill (histQ.begin(), histQ.end(), 0.0f);
            for (auto* v : { &midOut, &midBefore, &lateOut, &lateBefore }) std::fill (v->begin(), v->end(), 0.0f);
            newestP = newestQ = knownP = knownQ = fillP = fillQ = fadeLeft = 0;  // the rings count as empty: nothing to clear
        }

        void render (const Slot& s, const std::vector<float>& mid, const std::vector<float>& late, const float* now, float* d, int m) noexcept
        {
            const float* a = mid.data() + fillP;
            const float* b = late.data() + fillQ;
            for (int i = 0; i < m; ++i) d[i] = a[i] + b[i];
            const float* h = s.head.data();
            for (int k = 0; k + 3 < P; k += 4)          // four taps at a time
            {
                const float h0 = h[k], h1 = h[k + 1], h2 = h[k + 2], h3 = h[k + 3];
                const float* x = now - k;
                for (int i = 0; i < m; ++i) d[i] += h0 * x[i] + h1 * x[i - 1] + h2 * x[i - 2] + h3 * x[i - 3];
            }
        }

        void nextP() noexcept
        {
            if (midMax > 0)
            {
                newestP = newestP + 1 == midMax ? 0 : newestP + 1;
                knownP = juce::jmin (midMax, knownP + 1);
                std::copy (histP.begin(), histP.end(), workP.begin());
                std::fill (workP.begin() + 2 * P, workP.end(), 0.0f);
                fftP->performRealOnlyForwardTransform (workP.data(), true);
                float* x = pastP.data() + newestP * strideP;
                for (int k = 0; k <= P; ++k) { x[k] = workP[(size_t) (2 * k)]; x[P + 1 + k] = workP[(size_t) (2 * k + 1)]; }
            }
            std::copy (histP.begin() + P, histP.end(), histP.begin());
            makeMid (slots[(size_t) active], midOut);
            if (fadeLeft > 0) makeMid (slots[(size_t) previous], midBefore);
        }

        void nextQ() noexcept
        {
            if (lateMax > 0)
            {
                newestQ = newestQ + 1 == lateMax ? 0 : newestQ + 1;
                knownQ = juce::jmin (lateMax, knownQ + 1);
                std::copy (histQ.begin(), histQ.end(), workQ.begin());
                std::fill (workQ.begin() + 2 * Q, workQ.end(), 0.0f);
                fftQ->performRealOnlyForwardTransform (workQ.data(), true);
                float* x = pastQ.data() + newestQ * strideQ;
                for (int k = 0; k <= Q; ++k) { x[k] = workQ[(size_t) (2 * k)]; x[Q + 1 + k] = workQ[(size_t) (2 * k + 1)]; }
            }
            std::copy (histQ.begin() + Q, histQ.end(), histQ.begin());
            makeLate (slots[(size_t) active], lateOut);
            if (fadeLeft > 0) makeLate (slots[(size_t) previous], lateBefore);
        }

        /** Sums partitions * past spectra and returns the second half of the inverse (overlap-save): what they add to the
            block that starts now. */
        static void accumulate (const float* past, const float* parts, int count, int newest, int ringSize, int size, int stride,
                                float* sum, std::vector<float>& work, juce::dsp::FFT& f, std::vector<float>& out) noexcept
        {
            if (count == 0) { std::fill (out.begin(), out.end(), 0.0f); return; }
            const int half = size + 1;
            std::fill (sum, sum + stride, 0.0f);
            float* __restrict yr = sum;
            float* __restrict yi = sum + half;
            for (int p = 0; p < count; ++p)
            {
                const int at = newest - p < 0 ? newest - p + ringSize : newest - p;
                const float* xr = past + at * stride;
                const float* xi = xr + half;
                const float* hr = parts + p * stride;
                const float* hi = hr + half;
                for (int k = 0; k < half; ++k)
                {
                    yr[k] += xr[k] * hr[k] - xi[k] * hi[k];
                    yi[k] += xr[k] * hi[k] + xi[k] * hr[k];
                }
            }
            for (int k = 0; k <= size; ++k) { work[(size_t) (2 * k)] = yr[k]; work[(size_t) (2 * k + 1)] = yi[k]; }
            for (int k = 1; k < size; ++k) { work[(size_t) (2 * (2 * size - k))] = yr[k]; work[(size_t) (2 * (2 * size - k) + 1)] = -yi[k]; }
            f.performRealOnlyInverseTransform (work.data());
            std::copy (work.begin() + size, work.begin() + 2 * size, out.begin());
        }

        void makeMid (const Slot& s, std::vector<float>& out) noexcept
        {
            accumulate (pastP.data(), s.mid.data(), juce::jmin (s.midParts, knownP), newestP, midMax, P, strideP, sumP.data(), workP, *fftP, out);
        }

        void makeLate (const Slot& s, std::vector<float>& out) noexcept
        {
            accumulate (pastQ.data(), s.late.data(), juce::jmin (s.lateParts, knownQ), newestQ, lateMax, Q, strideQ, sumQ.data(), workQ, *fftQ, out);
        }
    };

    //==============================================================================
    /** A windowed sinc as a table, for resampling the responses of files (worker). */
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
                const double sinc = i == 0 ? 1.0 : std::sin (kPi * x) / (kPi * x);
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

    /** A file's response at another rate (band-limited to the lower of the two). Returns the samples written. */
    int resample (const ImpulseResponse& file, double rate, float* out, int maxOut)
    {
        static const Sinc sinc;
        const auto& in = file.samples;
        const int n = (int) in.size();
        const double from = juce::jlimit (8000.0, 768000.0, file.sampleRate);
        const double ratio = rate / from;
        const int count = juce::jlimit (0, maxOut, (int) std::ceil (n * ratio));
        if (std::abs (ratio - 1.0) < 1.0e-9)
        {
            std::copy_n (in.data(), count, out);
            return count;
        }
        const double cut = juce::jmin (1.0, ratio), reach = Sinc::zeros / cut;
        for (int o = 0; o < count; ++o)
        {
            const double t = o / ratio;
            const int a = juce::jmax (0, (int) std::ceil (t - reach)), b = juce::jmin (n - 1, (int) std::floor (t + reach));
            double sum = 0.0;
            for (int k = a; k <= b; ++k) sum += (double) in[(size_t) k] * sinc.at (cut * (t - k));
            out[o] = (float) (cut * sum);
        }
        return count;
    }

    /** Where the parameters start (their defaults): the left side a Dynamic 57 close on the cap edge, the right side a Ribbon
        121 further out on the cone. */
    CabParams defaultCab() noexcept
    {
        CabParams p;
        auto& r = p.mics[1];
        r.model = MicModel::ribbon121;
        r.speaker = 3;
        r.position = 0.48f;
        r.distanceCm = 15.0f;
        r.pan = 0.3f;
        r.roomOn = false;
        r.roomDb = limits::roomOffDb;
        return p;
    }
}

//==============================================================================
struct Cab::Impl : private juce::Thread
{
    Impl() : juce::Thread ("ST Guitar cab")
    {
        const auto d = defaultCab();
        for (int i = 0; i < limits::numSides; ++i) sides[(size_t) i].sent = CabDesignInput::from (d.mics[(size_t) i], d.head);
    }
    ~Impl() override { stopThread (4000); }

    enum class Made { nothing, design, file };

    struct Side
    {
        Convolution convolution;

        // audio thread
        CabDesignInput sent;                         // what was last asked of the worker
        LinearSmoother outL, outR, sendL, sendR;
        bool asleep = false;                         // off and faded out: not run

        // from the audio thread to the worker
        Mailbox<CabDesignInput> mailbox;
        std::atomic<bool> busy { false };

        // worker
        CabDesignInput wanted;
        Made made = Made::nothing;
        CabDesignInput madeInput;
        std::shared_ptr<const ImpulseResponse> madeFile;
        std::atomic<const ImpulseResponse*> playing { nullptr };    // what was made, for isDesigning(): the file, or nullptr
        std::atomic<bool> designed { false };                        // ... or a design
    };

    double fs = 48000.0;
    int designLength = 0;
    std::array<Side, limits::numSides> sides;
    bool fresh = true;

    // the files, from the message thread to the worker
    mutable juce::CriticalSection filesLock;
    std::array<std::shared_ptr<const ImpulseResponse>, limits::numSides> files;

    // the worker's (and prepare's, while the worker stands still)
    CabDesigner designer;
    std::vector<float> ir;

    //==============================================================================
    void prepare (double sampleRate, const CabParams& p)
    {
        stopThread (4000);
        fs = sampleRate;
        const int factor = fs < 50000.0 ? 1 : fs < 100000.0 ? 2 : 4;      // the same partitions in time at every rate
        const int partition = 64 * factor, big = 1024 * factor;
        designLength = (int) std::ceil (CabDesign::responseSeconds * fs);
        designer.prepare (fs, designLength);
        const int longest = (int) std::ceil ((limits::maxIrSeconds + CabDesign::leadSeconds) * fs) + 1;
        for (auto& s : sides)
        {
            s.convolution.prepare (partition, big, juce::jmax (longest, designLength), (int) (fs * 0.025));
            for (auto* g : { &s.outL, &s.outR, &s.sendL, &s.sendR }) g->prepare (fs, 20.0);
            s.mailbox.clear();
            s.busy.store (false);
            s.made = Made::nothing;
            s.madeFile.reset();
            s.playing.store (nullptr);
            s.designed.store (false);
            s.asleep = false;
        }
        ir.assign ((size_t) sides[0].convolution.capacity(), 0.0f);

        // the first responses, at once
        for (int i = 0; i < limits::numSides; ++i)
        {
            auto& s = sides[(size_t) i];
            s.sent = s.wanted = CabDesignInput::from (p.mics[(size_t) i], p.head);
            update (i);
            s.convolution.reset();
        }
        fresh = true;
        startThread (juce::Thread::Priority::normal);
    }

    void prepare (double sampleRate)
    {
        CabParams p = defaultCab();
        for (int i = 0; i < limits::numSides; ++i)
        {
            const auto& in = sides[(size_t) i].sent;
            auto& m = p.mics[(size_t) i];
            m.cab = in.cab; m.speaker = in.speaker; m.model = in.mic; m.position = in.position; m.distanceCm = in.distanceCm;
        }
        prepare (sampleRate, p);
    }

    void reset() noexcept
    {
        for (auto& s : sides) { s.convolution.reset(); s.asleep = false; }
        fresh = true;
    }

    void setFile (int side, std::shared_ptr<const ImpulseResponse> file)
    {
        {
            const juce::ScopedLock sl (filesLock);
            files[(size_t) side] = std::move (file);
        }
        notify();
    }

    std::shared_ptr<const ImpulseResponse> getFile (int side) const
    {
        const juce::ScopedLock sl (filesLock);
        return files[(size_t) side];
    }

    //==============================================================================
    /** Makes and hands over what a side should play, unless it plays it already. The worker (or prepare). */
    bool update (int index)
    {
        auto& s = sides[(size_t) index];
        s.busy.store (true);
        CabDesignInput in;
        if (s.mailbox.take (in)) s.wanted = in;
        const auto file = getFile (index);
        bool worked = false;
        if (file != nullptr)
        {
            if (s.made != Made::file || s.madeFile != file)
            {
                const int n = designer.align (ir.data(), resample (*file, fs, ir.data(), (int) ir.size()), (int) ir.size());
                std::fill (ir.begin() + n, ir.end(), 0.0f);
                designer.normalise (ir.data(), n);
                s.convolution.write (ir.data(), juce::jmax (1, n));
                s.made = Made::file;
                s.madeFile = file;
                s.playing.store (file.get());
                s.designed.store (false);
                worked = true;
            }
        }
        else if (s.made != Made::design || ! (s.madeInput == s.wanted))
        {
            designer.design (s.wanted, ir.data());
            s.convolution.write (ir.data(), designLength);
            s.made = Made::design;
            s.madeInput = s.wanted;
            s.madeFile.reset();
            s.playing.store (nullptr);
            s.designed.store (true);
            worked = true;
        }
        s.busy.store (false);
        return worked;
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            const auto start = juce::Time::getMillisecondCounterHiRes();
            bool worked = false;
            for (int i = 0; i < limits::numSides; ++i) worked = update (i) || worked;
            // a design every 20 ms or so while a knob turns is plenty, and leaves the machine alone
            const int pause = worked ? juce::jlimit (2, 20, 20 - (int) (juce::Time::getMillisecondCounterHiRes() - start)) : 6;
            wait (pause);
        }
    }

    bool isDesigning() const noexcept
    {
        for (size_t i = 0; i < sides.size(); ++i)
        {
            const auto& s = sides[i];
            if (s.mailbox.hasNews() || s.busy.load()) return true;
            const juce::ScopedTryLock sl (filesLock);
            if (! sl.isLocked()) return true;
            const auto* file = files[i].get();
            if (file != nullptr ? s.playing.load() != file : ! s.designed.load()) return true;
        }
        return false;
    }

    //==============================================================================
    void process (float* const* x, int n, const CabParams& p, float* const* send, std::array<float, limits::numSides>& levels) noexcept
    {
        float mono[kMaxChunk], y[kMaxChunk];
        for (int i = 0; i < n; ++i)
        {
            const float v = 0.5f * (x[0][i] + x[1][i]);
            mono[i] = std::isfinite (v) ? v : 0.0f;
        }
        std::fill_n (x[0], n, 0.0f);
        std::fill_n (x[1], n, 0.0f);
        std::fill_n (send[0], n, 0.0f);
        std::fill_n (send[1], n, 0.0f);

        for (int index = 0; index < limits::numSides; ++index)
        {
            auto& s = sides[(size_t) index];
            const auto& m = p.mics[(size_t) index];
            if (const auto want = CabDesignInput::from (m, p.head); ! (want == s.sent))
            {
                s.sent = want;
                s.mailbox.put (want);
            }

            const float level = m.on ? dbToGain (m.levelDb) * (m.phase ? -1.0f : 1.0f) : 0.0f;
            const auto [gl, gr] = equalPowerPan (m.pan);
            const float room = m.on && m.roomOn ? dbToGain (m.roomDb) : 0.0f;
            const float targets[4] { level * gl, level * gr, level * gl * room, level * gr * room };
            LinearSmoother* gains[4] { &s.outL, &s.outR, &s.sendL, &s.sendR };
            bool moving = false, sounding = false;
            for (int k = 0; k < 4; ++k)
            {
                if (fresh) gains[k]->setCurrentAndTarget (targets[k]);
                else gains[k]->setTarget (targets[k]);
                moving = moving || gains[k]->isSmoothing();
                sounding = sounding || std::abs (gains[k]->getCurrent()) > 0.0f;
            }
            if (! moving && ! sounding)                  // off, and faded out: silent, and it costs nothing
            {
                levels[(size_t) index] = 0.0f;
                s.asleep = true;
                continue;
            }
            if (s.asleep)                                 // back: from an empty past (it fades in)
            {
                s.convolution.reset();
                s.asleep = false;
            }

            s.convolution.process (mono, y, n);
            float power = 0.0f;
            for (int i = 0; i < n; ++i) power += y[i] * y[i];
            if (moving)
                for (int i = 0; i < n; ++i)
                {
                    const float v = y[i];
                    x[0][i] += v * s.outL.getNext();
                    x[1][i] += v * s.outR.getNext();
                    send[0][i] += v * s.sendL.getNext();
                    send[1][i] += v * s.sendR.getNext();
                }
            else
            {
                const float a = s.outL.getCurrent(), b = s.outR.getCurrent(), c = s.sendL.getCurrent(), d = s.sendR.getCurrent();
                for (int i = 0; i < n; ++i)
                {
                    const float v = y[i];
                    x[0][i] += v * a;
                    x[1][i] += v * b;
                    send[0][i] += v * c;
                    send[1][i] += v * d;
                }
            }
            // before the pan: the pan's gains are of equal power
            const float gain = std::sqrt (s.outL.getCurrent() * s.outL.getCurrent() + s.outR.getCurrent() * s.outR.getCurrent());
            levels[(size_t) index] = n > 0 ? gain * std::sqrt (power / (float) n) : 0.0f;
        }
        fresh = false;
    }
};

//==============================================================================
Cab::Cab() : impl (std::make_unique<Impl>()) {}
Cab::~Cab() = default;

void Cab::prepare (double sampleRate)
{
    fs = sampleRate;
    impl->prepare (sampleRate);
    rms.fill (0.0f);
}

void Cab::prepare (double sampleRate, const CabParams& startWith)
{
    fs = sampleRate;
    impl->prepare (sampleRate, startWith);
    rms.fill (0.0f);
}

void Cab::reset() noexcept
{
    impl->reset();
    rms.fill (0.0f);
}

void Cab::setImpulseResponse (int side, std::shared_ptr<const ImpulseResponse> ir)
{
    impl->setFile (juce::jlimit (0, limits::numSides - 1, side), std::move (ir));
}

std::shared_ptr<const ImpulseResponse> Cab::getImpulseResponse (int side) const
{
    return impl->getFile (juce::jlimit (0, limits::numSides - 1, side));
}

void Cab::process (float* const* x, int n, const CabParams& p, float* const* roomSend) noexcept
{
    impl->process (x, n, p, roomSend, rms);
}

bool Cab::isDesigning() const noexcept { return impl->isDesigning(); }

bool Cab::waitForDesigns (int timeoutMs) const
{
    const auto end = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    while (isDesigning())
    {
        if (juce::Time::getMillisecondCounterHiRes() > end) return false;
        juce::Thread::sleep (1);
    }
    return true;
}

} // namespace stg
