// toy_unit.h - a test-only unit for contract features the detune unit does not use: rows with decimals and an engine that handles
// its own bypass. The engine is an echo whose output can be written down by hand: an impulse repeats every kPeriod
// samples at 0.5, 0.25, 0.125 ... on top of the dry signal. JUCE-free. Not part of any plugin.
#pragma once
#include "rack/UnitContract.h"

namespace toy
{
constexpr int kPeriod = 100;

struct EchoCore
{
    float buf[kPeriod] {}; int w = 0; bool muted = false;
    void prepare (double, int) { reset(); }
    void reset() { for (auto& b : buf) b = 0.f; w = 0; }
    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float wet = 0.5f * buf[w];
            buf[w] = wet + (muted ? 0.f : inL[i]);
            w = (w + 1) % kPeriod;
            outL[i] = inL[i] + wet; outR[i] = inR[i] + wet;
        }
    }
    int latencySamples() const { return 0; }
    double tailSeconds() const { return 1.0; }
};
struct OwnBypassEcho : EchoCore { void setBypassed (bool b) { muted = b; } };

template <class E>
struct Unit
{
    static constexpr const char* id = "toy"; static constexpr const char* shortName = "TOY"; static constexpr const char* fullName = "Toy";
    static constexpr int kNumParams = 5;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "mix",   "Mix",         0.f,   1.f, 0.3f, "",   false },
            { "decay", "Decay",       0.3f,  8.f, 1.8f, "s",  false, 1 },
            { "long",  "Long Decay",  2.f,  60.f, 9.f,  "s",  false, 1 },
            { "trim",  "Trim",       -6.f,   6.f, 0.f,  "dB", false, 1 },
            { "pre",   "Pre-delay",   0.f, 250.f, 20.f, "ms", true  },
        };
        return t[i];
    }
    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::SettingsRow r[kNumRows] = { { 1, "DECAY", "S", "DCY" }, { 2, "LONG", "S", "LNG" }, { 3, "TRIM", "DB", "TRM" }, { 4, "PRE-DELAY", "MS", "PRE" } };
        return r[i];
    }
    using Engine = E;
    static void apply (Engine&, const float*) {}
};
using OwnBypass = Unit<OwnBypassEcho>;     // reverb style
using Crossfade = Unit<EchoCore>;          // default: the runner's 10 ms crossfade
} // namespace toy
