#include "Cab.h"
#include "CabFile.h"
#include <semaphore>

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
        /** Returns false while the last one is still waiting: whoever takes it takes this one instead. */
        bool put (const T& v) noexcept
        {
            slots[(size_t) writing] = v;
            const int was = shared.exchange (writing | kFresh, std::memory_order_acq_rel);
            writing = was & 3;
            return (was & kFresh) == 0;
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
        up to 2 Q in partitions of P through the FFT, everything after that in partitions of Q (long responses of files cost
        little that way). The partitions of Q add to the block after the next, so their work has the length of a block: it is
        done in pieces, one per P samples, and no chunk has to do it all.

        New responses come from one other thread without locks. What one adds to the sound that plays right now is worked out
        in the same pieces, then it is faded in over the old one; both hear the same past, so nothing drops out.

        How much of the past is kept goes by the longest response so far, not by the longest there may be: a second at 192 kHz
        is more than a megabyte, and designs need a tenth of it. The writer brings the longer ring along with the response. */
    class Convolution
    {
    public:
        /** P and Q powers of two, Q a multiple of P. maxLength: of the responses. `ahead` (P / 2 plus a multiple of P): how far
            into its first blocks it starts, so that two of them don't work in the same chunk. Allocates. */
        void prepare (int partition, int bigPartition, int maxLength, int fadeSamples, int ahead)
        {
            P = partition;
            Q = bigPartition;
            startAt = ahead;
            midMax = 2 * Q / P - 1;
            lateMax = juce::jmax (0, (maxLength + Q - 1) / Q - 2);
            ringQ = 1;
            ringMade.store (1);
            strideP = 2 * P;
            strideQ = 2 * Q;
            fadeLength = juce::jmax (1, (fadeSamples + P - 1) / P) * P;
            const auto order = [] (int n) { return juce::roundToInt (std::log2 ((double) n)); };
            fftP = fftForAudio (order (2 * P));
            fftQ = fftForAudio (order (2 * Q));
            writerP = fftForAudio (order (2 * P));
            writerQ = fftForAudio (order (2 * Q));
            for (auto& s : slots)
            {
                s.head.assign ((size_t) P, 0.0f);
                s.mid.assign ((size_t) (midMax * strideP), 0.0f);
                s.late = {};
                s.past = {};
                s.midParts = s.lateParts = 0;
            }
            shared.store (2);
            writerSlot = 3;
            for (auto& v : voices)
            {
                v.mid.assign ((size_t) P, 0.0f);
                for (auto& l : v.late) l.assign ((size_t) Q, 0.0f);
            }
            now.slot = 0;
            before.slot = 1;
            coming = false;
            histP.assign ((size_t) (2 * P), 0.0f);
            histQ.assign ((size_t) (2 * Q), 0.0f);
            pastP.assign ((size_t) (midMax * strideP), 0.0f);
            pastQ.assign ((size_t) (ringQ * strideQ), 0.0f);
            sumP.assign ((size_t) strideP, 0.0f);
            sumQ.assign ((size_t) strideQ, 0.0f);
            writerWork.assign ((size_t) (2 * Q), 0.0f);
            clearPast();
        }

        int capacity() const noexcept { return (lateMax + 2) * Q; }

        /** Audio thread: forgets the past and any fade; the last response that came is taken over at once. */
        void reset() noexcept
        {
            clearPast();
            if (coming) { std::swap (now.slot, before.slot); std::swap (now.slot, next.slot); coming = false; }
            if (hasNews())
            {
                now.slot = shared.exchange (now.slot, std::memory_order_acq_rel) & 3;
                lengthen (slots[(size_t) now.slot]);
            }
        }

        /** One other thread at a time: hands over a new response (cut to capacity()). Allocates when its length is another one
            than the last ones had: designs are short, and only the files that are long take the room of long ones. */
        void write (const float* ir, int length)
        {
            auto& s = slots[(size_t) writerSlot];
            length = juce::jlimit (0, capacity(), length);
            for (int i = 0; i < P; ++i) s.head[(size_t) i] = i < length ? ir[i] : 0.0f;

            // (the scale of all three transforms is in the response)
            auto spectra = [&] (int start, int parts, int size, st::dsp::RealFft& f, float* to)
            {
                const float scale = f.forwardScale() * f.forwardScale() * f.inverseScale();
                for (int p = 0; p < parts; ++p, start += size, to += 2 * size)
                {
                    std::fill (writerWork.begin(), writerWork.begin() + 2 * size, 0.0f);
                    juce::FloatVectorOperations::copyWithMultiply (writerWork.data(), ir + start, scale, juce::jmin (size, length - start));
                    f.forwardUnscaled (writerWork.data(), to, to + size);
                }
            };
            s.midParts = juce::jlimit (0, midMax, (length - 1) / P);
            spectra (P, s.midParts, P, *writerP, s.mid.data());
            s.lateParts = juce::jlimit (0, lateMax, (length - 1) / Q - 1);
            if (const auto room = (size_t) (s.lateParts * strideQ); s.late.size() != room) s.late = std::vector<float> (room);
            spectra (2 * Q, s.lateParts, Q, *writerQ, s.late.data());
            if (s.lateParts >= ringMade.load (std::memory_order_acquire)) s.past = std::vector<float> ((size_t) ((s.lateParts + 1) * strideQ));
            else s.past = {};
            writerSlot = shared.exchange (writerSlot | kFresh, std::memory_order_acq_rel) & 3;
        }

        /** Audio thread, n <= kMaxChunk: out = in convolved (overwritten). */
        void process (const float* in, float* out, int n) noexcept
        {
            for (int pos = 0; pos < n;)
            {
                // a new response starts with a partition, so that the plain filter and the partitions always belong together
                if (coming && fillP == 0 && next.ready[0] && next.ready[1])
                {
                    std::swap (before, now);
                    std::swap (now, next);
                    coming = false;
                    fadeLeft = fadeLength;
                    makeMid (now);
                }

                const int m = juce::jmin (n - pos, P - fillP);
                float* x = histP.data() + P + fillP;
                std::copy_n (in + pos, m, x);
                std::copy_n (in + pos, m, histQ.data() + Q + fillQ);

                float* d = out + pos;
                render (now, x, d, m);
                if (fadeLeft > 0)
                {
                    float old[kMaxChunk];
                    render (before, x, old, m);
                    const float stepAngle = 0.5f * juce::MathConstants<float>::pi / (float) fadeLength;
                    for (int i = 0; i < m; ++i)
                    {
                        const float s = std::sin (stepAngle * (float) (fadeLeft - i - 1));      // weight of the old one
                        d[i] += s * s * (old[i] - d[i]);
                    }
                    fadeLeft -= m;
                }
                fillP += m;
                fillQ += m;
                pos += m;
                if (fillP == P)
                {
                    fillP = 0;
                    nextP();
                    if (fillQ == Q) { fillQ = 0; nextQ(); }
                    else workOnLate();
                }
            }
        }

        bool isFading() const noexcept { return fadeLeft > 0 || coming || hasNews(); }

    private:
        struct Slot
        {
            std::vector<float> head;                 // the first P samples
            std::vector<float> mid;                  // [partition][re: P, im: P]: from P to 2 Q (im[0] is the real bin P)
            std::vector<float> late;                 // [partition][re: Q, im: Q]: from 2 Q on
            std::vector<float> past;                 // a ring as long as `late` needs, if the one in use is shorter
            int midParts = 0, lateParts = 0;         // in use
        };
        /** A response that plays, and what its partitions add to the sound. */
        struct Voice
        {
            int slot = 0;
            std::vector<float> mid;                  // to the block of P that plays
            std::array<std::vector<float>, 2> late;  // to the block of Q that plays, and to the one after it
            std::array<bool, 2> ready {};
        };
        static constexpr int partsAtOnce = 12;       // of Q, in one piece of work: a second takes 4 pieces and the block has 16 for all

        int P = 64, Q = 1024, startAt = 0, midMax = 0, lateMax = 0, ringQ = 1, strideP = 0, strideQ = 0, fadeLength = 1;
        std::shared_ptr<st::dsp::RealFft> fftP, fftQ, writerP, writerQ;
        std::array<Slot, 4> slots;
        std::atomic<int> shared { 2 }, ringMade { 1 };           // ringMade: blocks in the ring in use, which only grows
        int writerSlot = 3;

        // audio thread
        std::array<Voice, 3> voices;
        Voice &now = voices[0], &before = voices[1], &next = voices[2];      // before: while it fades; next: while `coming`
        bool coming = false;
        std::vector<float> histP, histQ;             // the last block and the one being filled
        std::vector<float> pastP, pastQ;             // rings of the input's spectra
        int newestP = 0, newestQ = 0, knownP = 0, knownQ = 0, fillP = 0, fillQ = 0, fadeLeft = 0;
        std::vector<float> sumP, sumQ;
        Voice* working = nullptr;                    // the piece of work that has begun: whose, for which block, how far
        int workingOn = 0, partsDone = 0;

        // writer
        std::vector<float> writerWork;

        bool hasNews() const noexcept { return (shared.load (std::memory_order_acquire) & kFresh) != 0; }

        void clearPast() noexcept
        {
            std::fill (histP.begin(), histP.end(), 0.0f);
            std::fill (histQ.begin(), histQ.end(), 0.0f);
            for (auto& v : voices)
            {
                std::fill (v.mid.begin(), v.mid.end(), 0.0f);
                for (auto& l : v.late) std::fill (l.begin(), l.end(), 0.0f);
                v.ready = { true, true };
            }
            newestP = newestQ = knownP = knownQ = fadeLeft = 0;      // the rings count as empty: nothing to clear
            fillP = startAt % P;
            fillQ = startAt;
            working = nullptr;
        }

        void render (const Voice& v, const float* x, float* d, int m) noexcept
        {
            const float* a = v.mid.data() + fillP;
            const float* b = v.late[0].data() + fillQ;
            for (int i = 0; i < m; ++i) d[i] = a[i] + b[i];
            const float* h = slots[(size_t) v.slot].head.data();
            for (int k = 0; k + 7 < P; k += 8, h += 8)      // eight taps at a time
            {
                const auto h0 = four (h[0]), h1 = four (h[1]), h2 = four (h[2]), h3 = four (h[3]), h4 = four (h[4]), h5 = four (h[5]), h6 = four (h[6]), h7 = four (h[7]);
                const float* p = x - k;
                int i = 0;
                for (; i + 3 < m; i += 4)
                {
                    const float* q = p + i;
                    store4 (d + i, load4 (d + i) + h0 * load4 (q) + h1 * load4 (q - 1) + h2 * load4 (q - 2) + h3 * load4 (q - 3)
                                       + h4 * load4 (q - 4) + h5 * load4 (q - 5) + h6 * load4 (q - 6) + h7 * load4 (q - 7));
                }
                for (; i < m; ++i)
                    for (int t = 0; t < 8; ++t) d[i] += h[t] * p[i - t];
            }
        }

        /** Takes over the longer ring a response has brought, with what is known of the past. */
        void lengthen (Slot& s) noexcept
        {
            const int longer = (int) s.past.size() / strideQ;
            if (longer <= ringQ) return;
            for (int p = 0; p < knownQ; ++p)
            {
                const int from = newestQ - p;
                std::copy_n (pastQ.data() + (from < 0 ? from + ringQ : from) * strideQ, strideQ, s.past.data() + (knownQ - 1 - p) * strideQ);
            }
            newestQ = juce::jmax (0, knownQ - 1);
            std::swap (pastQ, s.past);
            ringQ = longer;
            ringMade.store (longer, std::memory_order_release);
        }

        /** The spectrum of the last two blocks, into the ring. */
        static void hear (std::vector<float>& hist, int size, st::dsp::RealFft& f, float* x) noexcept
        {
            f.forwardUnscaled (hist.data(), x, x + size);
            std::copy (hist.begin() + size, hist.end(), hist.begin());
        }

        void nextP() noexcept
        {
            newestP = newestP + 1 == midMax ? 0 : newestP + 1;
            knownP = juce::jmin (midMax, knownP + 1);
            hear (histP, P, *fftP, pastP.data() + newestP * strideP);
            makeMid (now);
            if (fadeLeft > 0) makeMid (before);
        }

        /** A block of Q is full: what was worked out for the next one plays now. */
        void nextQ() noexcept
        {
            while (! (now.ready[1] && (fadeLeft == 0 || before.ready[1]))) workOnLate();      // (long done)
            working = nullptr;
            for (auto& v : voices)
            {
                std::swap (v.late[0], v.late[1]);
                v.ready = { v.ready[1], false };
            }
            newestQ = newestQ + 1 == ringQ ? 0 : newestQ + 1;
            knownQ = juce::jmin (ringQ, knownQ + 1);
            if (lateMax > 0) hear (histQ, Q, *fftQ, pastQ.data() + newestQ * strideQ);
        }

        /** The next piece of what the partitions of Q have to do, the responses that play first. */
        void workOnLate() noexcept
        {
            if (! coming && fadeLeft == 0 && hasNews())
            {
                next.slot = shared.exchange (before.slot, std::memory_order_acq_rel) & 3;
                lengthen (slots[(size_t) next.slot]);
                next.ready = {};
                coming = true;
            }
            if (working == nullptr)
            {
                if (! now.ready[1]) { working = &now; workingOn = 1; }
                else if (fadeLeft > 0 && ! before.ready[1]) { working = &before; workingOn = 1; }
                else if (coming && ! (next.ready[0] && next.ready[1])) { working = &next; workingOn = next.ready[0] ? 1 : 0; }
                else return;
                partsDone = 0;
                std::fill (sumQ.begin(), sumQ.end(), 0.0f);
            }
            // the block that plays hears what ended before the last one
            const auto& s = slots[(size_t) working->slot];
            const int skip = 1 - workingOn, parts = juce::jmin (s.lateParts, knownQ - skip), upTo = juce::jmin (parts, partsDone + partsAtOnce);
            add (pastQ, ringQ, newestQ - skip, s.late, partsDone, upTo, Q, sumQ.data());
            partsDone = juce::jmax (partsDone, upTo);
            if (partsDone < parts) return;
            auto& out = working->late[(size_t) workingOn];
            if (parts > 0) fftQ->inverseSecondHalfUnscaled (sumQ.data(), sumQ.data() + Q, out.data());
            else std::fill (out.begin(), out.end(), 0.0f);
            working->ready[(size_t) workingOn] = true;
            working = nullptr;
        }

        void makeMid (Voice& v) noexcept
        {
            const auto& s = slots[(size_t) v.slot];
            const int parts = juce::jmin (s.midParts, knownP);
            if (parts == 0) { std::fill (v.mid.begin(), v.mid.end(), 0.0f); return; }
            std::fill (sumP.begin(), sumP.end(), 0.0f);
            add (pastP, midMax, newestP, s.mid, 0, parts, P, sumP.data());
            fftP->inverseSecondHalfUnscaled (sumP.data(), sumP.data() + P, v.mid.data());
        }

        /** sum += the input's spectra x the partitions `from` to `to`; the first partition belongs to the block `newest`. */
        static void add (const std::vector<float>& past, int ring, int newest, const std::vector<float>& parts, int from, int to, int size, float* sum) noexcept
        {
            const auto x = [&] (int p) { const int at = newest - p; return past.data() + (at < 0 ? at + ring : at) * 2 * size; };
            const auto h = [&] (int p) { return parts.data() + p * 2 * size; };
            int p = from;
            for (; p + 3 < to; p += 4) multiply<4> ({ x (p), x (p + 1), x (p + 2), x (p + 3) }, { h (p), h (p + 1), h (p + 2), h (p + 3) }, size, sum);
            for (; p < to; ++p)        multiply<1> ({ x (p) }, { h (p) }, size, sum);
        }

        template <size_t num>
        static void multiply (const std::array<const float*, num> x, const std::array<const float*, num> h, int size, float* __restrict yr) noexcept
        {
            float* __restrict yi = yr + size;
            float dc = yr[0], top = yi[0];
            for (size_t p = 0; p < num; ++p) { dc += x[p][0] * h[p][0]; top += x[p][size] * h[p][size]; }
            for (int k = 0; k < size; ++k)
            {
                float re = yr[k], im = yi[k];
                for (size_t p = 0; p < num; ++p)
                {
                    const float xr = x[p][k], xi = x[p][k + size], hr = h[p][k], hi = h[p][k + size];
                    re += xr * hr - xi * hi;
                    im += xr * hi + xi * hr;
                }
                yr[k] = re;
                yi[k] = im;
            }
            yr[0] = dc;                              // two real bins
            yi[0] = top;
        }
    };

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
    ~Impl() override { stop(); }

    enum class Made { nothing, design, file };

    struct Side
    {
        Convolution convolution;

        // audio thread
        CabDesignInput sent;                         // what was last asked of the worker
        LinearSmoother outL, outR, sendL, sendR;
        bool asleep = false;                         // off and faded out: not run

        // two takes: half of what they differ by, which one channel has more of the middle and the other less
        Convolution apart;
        LinearSmoother outApart, sendApart;
        bool together = true;                        // one guitar: not run

        // from the audio thread to the worker
        Mailbox<CabDesignInput> mailbox;
        std::atomic<bool> busy { false };

        // worker
        CabDesignInput wanted;
        Made made = Made::nothing;
        CabDesignInput madeInput;
        CabFile file;                                // the last file it was given, read
        std::atomic<const ImpulseResponse*> playing { nullptr };    // what was made, for isDesigning(): the file, or nullptr
        std::atomic<bool> designed { false };                        // ... or a design
    };

    double fs = 0.0;
    int designLength = 0;
    std::array<Side, limits::numSides> sides;
    bool fresh = true;

    // the files, from the message thread to the worker
    mutable juce::CriticalSection filesLock;
    std::array<std::shared_ptr<const ImpulseResponse>, limits::numSides> files;

    // the worker's (and prepare's, while the worker stands still)
    CabDesigner designer;

    std::counting_semaphore<> work { 0 };            // wakes the worker, which sleeps while there is nothing to do; the audio thread can release it
    std::atomic<bool> offline { false };             // rendering: the sound waits for its responses
    juce::WaitableEvent done;                        // ... with this

    //==============================================================================
    /** The worker looks up every few milliseconds, whatever it does, so it is always waited for: a thread that is killed takes
        the locks it holds along. */
    void stop()
    {
        signalThreadShouldExit();
        work.release();
        stopThread (-1);
    }

    void prepare (double sampleRate, const CabParams& p)
    {
        stop();
        if (! juce::exactlyEqual (fs, sampleRate))
        {
            fs = sampleRate;
            const int factor = fs < 50000.0 ? 1 : fs < 100000.0 ? 2 : fs < 200000.0 ? 4 : 8;     // the same partitions in time at every rate
            const int partition = kMaxChunk * factor, big = 16 * partition;
            designLength = (int) std::ceil (CabDesign::responseSeconds * fs);
            designer.prepare (fs, designLength);
            const int longest = (int) std::ceil ((limits::maxIrSeconds + CabDesign::leadSeconds) * fs) + 1;
            for (int i = 0; i < limits::numSides; ++i)
            {
                auto& s = sides[(size_t) i];
                // (what the second take adds has its work a quarter of a block away from the rest)
                const int ahead = i * (big + partition) / 2;
                s.convolution.prepare (partition, big, juce::jmax (longest, designLength), (int) (fs * 0.025), ahead);
                s.apart.prepare (partition, big, juce::jmax (longest, designLength), (int) (fs * 0.025), ahead + 4 * partition + partition / 4);
                for (auto* g : { &s.outL, &s.outR, &s.sendL, &s.sendR, &s.outApart, &s.sendApart }) g->prepare (fs, 20.0);
                s.made = Made::nothing;
                s.playing.store (nullptr);
                s.designed.store (false);
            }
        }

        // the first responses, at once (what a side has already stays)
        for (int i = 0; i < limits::numSides; ++i)
        {
            auto& s = sides[(size_t) i];
            s.mailbox.clear();
            s.sent = s.wanted = CabDesignInput::from (p.mics[(size_t) i], p.head);
            update (i);
        }
        reset();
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
        for (auto& s : sides) { s.convolution.reset(); s.apart.reset(); s.asleep = false; s.together = true; }
        fresh = true;
    }

    void setFile (int side, std::shared_ptr<const ImpulseResponse> file)
    {
        {
            const juce::ScopedLock sl (filesLock);
            files[(size_t) side] = std::move (file);
        }
        work.release();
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
            if (s.made != Made::file || s.playing.load() != file.get())
            {
                s.made = Made::nothing;
                s.playing.store (nullptr);
                const bool known = s.file.get() == file.get() || s.file.read (file);
                std::vector<float> ir ((size_t) s.convolution.capacity());
                if (const int n = known ? s.file.write (fs, ir.data(), (int) ir.size()) : -1; n >= 0)      // (or it was asked to stop)
                {
                    for (auto* v : { &s.convolution, &s.apart }) v->write (ir.data(), n);
                    s.made = Made::file;
                    s.playing.store (file.get());
                    s.designed.store (false);
                    worked = true;
                }
            }
        }
        else if (s.made != Made::design || ! (s.madeInput == s.wanted))
        {
            std::vector<float> ir ((size_t) designLength);
            designer.design (s.wanted, ir.data());
            for (auto* c : { &s.convolution, &s.apart }) c->write (ir.data(), designLength);
            s.made = Made::design;
            s.madeInput = s.wanted;
            s.file.clear();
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
            work.acquire();
            while (work.try_acquire()) {}            // all that was asked meanwhile, in one go
            const auto start = juce::Time::getMillisecondCounterHiRes();
            bool worked = false;
            for (int i = 0; i < limits::numSides && ! threadShouldExit(); ++i) worked = update (i) || worked;
            done.signal();
            // a design every 20 ms or so while a knob turns is plenty, and leaves the machine alone
            if (worked && ! offline.load()) wait (juce::jlimit (1, 20, 20 - (int) (juce::Time::getMillisecondCounterHiRes() - start)));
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
    /** Asks the worker for what the sides are to play. While rendering the sound waits for it, and a side that moves takes its
        next step when the last one has faded in: so a render hangs on the sound alone, not on how fast the machine is. */
    void ask (const CabParams& p) noexcept
    {
        const bool waits = offline.load (std::memory_order_relaxed);
        for (int i = 0; i < limits::numSides; ++i)
        {
            auto& s = sides[(size_t) i];
            const auto& m = p.mics[(size_t) i];
            if (waits && ! fresh && (s.asleep ? ! m.on : s.convolution.isFading())) continue;
            if (const auto want = CabDesignInput::from (m, p.head); ! (want == s.sent))
            {
                s.sent = want;
                if (s.mailbox.put (want)) work.release();
            }
        }
        if (! waits) return;
        for (const auto end = juce::Time::getMillisecondCounterHiRes() + 5000.0; isThreadRunning() && isDesigning() && juce::Time::getMillisecondCounterHiRes() < end;) done.wait (5);
        if (fresh) for (auto& s : sides) { s.convolution.reset(); s.apart.reset(); }
    }

    void process (float* const* x, int n, const CabParams& p, float* const* send, bool twoTakes, std::array<float, limits::numSides>& levels) noexcept
    {
        ask (p);
        float mono[kMaxChunk], y[kMaxChunk], half[kMaxChunk], z[kMaxChunk];
        for (int i = 0; i < n; ++i)
        {
            const float v = 0.5f * (x[0][i] + x[1][i]), d = 0.5f * (x[0][i] - x[1][i]);
            mono[i] = std::isfinite (v) ? v : 0.0f;
            half[i] = std::isfinite (d) ? d : 0.0f;
        }
        // of two takes both sides get the middle of the mics, brought to what the mics give together where they are panned
        float middle = 1.0f;
        if (twoTakes)
        {
            float a = 0.0f, b = 0.0f;
            for (const auto& m : p.mics)
                if (m.on) { const auto [l, r] = equalPowerPan (m.pan); a += dbToGain (m.levelDb) * l; b += dbToGain (m.levelDb) * r; }
            if (a + b > 0.0f) middle = std::sqrt (2.0f * (a * a + b * b)) / (a + b);
        }
        std::fill_n (x[0], n, 0.0f);
        std::fill_n (x[1], n, 0.0f);
        std::fill_n (send[0], n, 0.0f);
        std::fill_n (send[1], n, 0.0f);

        for (int index = 0; index < limits::numSides; ++index)
        {
            auto& s = sides[(size_t) index];
            const auto& m = p.mics[(size_t) index];
            const float level = m.on ? dbToGain (m.levelDb) * (m.phase ? -1.0f : 1.0f) : 0.0f;
            auto [gl, gr] = equalPowerPan (m.pan);
            if (twoTakes) gl = gr = 0.5f * (gl + gr) * middle;
            const float room = m.on && m.roomOn ? dbToGain (m.roomDb) : 0.0f, apart = twoTakes ? level * gl : 0.0f;
            const float targets[6] { level * gl, level * gr, level * gl * room, level * gr * room, apart, apart * room };
            LinearSmoother* gains[6] { &s.outL, &s.outR, &s.sendL, &s.sendR, &s.outApart, &s.sendApart };
            bool moving = false, sounding = false;
            for (int k = 0; k < 6; ++k)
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
                s.together = true;
            }

            s.convolution.process (mono, y, n);
            const bool one = ! twoTakes && ! s.outApart.isSmoothing();
            if (! one)
            {
                if (s.together) s.apart.reset();          // until now they did not differ
                s.apart.process (half, z, n);
            }
            s.together = one;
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
            if (! one)
                for (int i = 0; i < n; ++i)
                {
                    const float a = z[i] * s.outApart.getNext(), b = z[i] * s.sendApart.getNext();
                    x[0][i] += a;
                    x[1][i] -= a;
                    send[0][i] += b;
                    send[1][i] -= b;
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

void Cab::setOffline (bool isOffline) noexcept { impl->offline.store (isOffline, std::memory_order_relaxed); }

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

void Cab::process (float* const* x, int n, const CabParams& p, float* const* roomSend, bool twoTakes) noexcept
{
    impl->process (x, n, p, roomSend, twoTakes, rms);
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
