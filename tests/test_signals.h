// test_signals.h - synthetic test signals for the gate and a second, plainly written gate to compare with. JUCE-free, test
// and tools only. The signals are models (no recordings): plucked strings from decaying partials, hum with odd-heavy
// harmonics, hiss, a crude high-gain amp. They test the logic and the timing; how it feels is for the ears.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <deque>
#include <random>
#include <vector>

namespace gs
{
using V = std::vector<float>;
constexpr double kPi = 3.14159265358979323846;
inline double lin (double db) { return std::pow (10.0, db / 20.0); }
inline double db (double a) { return 20.0 * std::log10 (std::fabs (a) + 1e-30); }
inline double peak (const V& x, size_t a = 0, size_t b = (size_t) -1) { double p = 0; for (size_t i = a; i < std::min (b, x.size()); ++i) p = std::max (p, (double) std::fabs (x[i])); return p; }
inline double energy (const V& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < std::min (b, x.size()); ++i) e += (double) x[i] * x[i]; return e; }
inline void scaleTo (V& x, double peakDb) { const double p = peak (x); for (auto& v : x) v = (float) (v * lin (peakDb) / p); }
inline void add (V& to, const V& x, size_t at = 0, double g = 1.0) { for (size_t i = 0; i < x.size() && at + i < to.size(); ++i) to[at + i] += (float) (g * x[i]); }

// One plucked string: partials k with amplitude sin(pi k 0.18)/k (plucked near the bridge), slightly sharp, higher ones
// dying faster; t60 = decay time of the fundamental; full level after about 0.5 ms; damped by hand from `stop` on (4 ms).
inline V pluck (double fs, double seconds, double f0, double t60, double peakDb, double stop = 1e9)
{
    V x ((size_t) (fs * seconds)); std::vector<double> y (x.size());
    for (int k = 1; k <= 60; ++k)
    {
        const double f = f0 * k * std::sqrt (1 + 6e-5 * k * k); if (f > std::min (7000.0, 0.45 * fs)) break;
        const double a = std::sin (kPi * k * 0.18) / k, d = std::log (1000.0) * (1 + 0.12 * (k - 1)) / (t60 * fs), w = 2 * kPi * f / fs, ph = 0.7 * k * k;
        std::complex<double> z (a * std::cos (ph), a * std::sin (ph)); const auto turn = std::polar (std::exp (-d), w);
        for (auto& v : y) { v += z.imag(); z *= turn; }
    }
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double t = (double) i / fs, on = t < 0.0005 ? 0.5 - 0.5 * std::cos (kPi * t / 0.0005) : 1.0;
        x[i] = (float) (y[i] * on * (t > stop ? std::exp (-(t - stop) / 0.004) : 1.0));
    }
    scaleTo (x, peakDb); return x;
}
inline V hum (double fs, size_t n, double peakDb, double mains = 50.0)
{
    V x (n); const double h[][2] = { { 1, 1 }, { 2, .25 }, { 3, .55 }, { 5, .35 }, { 7, .22 }, { 9, .14 }, { 11, .1 }, { 13, .07 }, { 21, .04 } };
    for (size_t i = 0; i < n; ++i) { double s = 0; for (auto& p : h) s += p[1] * std::sin (2 * kPi * mains * p[0] * (double) i / fs + p[0]); x[i] = (float) s; }
    scaleTo (x, peakDb); return x;
}
inline V hiss (size_t n, double rmsDb, unsigned seed)      // Gaussian, own transform: std::normal_distribution differs per compiler
{
    std::mt19937 g (seed); V x (n); const auto u = [&] { return ((double) g() + 1.0) / 4294967297.0; };
    for (auto& v : x) { const double a = u(), b = u(); v = (float) (lin (rmsDb) * std::sqrt (-2 * std::log (a)) * std::cos (2 * kPi * b)); }
    return x;
}
inline V amp (V x, double fs, double gainDb, double outDb)   // high gain: high-pass 80 Hz, tanh, low-pass 5 kHz (6 dB per octave each)
{
    const double g = lin (gainDb), o = lin (outDb), kh = 1 - std::exp (-2 * kPi * 80 / fs), kl = 1 - std::exp (-2 * kPi * 5000 / fs); double lo = 0, y = 0;
    for (auto& v : x) { lo += kh * (v - lo); y += kl * (std::tanh (g * (v - lo)) - y); v = (float) (o * y); }
    return x;
}

// The same gate written as plainly as possible, textbook biquad high-pass, a list of recent peaks,
// gain kept in dB. `fadeMs` > 0 replaces the 12 ms peak window with a peak meter falling with that time constant (the
// detector), for comparison.
struct PlainGate
{
    double fs = 48000, threshold = -60, hold = 30, release = 120, range = 60, cut = 100, windowMs = 12, fadeMs = 0, hysteresis = 6;
    std::vector<double> gain, level; std::vector<char> open;       // results per sample (level: after the high-pass, louder channel)

    void run (const V& l, const V& r, bool startOpen = false)
    {
        const double w = 2 * kPi * cut / fs, al = std::sin (w) / std::sqrt (2.0), c = std::cos (w), a0 = 1 + al;
        const double b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
        double x1[2] {}, x2[2] {}, y1[2] {}, y2[2] {}, env = 0; const V* in[2] = { &l, &r };
        const long win = std::lround ((windowMs + hold) * 0.001 * fs), holdN = std::lround (hold * 0.001 * fs);
        std::deque<std::pair<long, double>> recent;         // falling peaks inside the window: the front is the highest
        if (startOpen) { recent.push_back ({ -1, 1e9 }); env = 1; }   // as if a loud note had just ended
        bool op = startOpen; long below = 0; double gdb = op ? 0 : -range, glin = lin (gdb);
        gain.resize (l.size()); level.resize (l.size()); open.resize (l.size());
        for (long i = 0; i < (long) l.size(); ++i)
        {
            double m = 0;
            for (int q = 0; q < 2; ++q)
            {
                const double x = (*in[q])[(size_t) i], y = b0 * x + b1 * x1[q] + b0 * x2[q] - a1 * y1[q] - a2 * y2[q];
                x2[q] = x1[q]; x1[q] = x; y2[q] = y1[q]; y1[q] = y; m = std::max (m, std::fabs (y));
            }
            level[(size_t) i] = m;
            if (fadeMs > 0)
            {
                env = std::max (m, env * std::exp (-1000.0 / (fadeMs * fs)));
                if (db (env) >= threshold) { op = true; below = 0; } else if (op) { if (db (env) >= threshold - hysteresis) below = 0; else if (++below >= std::max (1L, holdN)) op = false; }
            }
            else
            {
                while (! recent.empty() && recent.back().second <= m) recent.pop_back();
                recent.push_back ({ i, m }); while (recent.front().first <= i - win) recent.pop_front();
                if (db (m) >= threshold) op = true; else if (db (recent.front().second) < threshold - hysteresis) op = false;
            }
            if (op) { glin = std::min (1.0, glin + 1000.0 / fs); gdb = db (glin); }
            else { gdb = std::max (-range, gdb - range / (release * 0.001 * fs)); glin = lin (gdb); }
            gain[(size_t) i] = glin; open[(size_t) i] = op;
        }
    }
};
} // namespace gs
