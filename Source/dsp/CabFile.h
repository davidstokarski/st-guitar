#pragma once
#include "Settings.h"

namespace stg
{

struct ImpulseResponse;

/** The impulse response of a file, made ready to stand beside the designs of the cab (CabDesign): its direct sound starts at
    CabDesign::leadSeconds and points the same way, and it is as loud as they are. Silence in front goes, reversed polarity is
    turned round; a file that rings before its sound (linear phase) becomes minimum phase, its tone unchanged.

    read() finds all that out, at 48 kHz and from the 200 ms around the loudest sample: about 10 ms of work whatever the
    length and the rates. It holds for every sample rate; write() then makes the samples for one in a single pass.

    Not for the audio thread, both allocate. They give up early (false, -1) when the juce::Thread they run on is to end. */
class CabFile
{
public:
    bool read (std::shared_ptr<const ImpulseResponse>);
    /** The file that was read last, or nullptr. */
    const ImpulseResponse* get() const noexcept { return file.get(); }
    void clear() { file = nullptr; even = {}; }

    /** Writes at most `capacity` samples and returns how many. */
    int write (double sampleRate, float* out, int capacity) const;

private:
    std::shared_ptr<const ImpulseResponse> file;
    std::vector<float> even;                                    // instead of the file's own samples, at 48 kHz: its minimum phase
    double start = 0.0;                                         // seconds of the samples that go in front (below 0: silence that is added)
    float scale = 1.0f;                                         // to the loudness of the designs (at 48 kHz), below 0 turned round
};

} // namespace stg
