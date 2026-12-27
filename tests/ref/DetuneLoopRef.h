// DetuneLoopRef.h - FROZEN, JUCE-free copy of the audio path that Lemon Twist was released with (parameter mapping, prepareToPlay,
// processBlock), on the frozen engine tests/ref/DetuneEngineRef.h. juce::jmin/jmax/
// exactlyEqual replaced by std::min/max and ==, which compute the same.  Do not edit.
#pragma once
#include <algorithm>
#include <cmath>
#include "ref/DetuneEngineRef.h"   // tests/ is on the include path

namespace detuneloopref
{
inline float clampP (float v, float lo, float hi, bool integer) { v = std::clamp (v, lo, hi); return integer ? std::round (v) : v; }

inline detunedspref::Params engineParams (float mix, float pitchL, float pitchR, float windowMs, float lowCutHz)
{
    detunedspref::Params p;
    p[detunedspref::pPitchL]   = clampP (pitchL, -50.f, 50.f, true);
    p[detunedspref::pPitchR]   = clampP (pitchR, -50.f, 50.f, true);
    p[detunedspref::pDelayL]   = 3.f;
    p[detunedspref::pDelayR]   = 25.f;
    p[detunedspref::pFeedback] = 0.f;
    p[detunedspref::pLowCut]   = clampP (lowCutHz, 20.f, 120.f, true);
    p[detunedspref::pTone]     = 8000.f;
    p[detunedspref::pMix]      = clampP (mix, 0.f, 1.f, false);
    p[detunedspref::pInput]    = 0.f;
    p[detunedspref::pOutput]   = 0.f;
    p.windowMs           = clampP (windowMs, 20.f, 100.f, true);
    return p;
}

struct Processor
{
    detunedspref::Engine engine;
    static constexpr int kChunk = 256;
    float dryL[kChunk] {}, dryR[kChunk] {}, wetL[kChunk] {}, wetR[kChunk] {};
    float bypassMix = 0.f, bypassStep = 0.001f;

    // plain: mix, pitchL, pitchR, window, lowcut
    void prepareToPlay (double sampleRate, const float* pl, bool bypass)
    {
        engine.setParams (engineParams (pl[0], pl[1], pl[2], pl[3], pl[4]));
        engine.prepare (sampleRate);
        bypassStep = (float) (1.0 / (0.010 * sampleRate));
        bypassMix  = bypass ? 1.f : 0.f;
    }

    void processBlock (float* L, float* R, int numIn, int n, const float* pl, bool bypass)
    {
        engine.setParams (engineParams (pl[0], pl[1], pl[2], pl[3], pl[4]));
        const float target = bypass ? 1.f : 0.f;
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            for (int j = 0; j < m; ++j)
            {
                dryL[j] = L[start + j];
                dryR[j] = (numIn > 1 && R != nullptr) ? R[start + j] : dryL[j];
            }
            engine.process (dryL, dryR, wetL, wetR, m);
            for (int j = 0; j < m; ++j)
            {
                float oL = wetL[j], oR = wetR[j];
                if (! (bypassMix == target) || target > 0.f)
                {
                    bypassMix = target > bypassMix ? std::min (target, bypassMix + bypassStep) : std::max (target, bypassMix - bypassStep);
                    if (bypassMix >= 1.f) { oL = dryL[j]; oR = dryR[j]; }
                    else { oL += bypassMix * (dryL[j] - oL); oR += bypassMix * (dryR[j] - oR); }
                }
                if (R != nullptr) { L[start + j] = oL; R[start + j] = oR; }
                else              { L[start + j] = 0.5f * (oL + oR); }
            }
        }
    }
};
} // namespace detuneloopref
