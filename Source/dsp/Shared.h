#pragma once
#include "Settings.h"
#include <map>

namespace stg
{

/** Tables that are the same for every instance and take long to make or much room: made by the first that asks, kept as long
    as anybody holds them. Never on the audio thread (a lock, and whoever comes first makes them). */
template <typename Key, typename Table>
class Shared
{
public:
    template <typename Make>
    std::shared_ptr<const Table> get (Key key, Make&& make)
    {
        const juce::ScopedLock sl (lock);
        auto& known = tables[key];
        if (auto table = known.lock()) return table;
        std::shared_ptr<const Table> table = make();
        known = table;
        return table;
    }

private:
    juce::CriticalSection lock;
    std::map<Key, std::weak_ptr<const Table>> tables;
};

using SharedFft = std::shared_ptr<const juce::dsp::FFT>;

/** The transform of 2^order points. One of 65536 takes 25 MB and some ten milliseconds to make, one of 2048 still 0.9 MB. */
SharedFft sharedFft (int order);
/** The shell's transform, for work on the audio thread: use its packed forms only. On a Mac those keep nothing in the object
    while they run, so all can use one; elsewhere they do, and every user gets its own. */
std::shared_ptr<st::dsp::RealFft> fftForAudio (int order);

} // namespace stg
