// GateModule.h - the Gate unit (noise gate; single plugin: Lime Out) on the module contract, JUCE-free.
// The start values were chosen by ear, with the gate after a high-gain amp and listening to the clean guitar; checked with only the knob touched
// in tests/gate_test.cpp. Host IDs, fixed from the first release: gate.threshold, gate.hold, gate.release, gate.range, gate.humcut.
// The knob fully left (-80 dB) is "Off": the gate stays open. The first real threshold is -79.9 dB.
#pragma once
#include "../dsp/GateEngine.h"
#include "../rack/UnitContract.h"

namespace gate
{
enum ParamId { pThreshold, pHold, pRelease, pRange, pHumCut, kNumParams };

struct Module
{
    static constexpr const char* id        = "gate";
    static constexpr const char* shortName = "GATE";
    static constexpr const char* fullName  = "JF Lime Out Gate";

    static constexpr int kNumParams = gate::kNumParams;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "threshold", "Threshold", -80.f, -30.f, -65.f, "dB", false, 1, "Off" },   // the knob; peak level in dBFS
            { "hold",      "Hold",        0.f, 500.f,  10.f, "ms", true  },
            { "release",   "Release",    10.f, 500.f,  50.f, "ms", true  },             // time to close by RANGE
            { "range",     "Range",       6.f,  80.f,  50.f, "dB", true  },             // how far it turns down
            { "humcut",    "Hum Cut",    20.f, 300.f, 100.f, "Hz", true  },             // high-pass in the detector only
        };
        return t[i];
    }

    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::SettingsRow r[kNumRows] = {
            { pHold,    "HOLD",    "MS", "HLD" },
            { pRelease, "RELEASE", "MS", "REL" },
            { pRange,   "RANGE",   "DB", "RNG" },
            { pHumCut,  "HUM CUT", "HZ", "CUT" },
        };
        return r[i];
    }

    using Engine = gatedsp::Engine;

    static gatedsp::Settings settings (const float* plain)
    {
        auto v = [plain] (int i) { return rack::clampParam (param (i), plain[i]); };
        gatedsp::Settings s;
        s.thresholdDb = v (pThreshold);
        s.off         = s.thresholdDb <= param (pThreshold).min;
        s.holdMs      = v (pHold);
        s.releaseMs   = v (pRelease);
        s.rangeDb     = v (pRange);
        s.humCutHz    = v (pHumCut);
        return s;
    }
    static void apply (Engine& e, const float* plain) { e.set (settings (plain)); }
};
} // namespace gate
