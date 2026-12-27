// DetunePresets.h - settings of the detune engine by name, for the tests (JUCE-free data). Values are plain parameter values keyed by parameter ID
// (see paramInfo in DetuneEngine.h); a preset sets every preset parameter (anything it does not list goes to its default).
// Global controls (Input, Output, Link, Power) are never part of a preset.
// Names are at most 15 characters so they fit the 16-cell LED display with the "modified" mark. Look presets up by name, never by index.
// All values are estimates chosen by reasoning.
#pragma once
#include <string>
#include <vector>
#include "DetuneEngine.h"

namespace detunedsp
{
struct PresetValue   { const char* id; float value; };
struct FactoryPreset { const char* name; const char* note; std::vector<PresetValue> values; };

inline const std::vector<FactoryPreset>& factoryPresets()
{
    //                         pitchL pitchR delayL delayR feedback lowcut  tone    mix
    static const std::vector<FactoryPreset> list = {
        { "Default",      "Engine defaults: classic rack doubling",
          { { "pitchL",  9 }, { "pitchR",  -9 }, { "delayL",  0 }, { "delayR", 10 }, { "feedback", 0.00f }, { "lowcut", 120 }, { "tone", 12000 }, { "mix", 0.40f } } },
        { "Subtle Double",    "Barely there: thickens without widening much",
          { { "pitchL",  5 }, { "pitchR",  -5 }, { "delayL",  0 }, { "delayR",  6 }, { "feedback", 0.00f }, { "lowcut", 120 }, { "tone", 10000 }, { "mix", 0.30f } } },
        { "Wide Rack",        "Wider spread and longer offsets for big clean parts",
          { { "pitchL", 12 }, { "pitchR", -12 }, { "delayL",  6 }, { "delayR", 18 }, { "feedback", 0.00f }, { "lowcut", 120 }, { "tone", 12000 }, { "mix", 0.45f } } },
        { "Lead Spread",      "Solo widener: darker wet, a touch of feedback",
          { { "pitchL", 15 }, { "pitchR", -15 }, { "delayL", 12 }, { "delayR", 24 }, { "feedback", 0.10f }, { "lowcut", 150 }, { "tone",  9000 }, { "mix", 0.35f } } },
        { "Vocal Thicken",    "Short, gentle detune for voices",
          { { "pitchL",  7 }, { "pitchR",  -7 }, { "delayL",  4 }, { "delayR", 14 }, { "feedback", 0.00f }, { "lowcut", 150 }, { "tone", 10000 }, { "mix", 0.30f } } },
        { "Downtune Rhythm",  "Drop tunings: lows stay dry and tight",
          { { "pitchL",  8 }, { "pitchR",  -8 }, { "delayL",  0 }, { "delayR", 12 }, { "feedback", 0.00f }, { "lowcut", 180 }, { "tone",  9000 }, { "mix", 0.35f } } },
        { "9-String Tight",   "Extended range: high Low Cut, short offsets",
          { { "pitchL",  6 }, { "pitchR",  -6 }, { "delayL",  0 }, { "delayR",  8 }, { "feedback", 0.00f }, { "lowcut", 200 }, { "tone",  8000 }, { "mix", 0.30f } } },
        { "Drop Wall",        "Heavy double-tracked wall for downtuned riffs",
          { { "pitchL", 10 }, { "pitchR", -10 }, { "delayL",  4 }, { "delayR", 16 }, { "feedback", 0.00f }, { "lowcut", 160 }, { "tone", 10000 }, { "mix", 0.42f } } },
        { "Slap Detune",      "Detuned slapback with a short repeat",
          { { "pitchL", 10 }, { "pitchR", -10 }, { "delayL", 60 }, { "delayR", 80 }, { "feedback", 0.15f }, { "lowcut", 150 }, { "tone",  7000 }, { "mix", 0.35f } } },
        { "Big Ambience",     "Long offsets and feedback: a detuned room",
          { { "pitchL", 18 }, { "pitchR", -18 }, { "delayL", 40 }, { "delayR", 70 }, { "feedback", 0.35f }, { "lowcut", 200 }, { "tone",  6000 }, { "mix", 0.40f } } },
        { "Wide Open",        "Strong detune for pads and arpeggios",
          { { "pitchL", 25 }, { "pitchR", -25 }, { "delayL", 20 }, { "delayR", 35 }, { "feedback", 0.00f }, { "lowcut", 120 }, { "tone", 12000 }, { "mix", 0.45f } } },
        { "Same Side Up",     "Both voices sharp: a brighter, one-sided double",
          { { "pitchL",  7 }, { "pitchR",  12 }, { "delayL",  0 }, { "delayR", 10 }, { "feedback", 0.00f }, { "lowcut", 120 }, { "tone", 12000 }, { "mix", 0.35f } } },
    };
    return list;
}

inline const char* startupPresetName() { return "Default"; }

// Index of a preset by name, or -1.
inline int findPreset (const std::string& name)
{
    const auto& l = factoryPresets();
    for (size_t i = 0; i < l.size(); ++i) if (name == l[i].name) return (int) i;
    return -1;
}

// Plain parameter values of a preset (every preset parameter set; unlisted ones at default; globals untouched = default here).
inline Params presetParams (const FactoryPreset& fp)
{
    Params p;
    for (const auto& v : fp.values)
        for (int i = 0; i < kNumParams; ++i)
            if (std::string (v.id) == paramInfo (i).id) p[i] = v.value;
    return p;
}
} // namespace detunedsp
