// compare_delay.cpp - reference harness for the Delay engine (JUCE-free): Source/dsp/DelayEngine.h vs the frozen copy
// (tests/ref/DelayEngineRef.h), bit for bit at equal settings. The start values of
// the unit do not matter here. Signals x settings (four modes, ducking, note values) x 44.1-192 kHz x still / moving; moving = every
// setting and the tempo change every block, jumps of TIME and MODE, bypass on and off, one reset. Blocks 1 / 7 / 64 / 333 alternate.
// Build/run with tests/run_ref.sh (self-tested there with three planted changes).
#include "dsp/DelayEngine.h"
#ifndef DELAY_REF_HEADER
#define DELAY_REF_HEADER "ref/DelayEngineRef.h"
#endif
#include DELAY_REF_HEADER
#include "test_signals.h"
#include "denormals.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
using gs::V;

struct Set { float mix, ms; int sync; float fb, tone; int mode; bool duck; double bpm; };
template <class S> static S settings (const Set& v)
{
    S s; s.mix = v.mix; s.timeMs = v.ms; s.sync = v.sync; s.feedback = v.fb; s.tone = v.tone; s.mode = v.mode; s.duck = v.duck; return s;
}
static V signal (int kind, double fs, unsigned seed)
{
    const size_t n = (size_t) (fs * 1.6); V x (n, 0.f); const double notes[] = { 82.4, 110, 329.6, 61.7 };
    if (kind == 0) for (int k = 0; k < 5; ++k) gs::add (x, gs::pluck (fs, .5, notes[(k + (int) seed) % 4], .4, -12 - 3 * k, .2), (size_t) (k * .3 * fs));
    if (kind == 1) { gs::add (x, gs::pluck (fs, 1.4, 82.4, 1.5, -3), (size_t) (.05 * fs)); gs::add (x, gs::hiss (n, -70, seed)); }
    if (kind == 2) x = gs::hiss (n, 6, seed);                             // hot
    if (kind == 3) for (size_t i = 0; i < n; ++i) { const double t = (double) i / fs; x[i] = (float) (0.5 * std::sin (2 * gs::kPi * (30 * t + 5000 * t * t) + seed)); }   // sweep
    if (kind == 4) x = gs::hiss (n, -90, seed);                           // quiet noise
    return x;                                                            // 5 = silence
}

int main()
{
    flushDenormals(); int cases = 0, differing = 0, nr = 0; std::string first; double tNew = 0, tRef = 0, frames = 0;
    const Set sets[] = { { .2f, 500, 6, .35f, .7f, 0, false, 120 }, { .5f, 90, 0, .9f, 0.f, 0, true, 0 }, { 1.f, 120, 0, .6f, .5f, 1, false, 0 },
                         { .4f, 77, 0, .75f, .3f, 2, true, 0 }, { .3f, 500, 3, .5f, 1.f, 3, false, 133.3 }, { .7f, 20, 0, .8f, .15f, 1, true, 0 }, { 0.f, 300, 2, 0.f, .85f, 2, false, 187 } };
    const int blocks[] = { 1, 7, 64, 333 }, kSets = (int) (sizeof sets / sizeof sets[0]);
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int kind = 0; kind < 6; ++kind)
    {
        const V l = signal (kind, fs, 3), r = signal (kind, fs, 8);
        for (int si = 0; si < kSets; ++si) for (int moving = 0; moving < 2; ++moving)
        {
            const int block = blocks[nr++ % 4]; V al (l.size()), ar (l.size()), bl (l.size()), br (l.size());
            const auto go = [&] (auto& e, auto tag, V& ol, V& oR)
            {
                using S = decltype (tag); Set v = sets[si]; e.set (settings<S> (v)); e.setTempo (v.bpm); e.prepare (fs, block);
                const auto t = std::chrono::steady_clock::now();
                for (size_t i = 0, b = 0; i < l.size(); i += (size_t) block, ++b)
                {
                    const int m = (int) std::min ((size_t) block, l.size() - i);
                    if (moving)
                    {
                        const double at = (double) i / fs; const Set& to = sets[(si + 1) % kSets]; const float w = (float) (0.5 - 0.5 * std::cos (2 * gs::kPi * 3 * at));
                        v = sets[si]; v.mix += w * (to.mix - v.mix); v.fb += w * (to.fb - v.fb); v.tone += w * (to.tone - v.tone); v.ms += w * (to.ms - v.ms);
                        if (std::fmod (at, .5) > .3) { v.mode = to.mode; v.sync = to.sync; } v.duck = std::fmod (at, .7) > .35; v.bpm = 100 + 40 * w;
                        e.set (settings<S> (v)); e.setTempo (v.bpm); e.setBypassed (std::fmod (at, .8) > .6); if (b == 40) e.reset();
                    }
                    e.process (&l[i], &r[i], &ol[i], &oR[i], m);
                }
                return std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t).count();
            };
            auto a = std::make_unique<delaydsp::Engine>(); auto b = std::make_unique<delaydspref::Engine>();
            const double t1 = go (*a, delaydsp::Settings(), al, ar), t2 = go (*b, delaydspref::Settings(), bl, br);
            if (block == 64) { tNew += t1; tRef += t2; frames += (double) l.size(); }
            const bool same = al == bl && ar == br && ! (a->tailSeconds() < b->tailSeconds()) && ! (a->tailSeconds() > b->tailSeconds()); ++cases;
            if (! same) { ++differing; if (first.empty()) first = "fs" + std::to_string ((int) fs) + " signal " + std::to_string (kind) + " settings " + std::to_string (si) + (moving ? " moving" : ""); }
        }
    }
    std::printf ("delay cases %d, differing %d%s%s\n", cases, differing, first.empty() ? "" : ", first: ", first.c_str());
    std::printf ("CPU delay engine %.1f ns/frame (%.2f %% of a core at 48 kHz), reference %.1f ns/frame\n", tNew / frames, tNew / frames * 48000 / 1e7, tRef / frames);
    if (differing == 0) std::puts ("Delay IDENTICAL to the accepted engine (bit for bit)");
    return differing == 0 ? 0 : 1;
}
