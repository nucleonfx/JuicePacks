// compare_detune.cpp - reference harness: the current engine vs the last accepted copy in tests/ref, bit for bit.
// Fixed deterministic signals x every factory preset x 44.1/48/96 kHz, static and with every preset dial moving every
// block plus a reset half-way. Prints differences (count, worst) and the CPU of both engines.
// Build/run with tests/run_ref.sh (which also self-tests the harness with a planted one-constant change).
#include "DetuneEngine.h"
#include "detune/DetunePresets.h"
#ifndef REF_HEADER
#define REF_HEADER "ref/DetuneEngineRef.h"
#endif
#include REF_HEADER
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

static std::vector<float> signal (int kind, double fs, size_t n)
{
    std::vector<float> x (n, 0.f); std::mt19937 g (11); std::uniform_real_distribution<float> u (-1, 1);
    switch (kind)
    {
        case 0: { const double notes[] = { 41.2, 82.4, 146.8, 246.9, 659.3 };          // plucks (low B/E to high E)
                  for (int k = 0; k < 5; ++k) { const size_t s = (size_t) (k * 0.3 * fs); const int L = (int) (fs / notes[k]);
                      std::vector<float> d ((size_t) L); for (auto& v : d) v = 0.4f * u (g);
                      for (size_t i = s, j = 0; i < n; ++i, ++j) { const size_t a = j % (size_t) L, b = (j + 1) % (size_t) L;
                          const float o = d[a]; d[a] = 0.995f * 0.5f * (d[a] + d[b]); x[i] += o; } } break; }
        case 1: { double ph = 0; for (size_t i = 0; i < n; ++i) { const double f = 20.0 * std::pow (1000.0, (double) i / (double) n);   // sweep 20 Hz-20 kHz
                      ph += 2 * 3.141592653589793 * f / fs; x[i] = 0.5f * (float) std::sin (ph); } break; }
        case 2: break;                                                                                  // silence
        case 3: for (size_t i = 0; i < n; ++i) x[i] = 1.9f * (float) std::sin (2 * 3.141592653589793 * 110.0 * (double) i / fs); break;   // hot (+5.6 dBFS)
        default: for (auto& v : x) v = 0.001f * u (g); break;                                           // quiet noise (-60 dBFS)
    }
    return x;
}

template <class E, class P>
static std::vector<float> render (const std::vector<float>& x, double fs, const float* base, bool moving, double* nsOut)
{
    E e; P p; for (int i = 0; i < detunedsp::kNumParams; ++i) p[i] = base[i];
    e.setParams (p); e.prepare (fs);
    const int block = 97;                       // odd on purpose: not a multiple of the control tick
    std::vector<float> l (x.size()), r (x.size());
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0, b = 0; i < x.size(); i += (size_t) block, ++b)
    {
        if (moving)
        {
            for (int k = 0; k < detunedsp::kNumParams; ++k)
            {
                const auto& t = detunedsp::paramInfo (k);
                if (! t.inPresets) continue;
                const double w = 0.5 + 0.5 * std::sin (0.013 * (double) b * (k + 1) + k);
                p[k] = (float) (t.min + (t.max - t.min) * w);
            }
            e.setParams (p);
            if (i >= x.size() / 2 && i < x.size() / 2 + (size_t) block) e.reset();
        }
        const int n = (int) std::min ((size_t) block, x.size() - i);
        e.process (x.data() + i, x.data() + i, l.data() + i, r.data() + i, n);
    }
    if (nsOut) *nsOut += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 1e9;
    l.insert (l.end(), r.begin(), r.end());
    return l;
}

int main()
{
    const char* sigNames[] = { "plucks", "sweep", "silence", "hot", "quiet noise" };
    long cases = 0, diffCases = 0; double worst = 0; std::string worstCase;
    double nsCur = 0, nsRef = 0, frames = 0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int s = 0; s < 5; ++s)
        {
            const auto x = signal (s, fs, (size_t) (fs * 1.5));
            for (const auto& fp : detunedsp::factoryPresets())
                for (int moving = 0; moving < 2; ++moving)
                {
                    const auto par = detunedsp::presetParams (fp);
                    const auto a = render<detunedsp::Engine, detunedsp::Params> (x, fs, par.v, moving, &nsCur);
                    const auto b = render<detunedspref::Engine, detunedspref::Params> (x, fs, par.v, moving, &nsRef);
                    frames += (double) x.size();
                    ++cases;
                    double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
                    if (d > 0 || a.size() != b.size())
                    {
                        ++diffCases;
                        if (d > worst) { worst = d; worstCase = std::string (fp.name) + ", " + sigNames[s] + ", " + std::to_string ((int) fs) + " Hz" + (moving ? ", moving" : ""); }
                    }
                }
        }
    std::printf ("cases %ld, differing %ld", cases, diffCases);
    if (diffCases) std::printf (", worst %.3g (%.1f dBFS) in %s", worst, 20 * std::log10 (worst), worstCase.c_str());
    std::printf ("\nCPU current %.1f ns/frame (%.2f %% of a core at 48 kHz), reference %.1f ns/frame\n",
                 nsCur / frames, nsCur / frames * 48000 * 1e-7, nsRef / frames);
    std::printf ("%s\n", diffCases ? "DIFFERENT from the reference" : "IDENTICAL to the reference (bit for bit)");
    return diffCases ? 1 : 0;
}
