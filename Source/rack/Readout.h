// Readout.h - the knob readout: the knob's value in a small box in the gap of the ring, on every unit.
// JUCE-free; tested in tests/unit_test.cpp with explicit times.
//   the wheel is pressed, or a drag has begun on the centre   = shown for as long as the button is down
//   mouse wheel, double-click                                 = shown, and for lingerMs afterwards
// A click on the centre (bypass) and holding it (SETTINGS) show nothing: they do not touch the knob. Nor does automation.
// It goes away in fadeMs. That also bridges the moments between the two clicks of a double-click, which would flicker otherwise.
// Box, colours, type size and times: "readout" in layout.json. Letter shapes: ReadoutFont.h.
#pragma once
#include <cmath>
#include <string>
#include "UnitContract.h"

namespace rack
{
// The knob's value as the readout shows it: "20 %", "-65 dB", "OFF". Whole numbers, rounded as the host text of a knob in %.
inline std::string readoutText (const ParamInfo& t, float plain)
{
    const float v = clampParam (t, plain);
    if (t.minText != nullptr && v <= t.min)
    {
        std::string s; for (const char* c = t.minText; *c != 0; ++c) s += (char) (*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
        return s;
    }
    if (t.decimals == 0 && ! t.integer) return std::to_string (std::lrint (v * 100.f)) + " %";
    return std::to_string (std::lrint (v)) + " " + t.unit;
}

class Readout
{
public:
    double lingerMs = 1000.0, fadeMs = 150.0;

    void press()               { held = true; }
    void release (double tMs)  { if (held) { held = false; if (until < tMs) until = tMs; } }   // a longer stay from a mouse wheel turn goes on
    void flash (double tMs)    { until = tMs + lingerMs; }
    void hide()                { held = false; until = kNever; }

    // 0 = not there, 1 = fully there
    float level (double tMs) const
    {
        if (held || tMs <= until) return 1.f;
        return (float) std::fmax (0.0, 1.0 - (tMs - until) / fadeMs);
    }

private:
    static constexpr double kNever = -1e12;
    bool held = false;
    double until = kNever;
};
} // namespace rack
