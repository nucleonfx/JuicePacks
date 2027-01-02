// UnitRunner.h - runs one unit's engine for a host (JUCE-free): parameter mapping once per block, chunking, the
// engine running while bypassed (tails and delay state keep going), a 10 ms bypass crossfade, mono/stereo handling.
// A unit whose engine has setBypassed (bool) makes its own bypass: no crossfade here, its output is passed on as it is.
// A unit with a key input (processKeyed) gets the key cut into the same chunks as the sound.
// A unit that follows the tempo (setTempo) gets it once per block; the last good one is kept when the host stops sending it.
// A broken input sample (NaN, infinity, anything absurdly loud) becomes silence here, before any engine: inside a filter or a reverb it would go
// round for ever. Every other sample passes bit for bit (tests/compare_detune_unit.cpp and the plugin test check against frozen copies).
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <functional>
#include "UnitContract.h"

namespace rack
{
// x itself up to a level of one million (+120 dBFS), otherwise 0. On the bits, so that no compiler setting can remove the test for NaN.
inline float soundSample (float x)
{
    std::uint32_t bits; std::memcpy (&bits, &x, sizeof bits);
    constexpr std::uint32_t million = 0x49742400u;
    return (bits & 0x7fffffffu) <= million ? x : 0.f;
}

// The last tempo the host sent, for the audio thread and the panel. Units that do not follow it carry nothing.
template <bool used> struct TempoStore { void set (double) {} double get() const { return 0.0; } };
template <> struct TempoStore<true>
{
    void set (double bpm) { last.store (bpm, std::memory_order_relaxed); }
    double get() const { return last.load (std::memory_order_relaxed); }
    std::atomic<double> last { 0.0 };
};

template <class M>
class UnitRunner
{
public:
    static constexpr bool ownBypass = HandlesOwnBypass<typename M::Engine>::value;
    static constexpr bool hasKey    = HasKeyInput<typename M::Engine>::value;
    static constexpr bool usesTempo = FollowsTempo<typename M::Engine>::value;

    // plain = M::kNumParams plain values; called on the audio thread's prepare
    void prepare (double sampleRate, int maxBlock, const float* plain, bool bypassed)
    {
        M::apply (engine, plain);
        if constexpr (ownBypass) engine.setBypassed (bypassed);   // before prepare: starts in that state, no fade
        engine.prepare (sampleRate, maxBlock);
        bypassStep = (float) (1.0 / (0.010 * sampleRate));
        bypassMix  = bypassed && ! ownBypass ? 1.f : 0.f;
    }

    void reset() { engine.reset(); }                         // no old sound: delay lines, tails and filters empty, settings as they are

    // once per block, before process; bpm as the host gives it (0, NaN, anything odd = not known)
    void setTempo (double bpm)
    {
        if (bpm >= 1.0 && bpm <= 9999.0) lastTempo.set (bpm);
        if constexpr (usesTempo) engine.setTempo (tempo());
    }
    double tempo() const { return lastTempo.get(); }    // any thread; 0 = never received, or the unit does not follow it

    // L, R: channel buffers (R == nullptr for mono out); numIn = host input channels (1 or 2); in place.
    // keyL, keyR: the key (sidechain) channels, nullptr = no key; keyR = nullptr: mono key. They may be the same memory as L
    // or R (hosts put the key in channels that are outputs too): each chunk of the key is read before that chunk is written.
    void process (float* L, float* R, int numIn, int n, const float* plain, bool bypassed,
                  const float* keyL = nullptr, const float* keyR = nullptr)
    {
        M::apply (engine, plain);
        (void) keyL; (void) keyR;                                 // units without a key input
        if constexpr (ownBypass) engine.setBypassed (bypassed);
        const float target = bypassed && ! ownBypass ? 1.f : 0.f;
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            for (int j = 0; j < m; ++j)
            {
                dryL[j] = soundSample (L[start + j]);
                dryR[j] = (numIn > 1 && R != nullptr) ? soundSample (R[start + j]) : dryL[j];
            }
            bool keyed = false;
            if constexpr (hasKey)
                if (keyL != nullptr)
                {
                    engine.processKeyed (dryL, dryR, keyL + start, (keyR != nullptr ? keyR : keyL) + start, wetL, wetR, m);
                    keyed = true;
                }
            if (! keyed) engine.process (dryL, dryR, wetL, wetR, m);      // runs while bypassed too
            for (int j = 0; j < m; ++j)
            {
                float oL = wetL[j], oR = wetR[j];
                if (! std::equal_to<float>() (bypassMix, target) || target > 0.f)   // exact on purpose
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

    int latencySamples() const { return engine.latencySamples(); }
    double tailSeconds() const { return engine.tailSeconds(); }
    // false while a gate is shut; units without that signal are always open. Any thread.
    bool signalOpen() const
    {
        if constexpr (HasOpenSignal<typename M::Engine>::value) return engine.isOpen();
        else return true;
    }
    // how much a compressor turns the sound down, 0 to 1; units without that signal: 0. Any thread.
    float working() const
    {
        if constexpr (HasWorkSignal<typename M::Engine>::value) return engine.working();
        else return 0.f;
    }
    typename M::Engine& getEngine() { return engine; }

private:
    typename M::Engine engine;
    static constexpr int kChunk = 256;
    float dryL[kChunk] {}, dryR[kChunk] {}, wetL[kChunk] {}, wetR[kChunk] {};
    float bypassMix = 0.f, bypassStep = 0.001f;
    TempoStore<usesTempo> lastTempo;
};
} // namespace rack
