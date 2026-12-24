#include "Shared.h"

namespace stg
{

SharedFft sharedFft (int order)
{
    static Shared<int, juce::dsp::FFT> all;
    return all.get (order, [order] { return std::make_shared<const juce::dsp::FFT> (order); });
}

std::shared_ptr<st::dsp::RealFft> fftForAudio (int order)
{
    const auto make = [order] { return std::make_shared<st::dsp::RealFft> (order); };
   #if JUCE_MAC || JUCE_IOS
    static Shared<int, st::dsp::RealFft> all;
    return std::const_pointer_cast<st::dsp::RealFft> (all.get (order, make));
   #else
    return make();
   #endif
}

} // namespace stg
