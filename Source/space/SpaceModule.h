// SpaceModule.h - the Space unit (Blueberry Hall: natural reverb, room to cathedral) on the module contract, JUCE-free.
// The reverb engine with its character fixed to Space. Host IDs, fixed from the first release: space.mix, space.decay, space.size, space.predelay, space.tone.
#pragma once
#include "../dsp/ReverbUnit.h"
#include "../rack/UnitContract.h"

namespace space
{
enum ParamId { pMix, pDecay, pSize, pPreDelay, pTone, kNumParams };

// fixed settings (not host parameters)
constexpr float kDiffusion = 0.70f, kModulation = 0.20f, kShimmer = 0.f;

struct Module
{
    static constexpr const char* id        = "space";
    static constexpr const char* shortName = "SPACE";
    static constexpr const char* fullName  = "JF Blueberry Hall Reverb";

    static constexpr int kNumParams = space::kNumParams;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "mix",      "Mix",       0.f,    1.f, 0.21f, "",   false    },   // amount knob; shown in %.
            { "decay",    "Decay",     0.3f,   8.f, 1.8f,  "s",  false, 1 },   // seconds at 1 kHz
            { "size",     "Size",      0.f,  100.f, 60.f,  "%",  true     },
            { "predelay", "Pre-delay", 0.f,  250.f, 20.f,  "ms", true     },
            { "tone",     "Tone",      0.f,  100.f, 60.f,  "%",  true     },   // dark to bright decay
        };
        return t[i];
    }

    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::SettingsRow r[kNumRows] = {
            { pDecay,    "DECAY",     "S",  "DCY" },
            { pSize,     "SIZE",      "%",  "SIZ" },
            { pPreDelay, "PRE-DELAY", "MS", "PRE" },
            { pTone,     "TONE",      "%",  "TON" },
        };
        return r[i];
    }

    using Engine = reverbunit::Engine;

    static void apply (Engine& e, const float* plain)
    {
        auto v = [plain] (int i) { return rack::clampParam (param (i), plain[i]); };
        reverbdsp::Parameters p;
        p.character  = reverbunit::kSpace;
        p.mix        = v (pMix);
        p.size       = v (pSize) / 100.f;
        p.preDelayMs = v (pPreDelay);
        p.tone       = v (pTone) / 100.f;
        p.diffusion  = kDiffusion;
        p.modulation = kModulation;
        p.shimmer    = kShimmer;
        p.freeze     = false;
        e.set (p, v (pDecay));
    }
};
} // namespace space
