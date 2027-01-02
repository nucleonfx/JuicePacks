// JuiceRow.h - Juice Factory, the effects rack: Lemon Twist (detune), Cherry Echo (delay), Blueberry Hall (space) and Grape Escape (ambient), each
// on or off, in series or parallel. JUCE-free; tested in tests/rack_test.cpp.
//
// Series: no sound of its own, the output is that of the four single plugins one after the other, bit for bit.
// Parallel: Lemon Twist first; its sound goes to the other three separately and their effects are added. The dry sound is in it once, at the
// product of the levels the three knobs give it: full up to halfway on each of them, as in series.
// Switching: a crossfade of kSwitchMs in what the effects are fed with and in the sum; each effect runs once, so its tail stays its own.
//
// Off = the unit's own bypass, as in the single plugins: repeats and reverb that are still sounding ring out, new playing passes dry. The
// ON button of the rack does that to all four at once. So with everything off and the tails gone the output is the input, bit for bit.
// Host IDs, fixed from the first release: <unit>.<key> as in the single plugins, <unit>.on, juice.bypass, juice.parallel. The unit IDs in kNames
// are also in saved projects and presets: never change them.
#pragma once
#include <algorithm>
#include <atomic>
#include "../ambient/AmbientModule.h"
#include "../delay/DelayModule.h"
#include "../detune/DetuneModule.h"
#include "../rack/UnitRunner.h"
#include "../space/SpaceModule.h"

namespace juice
{
constexpr int kUnits = 4;
enum Unit { uLemon, uCherry, uBlueberry, uGrape };

struct UnitName { const char* id; const char* title; const char* fruit; bool onAtStart; };   // fruit: front part of the names in the DAW
inline constexpr UnitName kNames[kUnits] = {
    { "detune",  "LEMON TWIST",    "Lemon",     true  },
    { "delay",   "CHERRY ECHO",    "Cherry",    true  },
    { "space",   "BLUEBERRY HALL", "Blueberry", true  },
    { "ambient", "GRAPE ESCAPE",   "Grape",     false },
};

// All values in one row: the parameters of the four units behind each other
constexpr int kCount[kUnits]  = { detune::Module::kNumParams, delay::Module::kNumParams, space::Module::kNumParams, ambient::Module::kNumParams };
constexpr int kOffset[kUnits] = { 0, kCount[0], kCount[0] + kCount[1], kCount[0] + kCount[1] + kCount[2] };
constexpr int kValues = kOffset[3] + kCount[3];

inline const rack::ParamInfo& info (int unit, int i)
{
    switch (unit) { case uLemon: return detune::Module::param (i); case uCherry: return delay::Module::param (i);
                    case uBlueberry: return space::Module::param (i); default: return ambient::Module::param (i); }
}

struct Settings
{
    float value[kValues] {};
    bool on[kUnits] {};
    bool parallel = false;
    float& at (int unit, int i) { return value[kOffset[unit] + i]; }
    float at (int unit, int i) const { return value[kOffset[unit] + i]; }
};
inline Settings startSettings()
{
    Settings s;
    for (int u = 0; u < kUnits; ++u)
    {
        s.on[u] = kNames[u].onAtStart;
        for (int i = 0; i < kCount[u]; ++i) s.at (u, i) = info (u, i).def;
    }
    return s;
}

class Row
{
public:
    void prepare (double sampleRate, int maxBlock, const Settings& s, bool bypassed)
    {
        maxBlock = std::min (maxBlock, kChunk);
        lemon.prepare     (sampleRate, maxBlock, s.value + kOffset[uLemon],     bypassed || ! s.on[uLemon]);
        cherry.prepare    (sampleRate, maxBlock, s.value + kOffset[uCherry],    bypassed || ! s.on[uCherry]);
        blueberry.prepare (sampleRate, maxBlock, s.value + kOffset[uBlueberry], bypassed || ! s.on[uBlueberry]);
        grape.prepare     (sampleRate, maxBlock, s.value + kOffset[uGrape],     bypassed || ! s.on[uGrape]);
        fs = sampleRate; for (auto& r : ringing) r.store (0.0, std::memory_order_relaxed);
        noteTails (s, bypassed, 0);
        share = s.parallel ? 1.f : 0.f; shareStep = (float) (1000.0 / (kSwitchMs * sampleRate));
    }
    void reset() { lemon.reset(); cherry.reset(); blueberry.reset(); grape.reset(); }
    void setTempo (double bpm) { cherry.setTempo (bpm); }                 // once per block, before process
    double tempo() const { return cherry.tempo(); }

    // L, R: channel buffers, in place (R = nullptr: mono out, half the sum of both sides); numIn: host input channels (1 or 2)
    void process (float* L, float* R, int numIn, int n, const Settings& s, bool bypassed)
    {
        noteTails (s, bypassed, n);
        const auto off = [&] (int u) { return bypassed || ! s.on[u]; };
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            float* l = L + start; float* r = R != nullptr ? R + start : side;
            if (numIn < 2 || R == nullptr) std::copy (l, l + m, r);
            lemon.process     (l, r, 2, m, s.value + kOffset[uLemon],     off (uLemon));
            const bool series = ! s.parallel && ! (share > 0.f);
            if (! series) startSplit (l, r, m, s.parallel);
            cherry.getEngine().tap           = series ? EffectTap() : tapOf (uCherry);
            blueberry.getEngine().reverb.tap = series ? EffectTap() : tapOf (uBlueberry);
            grape.getEngine().reverb.tap     = series ? EffectTap() : tapOf (uGrape);
            cherry.process    (l, r, 2, m, s.value + kOffset[uCherry],    off (uCherry));
            if (! series) feedFromLemon (l, r, m);
            blueberry.process (l, r, 2, m, s.value + kOffset[uBlueberry], off (uBlueberry));
            if (! series) feedFromLemon (l, r, m);
            grape.process     (l, r, 2, m, s.value + kOffset[uGrape],     off (uGrape));
            if (! series) addUp (l, r, m);
            if (R == nullptr) for (int i = 0; i < m; ++i) l[i] = 0.5f * (l[i] + r[i]);
        }
    }

    int latencySamples() const { return lemon.latencySamples() + cherry.latencySamples() + blueberry.latencySamples() + grape.latencySamples(); }
    // For the host, any thread: the tails one after the other (repeats feed the reverbs); parallel: Lemon and the longest. A unit that was switched
    // off counts for as long as it can still ring out.
    double tailSeconds() const
    {
        double t[kUnits]; for (int u = 0; u < kUnits; ++u) t[u] = ringing[u].load (std::memory_order_relaxed);
        const bool parallel = sideBySide.load (std::memory_order_relaxed);
        return t[uLemon] + (parallel ? std::max ({ t[uCherry], t[uBlueberry], t[uGrape] }) : t[uCherry] + t[uBlueberry] + t[uGrape]);
    }

private:
    static constexpr int kChunk = 256;                                    // not more than that of rack::UnitRunner: one engine call per chunk
    static constexpr double kSwitchMs = 30.0;

    void noteTails (const Settings& s, bool bypassed, int n)
    {
        const double full[kUnits] = { lemon.tailSeconds(), cherry.tailSeconds(), blueberry.tailSeconds(), grape.tailSeconds() };
        for (int u = 0; u < kUnits; ++u)
        {
            const bool on = ! bypassed && s.on[u];
            ringing[u].store (on ? full[u] : std::max (0.0, ringing[u].load (std::memory_order_relaxed) - n / fs), std::memory_order_relaxed);
        }
        sideBySide.store (s.parallel, std::memory_order_relaxed);
    }
    EffectTap tapOf (int u) { return { fxL[u - 1], fxR[u - 1], own[u - 1] }; }
    // keeps Lemon's sound and works out, per sample, how parallel it is now: 0 = series, 1 = parallel
    void startSplit (const float* l, const float* r, int m, bool parallel)
    {
        std::copy (l, l + m, lemonL); std::copy (r, r + m, lemonR);
        for (int i = 0; i < m; ++i)
        {
            share = parallel ? std::min (1.f, share + shareStep) : std::max (0.f, share - shareStep);
            part[i] = share * share * (3.f - 2.f * share);
        }
    }
    static float between (float a, float b, float t) { return t >= 1.f ? b : a + t * (b - a); }
    void feedFromLemon (float* l, float* r, int m) const
    {
        for (int i = 0; i < m; ++i) { l[i] = between (l[i], lemonL[i], part[i]); r[i] = between (r[i], lemonR[i], part[i]); }
    }
    void addUp (float* l, float* r, int m) const
    {
        for (int i = 0; i < m; ++i)
        {
            const float level = own[0][i] * own[1][i] * own[2][i];
            l[i] = between (l[i], level * lemonL[i] + fxL[0][i] + fxL[1][i] + fxL[2][i], part[i]);
            r[i] = between (r[i], level * lemonR[i] + fxR[0][i] + fxR[1][i] + fxR[2][i], part[i]);
        }
    }
    rack::UnitRunner<detune::Module> lemon;
    rack::UnitRunner<delay::Module> cherry;
    rack::UnitRunner<space::Module> blueberry;
    rack::UnitRunner<ambient::Module> grape;
    float side[kChunk] {};
    float share = 0.f, shareStep = 1.f, part[kChunk] {}, lemonL[kChunk] {}, lemonR[kChunk] {};
    float fxL[3][kChunk] {}, fxR[3][kChunk] {}, own[3][kChunk] {};
    double fs = 48000.0;
    std::atomic<double> ringing[kUnits] {};                               // seconds
    std::atomic<bool> sideBySide { false };
};
} // namespace juice
