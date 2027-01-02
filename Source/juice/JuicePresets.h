// JuicePresets.h - the factory presets of Juice Factory as data, JUCE-free. Look them up by name, never by number.
// Checked in tests/rack_test.cpp: levels, no clicks between them.
// A preset holds all settings of the four units and which of them are on; the ON button of the rack is not part of it.
#pragma once
#include <cstring>
#include "JuiceRow.h"

namespace juice
{
struct Preset
{
    const char* name;
    bool on[kUnits];
    float lemon[detune::kNumParams];        // mix, pitch L, pitch R, window ms, low cut Hz
    float cherry[delay::kNumParams];        // mix, time ms, sync, feedback %, tone %, mode, ducking
    float blueberry[space::kNumParams];     // mix, decay s, size %, pre-delay ms, tone %
    float grape[ambient::kNumParams];       // mix, decay s, tone %, mod %, shimmer %
};

inline constexpr Preset kPresets[] = {
    // the start values
    { "Freshly Squeezed", { true,  true,  true,  false }, { .40f, 9, -9, 50, 100 },   { .20f, 500, delay::s4, 35, 70, 0, 0 },   { .21f, 1.8f, 60, 20, 60 }, { .41f, 9.0f, 55, 45, 0 } },
    // thick, wide rhythm guitar in a small room
    { "Extra Pulp",       { true,  false, true,  false }, { .55f, 12, -12, 40, 110 }, { .20f, 500, delay::s4, 35, 70, 0, 0 },   { .13f, 0.8f, 30, 10, 50 }, { .41f, 9.0f, 55, 45, 0 } },
    // dark, worn tape repeats in a dim hall
    { "Blood Orange",     { true,  true,  true,  false }, { .25f, 7, -7, 60, 100 },   { .30f, 500, delay::s4D, 45, 20, 0, 0 },  { .18f, 2.2f, 65, 30, 40 }, { .41f, 9.0f, 55, 45, 0 } },
    // bright lead: dotted eighths left and right that step back while you play
    { "Berry Blast",      { false, true,  true,  false }, { .40f, 9, -9, 50, 100 },   { .28f, 500, delay::s8D, 32, 90, 1, 1 },  { .16f, 1.5f, 50, 25, 80 }, { .41f, 9.0f, 55, 45, 0 } },
    // quarters jumping from side to side
    { "Fruit Punch",      { true,  true,  true,  false }, { .30f, 8, -8, 50, 100 },   { .35f, 500, delay::s4, 45, 75, 1, 0 },   { .14f, 1.6f, 55, 20, 60 }, { .41f, 9.0f, 55, 45, 0 } },
    // clean chords on a sparkling pad
    { "Grape Soda",       { true,  true,  false, true  }, { .25f, 8, -8, 50, 90 },    { .22f, 500, delay::s4, 40, 60, 2, 0 },   { .21f, 1.8f, 60, 20, 60 }, { .32f, 12.0f, 60, 50, 25 } },
    // slow and dark: half notes that sink into a long pad
    { "Slow Drip",        { false, true,  false, true  }, { .40f, 9, -9, 50, 100 },   { .24f, 1000, delay::s2, 45, 35, 2, 0 },  { .21f, 1.8f, 60, 20, 60 }, { .17f, 18.0f, 40, 55, 0 } },
    // all four at once
    { "Concentrate",      { true,  true,  true,  true  }, { .45f, 11, -11, 45, 100 }, { .24f, 500, delay::s4, 38, 65, 3, 0 },   { .18f, 3.0f, 75, 30, 55 }, { .25f, 8.0f, 50, 50, 10 } },
};
inline constexpr int kNumPresets = (int) (sizeof kPresets / sizeof kPresets[0]);

inline Settings settingsOf (const Preset& p)
{
    Settings s;
    const float* from[kUnits] = { p.lemon, p.cherry, p.blueberry, p.grape };
    for (int u = 0; u < kUnits; ++u)
    {
        s.on[u] = p.on[u];
        for (int i = 0; i < kCount[u]; ++i) s.at (u, i) = from[u][i];
    }
    return s;
}
inline const Preset* findPreset (const char* name)
{
    for (const auto& p : kPresets) if (std::strcmp (p.name, name) == 0) return &p;
    return nullptr;
}
} // namespace juice
