// gate_test.cpp - the Gate unit (JUCE-free): panel values in, sound out, through rack::UnitRunner as the plugin runs it.
// References: a second gate written plainly (test_signals.h PlainGate),
// the analytic Butterworth response, plain copies of the input; for the key input the detector and gain stage used separately. Table, keypad and LCD: tests/unit_test.cpp.
// Build: g++ -std=c++17 -O2 -ISource -Itests tests/gate_test.cpp -o gate_test && ./gate_test
#include "gate/GateModule.h"
#include "rack/UnitRunner.h"
#include "test_signals.h"
#include "denormals.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
using namespace gs;
using M = gate::Module;

static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}
static std::string f (const char* fmt, double a, double b = 0, double c = 0, double d = 0) { char s[200]; std::snprintf (s, sizeof s, fmt, a, b, c, d); return s; }

struct Set { float v[5]; bool byp = false; float& operator[] (int i) { return v[i]; } };
static Set defaults() { Set s {}; for (int i = 0; i < 5; ++i) s.v[i] = M::param (i).def; return s; }
// with (-60): a fixed set for the tests that are not about the start values
static Set with (float thr, float hold = 30, float rel = 120, float range = 60, float cut = 100) { Set s { { thr, hold, rel, range, cut } }; return s; }

struct Out { V l, r; std::vector<char> open; };          // open: the panel signal after each block
static Out run (Set s, double fs, V l, V r, int block, const std::function<void (Set&, size_t)>& move = {}, int in = 2, int out = 2)
{
    auto u = std::make_unique<rack::UnitRunner<M>>(); u->prepare (fs, block, s.v, s.byp); Out o;
    for (size_t i = 0; i < l.size(); i += (size_t) block)
    {
        const int m = (int) std::min ((size_t) block, l.size() - i);
        if (move) move (s, i);
        u->process (l.data() + i, out == 2 ? r.data() + i : nullptr, in, m, s.v, s.byp);
        o.open.push_back (u->signalOpen());
    }
    o.l = std::move (l); o.r = std::move (r); return o;
}
// the detector alone: gain and open state per sample
struct Curve { V g; std::vector<char> open; };
static Curve curve (Set s, double fs, const V& l, const V& r, bool startOpen = false)
{
    gatedsp::Detector d; auto st = M::settings (s.v);
    if (startOpen) { auto off = st; off.off = true; d.set (off); d.prepare (fs); float one = 1, g; d.process (&one, &one, &g, 1); d.set (st); } else { d.set (st); d.prepare (fs); }
    Curve c; c.g.resize (l.size()); c.open.resize (l.size());
    for (size_t i = 0; i < l.size(); ++i) { d.process (&l[i], &r[i], &c.g[i], 1); c.open[i] = d.isOpen(); }
    return c;
}
static std::vector<long> edges (const std::vector<char>& o) { std::vector<long> e; for (size_t i = 1; i < o.size(); ++i) if (o[i] != o[i - 1]) e.push_back ((long) i); return e; }
static int shuts (const std::vector<char>& o, size_t a = 1, size_t b = (size_t) -1) { int n = 0; for (size_t i = std::max<size_t> (1, a); i < std::min (b, o.size()); ++i) n += o[i - 1] && ! o[i]; return n; }
static V sine (double fs, double sec, double hz, double peakDb) { V x ((size_t) (fs * sec)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (lin (peakDb) * std::sin (2 * kPi * hz * (double) i / fs)); return x; }
static V fadeIn (V x, double fs, double sec) { for (size_t i = 0; i < x.size() && (double) i < sec * fs; ++i) x[i] *= (float) (0.5 - 0.5 * std::cos (kPi * (double) i / (sec * fs))); return x; }
static V sum (V a, const V& b) { add (a, b); return a; }

int main()
{
    flushDenormals();
    const double FS = 48000;
    const auto riff = [] (double fs, double bpm, double f0, double peakDb)      // 16 palm-muted 16ths, the last one damped after 60 ms
    { const double st = 60.0 / bpm / 4; V x ((size_t) (fs * (0.2 + 16 * st + 1.2))); for (int k = 0; k < 16; ++k) add (x, pluck (fs, 0.3, f0, 0.18, peakDb, k == 15 ? 0.06 : st), (size_t) (fs * (0.2 + k * st))); return x; };

    // ---- the engine = the same gate written plainly
    {
        long worst = 0; double gd = 0; int n = 0; std::string bad;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (auto s : { defaults(), with (-45, 0, 10, 80, 300), with (-70, 100, 500, 6, 20), with (-52, 10, 60, 20, 150) })
            {
                const V l = sum (riff (fs, 160, 82.4, -14), hiss ((size_t) (fs * 2.9), -76, 3)), r = sum (pluck (fs, 2.0, 146.8, 1.5, -30), hiss ((size_t) (fs * 2.0), -80, 4));
                V rr (l.size(), 0.f); add (rr, r, (size_t) (fs * 0.31));
                PlainGate p; p.fs = fs; p.threshold = s[0]; p.hold = s[1]; p.release = s[2]; p.range = s[3]; p.cut = s[4]; p.run (l, rr);
                const auto c = curve (s, fs, l, rr); const auto a = edges (c.open), b = edges (p.open);
                if (a.size() != b.size() || a.empty()) bad += f (" %.0f Hz: %.0f edges, plain %.0f;", fs, (double) a.size(), (double) b.size());
                else for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, std::labs (a[i] - b[i]));
                for (size_t i = 0; i < l.size(); ++i) gd = std::max (gd, std::fabs (c.g[i] - p.gain[i]));
                n += (int) a.size();
            }
        check (bad.empty() && worst <= 1 && gd < 0.03, "engine = plain gate: opens and shuts at the same sample, same gain curve", bad + f ("%.0f edges, at most %.0f sample apart, gain within %.1g", n, (double) worst, gd));
    }
    // ---- threshold, hysteresis, range
    {
        bool shut = true, opens = true; double err = 0;
        for (float t : { -79.9f, -70.f, -60.f, -45.5f, -30.f })
        {
            auto s = with (t, 30, 120, 60, 20);
            shut  = shut  && edges (curve (s, FS, fadeIn (sine (FS, 1, 1000, t - 0.1), FS, .1), V (48000)).open).empty();
            opens = opens && curve (s, FS, fadeIn (sine (FS, 1, 1000, t + 0.1), FS, .1), V (48000)).open.back();
        }
        check (shut && opens, "1 kHz 0.1 dB under the threshold: shut; 0.1 dB over: open (-79.9 to -30 dB)");
        for (float rg : { 6.f, 20.f, 60.f, 80.f })
        {
            const V x = fadeIn (sine (FS, 1, 1000, -61), FS, .1); const auto o = run (with (-60, 30, 120, rg), FS, x, x, 64);
            for (size_t i = 0; i < x.size(); ++i) err = std::max (err, std::fabs (o.l[i] - x[i] * lin (-rg)) / lin (-61 - rg));
        }
        check (err < 1e-5, "shut: the input turned down by exactly RANGE (6, 20, 60, 80 dB)", f ("error %.1g of the signal", err));
        const auto after = [&] (double lev) { V x = sine (FS, 2, 1000, -40); for (size_t i = 24000; i < x.size(); ++i) x[i] *= (float) lin (lev + 40); return curve (with (-60), FS, x, x).open.back(); };
        check (after (-65.9) && ! after (-66.1), "once open it stays open down to 6 dB under the threshold (-65.9 dB open, -66.1 dB shuts)");
    }
    // ---- HUM CUT: level needed to open at one frequency = Butterworth high-pass, 2nd order (bilinear, analytic)
    {
        double worst = 0; int n = 0;
        for (double fs : { 44100.0, 192000.0 }) for (float cut : { 20.f, 100.f, 300.f }) for (double hz : { 41.2, 50.0, 100.0, 220.0, 2000.0 })
        {
            const double want = 10 * std::log10 (1 + std::pow (std::tan (kPi * cut / fs) / std::tan (kPi * hz / fs), 4)); if (want > 45) continue;
            double lo = -65, hi = 0; const V zero ((size_t) fs), unit = fadeIn (sine (fs, 1, hz, 0), fs, .4);
            for (int k = 0; k < 11; ++k) { const double mid = (lo + hi) / 2; V x = unit; for (auto& v : x) v *= (float) lin (mid); (edges (curve (with (-60, 30, 120, 60, cut), fs, x, zero).open).empty() ? lo : hi) = mid; }
            worst = std::max (worst, std::fabs ((lo + hi) / 2 + 60 - want)); ++n;
        }
        check (worst < 0.1, "HUM CUT = 12 dB per octave high-pass on the detector", f ("%.0f points against the formula, worst %.2f dB", n, worst));
        const V h = fadeIn (sine (FS, 1, 50, -50), FS, .3);
        check (edges (curve (with (-60), FS, h, h).open).empty() && curve (with (-60, 30, 120, 60, 20), FS, h, h).open.back(), "50 Hz at -50 dB, knob at -60: HUM CUT 100 keeps the gate shut, 20 lets it open");
        V low = sum (sine (FS, 1, 30, -12), sine (FS, 1, 1000, -30)); const auto o = run (with (-60, 30, 120, 60, 300), FS, low, low, 64);
        check (std::equal (low.begin() + 480, low.end(), o.l.begin() + 480), "30 Hz in the sound passes the open gate bit for bit at HUM CUT 300");
        V dc (48000, 0.3f); dc = fadeIn (dc, FS, .3); check (edges (curve (defaults(), FS, dc, dc).open).empty(), "a constant offset (DC) does not open it");
    }
    // ---- transparent when open; off
    {
        const V x = sum (pluck (FS, 2, 110, 6, -12), hiss (96000, -85, 7)), y = sum (pluck (FS, 2, 165, 6, -20), hiss (96000, -85, 8));
        const auto o = run (defaults(), FS, x, y, 64); const auto c = curve (defaults(), FS, x, y);
        size_t o1 = 0; while (! c.open[o1]) ++o1;
        const size_t full = o1 + 48; bool same = true; for (size_t i = full; i < x.size(); ++i) same = same && o.l[i] == x[i] && o.r[i] == y[i];
        check (same && c.g[full - 1] == 1.f && o1 < 48, "a note: fully open 1 ms after the threshold is crossed, then bit for bit the input, both channels", f ("crossed after %.2f ms", (double) o1 / 48));
        double pin = 0, pout = 0; for (size_t i = 0; i < 480; ++i) { pin = std::max (pin, (double) std::fabs (x[i])); pout = std::max (pout, (double) std::fabs (o.l[i])); }
        check (db (pout / pin) > -0.5, "the pick attack keeps its peak (first 10 ms)", f ("%.2f dB", db (pout / pin)));
        const V q = sum (hiss (48000, -100, 9), hum (FS, 48000, -90)); const auto off = run (with (-80), FS, q, q, 64); const auto on = run (with (-79.9f), FS, q, q, 64);
        check (off.l == q && off.r == q && off.open.front() && on.l != q, "knob fully left = off: bit for bit the input from the first sample, however quiet; -79.9 dB gates");
        const auto z = run (defaults(), FS, V (48000), V (48000), 64); check (peak (z.l) == 0 && peak (z.r) == 0, "silence in = exact silence out");
        const auto mono = run (defaults(), FS, x, x, 64, {}, 1, 1); const auto st = run (defaults(), FS, x, x, 64); check (mono.l == st.l, "mono = one side of stereo");
        const auto lr = run (defaults(), FS, x, hiss (96000, -85, 8), 64); bool link = true; const V n = hiss (96000, -85, 8); for (size_t i = full; i < x.size(); ++i) link = link && lr.r[i] == n[i];
        check (link, "stereo linked: a note on the left opens the right side too");
    }
    // ---- timing: 1 kHz bursts of 200 ms, ending on a peak
    {
        double wOpen = 0, wWait = 0, wRel = 0, wMid = 0; int n = 0;
        for (double fs : { 44100.0, 48000.0, 192000.0 }) for (double lev : { -6.0, -50.0 }) for (float hold : { 0.f, 30.f, 500.f }) for (auto rr : { std::pair<float, float> { 10.f, 6.f }, std::pair<float, float> { 10.f, 80.f }, std::pair<float, float> { 120.f, 60.f }, std::pair<float, float> { 500.f, 60.f } })
        {
            V x = sine (fs, 1.6, 1000, lev); const size_t stop = (size_t) std::lround (0.20025 * fs); for (size_t i = stop + 1; i < x.size(); ++i) x[i] = 0;
            const auto s = with (-60, hold, rr.first, rr.second); const auto c = curve (s, fs, x, x); const auto e = edges (c.open); if (e.size() < 1) { wOpen = 99; break; }
            size_t full = 0; while (c.g[full] < 1.f) ++full; size_t first = 0; while (std::fabs (x[first]) < lin (-60)) ++first;
            wOpen = std::max (wOpen, (double) (full - first) / fs * 1000);
            PlainGate p; p.fs = fs; p.run (x, x); size_t lastPeak = x.size() - 1; while (p.level[lastPeak] < lin (-66)) --lastPeak;     // after the high-pass, whose own ringing outlasts a hard cut a little
            const double ms = (double) (e.back() - (long) lastPeak) / fs * 1000; wWait = std::max (wWait, std::fabs (ms - 12 - hold));
            const double fl = lin (-rr.second); size_t a = (size_t) e.back(), b = a, mid = a; while (c.g[b] > fl * 1.0001) { ++b; if (c.g[mid] > lin (-rr.second / 2)) ++mid; }
            wRel = std::max (wRel, std::fabs ((double) (b - a) / fs * 1000 - rr.first)); wMid = std::max (wMid, std::fabs ((double) (mid - a) / fs * 1000 - rr.first / 2)); ++n;
        }
        check (wOpen <= 1.05, "opens fully within 1 ms", f ("longest %.2f ms (%.0f cases)", wOpen, n));
        check (wWait < 0.03, "starts to close 12 ms + HOLD after the last peak at the threshold - 6 dB", f ("off by at most %.2f ms", wWait));
        check (wRel < 0.1 && wMid < 0.1, "closes by RANGE in RELEASE ms, half-way (in dB) at half the time", f ("off by at most %.2f / %.2f ms", wRel, wMid));
    }
    // ---- a decaying note shuts the gate once
    {
        std::string bad; int n = 0;
        for (double f0 : { 41.2, 55.0, 61.7, 82.4, 110.0, 196.0, 330.0, 660.0 }) for (float thr : { -60.f, -45.f }) for (int k = 0; k < 3; ++k)
        {
            const double t60 = f0 < 100 ? 4 : 3; V x = pluck (FS, 6, f0, t60, -14);
            if (k == 1) add (x, pluck (FS, 6, f0 * 1.4983, t60, -17));                                          // power chord
            if (k == 2) { x = sum (x, hum (FS, x.size(), thr - 9)); add (x, hiss (x.size(), thr - 28, 11)); }    // noise that the gate can just shut
            const auto c = curve (with (thr), FS, x, x); ++n; const int q = shuts (c.open); if (q != 1 || edges (c.open).size() > 2 || c.open.back()) bad += f (" %.0f Hz %.0f dB kind %.0f: %.0f;", f0, thr, k, q);
        }
        check (bad.empty(), "a note fading out shuts it exactly once, no flutter", f ("%.0f notes, 41-660 Hz: single, power chord, over hum and hiss", n) + bad);
    }
    // ---- the defaults work with only the knob touched. Knob set as in the manual: from off, up until the noise is gone, then a touch (2 dB) more
    {
        struct Case { const char* name; double humDb, hissRms, mains; } cases[] = { { "quiet hiss", -95, -88, 50 }, { "single-coil hum and hiss", -58, -80, 50 }, { "strong 60 Hz hum and hiss", -50, -76, 60 } };
        for (auto& k : cases)
        {
            const std::string who = std::string (k.name) + ": "; const auto noise = [&] (size_t n) { return sum (hum (FS, n, k.humDb, k.mains), hiss (n, k.hissRms, 21)); };
            const V nz = noise (96000); auto s = defaults(); float t = -79; for (; t < -30; ++t) { s[0] = t; const auto c = curve (s, FS, nz, nz, true); if (! c.open[47999] && shuts (c.open, 48000) == 0 && ! c.open.back()) break; }
            t += 2; s[0] = t;
            V x = noise (144000); add (x, pluck (FS, 0.3, 110, 1, -14, 0.1)); const auto o = run (s, FS, x, x, 64);
            const double drop = 10 * std::log10 (energy (o.l, 96000, 144000) / energy (x, 96000, 144000)); check (std::fabs (drop + M::param (gate::pRange).def) < 0.1, who + "after a note the noise is down by the start value of RANGE, 50 dB", f ("knob %.0f dB, noise peaks %.0f dB", t, db (peak (nz))));
            for (double bpm : { 120.0, 200.0 })
            {
                const double st = 60 / bpm / 4; V r = riff (FS, bpm, 61.7, -14); r = sum (r, noise (r.size())); const auto c = curve (s, FS, r, r); double worst = 0, pk = 0;
                for (int j = 0; j < 16; ++j) { const size_t a = (size_t) (FS * (0.2 + j * st)), b = a + 2400; double in = 0, out = 0, pi = 0, po = 0; for (size_t i = a; i < b; ++i) { const double y = (double) r[i] * c.g[i]; in += (double) r[i] * r[i]; out += y * y; pi = std::max (pi, (double) std::fabs (r[i])); po = std::max (po, std::fabs (y)); } worst = std::min (worst, 10 * std::log10 (out / in)); pk = std::min (pk, db (po / pi)); }
                int flutter = 0; for (int j = 0; j < 16; ++j) flutter += shuts (c.open, (size_t) (FS * (0.2 + j * st)) + 48, (size_t) (FS * (0.2 + (j + 1) * st))) > 1;     // once between slow notes is right, twice is stutter
                const size_t end = (size_t) (FS * (0.2 + 15 * st + 0.06)); size_t i40 = end; while (i40 < r.size() && c.g[i40] > 0.01) ++i40; const double ms = (double) (i40 - end) / 48;
                check (worst > -0.5 && pk > -0.5 && flutter == 0 && ms < 200, who + f ("palm-muted 16ths at %.0f bpm keep their attack, gate silent soon after the last", bpm), f ("notes lose at most %.2f dB (peak %.2f dB); 40 dB down %.0f ms after the stop", -worst, -pk, ms));
            }
            V l = sum (pluck (FS, 8, 110, 4, -14), noise (384000)); const auto c = curve (s, FS, l, l); size_t e = 1; while (e < l.size() && ! (c.open[e - 1] && ! c.open[e])) ++e;
            const double under = db (peak (l, e - 2400, e)) - t; check (shuts (c.open) == 1 && under < 3 && ! c.open.back(), who + "a long note fades out and is cut once, near the noise", f ("after %.1f s of 4 s decay, note %+.0f dB from the knob setting", (double) e / FS, under));
            V b = sum (pluck (FS, 2, 61.7, 3, t + 12), noise (96000)); const auto d = curve (s, FS, b, b); size_t on = 0; while (on < b.size() && ! d.open[on]) ++on; size_t un = on; while (un < b.size() && d.open[un]) ++un;
            check (on < 480 && un - on > 9600, who + "a soft low B string, peak 12 dB over the knob setting, opens it", f ("after %.1f ms, stays open %.1f s", (double) on / 48, (double) (un - on) / FS));
        }
    }
    // ---- block size, setting changes, no jumps
    {
        const V x = sum (riff (FS, 160, 82.4, -14), hiss ((size_t) (FS * 2.9), -70, 3)), y = sum (riff (FS, 160, 110, -20), hiss ((size_t) (FS * 2.9), -70, 4));
        const auto move = [] (Set& s, size_t i) { s = i < 21504 ? defaults() : i < 43008 ? with (-50, 0, 10, 80, 200) : i < 64512 ? with (-35, 100, 300, 12, 20) : i < 86016 ? with (-80) : with (-55, 5, 40, 40, 80); };
        std::vector<Out> r; for (int b : { 1, 7, 64, 512, 21504 }) r.push_back (run (defaults(), FS, x, y, b, move));      // 21504 = 7 x 3072: all sizes meet the changes
        bool same = true; for (auto& o : r) same = same && o.l == r[0].l && o.r == r[0].r; check (same, "blocks 1, 7, 64, 512, 21504: the same output, with setting changes");
        bool rates = true; for (double fs : { 44100.0, 96000.0, 192000.0 }) { const V z = sum (riff (fs, 160, 82.4, -14), hiss ((size_t) (fs * 1.0), -70, 3)); const auto a = run (defaults(), fs, z, z, 1), b = run (defaults(), fs, z, z, 64); rates = rates && a.l == b.l && peak (a.l) > 0.1 && peak (a.l) < 0.5; }
        check (rates, "44.1, 96, 192 kHz: blocks 1 and 64 the same");
        // every setting jumping at random every 1-60 ms, often to short times so that the gate really shuts in between: the gain never moves faster than the opening line or the fastest close
        std::mt19937 g (5); gatedsp::Detector d; auto s = with (-60); d.set (M::settings (s.v)); d.prepare (FS); double up = 0, down = 1, last = lin (-60); bool range = true; const V nz = hiss (480000, -62, 6); V note (480000); for (int k = 0; k < 20; ++k) add (note, pluck (FS, 0.4, 82.4, 0.3, -14), (size_t) k * 24000);
        const V in = sum (nz, note);
        for (size_t i = 0; i < in.size();)
        {
            for (int p = 0; p < 5; ++p) { const auto& t = M::param (p); s[p] = t.min + (t.max - t.min) * (float) ((double) g() / 4294967296.0); } if (g() % 5 == 0) s[0] = -80; if (g() % 4) { s[1] = 0; s[2] = 10; }
            d.set (M::settings (s.v)); const size_t m = std::min (in.size() - i, (size_t) (48 + g() % 2880));
            for (size_t j = 0; j < m; ++j, ++i) { float o; d.process (&in[i], &in[i], &o, 1); range = range && o >= 0.99e-4f && o <= 1.f; up = std::max (up, o - last); down = std::min (down, o / last); last = o; }
        }
        check (range && up <= 1.0 / 48 + 1e-6 && db (down) > -80.0 / 480 - 0.001, "settings jumping at random while playing: the gain never jumps", f ("at most +%.4f and %.3f dB per sample", up, db (down)));
        {   // the engine called directly with a long block (the runner never sends more than 256 at once)
            gatedsp::Engine a, b2; const auto st = M::settings (defaults().v); a.set (st); a.prepare (FS, 512); b2.set (st); b2.prepare (FS, 1); const V quiet (x.size()); V al (x.size()), ar (x.size()), bl (x.size()), br (x.size());
            a.process (x.data(), quiet.data(), al.data(), ar.data(), (int) x.size()); for (size_t i = 0; i < x.size(); ++i) b2.process (&x[i], &quiet[i], &bl[i], &br[i], 1);
            check (al == bl && ar == br && peak (al) > 0.1, "engine alone: one block of 2.9 s = sample by sample");
        }
        {   // turned to off while shut and silent
            const V q = hiss (9600, -95, 13); const auto t = run (defaults(), FS, q, q, 64, [] (Set& s, size_t i) { if (i >= 4800) s[0] = -80; }); bool ok = ! t.open[70] && t.open.back(); for (size_t i = 4800 + 48; i < 9600; ++i) ok = ok && t.l[i] == q[i];
            check (ok, "knob turned to off while shut: open within 1 ms, without a note");
        }
        // a low sine through the closing gate: nothing audible above the note
        V lo = sine (FS, 1.5, 220, -20); for (size_t i = 24000; i < lo.size(); ++i) lo[i] *= (float) lin (-47); const auto c = run (with (-60, 0, 10, 80), FS, lo, lo, 64); double step = 0; for (size_t i = 24600; i < lo.size(); ++i) step = std::max (step, (double) std::fabs (c.l[i] - c.l[i - 1]));
        check (step < 1.1 * lin (-67) * 2 * kPi * 220 / FS + lin (-67) * 0.02, "fastest close (10 ms, 80 dB) on a held note: no step in the sound", f ("largest step %.0f dBFS", db (step)));
        // a shorter HOLD counts at once
        V bu = sine (FS, 1, 1000, -10); for (size_t i = 9600; i < bu.size(); ++i) bu[i] = 0; gatedsp::Detector h; h.set (M::settings (with (-60, 500).v)); h.prepare (FS); float o; size_t at = 0;
        for (size_t i = 0; i < bu.size(); ++i) { if (i == 12000) h.set (M::settings (with (-60, 0).v)); h.process (&bu[i], &bu[i], &o, 1); if (! at && i > 9600 && ! h.isOpen()) at = i; }
        check (at > 12000 && at < 12000 + 600, "HOLD 500 turned to 0 while waiting: closes at once", f ("%.1f ms later", ((double) at - 12000) / 48));
    }
    // ---- start, bypass, panel signal, broken input
    {
        const V nz = hiss (48000, -75, 12); const auto o = run (with (-60), FS, nz, nz, 64); double e = 0; for (size_t i = 0; i < nz.size(); ++i) e = std::max (e, std::fabs (o.l[i] - nz[i] * 1e-3)); check (e < 1e-9 && ! o.open.front(), "starts shut: no burst of noise when a project loads");
        const auto b = run (with (-60), FS, nz, nz, 64, [] (Set& s, size_t i) { s.byp = i >= 9600 && i < 28800; }); bool dry = true, back = true; for (size_t i = 9600 + 480 + 64; i < 28800; ++i) dry = dry && b.l[i] == nz[i]; for (size_t i = 28800 + 480 + 64; i < 48000; ++i) back = back && b.l[i] == o.l[i];
        check (dry && back, "bypass: dry bit for bit after the 10 ms fade; back on: gated as if never bypassed");
        V x = pluck (FS, 1, 110, 1, -14, 0.3); const auto c = curve (defaults(), FS, x, x); const auto p = run (defaults(), FS, x, x, 32); bool sig = true; for (size_t k = 0; k < p.open.size(); ++k) sig = sig && p.open[k] == c.open[std::min (x.size(), (k + 1) * 32) - 1];
        check (sig && p.open[20] && ! p.open.back(), "gate-open signal for the panel follows the gate, off when it starts to close");
        V n2 = pluck (FS, 1, 110, 2, -14); V bad = n2; for (size_t i = 4800; i < 4900; ++i) bad[i] = i % 2 ? NAN : INFINITY; const auto r = run (defaults(), FS, bad, bad, 64); bool ok = true; for (size_t i = 6400; i < 40000; ++i) ok = ok && r.l[i] == n2[i];
        check (ok, "a broken input block (NaN, infinity) does not jam the gate");
        rack::UnitRunner<M> u; auto s = defaults(); u.prepare (FS, 64, s.v, false); check (u.latencySamples() == 0 && u.tailSeconds() == 0.0 && ! rack::UnitRunner<M>::ownBypass, "latency 0, tail 0, standard 10 ms bypass fade");
    }
    // ---- key (sidechain) input: listens to the key, turns down the main sound
    {
        const std::string who = "key: ";
        const auto keyed = [] (Set s, double fs, V l, V r, const V* kl, const V* kr, int block, int in = 2, int out = 2, const std::function<void (Set&, size_t)>& move = {})
        {
            auto u = std::make_unique<rack::UnitRunner<M>>(); u->prepare (fs, block, s.v, s.byp); Out o;
            for (size_t i = 0; i < l.size(); i += (size_t) block)
            {
                if (move) move (s, i);
                u->process (l.data() + i, out == 2 ? r.data() + i : nullptr, in, (int) std::min ((size_t) block, l.size() - i), s.v, s.byp, kl ? kl->data() + i : nullptr, kr ? kr->data() + i : nullptr);
                o.open.push_back (u->signalOpen());
            }
            o.l = std::move (l); o.r = std::move (r); return o;
        };
        const auto guitar = [&] (double fs, double f0, double peakDb, unsigned seed) { V x = riff (fs, 160, f0, peakDb); return sum (x, sum (hum (fs, x.size(), -76), hiss (x.size(), -88, seed))); };
        const V kl = guitar (FS, 82.4, -14, 31), kr = guitar (FS, 110, -20, 32), ml = amp (kl, FS, 45, -12), mr = amp (kr, FS, 45, -14); const size_t N = kl.size();

        bool same = true; int n = 0;                    // reference: the two parts used separately, as the rack will
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (auto s : { defaults(), with (-45, 0, 10, 80, 300), with (-70, 100, 500, 6, 20) }) for (int block : { 7, 64, 1000 })
        {
            const V a = guitar (fs, 82.4, -14, 31), b = guitar (fs, 110, -20, 32), x = amp (a, fs, 45, -12), y = amp (b, fs, 45, -14);
            gatedsp::Detector d; d.set (M::settings (s.v)); d.prepare (fs); V g (a.size()), wl = x, wr = y; d.process (a.data(), b.data(), g.data(), (int) a.size());
            gatedsp::GainStage::process (g.data(), x.data(), y.data(), wl.data(), wr.data(), (int) x.size());
            const auto o = keyed (s, fs, x, y, &a, &b, block); same = same && o.l == wl && o.r == wr && a[0] != 0.f && wl != x; ++n;
        }
        check (same, who + "output = detector on the key, gain on the main sound, bit for bit", f ("%.0f cases: 44.1-192 kHz, 3 settings, blocks 7 / 64 / 1000", n));

        const V zero (N); V minusZero (N, -0.f); const auto plain = run (with (-60), FS, ml, mr, 64);
        const auto off = keyed (with (-60), FS, ml, mr, nullptr, nullptr, 64), z = keyed (with (-60), FS, ml, mr, &zero, &zero, 64), mz = keyed (with (-60), FS, ml, mr, &minusZero, nullptr, 64);
        check (off.l == plain.l && off.r == plain.r && z.l == plain.l && z.r == plain.r && mz.l == plain.l && z.open == plain.open, who + "no key, or a key bus full of zeros: listens to the main sound as without a key input, bit for bit");
        const auto k0 = keyed (with (-60), FS, ml, mr, &kl, &kr, 64);
        check (k0.l != plain.l, who + "(these signals do tell the two apart)");

        // the key starts somewhere inside a block: up to there the main sound counts, from there on the key alone
        const size_t at = 30011; V late = kl; std::fill (late.begin(), late.begin() + (long) at, 0.f); std::vector<Out> v; for (int b : { 1, 7, 64, 333, 4096 }) v.push_back (keyed (with (-60), FS, ml, mr, &late, nullptr, b));
        bool blocks = true; for (auto& o : v) blocks = blocks && o.l == v[0].l && o.r == v[0].r; check (blocks, who + "arrives at sample 30011: the same output with blocks 1, 7, 64, 333, 4096");
        {   // the same with a key that is only hiss: the moment of closing then depends on the exact sample
            V q = hiss (N, -95, 34); std::fill (q.begin(), q.begin() + (long) at, 0.f); std::vector<Out> w; for (int block : { 1, 7, 64, 333, 4096 }) w.push_back (keyed (with (-60), FS, ml, mr, &q, nullptr, block));
            bool eq = true; for (auto& o : w) eq = eq && o.l == w[0].l && o.r == w[0].r; check (eq && w[0].l != plain.l, who + "the same with a key of hiss only");
        }
        {
            PlainGate p; p.fs = FS; V tail (late.begin() + (long) at, late.end()), sl (ml.begin(), ml.begin() + (long) at), sr (mr.begin(), mr.begin() + (long) at); p.run (sl, sr); const bool wasOpen = p.open.back() != 0;
            p.run (tail, tail, wasOpen); double e = 0, lowest = 1; for (size_t i = at + 7200; i < N; ++i) if (std::fabs (ml[i]) > 1e-3f) { e = std::max (e, std::fabs (v[0].l[i] / ml[i] - p.gain[i - at])); lowest = std::min (lowest, p.gain[i - at]); }
            bool before = true; for (size_t i = 0; i < at; ++i) before = before && v[0].l[i] == plain.l[i]; check (before && e < 0.03 && lowest < 0.0011, who + "before that sample as without a key, afterwards as a plain gate that only knows the key", f ("gain within %.1g, open and shut", e));
        }
        {   // no click: a held low note on the main sound, cut over to a silent-ish key at its loudest moment
            const V low = sine (FS, 1, 50, -3); V q = hiss (48000, -95, 33); const size_t sw = 24240; std::fill (q.begin(), q.begin() + (long) sw, 0.f);
            gatedsp::Engine en; const auto s = with (-60); en.set (M::settings (s.v)); en.prepare (FS, 1); double down = 1; long shut = -1; int shutsN = 0; double last = 0; bool was = false;
            for (size_t i = 0; i < 48000; ++i)
            {
                float a = low[i], b = 1.f, ol, g; en.processKeyed (&a, &b, &q[i], &q[i], &ol, &g, 1);       // right channel = 1: the output is the gain itself
                if (i > 2000) down = std::min (down, g / last); last = g; if (was && ! en.isOpen()) { ++shutsN; shut = (long) i; } was = en.isOpen();
            }
            const double ms = (double) (shut - (long) sw) / 48; check (shutsN == 1 && ms > 30 && ms <= 42.1 && db (down) > -60.0 / 5760 - 1e-3, who + "switching over does not click: the open gate closes once, 12 ms + HOLD later, at the RELEASE speed", f ("%.1f ms, steepest %.4f dB per sample", ms, db (down)));
        }
        // channels
        const auto monoKey = keyed (with (-60), FS, ml, mr, &kl, nullptr, 64), twice = keyed (with (-60), FS, ml, mr, &kl, &kl, 64), right = keyed (with (-60), FS, ml, mr, &zero, &kl, 64), leftOnly = keyed (with (-60), FS, ml, mr, &kl, &zero, 64);
        check (monoKey.l == twice.l && monoKey.r == twice.r && right.l == twice.l && leftOnly.l == twice.l && right.r == twice.r, who + "mono key = the same key on both sides; a key on one side only works too");
        const auto mono = keyed (with (-60), FS, ml, ml, &kl, nullptr, 64, 1, 1); check (mono.l == monoKey.l, who + "mono main sound = one side of stereo");
        {   // mono in, stereo out: the host hands the key over in the memory of the right output
            bool ok = true; for (int block : { 1, 64, 256, 1000, 4096 })
            {
                V a = ml, b = kl; auto u = std::make_unique<rack::UnitRunner<M>>(); auto s = with (-60); u->prepare (FS, block, s.v, false);
                for (size_t i = 0; i < N; i += (size_t) block) u->process (a.data() + i, b.data() + i, 1, (int) std::min ((size_t) block, N - i), s.v, false, b.data() + i, nullptr);
                ok = ok && a == monoKey.l && b == monoKey.l;
            }
            check (ok, who + "sharing memory with the right output (mono in, stereo out): not overwritten before it is read, blocks 1 to 4096");
        }
        // bypass, restart, disconnected, broken
        const auto b = keyed (with (-60), FS, ml, mr, &kl, &kr, 64, 2, 2, [] (Set& s, size_t i) { s.byp = i >= 9600 && i < 28800; }); bool dry = true, back = true; for (size_t i = 9600 + 544; i < 28800; ++i) dry = dry && b.l[i] == ml[i] && b.r[i] == mr[i]; for (size_t i = 28800 + 544; i < N; ++i) back = back && b.l[i] == k0.l[i];
        check (dry && back, who + "bypass: the main sound bit for bit; back on: as if never bypassed");
        {
            auto u = std::make_unique<rack::UnitRunner<M>>(); auto s = with (-60); u->prepare (FS, 64, s.v, false); V a = ml, c = mr; bool on = false, shut = true;
            for (size_t i = 0; i + 64 <= N; i += 64) { const bool plugged = i < 24000; u->process (a.data() + i, c.data() + i, 2, 64, s.v, false, (plugged ? kl : zero).data() + i, nullptr); on = on || u->getEngine().listensToKey(); if (i > 36000) shut = shut && ! u->signalOpen(); }
            check (on && shut, who + "disconnected while playing: the gate stays shut ...");
            u->prepare (FS, 64, s.v, false); a = ml; c = mr; for (size_t i = 0; i < N; i += 64) u->process (a.data() + i, c.data() + i, 2, (int) std::min<size_t> (64, N - i), s.v, false, zero.data() + i, nullptr);
            check (a == plain.l && c == plain.r && ! u->getEngine().listensToKey(), who + "... until playback is prepared again: then the main sound counts");
        }
        {
            V bad = zero; bad[5000] = NAN; bad[5001] = INFINITY; const auto o = keyed (with (-60), FS, ml, mr, &bad, nullptr, 64); V bad2 = kl; for (size_t i = 4800; i < 4900; ++i) bad2[i] = i % 2 ? NAN : INFINITY; const auto q = keyed (with (-60), FS, ml, mr, &bad2, nullptr, 64); bool fine = true; for (size_t i = 0; i < N; ++i) fine = fine && std::isfinite (q.l[i]); bool end = true; for (size_t i = N - 9600; i < N; ++i) end = end && q.l[i] == monoKey.l[i];
            check (o.l == plain.l && fine && end, who + "NaN or infinity does not count as a key and does not jam the gate");
        }
        {   // what it is for: after a high-gain amp, knob set on the clean guitar's noise
            const size_t e = (size_t) (FS * (0.2 + 15 * 60.0 / 160 / 4 + 0.06)); const auto rms = [] (const V& x, size_t i, size_t j) { return 10 * std::log10 (energy (x, i, j) / (double) (j - i) + 1e-30); };
            const auto on = keyed (defaults(), FS, ml, ml, &kl, nullptr, 64); const double noise = rms (ml, e + 14400, N), left = rms (on.l, e + 14400, N); double lost = 0; for (int j = 0; j < 16; ++j) { const size_t i = (size_t) (FS * (0.2 + j * 60.0 / 160 / 4)); lost = std::min (lost, rms (on.l, i, i + 2880) - rms (ml, i, i + 2880)); }
            check (noise - left > M::param (gate::pRange).def - 0.1 && lost > -0.3, who + "start values, after an amp with 45 dB gain: its noise is 50 dB down between riffs, the riff keeps its level", f ("amp noise %.0f dBFS -> %.0f, riff loses at most %.2f dB", noise, left, -lost));
        }
    }
    {
        V x = sum (riff (FS, 160, 82.4, -14), hiss ((size_t) (FS * 2.9), -70, 3)); x.resize (96000); auto u = std::make_unique<rack::UnitRunner<M>>(); auto s = defaults(); u->prepare (FS, 128, s.v, false); double best = 1e9;
        for (int k = 0; k < 20; ++k) { V l = x, r = x; const auto t0 = std::chrono::steady_clock::now(); for (size_t i = 0; i < 96000; i += 128) u->process (l.data() + i, r.data() + i, 2, 128, s.v, false); best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); }
        std::printf ("CPU %.1f ns/frame (%.2f %% of a core at 48 kHz)\n", best / 96000 * 1e9, best / 2 * 100);
    }
    std::printf ("%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
