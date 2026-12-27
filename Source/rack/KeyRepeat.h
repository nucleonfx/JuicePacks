// KeyRepeat.h - a held +1 / -1 key keeps stepping. JUCE-free, explicit times (ms), tested in
// tests/unit_test.cpp. The first step comes on the press; after delayMs one step per intervalMs. While the pointer is off
// the key the steps pause. Timings: layout.json `interaction.keyRepeat`.
#pragma once

namespace rack
{
class KeyRepeat
{
public:
    double delayMs = 400, intervalMs = 65;

    void down (double tMs) { held = true; next = tMs + delayMs; }     // the caller does the first step
    void up() { held = false; }
    bool active() const { return held; }

    // true = do one step now. At most one per call, so a stalled message thread cannot make the value jump.
    bool tick (double tMs, bool overKey)
    {
        if (! held || tMs < next) return false;
        next += intervalMs;                                           // keeps the average rate with a coarse timer
        if (next <= tMs) next = tMs + intervalMs;                     // after a stall: carry on from now
        return overKey;
    }

private:
    bool held = false;
    double next = 0;
};
} // namespace rack
