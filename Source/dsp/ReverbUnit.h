// ReverbUnit.h - the reverb engine (Reverb.h) in the shape the module contract asks for (Source/rack/UnitContract.h). Shared by the Space and
// Ambient units; JUCE-free. The Mix knob follows the law of the delay: the dry signal at full level up to halfway, then it fades.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include "Reverb.h"

namespace reverbunit
{
constexpr int kSpace = 0, kAmbient = 1;     // reverbdsp::Parameters::character

// Decay in seconds (at 1 kHz) -> the engine's 0..1 position; the inverse of reverbdsp::decaySeconds
inline float decayPosition (float seconds, int character)
{
    const double lo = character == kAmbient ? 2.0 : 0.3, ratio = character == kAmbient ? 30.0 : 8.0 / 0.3;
    return (float) std::clamp (std::log ((double) seconds / lo) / std::log (ratio), 0.0, 1.0);
}

struct Engine
{
    reverbdsp::Reverb reverb;

    void prepare (double fs, int /*maxBlock*/) { reverb.prepare (fs); }
    void reset() { reverb.reset(); }

    // once per block (cheap when nothing changed). `p.power` is ignored: bypass belongs to setBypassed.
    void set (reverbdsp::Parameters p, float decaySeconds)
    {
        p.decay = decayPosition (decaySeconds, p.character);
        p.power = reverb.getParameters().power;
        p.fullDryToHalf = true;
        reverb.setParameters (p);
        tail.store (kTailFactor * decaySeconds + 0.001f * p.preDelayMs + kTailExtra, std::memory_order_relaxed);
    }

    // Own bypass (contract option): the input to the reverb is muted, the tail rings out, new playing passes dry.
    void setBypassed (bool b)
    {
        auto p = reverb.getParameters();
        p.power = ! b;
        reverb.setParameters (p);
    }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        std::copy (inL, inL + n, outL);      // the reverb works in place
        std::copy (inR, inR + n, outR);
        reverb.process (outL, outR, n);
    }

    int latencySamples() const { return 0; }

    // For the host, from any thread: how long to keep running after the input stops. Decay is the time to -60 dB;
    // 1.5 x that = -90 dB, so an export does not cut an audible tail (estimate).
    double tailSeconds() const { return (double) tail.load (std::memory_order_relaxed); }

private:
    static constexpr float kTailFactor = 1.5f, kTailExtra = 0.5f;
    std::atomic<float> tail { 60.f };        // replaced by the first set()
};
} // namespace reverbunit
