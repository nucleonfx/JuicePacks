// detune_golden.h - golden scenarios of Lemon Twist (JUCE-free). The same scenarios were run once through the plugin as it
// was first released, and their output hashes frozen in tests/ref/detune_golden.txt. The plugin must still reproduce every hash.
// Parameters by plain value, in this order: 0 mix, 1 pitchL, 2 pitchR, 3 window, 4 lowcut, 5 bypass.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace golden
{
struct Host
{
    virtual ~Host() = default;
    virtual bool setLayout (int inCh, int outCh) = 0;          // 2/2, 1/2 or 1/1
    virtual void set (int param, float plain) = 0;
    virtual void prepare (double fs, int block) = 0;
    virtual void process (float* const* ch, int numCh, int n) = 0;
};

inline std::vector<float> signal (double fs, size_t n, int channel)
{
    std::vector<float> x (n);
    std::mt19937 g (7 + (unsigned) channel); std::uniform_real_distribution<float> u (-1.f, 1.f);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / fs;
        x[i] = 0.3f * (float) std::sin (2 * 3.141592653589793 * 110.0 * t) * (channel ? 0.8f : 1.f)
             + 0.05f * u (g)
             + (t > 0.3 && t < 0.31 ? 0.5f * (float) std::sin (2 * 3.141592653589793 * 1250.0 * t) : 0.f);   // a burst
    }
    return x;
}

inline std::uint64_t fnv (const std::vector<float>& v, std::uint64_t h = 1469598103934665603ull)
{
    for (float f : v) { std::uint32_t b; std::memcpy (&b, &f, 4); for (int k = 0; k < 4; ++k) { h ^= (b >> (8 * k)) & 0xff; h *= 1099511628211ull; } }
    return h;
}

struct Event { double t; int param; float value; };

inline std::vector<Event> scenario (int s)
{
    switch (s)
    {
        case 0:  return {};                                                                  // defaults
        case 1:  return { { 0.0, 0, 0.7f }, { 0.0, 2, -14.f }, { 0.1, 3, 36.f }, { 0.2, 1, 23.f }, { 0.25, 4, 60.f },
                          { 0.35, 0, 1.f }, { 0.4, 3, 90.f }, { 0.45, 2, 50.f }, { 0.5, 4, 20.f }, { 0.55, 0, 0.f } };
        default: return { { 0.0, 0, 0.55f }, { 0.15, 5, 1.f }, { 0.3, 5, 0.f }, { 0.32, 5, 1.f }, { 0.45, 5, 0.f } };   // bypass
    }
}

// Runs one case; returns the FNV-1a hash of all output channels (or 0 if the layout was refused).
inline std::uint64_t runCase (Host& h, double fs, int block, int scen, int inCh, int outCh)
{
    if (! h.setLayout (inCh, outCh)) return 0;
    const auto ev = scenario (scen);
    const size_t n = (size_t) (fs * 0.6);
    const int numCh = std::max (inCh, outCh);
    std::vector<std::vector<float>> buf ((size_t) numCh);
    for (int c = 0; c < numCh; ++c) buf[(size_t) c] = c < inCh ? signal (fs, n, c) : std::vector<float> (n, 0.f);
    size_t next = 0;
    while (next < ev.size() && ev[next].t <= 0.0) { h.set (ev[next].param, ev[next].value); ++next; }
    h.prepare (fs, block);
    std::vector<float*> ptr ((size_t) numCh);
    for (size_t s = 0; s < n; s += (size_t) block)
    {
        while (next < ev.size() && ev[next].t * fs <= (double) s) { h.set (ev[next].param, ev[next].value); ++next; }
        const int m = (int) std::min ((size_t) block, n - s);
        for (int c = 0; c < numCh; ++c) ptr[(size_t) c] = buf[(size_t) c].data() + s;
        h.process (ptr.data(), numCh, m);
    }
    std::uint64_t hash = 1469598103934665603ull;
    for (int c = 0; c < outCh; ++c) hash = fnv (buf[(size_t) c], hash);
    return hash;
}

struct Case { double fs; int block, scen, inCh, outCh; std::string name() const
    { char b[96]; std::snprintf (b, sizeof b, "fs%d b%d s%d %d>%d", (int) fs, block, scen, inCh, outCh); return b; } };

inline std::vector<Case> cases()
{
    std::vector<Case> c;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int block : { 1, 7, 64, 333 })
            for (int s = 0; s < 3; ++s) c.push_back ({ fs, block, s, 2, 2 });
    for (int s = 0; s < 3; ++s) { c.push_back ({ 48000.0, 64, s, 1, 2 }); c.push_back ({ 48000.0, 64, s, 1, 1 }); }
    return c;
}
} // namespace golden
