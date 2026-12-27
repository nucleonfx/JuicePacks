// compare_detune_unit.cpp - reference harness for the Detune unit (JUCE-free): rack::UnitRunner<detune::Module> on the current
// engine vs the frozen audio path on the frozen engine (tests/ref/DetuneLoopRef.h), bit for bit. Golden
// scenarios (parameter moves, window switches, bypass fades) x 44.1-192 kHz x blocks 1/7/64/333 x stereo / mono in /
// mono out, plus odd plain values that the host would never send (clamping). Prints differences and CPU.
// Build/run with tests/run_ref.sh (which also self-tests the harness with a planted change).
#include "detune/DetuneModule.h"
#include "rack/UnitRunner.h"
#ifndef DETUNE_LOOP_REF_HEADER
#define DETUNE_LOOP_REF_HEADER "ref/DetuneLoopRef.h"
#endif
#include DETUNE_LOOP_REF_HEADER
#include "ref/detune_golden.h"
#include <chrono>
#include <cstdio>

struct Plain { float v[6] = { 0.4f, 9.f, -9.f, 50.f, 100.f, 0.f }; };   // mix, pitchL, pitchR, window, lowcut, bypass

struct NewHost : golden::Host
{
    rack::UnitRunner<detune::Module> run; Plain p; int in = 2, out = 2; double ns = 0;
    bool setLayout (int i, int o) override { run = {}; p = {}; in = i; out = o; return true; }
    void set (int k, float v) override { p.v[k] = v; }
    void prepare (double fs, int b) override { run.prepare (fs, b, p.v, p.v[5] > 0.5f); }
    void process (float* const* ch, int, int n) override
    {
        const auto t0 = std::chrono::steady_clock::now();
        run.process (ch[0], out > 1 ? ch[1] : nullptr, in, n, p.v, p.v[5] > 0.5f);
        ns += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 1e9;
    }
};
struct RefHost : golden::Host
{
    detuneloopref::Processor proc; Plain p; int in = 2, out = 2; double ns = 0;
    bool setLayout (int i, int o) override { proc = {}; p = {}; in = i; out = o; return true; }
    void set (int k, float v) override { p.v[k] = v; }
    void prepare (double fs, int) override { proc.prepareToPlay (fs, p.v, p.v[5] > 0.5f); }
    void process (float* const* ch, int, int n) override
    {
        const auto t0 = std::chrono::steady_clock::now();
        proc.processBlock (ch[0], out > 1 ? ch[1] : nullptr, in, n, p.v, p.v[5] > 0.5f);
        ns += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 1e9;
    }
};

int main()
{
    static NewHost a; static RefHost b;    // large members: static storage
    long cases = 0, diff = 0; std::string first; double frames = 0;
    auto all = golden::cases();
    for (auto& c : all)
    {
        const auto ha = golden::runCase (a, c.fs, c.block, c.scen, c.inCh, c.outCh);
        const auto hb = golden::runCase (b, c.fs, c.block, c.scen, c.inCh, c.outCh);
        frames += c.fs * 0.6; ++cases;
        if (ha != hb) { ++diff; if (first.empty()) first = c.name(); }
    }
    // values the host never sends: below/above range, fractions on integer parameters
    {
        golden::Case c { 48000.0, 64, 1, 2, 2 };
        struct Odd : golden::Host { golden::Host& h; explicit Odd (golden::Host& x) : h (x) {}
            bool setLayout (int i, int o) override { bool r = h.setLayout (i, o); h.set (0, 1.3f); h.set (1, 12.6f); h.set (2, -80.f); h.set (3, 7.f); h.set (4, 300.f); return r; }
            void set (int k, float v) override { h.set (k, v * 1.5f + 0.3f); }
            void prepare (double fs, int bl) override { h.prepare (fs, bl); }
            void process (float* const* ch, int nc, int n) override { h.process (ch, nc, n); } };
        Odd oa (a), ob (b);
        ++cases; if (golden::runCase (oa, c.fs, c.block, c.scen, 2, 2) != golden::runCase (ob, c.fs, c.block, c.scen, 2, 2)) { ++diff; if (first.empty()) first = "odd values"; }
    }
    std::printf ("detune unit cases %ld, differing %ld%s%s\n", cases, diff, diff ? ", first: " : "", first.c_str());
    std::printf ("CPU unit runner %.1f ns/frame (%.2f %% of a core at 48 kHz), reference %.1f ns/frame\n",
                 a.ns / frames, a.ns / frames * 48000 * 1e-7, b.ns / frames);
    std::printf ("%s\n", diff ? "Detune unit DIFFERENT from the reference" : "Detune unit IDENTICAL to the reference (bit for bit)");
    return diff ? 1 : 0;
}
