#pragma once
#include <vector>
#include <juce_core/juce_core.h>

namespace penta
{
/** A small calculator for wave formulas. Variables: x (0..1 over the cycle), y (0..1 over the
    frames), pi. Functions: sin cos tan abs sqrt exp log tanh floor sign, saw tri square (one
    cycle per unit), min max pow mod. Compiled once, then quick to evaluate. */
class Formula
{
public:
    /** Returns an empty string on success, otherwise what is wrong. */
    juce::String compile (const juce::String& text);
    float evaluate (float x, float y) const noexcept; // never returns NaN or infinity

private:
    enum class Op { number, x, y, add, sub, mul, div, power, negate, sin, cos, tan, abs, sqrt, exp, log, tanh, floor, sign, saw, tri, square, min, max, mod };
    struct Step { Op op; float value; };
    struct Parser;
    static constexpr int kMaxDepth = 64;
    std::vector<Step> steps; // reverse Polish order
};
}
