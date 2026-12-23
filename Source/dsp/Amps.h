#pragma once
#include "Amp.h"
#include "Reaper.h"
#include "Chime.h"
#include "Glass.h"
#include "Brit.h"

namespace stg
{

/** The head there is on the cab: every amp model, the chosen one playing. Changing it while it plays crossfades. The engine
    runs it as one part. */
class Amps
{
    Amp tight;
    Reaper reaper;
    Chime chime;
    Glass glass;
    Brit brit;

    /** Calls fn with the head of a model. */
    template <typename Self, typename Fn>
    static auto with (Self& self, AmpModel m, Fn&& fn) noexcept
    {
        switch (m)
        {
            case AmpModel::reaper: return fn (self.reaper);
            case AmpModel::chime:  return fn (self.chime);
            case AmpModel::glass:  return fn (self.glass);
            case AmpModel::brit:   return fn (self.brit);
            case AmpModel::tight: case AmpModel::count: default: return fn (self.tight);
        }
    }

public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const AmpParams&) noexcept;
    int latencySamples() const noexcept { return 0; }
    float getLamp() const noexcept { return with (*this, playing.load (std::memory_order_relaxed), [] (auto& head) { return head.getLamp(); }); }

private:
    std::atomic<AmpModel> playing { AmpModel::tight };
    AmpModel next = AmpModel::tight;                                       // what is fading in (the same as `playing`: nothing)
    float fade = 0.0f, fadeStep = 0.001f;
    bool fresh = true;
    std::array<std::vector<float>, 2> other;

    void run (AmpModel, float* const* x, int n, const AmpParams&) noexcept;
    void restart (AmpModel) noexcept;
};

} // namespace stg
