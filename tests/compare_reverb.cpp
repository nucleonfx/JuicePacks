// compare_reverb.cpp - reference harness for the Space and Ambient units (JUCE-free), at Mix 100 % (the law of the
// knob is tested in tests/reverb_test.cpp): the unit on the runner vs the frozen engine (tests/ref/ReverbRef.h) driven directly, bit for bit. The settings of the reference are
// written out here, not taken from the modules.
// Settings (default, all low, all high, in between) x signals (plucks, sweep, silence, hot, quiet noise) x 44.1-192 kHz x
// still / moving (every value each block, bypass on and off, a reset); blocks 1 / 7 / 64 / 333 and stereo / mono in /
// mono out alternate over the cases. Prints differences and CPU. Build/run with tests/run_ref.sh (self-tested there).
#include "space/SpaceModule.h"
#include "ambient/AmbientModule.h"
#include "rack/UnitRunner.h"
#ifndef REVERB_REF_HEADER
#define REVERB_REF_HEADER "ref/ReverbRef.h"
#endif
#include REVERB_REF_HEADER
#include "denormals.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

using V = std::vector<float>;

// ---- the settings, written out: values as shown on the panel -> engine parameters
static reverbdspref::Parameters spaceRef (const float* p, bool bypassed)      // mix 0-1, decay s, size %, pre-delay ms, tone %
{
    reverbdspref::Parameters r;
    r.mix = p[0]; r.decay = (float) (std::log ((double) p[1] / 0.3) / std::log (8.0 / 0.3));
    r.size = p[2] / 100.f; r.preDelayMs = p[3]; r.tone = p[4] / 100.f;
    r.diffusion = 0.7f; r.modulation = 0.2f; r.shimmer = 0.f; r.character = 0; r.freeze = false; r.power = ! bypassed;
    return r;
}
static reverbdspref::Parameters ambientRef (const float* p, bool bypassed)    // mix 0-1, decay s, tone %, mod %, shimmer %
{
    reverbdspref::Parameters r;
    r.mix = p[0]; r.decay = (float) (std::log ((double) p[1] / 2.0) / std::log (30.0));
    r.size = 0.6f; r.preDelayMs = 30.f; r.tone = p[2] / 100.f;
    r.diffusion = 0.8f; r.modulation = p[3] / 100.f; r.shimmer = p[4] / 100.f; r.character = 1; r.freeze = false; r.power = ! bypassed;
    return r;
}

static V signal (int kind, double fs, int n)
{
    V x ((size_t) n, 0.f); std::mt19937 g (5);
    auto u = [&g] { return (float) ((double) g() / 4294967295.0 * 2.0 - 1.0); };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        if (kind == 0) { const double q = std::fmod (t, 0.25); x[(size_t) i] = (float) (0.7 * std::exp (-q * 18) * std::sin (6.283185307 * (110 + 440 * std::floor (t * 4)) * q)); }
        if (kind == 1) x[(size_t) i] = (float) (0.5 * std::sin (6.283185307 * 30 * (std::exp (t * 6) - 1) / 6));
        if (kind == 3) x[(size_t) i] = 4.f * u();
        if (kind == 4) x[(size_t) i] = 1e-4f * u();
    }
    return x;                                                             // kind 2 = silence
}

struct Tally { long cases = 0, diff = 0; double nsNew = 0, nsRef = 0, frames = 0, worst = 0; std::string first; };

template <class M, class Map>
static void compareUnit (Tally& T, Map map, const float (&settings)[4][5])
{
    const double rates[] = { 44100, 48000, 96000, 192000 };
    const int blocks[] = { 64, 1, 7, 333 }, layouts[][2] = { { 2, 2 }, { 1, 2 }, { 2, 1 }, { 1, 1 } };
    int k = 0;
    for (int s = 0; s < 4; ++s) for (int kind = 0; kind < 5; ++kind) for (double fs : rates) for (bool moving : { false, true })
    {
        const int block = blocks[(k / 2 + k / 8) % 4], in = layouts[(k / 2 + k / 40) % 4][0], out = layouts[(k / 2 + k / 40) % 4][1]; ++k;
        const int n = (int) (fs * 0.8);
        V aL = signal (kind, fs, n), aR = aL; if (in == 2) for (auto& v : aR) v *= -0.6f;
        V bL = aL, bR = in == 2 ? aR : aL;
        float p[5]; for (int i = 0; i < 5; ++i) p[i] = settings[s][i]; p[0] = 1.f;
        auto unit = std::make_unique<rack::UnitRunner<M>>(); auto ref = std::make_unique<reverbdspref::Reverb>();
        unit->prepare (fs, block, p, false); ref->setParameters (map (p, false)); ref->prepare (fs);
        std::mt19937 g (11); int step = 0; bool byp = false;
        for (int i = 0; i < n; i += block, ++step)
        {
            const int m = std::min (block, n - i);
            if (moving)
            {
                for (int q = 0; q < 5; ++q)      // on the parameter's own grid, as the host delivers it
                {
                    const auto& t = M::param (q); const float f = (float) ((double) g() / 4294967295.0);
                    p[q] = q == 0 ? 1.f : t.integer ? std::round (t.min + f * (t.max - t.min)) : std::round ((t.min + f * (t.max - t.min)) * 10.f) / 10.f;
                }
                const double pos = (double) i / n; byp = (pos > 0.3 && pos < 0.5) || pos > 0.9;
                if (i <= n / 4 && i + block > n / 4) { unit->reset(); ref->reset(); }
            }
            const auto t0 = std::chrono::steady_clock::now();
            unit->process (aL.data() + i, out == 2 ? aR.data() + i : nullptr, in, m, p, byp);
            const auto t1 = std::chrono::steady_clock::now();
            ref->setParameters (map (p, byp));
            // mono out: the runner hands the engine the left channel twice (Source/rack/UnitRunner.h)
            if (out == 1) std::copy (bL.data() + i, bL.data() + i + m, bR.data() + i);
            ref->process (bL.data() + i, bR.data() + i, m);
            if (out == 1) for (int j = i; j < i + m; ++j) bL[(size_t) j] = 0.5f * (bL[(size_t) j] + bR[(size_t) j]);
            const auto t2 = std::chrono::steady_clock::now();
            if (block >= 64 && ! moving && fs < 50000) { T.nsNew += std::chrono::duration<double, std::nano> (t1 - t0).count(); T.nsRef += std::chrono::duration<double, std::nano> (t2 - t1).count(); T.frames += m; }
        }
        double worst = 0; bool same = true;
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            same = same && aL[i] == bL[i] && (out == 1 || aR[i] == bR[i]);     // false for NaN as well
            worst = std::max (worst, (double) std::fabs (aL[i] - bL[i]));
        }
        ++T.cases;
        if (! same)
        {
            ++T.diff; T.worst = std::max (T.worst, worst);
            if (T.first.empty()) T.first = std::string (M::shortName) + " settings " + std::to_string (s) + " signal " + std::to_string (kind) + " " + std::to_string ((int) fs) + " Hz block " + std::to_string (block) + (moving ? " moving" : "");
        }
    }
}

int main()
{
    flushDenormals();
    const float sp[4][5] = { { 0.30f, 1.8f, 60, 20, 60 }, { 0.10f, 0.3f, 0, 0, 0 }, { 1.f, 8.f, 100, 250, 100 }, { 0.55f, 3.7f, 33, 121, 81 } };
    const float am[4][5] = { { 0.45f, 9.f, 55, 45, 0 }, { 0.10f, 2.f, 0, 0, 0 }, { 1.f, 60.f, 100, 100, 100 }, { 0.65f, 17.3f, 29, 73, 37 } };
    Tally s, a;
    compareUnit<space::Module> (s, spaceRef, sp); compareUnit<ambient::Module> (a, ambientRef, am);
    const long cases = s.cases + a.cases, diff = s.diff + a.diff;
    std::printf ("reverb cases %ld, differing %ld", cases, diff);
    if (diff) std::printf (", worst %.3g, first: %s", std::max (s.worst, a.worst), (s.diff ? s.first : a.first).c_str());
    std::printf ("\n");
    for (auto* t : { &s, &a })
        std::printf ("CPU %s unit %.1f ns/frame (%.2f %% of a core at 48 kHz), reference %.1f ns/frame\n", t == &s ? "Space" : "Ambient",
                     t->nsNew / t->frames, t->nsNew / t->frames * 48000 * 1e-7, t->nsRef / t->frames);
    std::printf ("%s\n", diff ? "Space / Ambient DIFFERENT from the reference" : "Space / Ambient IDENTICAL to the reference (bit for bit, reverb only)");
    return diff ? 1 : 0;
}
