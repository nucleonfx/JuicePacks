// delay_offline.cpp - offline reference for the Delay unit (Cherry Echo): the sound that was chosen by ear.
// Not the plugin engine: double precision, settings fixed for the whole file, no crossfade when TIME changes, no bypass, no soft ceiling.
// Use it as the independent reference for the engine tests, and to render sound examples.
//
//   g++ -std=c++17 -O2 tests/ref/delay_offline.cpp -o delay_offline
//   ffmpeg -i guitar.wav -ac 2 -ar 48000 -f f32le in.f32
//   ./delay_offline in.f32 out.f32 fs=48000 time=500 feedback=35 tone=70 mode=1 duck=0 mix=20 wet=0
//
// mode: 1 NORMAL, 2 PING-PONG, 3 GOLDEN, 4 DOTTED. time in ms, percentages as on the panel. wet=1: repeats only, at full level.
// Input and output: raw 32-bit float, stereo, interleaved. The output stops with the input: add silence for the tail.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

static const double kPi = 3.14159265358979323846;
static double onePole (double seconds, double fs) { return 1 - std::exp (-1 / (seconds * fs)); }
static double cents (double c) { return std::pow (2.0, c / 1200) - 1; }

struct LowPass2                                                  // Butterworth, 12 dB per octave
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void set (double fc, double fs)
    {
        const double k = std::tan (kPi * fc / fs), q = std::sqrt (.5), n = 1 / (1 + k / q + k * k);
        b0 = k * k * n; b1 = 2 * b0; b2 = b0; a1 = 2 * (k * k - 1) * n; a2 = (1 - k / q + k * k) * n;
    }
    double operator() (double x)
    {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y; return y;
    }
};

struct HighPass1                                                 // 6 dB per octave
{
    double g = 0, s = 0;
    void set (double fc, double fs) { const double k = std::tan (kPi * fc / fs); g = k / (1 + k); }
    double operator() (double x) { const double v = (x - s) * g, l = v + s; s = l + v; return x - l; }
};

struct Line
{
    std::vector<double> b; size_t w = 0;
    explicit Line (size_t n) : b (n, 0.0) {}
    void put (double x) { b[w] = x; w = (w + 1) % b.size(); }
    double at (long d) const { return b[(w + b.size() - (size_t) d) % b.size()]; }      // d >= 1: written d samples ago
    double get (double d) const                                  // 4-point Lagrange; whole numbers are exact
    {
        const long i = (long) std::floor (d); const double f = d - i;
        if (f == 0) return at (i);
        const double a = at (i - 1), c = at (i), e = at (i + 1), g = at (i + 2);
        return a * (-f * (f - 1) * (f - 2) / 6) + c * ((f + 1) * (f - 1) * (f - 2) / 2) + e * (-(f + 1) * f * (f - 2) / 2) + g * ((f + 1) * f * (f - 1) / 6);
    }
};

// Follows the player: 16 dB on low playing, 2 dB on high playing, lets go on held notes. Returns the gain for the repeats.
struct Ducker
{
    double s = 0, ref = -45, pe = 0, pl = 0, key = 0, he = 1e-12, hmax = -120, since = 0, held = 1, ring[20];
    int rp = 0; long n = 0, step; double fs, pa, up, down, idle, attack, release, ha; LowPass2 low[2]; HighPass1 high[2];
    explicit Ducker (double f) : step ((long) (.004 * f)), fs (f), pa (onePole (.03, f)), up (onePole (.1, f)), down (onePole (.05, f)),
        idle (onePole (.5, f)), attack (onePole (.02, f)), release (onePole (.2, f)), ha (onePole (.008, f))
    { for (auto& v : ring) v = -120; for (auto& l : low) l.set (250, f); for (auto& h : high) h.set (1500, f); }
    double operator() (double q)                                 // q = (left + right) / 2 of the player's own sound
    {
        const double lo = low[1] (low[0] (q)); pe += pa * (q * q - pe); pl += pa * (lo * lo - pl);
        const double level = 10 * std::log10 (pe + 1e-12), share = 10 * std::log10 (pl + 1e-14) - level;
        if (level > std::max (-55.0, ref - 24)) { const double k = std::clamp ((share + 18) / 10, 0.0, 1.0); key += (k > key ? up : down) * (k - key); }
        else key += idle * (.3 - key);                           // silence: back to neutral
        ref = std::max ({ ref - 3.0 / fs, level, -45.0 });       // the player's own recent level, falls 3 dB per second
        const double on = std::clamp ((level - ref + 18) / 12, 0.0, 1.0) * std::clamp ((level + 60) / 10, 0.0, 1.0);
        const double h = high[1] (high[0] (q)); he += ha * (h * h - he);
        if (n++ % step == 0)                                     // attack: above 1.5 kHz 6 dB up within 80 ms (also behind a high-gain amp)
        {
            const double e = 10 * std::log10 (he + 1e-12); double least = e;
            for (double v : ring) least = std::min (least, v);
            ring[rp] = e; rp = (rp + 1) % 20; hmax = std::max (hmax - .012, e);
            since = (e - least > 6 && e > hmax - 25) ? 0 : since + .004;
            held = 1 - .85 * std::clamp ((since - .6) / 1.0, 0.0, 1.0);
        }
        const double target = on * held * (2 + (16 - 2) * key);
        s += (target - s) * (target > s ? attack : release);
        return std::pow (10, -s / 20);
    }
};

int main (int argc, char** argv)
{
    if (argc < 3) { std::fprintf (stderr, "usage: see the top of tests/ref/delay_offline.cpp\n"); return 1; }
    std::map<std::string, double> p { { "fs", 48000 }, { "time", 500 }, { "feedback", 35 }, { "tone", 70 }, { "mode", 1 }, { "duck", 0 }, { "mix", 20 }, { "wet", 0 } };
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i]; const auto e = a.find ('=');
        if (e == std::string::npos || p.count (a.substr (0, e)) == 0) { std::fprintf (stderr, "unknown setting: %s\n", argv[i]); return 1; }
        p[a.substr (0, e)] = std::atof (a.c_str() + e + 1);
    }
    const double fs = p["fs"], T = p["time"] * fs / 1000, fb = p["feedback"] / 100, tone = p["tone"] / 100, mix = p["mix"] / 100;
    const int mode = (int) p["mode"]; const bool duck = p["duck"] > 0, wetOnly = p["wet"] > 0;

    std::vector<float> in;
    { FILE* f = std::fopen (argv[1], "rb"); if (f == nullptr) return 2; float t[4096]; size_t n; while ((n = std::fread (t, 4, 4096, f)) > 0) in.insert (in.end(), t, t + n); std::fclose (f); }
    const size_t N = in.size() / 2; std::vector<float> out (N * 2);

    // MODE: the second side's time; FEEDBACK belongs to the longer side, the shorter side gets more, so both are gone at the same moment
    const double ratio = mode == 3 ? (std::sqrt (5.0) + 1) / 2 : mode == 4 ? .75 : 1, longer = std::max (1.0, ratio);
    const double time[2] = { std::round (T), std::round (T * ratio) }, back[2] = { std::pow (fb, 1 / longer), std::pow (fb, ratio / longer) };

    // TONE
    const double t = std::pow (tone, 1.357), highCut = 1200 * std::pow (8000.0 / 1200, t), lowCut = 150 * std::pow (100.0 / 150, t);
    const double dirt = std::max (0.0, 1 - tone / .3), a = .72 * dirt, bias = .10 * dirt, tb = std::tanh (bias);
    auto zones = [tone] (double z1, double z2, double z3, double z4, double m1, double m2, double m3)      // four values, glides 10 % wide around the marks
    {
        auto g = [tone] (double at) { return std::clamp ((tone - at + .05) / .1, 0.0, 1.0); };
        return z1 + (z2 - z1) * g (m1) + (z3 - z2) * g (m2) + (z4 - z3) * g (m3);
    };
    const double strength = zones (2, 1, .5, 0, .15, .40, .70), speed = .7 * zones (2, 1, .5, .5, .10, .30, .70);
    const double slow = strength * cents (14) / (2 * kPi * speed) * fs, fast = strength * cents (4) / (2 * kPi * 5.3) * fs;
    static const double mt[] = { 0, .15, .3, .4, .6, .7, 1 }, md[] = { 5.6, 4.3, 3, 2.3, 1, .6, 0 };          // loudness make-up in dB, outside the loop
    double makeUp = md[6]; for (int i = 0; i < 6; ++i) if (tone < mt[i + 1]) { makeUp = md[i] + (md[i + 1] - md[i]) * (tone - mt[i]) / (mt[i + 1] - mt[i]); break; }

    Line line[2] { Line ((size_t) (4 * fs)), Line ((size_t) (4 * fs)) };
    LowPass2 lp[2]; HighPass1 hp[2], post[2]; double follow[2] = { 0, 0 }; Ducker ducker (fs);
    const double rise = onePole (.01, fs), fall = onePole (.3, fs);
    for (int k = 0; k < 2; ++k) { lp[k].set (highCut, fs); hp[k].set (lowCut, fs); post[k].set (std::min (3000 / std::max (dirt, 1e-3), .45 * fs), fs); }

    // MIX: own sound at full level up to halfway, repeats at full level from halfway
    const double dryGain = wetOnly ? 0 : std::min (1.0, 2 * (1 - mix)), wetGain = (wetOnly ? 1 : std::min (1.0, 2 * mix)) * std::pow (10, makeUp / 20);

    for (size_t i = 0; i < N; ++i)
    {
        const double x[2] = { in[2 * i], in[2 * i + 1] }, now = i / fs;
        const double wobble = slow * std::sin (2 * kPi * speed * now) + fast * std::sin (2 * kPi * 5.3 * now);
        double w[2];
        for (int k = 0; k < 2; ++k)
        {
            double y = lp[k] (line[k].get (time[k] + wobble));
            if (a > 0)                                           // dirt: slope never above 1, so the loop can only lose level
            {
                const double q = 2 * y * y; follow[k] += (q > follow[k] ? rise : fall) * (q - follow[k]);
                const double e = std::sqrt (follow[k]) + 1e-6, z = (std::tanh (a * y / e + bias) - tb) * e * (1 / a);
                y = z - post[k] (z);                             // what the high-pass leaves out = one-pole high cut
            }
            w[k] = hp[k] (y);
        }
        if (mode == 2) { line[0].put (.5 * (x[0] + x[1]) + fb * w[1]); line[1].put (fb * w[0]); }
        else for (int k = 0; k < 2; ++k) line[k].put (x[k] + back[k] * w[k]);
        const double g = ducker (.5 * (x[0] + x[1]));
        for (int k = 0; k < 2; ++k) out[2 * i + (size_t) k] = (float) (dryGain * x[k] + wetGain * (duck ? g : 1.0) * w[k]);
    }
    FILE* f = std::fopen (argv[2], "wb"); if (f == nullptr) return 3;
    std::fwrite (out.data(), 4, out.size(), f); std::fclose (f); return 0;
}
