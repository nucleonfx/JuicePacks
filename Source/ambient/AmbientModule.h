// AmbientModule.h - the Ambient unit (Grape Escape: pads and washes, optional octave shimmer) on the module contract, JUCE-free.
// The reverb engine with its character fixed to Ambient (bloom built in). Host IDs, fixed from the first release: ambient.mix, ambient.decay,
// ambient.tone, ambient.mod, ambient.shimmer.
#pragma once
#include "../dsp/ReverbUnit.h"
#include "../rack/UnitContract.h"

namespace ambient
{
enum ParamId { pMix, pDecay, pTone, pMod, pShimmer, kNumParams };

// fixed settings (not host parameters)
constexpr float kPreDelayMs = 30.f, kSize = 0.60f, kDiffusion = 0.80f;

struct Module
{
    static constexpr const char* id        = "ambient";
    static constexpr const char* shortName = "AMBIENT";
    static constexpr const char* fullName  = "JF Grape Escape Ambient";

    static constexpr int kNumParams = ambient::kNumParams;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "mix",     "Mix",     0.f,   1.f, 0.41f, "",  false    },   // amount knob; shown in %.
            { "decay",   "Decay",   2.f,  60.f, 9.f,   "s", false, 1 },   // seconds at 1 kHz
            { "tone",    "Tone",    0.f, 100.f, 55.f,  "%", true     },
            { "mod",     "Mod",     0.f, 100.f, 45.f,  "%", true     },   // movement
            { "shimmer", "Shimmer", 0.f, 100.f, 0.f,   "%", true     },   // 100 % = 0.7 inside the engine, by ear
        };
        return t[i];
    }

    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::SettingsRow r[kNumRows] = {
            { pDecay,   "DECAY",   "S", "DCY" },
            { pTone,    "TONE",    "%", "TON" },
            { pMod,     "MOD",     "%", "MOD" },
            { pShimmer, "SHIMMER", "%", "SHM" },
        };
        return r[i];
    }

    using Engine = reverbunit::Engine;

    static void apply (Engine& e, const float* plain)
    {
        auto v = [plain] (int i) { return rack::clampParam (param (i), plain[i]); };
        reverbdsp::Parameters p;
        p.character  = reverbunit::kAmbient;
        p.mix        = v (pMix);
        p.size       = kSize;
        p.preDelayMs = kPreDelayMs;
        p.tone       = v (pTone) / 100.f;
        p.diffusion  = kDiffusion;
        p.modulation = v (pMod) / 100.f;
        p.shimmer    = v (pShimmer) / 100.f;
        p.freeze     = false;
        e.set (p, v (pDecay));
    }
};
} // namespace ambient
