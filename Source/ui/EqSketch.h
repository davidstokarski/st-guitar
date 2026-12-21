#pragma once
#include "../Params.h"

/** EQ Sketch, as in ST EQ: bands made to follow a curve drawn with the pen. */
namespace stg::eqsketch
{

struct FitBand
{
    Shape shape = Shape::bell;
    float freq = 1000.0f, gain = 0.0f, q = 1.0f;
    int slope = 1;
};

/** Fits up to `maxBands` bells and shelves to a target curve (points sorted by frequency, dB). Only the drawn span is
    fitted. Greedy: each step adds the candidate (a bell at the largest difference, or a shelf at either end) that brings
    the error down most after a local search, then all bands are refined together. */
std::vector<FitBand> fit (const std::vector<std::pair<float, float>>& target, int maxBands = 8, float toleranceDb = 0.6f);

/** dB of a set of fitted bands at hz. */
float response (const std::vector<FitBand>&, float hz);

} // namespace stg::eqsketch
