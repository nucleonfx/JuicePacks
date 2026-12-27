// DetuneModule.h - the Detune unit (Lemon Twist) on the module contract (Source/rack/UnitContract.h), JUCE-free.
// The detune engine with everything fixed except Mix (the amount knob), Pitch L/R, the splice window and Low Cut.
// Host IDs, fixed from version 1.0 on: detune.mix, detune.pitchL, detune.pitchR, detune.window, detune.lowcut. Saved projects and presets look
// for them: never change them.
#pragma once
#include "../dsp/DetuneEngine.h"
#include "../rack/UnitContract.h"

namespace detune
{
enum GParamId { gMix, gPitchL, gPitchR, gWindow, gLowCut, kNumParams };

// fixed settings (not host parameters)
constexpr float kDelayLms = 3.f, kDelayRms = 25.f, kToneHz = 8000.f, kFeedback = 0.f;

struct Module
{
    static constexpr const char* id        = "detune";
    static constexpr const char* shortName = "DETUNE";
    static constexpr const char* fullName  = "JF Lemon Twist Detune";

    static constexpr int kNumParams = detune::kNumParams;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "mix",    "Mix",      0.f,   1.f,  0.40f, "",   false },   // amount knob; shown in %
            { "pitchL", "Pitch L", -50.f, 50.f,  9.f,   "ct", true  },   // whole cents
            { "pitchR", "Pitch R", -50.f, 50.f, -9.f,   "ct", true  },
            { "window", "Window",  20.f, 100.f, 50.f,   "ms", true  },   // splice window; mean delay = window / 2
            { "lowcut", "Low Cut", 20.f, 120.f, 100.f,  "Hz", true  },   // high-pass in the voices only
        };
        return t[i];
    }

    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::SettingsRow r[kNumRows] = {
            { gPitchL, "PITCH L", "CT", "L"   },
            { gPitchR, "PITCH R", "CT", "R"   },
            { gWindow, "WINDOW",  "MS", "WIN" },
            { gLowCut, "LOW CUT", "HZ", "CUT" },
        };
        return r[i];
    }

    struct Engine
    {
        detunedsp::Engine e;
        void prepare (double fs, int /*maxBlock*/) { e.prepare (fs); }
        void process (const float* inL, const float* inR, float* outL, float* outR, int n) { e.process (inL, inR, outL, outR, n); }
        void reset() { e.reset(); }
        int latencySamples() const { return 0; }
        double tailSeconds() const { return 0.2; }   // no feedback: longest wet path is 25 + 50 + 25 ms
        float windowInUseMs() const { return e.windowInUseMs(); }
    };

    static void apply (Engine& en, const float* plain);
};

inline float clampParam (int i, float v) { return rack::clampParam (Module::param (i), v); }

inline detunedsp::Params engineParams (const float* plain)
{
    detunedsp::Params p;
    p[detunedsp::pPitchL]   = clampParam (gPitchL, plain[gPitchL]);
    p[detunedsp::pPitchR]   = clampParam (gPitchR, plain[gPitchR]);
    p[detunedsp::pDelayL]   = kDelayLms;
    p[detunedsp::pDelayR]   = kDelayRms;
    p[detunedsp::pFeedback] = kFeedback;
    p[detunedsp::pLowCut]   = clampParam (gLowCut, plain[gLowCut]);
    p[detunedsp::pTone]     = kToneHz;
    p[detunedsp::pMix]      = clampParam (gMix, plain[gMix]);
    p[detunedsp::pInput]    = 0.f;
    p[detunedsp::pOutput]   = 0.f;
    p.windowMs        = clampParam (gWindow, plain[gWindow]);
    return p;
}
inline void Module::apply (Engine& en, const float* plain) { en.e.setParams (engineParams (plain)); }
} // namespace detune
