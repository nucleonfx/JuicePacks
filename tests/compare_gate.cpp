// compare_gate.cpp - reference harness for the Gate engine (JUCE-free): Source/dsp/GateEngine.h vs the frozen copy
// (tests/ref/GateEngineRef.h), bit for bit at equal settings. The start values of the unit do not
// matter here. Signals x settings x 44.1-192 kHz x still / moving x key off / on / arriving late; blocks 1 / 7 / 64 / 333 alternate.
// Build/run with tests/run_ref.sh (self-tested there).
#include "dsp/GateEngine.h"
#ifndef GATE_REF_HEADER
#define GATE_REF_HEADER "ref/GateEngineRef.h"
#endif
#include GATE_REF_HEADER
#include "test_signals.h"
#include "denormals.h"
#include <chrono>
#include <cstdio>
#include <string>
using gs::V;

template <class S> static S settings (const float (&v)[5])
{
    S s; s.thresholdDb = v[0]; s.off = v[0] <= -80.f; s.holdMs = v[1]; s.releaseMs = v[2]; s.rangeDb = v[3]; s.humCutHz = v[4]; return s;
}
static V signal (int kind, double fs, unsigned seed)
{
    const size_t n = (size_t) (fs * 1.2); V x (n, 0.f); const double notes[] = { 82.4, 110, 329.6, 61.7 };
    if (kind == 0) { for (int k = 0; k < 4; ++k) gs::add (x, gs::pluck (fs, .4, notes[(k + (int) seed) % 4], .3, -14 - 8 * k, .15), (size_t) (k * .3 * fs)); gs::add (x, gs::hiss (n, -78, seed)); }
    if (kind == 1) { gs::add (x, gs::hum (fs, n, -50)); gs::add (x, gs::hiss (n, -70, seed)); gs::add (x, gs::pluck (fs, 1, 41.2, .8, -10), (size_t) (.1 * fs)); }
    if (kind == 2) x = gs::hiss (n, 6, seed);                             // hot
    return x;                                                            // 3 = silence
}

int main()
{
    flushDenormals(); int cases = 0, differing = 0, n = 0; std::string first; double tNew = 0, tRef = 0, frames = 0;
    const float sets[][5] = { { -65, 10, 50, 50, 100 }, { -60, 30, 120, 60, 100 }, { -52.5f, 0, 10, 60, 20 }, { -30, 500, 500, 6, 300 }, { -80, 10, 50, 50, 100 }, { -79.9f, 100, 300, 80, 150 } };
    const int blocks[] = { 1, 7, 64, 333 };
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) { const V clean = signal (0, fs, 21); for (int kind = 0; kind < 4; ++kind) { const V l = signal (kind, fs, 3), r = signal (kind, fs, 8); for (int si = 0; si < 6; ++si) for (int moving = 0; moving < 2; ++moving) for (int key = 0; key < 3; ++key)
    {
        V k = clean; if (key == 2) std::fill (k.begin(), k.begin() + (long) k.size() / 3 + 5, 0.f);
        gatedsp::Engine a; gatedspref::Engine b; const int block = blocks[n++ % 4]; V al (l.size()), ar (l.size()), bl (l.size()), br (l.size());
        a.set (settings<gatedsp::Settings> (sets[si])); b.set (settings<gatedspref::Settings> (sets[si])); a.prepare (fs, block); b.prepare (fs, block); bool same = true;
        const auto go = [&] (auto& e, auto tag, V& ol, V& oR)
        {
            using S = decltype (tag); const auto t = std::chrono::steady_clock::now();
            for (size_t i = 0; i < l.size(); i += (size_t) block)
            {
                const int m = (int) std::min ((size_t) block, l.size() - i);
                if (moving) { float v[5]; for (int q = 0; q < 5; ++q) { const float w = (float) ((i / (size_t) block * 7 + (size_t) q * 5) % 64) / 63.f; v[q] = sets[si][q] + w * (sets[(si + 1) % 6][q] - sets[si][q]); } e.set (settings<S> (v)); if (i / (size_t) block == 40) e.reset(); }
                if (key) e.processKeyed (&l[i], &r[i], &k[i], &k[i], &ol[i], &oR[i], m); else e.process (&l[i], &r[i], &ol[i], &oR[i], m);
            }
            return std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t).count();
        };
        const double t1 = go (a, gatedsp::Settings(), al, ar), t2 = go (b, gatedspref::Settings(), bl, br);
        if (block == 64) { tNew += t1; tRef += t2; frames += (double) l.size(); }
        same = al == bl && ar == br && a.isOpen() == b.isOpen(); ++cases;
        if (! same) { ++differing; if (first.empty()) first = "fs" + std::to_string ((int) fs) + " signal " + std::to_string (kind) + " settings " + std::to_string (si) + (moving ? " moving" : "") + " key " + std::to_string (key); }
    } } }
    std::printf ("gate cases %d, differing %d%s%s\n", cases, differing, first.empty() ? "" : ", first: ", first.c_str());
    std::printf ("CPU gate engine %.1f ns/frame (%.2f %% of a core at 48 kHz), reference %.1f ns/frame\n", tNew / frames, tNew / frames * 48000 / 1e7, tRef / frames);
    if (differing == 0) std::puts ("Gate IDENTICAL to the accepted engine (bit for bit)");
    return differing == 0 ? 0 : 1;
}
