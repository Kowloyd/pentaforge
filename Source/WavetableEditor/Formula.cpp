#include "Formula.h"
#include <array>
#include <cmath>

namespace penta
{
using juce::String;

struct Formula::Parser
{
    juce::String::CharPointerType p;
    std::vector<Step> out;
    String error;
    int nesting = 0;

    void fail (const String& e) { if (error.isEmpty()) error = e; }
    void skip() { while (p.isWhitespace()) ++p; }
    bool take (char c) { skip(); if (*p == (juce::juce_wchar) c) { ++p; return true; } return false; }
    void emit (Op op, float v = 0.0f) { out.push_back ({ op, v }); }

    void sum()
    {
        if (++nesting > 40) { fail ("Too many nested brackets"); return; }
        product();
        for (;;)
        {
            if (take ('+'))      { product(); emit (Op::add); }
            else if (take ('-')) { product(); emit (Op::sub); }
            else break;
            if (error.isNotEmpty()) break;
        }
        --nesting;
    }
    void product()
    {
        unary();
        while (error.isEmpty())
        {
            if (take ('*'))      { unary(); emit (Op::mul); }
            else if (take ('/')) { unary(); emit (Op::div); }
            else break;
        }
    }
    void unary()
    {
        int minus = 0;
        for (;;) { if (take ('-')) ++minus; else if (! take ('+')) break; }
        value();
        if (error.isEmpty() && take ('^')) { unaryExponent(); emit (Op::power); }
        if (minus % 2) emit (Op::negate);
    }
    void unaryExponent() { if (++nesting > 40) { fail ("Too many nested powers"); return; } unary(); --nesting; }

    void value()
    {
        skip();
        if (take ('(')) { sum(); if (! take (')')) fail ("A closing bracket is missing"); return; }
        if (p.isDigit() || *p == '.')
        {
            const auto start = p;
            emit (Op::number, static_cast<float> (juce::CharacterFunctions::readDoubleValue (p)));
            if (p == start) fail ("Not a number");
            return;
        }
        String word;
        while (p.isLetter()) word << *p++;
        word = word.toLowerCase();
        if (word == "x")  { emit (Op::x); return; }
        if (word == "y")  { emit (Op::y); return; }
        if (word == "pi") { emit (Op::number, juce::MathConstants<float>::pi); return; }

        struct Function { const char* name; Op op; int arguments; };
        static constexpr Function functions[] { { "sin", Op::sin, 1 }, { "cos", Op::cos, 1 }, { "tan", Op::tan, 1 }, { "abs", Op::abs, 1 }, { "sqrt", Op::sqrt, 1 },
            { "exp", Op::exp, 1 }, { "log", Op::log, 1 }, { "tanh", Op::tanh, 1 }, { "floor", Op::floor, 1 }, { "sign", Op::sign, 1 }, { "saw", Op::saw, 1 },
            { "tri", Op::tri, 1 }, { "square", Op::square, 1 }, { "min", Op::min, 2 }, { "max", Op::max, 2 }, { "pow", Op::power, 2 }, { "mod", Op::mod, 2 } };
        for (const auto& f : functions)
            if (word == f.name)
            {
                if (! take ('(')) { fail (word + " needs brackets, like " + word + "(x)"); return; }
                sum();
                if (f.arguments == 2) { if (! take (',')) { fail (word + " needs two values, separated by a comma"); return; } sum(); }
                if (! take (')')) { fail ("A closing bracket is missing"); return; }
                emit (f.op);
                return;
            }
        if (word.isNotEmpty())  fail ("Unknown word: " + word);
        else if (p.isEmpty())   fail ("The formula ends too early");
        else                    fail ("Unexpected character: " + String::charToString (*p));
    }
};

String Formula::compile (const String& text)
{
    if (text.trim().isEmpty()) return "Type a formula first";
    if (text.length() > 500) return "The formula is too long";
    Parser q { text.getCharPointer(), {}, {} };
    q.sum();
    q.skip();
    if (q.error.isEmpty() && ! q.p.isEmpty()) q.fail ("Unexpected character: " + String::charToString (*q.p));
    if (q.error.isNotEmpty()) return q.error;

    int depth = 0, deepest = 0;
    for (const auto& s : q.out)
    {
        const bool pushes = s.op == Op::number || s.op == Op::x || s.op == Op::y;
        const bool two = s.op == Op::add || s.op == Op::sub || s.op == Op::mul || s.op == Op::div || s.op == Op::power || s.op == Op::min || s.op == Op::max || s.op == Op::mod;
        depth += pushes ? 1 : two ? -1 : 0;
        deepest = juce::jmax (deepest, depth);
    }
    if (deepest > kMaxDepth) return "The formula is too complex";
    steps = std::move (q.out);
    return {};
}

float Formula::evaluate (float x, float y) const noexcept
{
    std::array<float, kMaxDepth + 1> s;
    size_t n = 0;
    for (const auto& step : steps)
    {
        const auto unary = [&] (float v) { s[n - 1] = v; };
        const auto binary = [&] (float v) { --n; s[n - 1] = v; };
        const float a = n > 0 ? s[n - 1] : 0.0f, b = n > 1 ? s[n - 2] : 0.0f; // a is on top: "b op a"
        switch (step.op)
        {
            case Op::number: s[n++] = step.value; break;
            case Op::x:      s[n++] = x; break;
            case Op::y:      s[n++] = y; break;
            case Op::add:    binary (b + a); break;
            case Op::sub:    binary (b - a); break;
            case Op::mul:    binary (b * a); break;
            case Op::div:    binary (b / a); break;
            case Op::power:  binary (std::pow (b, a)); break;
            case Op::min:    binary (juce::jmin (a, b)); break;
            case Op::max:    binary (juce::jmax (a, b)); break;
            case Op::mod:    binary (b - a * std::floor (b / a)); break;
            case Op::negate: unary (-a); break;
            case Op::sin:    unary (std::sin (a)); break;
            case Op::cos:    unary (std::cos (a)); break;
            case Op::tan:    unary (std::tan (a)); break;
            case Op::abs:    unary (std::abs (a)); break;
            case Op::sqrt:   unary (std::sqrt (a)); break;
            case Op::exp:    unary (std::exp (a)); break;
            case Op::log:    unary (std::log (a)); break;
            case Op::tanh:   unary (std::tanh (a)); break;
            case Op::floor:  unary (std::floor (a)); break;
            case Op::sign:   unary (a > 0.0f ? 1.0f : a < 0.0f ? -1.0f : 0.0f); break;
            case Op::saw:    unary (1.0f - 2.0f * (a - std::floor (a))); break;
            case Op::square: unary (a - std::floor (a) < 0.5f ? 1.0f : -1.0f); break;
            case Op::tri:    { const float t = a + 0.25f - std::floor (a + 0.25f); unary (1.0f - 4.0f * std::abs (t - 0.5f)); break; }
        }
    }
    const float v = n > 0 ? s[0] : 0.0f;
    return std::isfinite (v) ? juce::jlimit (-1000.0f, 1000.0f, v) : 0.0f;
}
}
