// rack_test.cpp - Juice Factory's audio (JUCE-free): Source/juice/JuiceRow.h and the factory presets. References: the four single units, each on
// its own rack::UnitRunner in mono / stereo as the single plugins run them, one after the other; the input itself when everything is off; for parallel:
// Lemon as a single plugin, then the other three as single plugins with the knob fully right (only the effect), levels and sum written out here.
// Build: g++ -std=c++17 -O2 -ISource -Itests tests/rack_test.cpp -o rack_test && ./rack_test
#include "juice/JuicePresets.h"
#include "test_signals.h"
#include "denormals.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <string>
using gs::V; using juice::Settings;

static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = {})
{
    (ok ? passed : failed)++; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}
static std::string f (const char* fmt, double a, double b = 0, double c = 0) { char s[200]; std::snprintf (s, sizeof s, fmt, a, b, c); return s; }
struct St { V l, r; };
struct State { Settings s; bool byp = false; double bpm = 120; };
using Move = std::function<void (State&, size_t)>;

static St riff (double fs, double seconds, double db = -12)
{
    const size_t n = (size_t) (fs * seconds); St x { V (n, 0.f), V (n, 0.f) }; const double notes[] = { 82.4, 164.8, 110, 246.9, 329.6, 98 };
    for (int k = 0; k * .27 < seconds; ++k) { const auto p = gs::pluck (fs, .8, notes[k % 6], .7, db - (k % 3) * 3); gs::add (x.l, p, (size_t) (k * .27 * fs)); gs::add (x.r, p, (size_t) (k * .27 * fs), .8); }
    return x;
}
static St run (State st, double fs, St x, int block, const Move& move = {}, int in = 2, int out = 2, double* tail = nullptr)
{
    auto row = std::make_unique<juice::Row>(); row->prepare (fs, block, st.s, st.byp);
    for (size_t i = 0; i < x.l.size(); i += (size_t) block)
    {
        if (move) move (st, i);
        row->setTempo (st.bpm); row->process (&x.l[i], out == 2 ? &x.r[i] : nullptr, in, (int) std::min ((size_t) block, x.l.size() - i), st.s, st.byp);
    }
    if (tail) *tail = row->tailSeconds();
    return x;
}
// the reference: four single plugins in a row
template <class M> static void single (St& x, int unit, State st, double fs, int block, const Move& move)
{
    auto u = std::make_unique<rack::UnitRunner<M>>(); const auto off = [&] { return st.byp || ! st.s.on[unit]; };
    u->prepare (fs, block, st.s.value + juice::kOffset[unit], off());
    for (size_t i = 0; i < x.l.size(); i += (size_t) block)
    {
        if (move) move (st, i);
        u->setTempo (st.bpm); u->process (&x.l[i], &x.r[i], 2, (int) std::min ((size_t) block, x.l.size() - i), st.s.value + juice::kOffset[unit], off());
    }
}
static St four (State st, double fs, St x, int block, const Move& move = {})
{
    single<detune::Module> (x, 0, st, fs, block, move); single<delay::Module> (x, 1, st, fs, block, move);
    single<space::Module> (x, 2, st, fs, block, move); single<ambient::Module> (x, 3, st, fs, block, move); return x;
}
static double loud (const V& x, size_t a, size_t b) { return 10 * std::log10 (gs::energy (x, a, b) / (double) (b - a) + 1e-30); }
// a click = a jump that the sound around it does not have: the largest second difference around `at`, against the same elsewhere
static double jump (const V& x, size_t a, size_t b) { double m = 0; for (size_t i = std::max<size_t> (a, 2); i < std::min (b, x.size()); ++i) m = std::max (m, std::fabs ((double) x[i] - 2.0 * x[i - 1] + x[i - 2])); return m; }

int main()
{
    flushDenormals(); const double fs = 48000;
    // ---- tables
    {
        bool ids = true; const char* want[] = { detune::Module::id, delay::Module::id, space::Module::id, ambient::Module::id }; for (int u = 0; u < 4; ++u) ids = ids && std::string (juice::kNames[u].id) == want[u];
        check (ids && juice::kValues == 22 && juice::kOffset[3] == 17, "order Lemon, Cherry, Blueberry, Grape = detune, delay, space, ambient; 22 values");
        std::set<std::string> names; bool range = true; std::string bad; size_t longest = 0;
        for (const auto& p : juice::kPresets)
        {
            names.insert (p.name); longest = std::max (longest, std::strlen (p.name)); const auto s = juice::settingsOf (p); int on = 0;
            for (int u = 0; u < 4; ++u) { on += s.on[u]; for (int i = 0; i < juice::kCount[u]; ++i) if (std::fabs (rack::clampParam (juice::info (u, i), s.at (u, i)) - s.at (u, i)) > 1e-6f) { range = false; bad += std::string (p.name) + "/" + juice::info (u, i).key + " "; } }
            range = range && on > 0;
        }
        check (juice::kNumPresets == 8 && names.size() == 8 && range && longest <= 19, "8 factory presets, own names, every value within range and on the step grid, at least one unit on", bad);
        const auto a = juice::startSettings(), b = juice::settingsOf (juice::kPresets[0]); bool same = true; for (int i = 0; i < juice::kValues; ++i) same = same && a.value[i] == b.value[i]; for (int u = 0; u < 4; ++u) same = same && a.on[u] == b.on[u];
        check (same && std::string (juice::kPresets[0].name) == "Freshly Squeezed" && juice::findPreset ("Slow Drip") == &juice::kPresets[6] && juice::findPreset ("Vodka") == nullptr, "Freshly Squeezed = the start values; presets are found by name");
    }
    // ---- the rack = the four single plugins one after the other, bit for bit
    {
        int n = 0, bad = 0; std::string first; const int blocks[] = { 64, 1, 7, 333, 1024 };
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int k = 0; k < juice::kNumPresets; ++k) for (int moving = 0; moving < 2; ++moving, ++n)
        {
            const int block = blocks[(n + n / 5) % 5]; State st; st.s = juice::settingsOf (juice::kPresets[k]); const auto x = riff (rate, 1.2, -6);
            const Move move = moving ? Move ([&, k] (State& q, size_t i) {
                const double t = (double) i / rate; const auto to = juice::settingsOf (juice::kPresets[(k + 3) % 8]); if (t > .5) q.s = to; const float w = (float) (.5 + .5 * std::sin (t * 20));
                for (int u = 0; u < 4; ++u) q.s.at (u, 0) = w * .8f; q.s.on[1] = std::fmod (t, .4) > .15; q.s.on[2] = std::fmod (t, .7) < .4; q.byp = t > .8 && t < .95; q.bpm = 90 + 60 * w; }) : Move();
            const auto a = run (st, rate, x, block, move), b = four (st, rate, x, block, move);
            if (a.l != b.l || a.r != b.r) { ++bad; if (first.empty()) first = std::string (juice::kPresets[k].name) + f (" %g Hz block %g", rate, block); }
        }
        check (bad == 0, "rack = four single plugins in a row, bit for bit (" + std::to_string (n) + " cases: presets, 44.1 to 192 kHz, blocks 1 to 1024, still and with everything moving)", first);
    }
    // ---- mono, block size
    {
        State st; st.s = juice::settingsOf (juice::kPresets[7]); const auto x = riff (fs, 1.0); const auto ref = run (st, fs, x, 64), both = run (st, fs, { x.l, x.l }, 64); bool same = true;
        for (int b : { 1, 7, 333, 4096 }) { const auto y = run (st, fs, x, b); same = same && y.l == ref.l && y.r == ref.r; }
        const auto ms = run (st, fs, x, 64, {}, 1, 2), mm = run (st, fs, x, 64, {}, 1, 1); bool half = true; for (size_t i = 0; i < x.l.size(); ++i) half = half && mm.l[i] == .5f * (both.l[i] + both.r[i]);
        check (same, "blocks 1, 7, 333, 4096 identical to 64"); check (ms.l == both.l && ms.r == both.r && half, "mono in = both sides fed; mono out = half the sum, taken once at the end");
    }
    // ---- off
    {
        const auto x = riff (fs, 3.0); State st; for (bool& o : st.s.on) o = false; const auto s = juice::startSettings(); std::copy (s.value, s.value + juice::kValues, st.s.value);
        const auto a = run (st, fs, x, 64); State b2; b2.s = juice::settingsOf (juice::kPresets[7]); b2.byp = true; const auto b = run (b2, fs, x, 64);
        check (a.l == x.l && a.r == x.r, "all four off = input, bit for bit"); check (b.l == x.l && b.r == x.r, "rack off with all four on = input, bit for bit");
        for (int u = 0; u < 4; ++u)
        {
            State q; q.s = juice::startSettings(); for (int k = 0; k < 4; ++k) q.s.on[k] = k == u; const auto y = run (q, fs, x, 64); St z = x;
            if (u == 0) single<detune::Module> (z, 0, q, fs, 64, {}); if (u == 1) single<delay::Module> (z, 1, q, fs, 64, {}); if (u == 2) single<space::Module> (z, 2, q, fs, 64, {}); if (u == 3) single<ambient::Module> (z, 3, q, fs, 64, {});
            check (y.l == z.l && y.r == z.r && y.l != x.l, std::string (juice::kNames[u].title) + " alone = the single plugin, the other three add nothing");
        }
        // switched off while sounding: the tail rings on, what is played after that stays dry
        St p = riff (fs, 1.0); p.l.resize ((size_t) (5 * fs), 0.f); p.r.resize (p.l.size(), 0.f); State c; c.s = juice::settingsOf (juice::kPresets[5]);
        const auto y = run (c, fs, p, 64, [&] (State& q, size_t i) { q.byp = i >= (size_t) fs; }); const auto open = run (c, fs, p, 64);
        const double ring = loud (y.l, (size_t) (1.5 * fs), (size_t) (2.5 * fs)), ref = loud (open.l, (size_t) (1.5 * fs), (size_t) (2.5 * fs));
        check (ring > ref - 14 && ring < ref + 1, "rack off while sounding: the tails ring out", f ("%.1f dB, left on %.1f dB", ring, ref));
    }
    // ---- no clicks: every preset to every other one, and every switch, while a low note sounds
    {
        const size_t n = (size_t) (2.0 * fs), at = (size_t) (1.2 * fs); St x { V (n), V (n) }; for (size_t i = 0; i < n; ++i) { x.l[i] = (float) (.25 * std::sin (2 * gs::kPi * 110 * (double) i / fs)); x.r[i] = .8f * x.l[i]; }
        double worst = 0; std::string where; int cases = 0;
        const auto look = [&] (const St& y, const std::string& name) { const double calm = std::max (jump (y.l, at - 9600, at - 64), jump (y.l, n - 9600, n)), now = std::max (jump (y.l, at - 64, at + 9600), jump (y.r, at - 64, at + 9600)), r = 20 * std::log10 (now - calm + 1e-9); ++cases; if (worst == 0 || r > worst) { worst = r; where = name; } };
        for (int a = 0; a < 8; ++a) for (int b = 0; b < 8; ++b) if (a != b) { State st; st.s = juice::settingsOf (juice::kPresets[a]); look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at) q.s = juice::settingsOf (juice::kPresets[b]); }), std::string (juice::kPresets[a].name) + " to " + juice::kPresets[b].name); }
        for (int a = 0; a < 8; ++a) for (int u = 0; u < 5; ++u) { State st; st.s = juice::settingsOf (juice::kPresets[a]); look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at) { if (u == 4) q.byp = true; else q.s.on[u] = ! juice::kPresets[a].on[u]; } }), std::string (juice::kPresets[a].name) + " switch " + std::to_string (u)); }
        check (worst < -46, "no clicks: preset to preset and every on / off while a note sounds (" + std::to_string (cases) + " cases)", f ("sharpest extra corner %.1f dBFS at ", worst) + where);
    }
    // ---- parallel
    {
        // written out: y = x * own(C) own(B) own(G) + level(C) C(x) + level(B) B(x) + level(G) G(x), x = Lemon's output, own = min (1, 2 - 2 knob), level = min (1, 2 knob); off: own 1, level 0
        int n = 0, bad = 0; double worst = 0; std::string where; const int blocks[] = { 64, 1, 7, 333, 1024 };
        for (double rate : { 44100.0, 48000.0, 96000.0 }) for (int k = 0; k < juice::kNumPresets; ++k) for (int high = 0; high < 2; ++high, ++n)
        {
            State st; st.s = juice::settingsOf (juice::kPresets[k]); st.s.parallel = true; if (high) for (int u = 1; u < 4; ++u) st.s.at (u, 0) = .35f + .2f * (float) ((u + k) % 4);       // knobs below and above halfway
            const auto x = riff (rate, 1.5, -6); const auto got = run (st, rate, x, blocks[n % 5]); St from = x; single<detune::Module> (from, 0, st, rate, 64, {}); double own = 1; St sum { V (x.l.size()), V (x.l.size()) };
            for (int u = 1; u < 4; ++u) if (st.s.on[u])
            {
                const double knob = st.s.at (u, 0); own *= std::min (1.0, 2 - 2 * knob); State full = st; full.s.at (u, 0) = 1.f; St z = from;
                if (u == 1) single<delay::Module> (z, 1, full, rate, 64, {}); if (u == 2) single<space::Module> (z, 2, full, rate, 64, {}); if (u == 3) single<ambient::Module> (z, 3, full, rate, 64, {});
                for (size_t i = 0; i < z.l.size(); ++i) { sum.l[i] += (float) (std::min (1.0, 2 * knob) * z.l[i]); sum.r[i] += (float) (std::min (1.0, 2 * knob) * z.r[i]); }
            }
            double e = 0; for (size_t i = 0; i < x.l.size(); ++i) e = std::max ({ e, std::fabs (own * from.l[i] + sum.l[i] - got.l[i]), std::fabs (own * from.r[i] + sum.r[i] - got.r[i]) });
            const double rel = 20 * std::log10 (e / std::max (gs::peak (got.l), gs::peak (got.r)) + 1e-12); bad += rel > -110; if (n == 0 || rel > worst) { worst = rel; where = juice::kPresets[k].name + f (" %g Hz", rate); }
        }
        check (bad == 0, "parallel = Lemon, then the other three side by side, written out (" + std::to_string (n) + " cases)", f ("largest difference %.0f dB below the peak: ", worst) + where);
        const auto x = riff (fs, 3.0); State q; q.s = juice::startSettings(); q.s.parallel = true; for (bool& o : q.s.on) o = false; const auto a = run (q, fs, x, 64); q.s = juice::settingsOf (juice::kPresets[7]); q.s.parallel = true; q.byp = true; const auto b = run (q, fs, x, 64);
        check (a.l == x.l && a.r == x.r && b.l == x.l && b.r == x.r, "parallel, all four off or the rack off = input, bit for bit");
        bool one = true; for (int u = 1; u < 4; ++u) { State o; o.s = juice::settingsOf (juice::kPresets[7]); for (int k = 1; k < 4; ++k) o.s.on[k] = k == u; const auto s = run (o, fs, x, 64); o.s.parallel = true; const auto p = run (o, fs, x, 64); for (size_t i = 0; i < x.l.size(); ++i) one = one && std::fabs (s.l[i] - p.l[i]) < 3e-6 && std::fabs (s.r[i] - p.r[i]) < 3e-6; }
        check (one, "with only one of the three on, parallel sounds the same as series");
        State d; d.s = juice::settingsOf (juice::kPresets[7]); const auto s0 = run (d, fs, x, 64); d.s.parallel = true; const auto p0 = run (d, fs, x, 64); double diff = 0; for (size_t i = 0; i < x.l.size(); ++i) diff += std::pow ((double) s0.l[i] - p0.l[i], 2); check (diff > 1e-3 * gs::energy (s0.l, 0, s0.l.size()), "with all four on it does not", f ("difference %.1f dB below the sound", 10 * std::log10 (gs::energy (s0.l, 0, s0.l.size()) / diff)));
        // switching at the same moment, whatever the block size
        const size_t at = 64 * 7 * 100; const Move flip = [&] (State& z, size_t i) { z.s.parallel = i >= at && i < 2 * at; }; State m; m.s = juice::settingsOf (juice::kPresets[7]); const auto ref = run (m, fs, x, 64, flip); bool same = true; for (int bl : { 1, 7, 448, 6400 }) { const auto y = run (m, fs, x, bl, flip); same = same && y.l == ref.l && y.r == ref.r; }
        check (same, "to parallel and back while playing: the same for blocks of 1, 7, 64, 448 and 6400"); bool start = true; for (size_t i = 0; i < at; ++i) start = start && ref.l[i] == s0.l[i]; check (start, "and series, bit for bit, until the switch");
        // off while sounding
        St p = riff (fs, 1.0); p.l.resize ((size_t) (5 * fs), 0.f); p.r.resize (p.l.size(), 0.f); State c; c.s = juice::settingsOf (juice::kPresets[5]); c.s.parallel = true; const auto y = run (c, fs, p, 64, [&] (State& z, size_t i) { z.byp = i >= (size_t) fs; }), open = run (c, fs, p, 64);
        const double ring = loud (y.l, (size_t) (1.5 * fs), (size_t) (2.5 * fs)), stay = loud (open.l, (size_t) (1.5 * fs), (size_t) (2.5 * fs)); check (ring > stay - 14 && ring < stay + 1, "parallel, rack off while sounding: the tails ring out", f ("%.1f dB, left on %.1f dB", ring, stay));
    }
    {
        const size_t n = (size_t) (2.0 * fs), at = (size_t) (1.2 * fs); St x { V (n), V (n) }; for (size_t i = 0; i < n; ++i) { x.l[i] = (float) (.25 * std::sin (2 * gs::kPi * 110 * (double) i / fs)); x.r[i] = .8f * x.l[i]; }
        double worst = -999; std::string where; int cases = 0;
        const auto look = [&] (const St& y, const std::string& name) { const double calm = std::max (jump (y.l, at - 9600, at - 64), jump (y.l, n - 9600, n)), now = std::max (jump (y.l, at - 64, at + 9600), jump (y.r, at - 64, at + 9600)), r = 20 * std::log10 (std::max (0.0, now - calm) + 1e-9); ++cases; if (r > worst) { worst = r; where = name; } };
        for (int a = 0; a < 8; ++a) for (int way = 0; way < 2; ++way) { State st; st.s = juice::settingsOf (juice::kPresets[a]); st.s.parallel = way; look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at) q.s.parallel = ! way; }), std::string (juice::kPresets[a].name) + (way ? " to series" : " to parallel")); }
        for (int a = 0; a < 8; ++a) for (int u = 0; u < 5; ++u) { State st; st.s = juice::settingsOf (juice::kPresets[a]); st.s.parallel = true; look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at) { if (u == 4) q.byp = true; else q.s.on[u] = ! juice::kPresets[a].on[u]; } }), std::string (juice::kPresets[a].name) + " parallel, switch " + std::to_string (u)); }
        for (int a = 0; a < 8; ++a) { State st; st.s = juice::settingsOf (juice::kPresets[a]); st.s.parallel = true; look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at) q.s = juice::settingsOf (juice::kPresets[(a + 3) % 8]); }), std::string (juice::kPresets[a].name) + " parallel to the next but two"); }
        { State st; st.s = juice::settingsOf (juice::kPresets[7]); look (run (st, fs, x, 64, [&] (State& q, size_t i) { if (i >= at && i < at + 2400) q.s.parallel = (i / 480) % 2 == 0; else q.s.parallel = false; }), "to and fro every 10 ms"); }
        check (worst < -46, "no clicks: series / parallel, and every switch and preset change in parallel, while a note sounds (" + std::to_string (cases) + " cases)", f ("sharpest extra corner %.1f dBFS at ", worst) + where);
    }
    // ---- levels of the presets, and their stability
    {
        const auto x = riff (fs, 8.0, -12); const double dry = loud (x.l, (size_t) (2 * fs), x.l.size()); double lo = 99, hi = -99, top = 0; std::string all;
        for (const auto& p : juice::kPresets) { State st; st.s = juice::settingsOf (p); const auto y = run (st, fs, x, 256); const double d = .5 * (loud (y.l, (size_t) (2 * fs), y.l.size()) + loud (y.r, (size_t) (2 * fs), y.l.size())) - .5 * (dry + loud (x.r, (size_t) (2 * fs), x.r.size())); lo = std::min (lo, d); hi = std::max (hi, d); top = std::max ({ top, gs::peak (y.l), gs::peak (y.r) }); all += std::string (p.name) + f (" %+.1f, ", d); }
        check (lo > -1.0 && hi < 3.0, "level of the presets against the plain guitar (riff)", all); check (top < 1.0, "peaks of the presets with a guitar at -12 dBFS", f ("%.1f dBFS", gs::db (top)));
        lo = 99; hi = -99; top = 0; all.clear(); double apart = 0;
        for (const auto& p : juice::kPresets) { State st; st.s = juice::settingsOf (p); const auto level = [&] { const auto y = run (st, fs, x, 256); top = std::max ({ top, gs::peak (y.l), gs::peak (y.r) }); return .5 * (loud (y.l, (size_t) (2 * fs), y.l.size()) + loud (y.r, (size_t) (2 * fs), y.l.size())) - .5 * (dry + loud (x.r, (size_t) (2 * fs), x.r.size())); }; const double s = level(); st.s.parallel = true; const double d = level(); lo = std::min (lo, d); hi = std::max (hi, d); apart = std::max (apart, std::fabs (d - s)); all += std::string (p.name) + f (" %+.1f, ", d); }
        check (lo > -1.0 && hi < 3.0 && top < 1.0 && apart < 1.5, "level of the presets in parallel against the plain guitar", all + f ("at most %.1f dB away from series", apart));
        State st; st.s = juice::settingsOf (juice::kPresets[7]); st.s.at (1, 3) = 90; st.s.at (2, 1) = 8; st.s.at (3, 1) = 60; for (int u = 1; u < 4; ++u) st.s.at (u, 0) = .5f; const auto y = run (st, fs, riff (fs, 20.0, 0), 256); double m = std::max (gs::peak (y.l), gs::peak (y.r)); check (std::isfinite (m) && m < 40, "longest settings on all four, 20 s of loud playing: stays finite", f ("peak %.1f dBFS", gs::db (m)));
        St z { V (48000, 0.f), V (48000, 0.f) }; z = run (st, fs, z, 64); check (gs::peak (z.l) == 0 && gs::peak (z.r) == 0, "silence in = silence out");
    }
    // ---- what the host hears about: tail, latency, tempo
    {
        State st; st.s = juice::settingsOf (juice::kPresets[7]); double t = 0, o = 0; St x { V (640, 0.f), V (640, 0.f) }; run (st, fs, x, 64, {}, 2, 2, &t); const auto cut = st; for (int u = 0; u < 4; ++u) st.s.on[u] = u == 2; run (st, fs, x, 64, {}, 2, 2, &o); double none = 1; auto off = cut; off.byp = true; run (off, fs, x, 64, {}, 2, 2, &none);
        check (std::fabs (o - (1.5 * 3.0 + .03 + .5)) < 1e-3 && t > o + 1.5 * 8 && none == 0 && juice::Row().latencySamples() == 0, "tail = the units that are on, one after the other; off: none; latency 0", f ("Concentrate %.1f s, only Blueberry %.2f s", t, o));
    }
    {
        State st; st.s = juice::settingsOf (juice::kPresets[7]); st.s.parallel = true; double t = 0, a = 0; St x { V (640, 0.f), V (640, 0.f) }; run (st, fs, x, 64, {}, 2, 2, &t); st.s.on[1] = st.s.on[2] = false; run (st, fs, x, 64, {}, 2, 2, &a);
        check (std::fabs (a - t) < 1e-9 && t > 1.5 * 8 && t < 1.5 * 8 + 1, "tail in parallel = the longest of the three, not their sum", f ("%.1f s", t));
    }
    // ---- cost
    {
        const auto x = riff (fs, 10.0); double w = 0; std::string all; for (int k : { 0, 7, 15 }) { State st; st.s = juice::settingsOf (juice::kPresets[k % 8]); st.s.parallel = k > 7; auto row = std::make_unique<juice::Row>(); row->prepare (fs, 64, st.s, false); auto y = x; const auto t0 = std::chrono::steady_clock::now(); for (size_t i = 0; i + 64 <= y.l.size(); i += 64) { row->setTempo (120); row->process (&y.l[i], &y.r[i], 2, 64, st.s, false); } const double pc = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10 * 100; w = std::max (w, pc); all += std::string (juice::kPresets[k % 8].name) + (k > 7 ? " parallel" : "") + f (" %.1f %%, ", pc); }
        std::printf ("CPU of the whole rack at 48 kHz, one core: %s(budget 5 %%)\n", all.c_str());
    }
    {   // the tail the host is told, for a unit that was switched off: as long as it can still ring out
        for (bool rack : { false, true })
        {
            State st; st.s = juice::startSettings(); auto row = std::make_unique<juice::Row>(); const double fs = 48000; row->prepare (fs, 480, st.s, false); auto x = riff (fs, 1.0);
            for (size_t i = 0; i < x.l.size(); i += 480) row->process (&x.l[i], &x.r[i], 2, 480, st.s, false);
            const double full = row->tailSeconds(); if (! rack) for (bool& on : st.s.on) on = false; St q { V (480, 0.f), V (480, 0.f) }; row->process (q.l.data(), q.r.data(), 2, 480, st.s, rack);
            const double first = row->tailSeconds(); double last = 0, t = .01; bool falls = true; double told = first;
            for (; t < full + 1; t += .01) { std::fill (q.l.begin(), q.l.end(), 0.f); std::fill (q.r.begin(), q.r.end(), 0.f); row->process (q.l.data(), q.r.data(), 2, 480, st.s, rack); if (std::fabs (q.l[100]) > 1e-4f) last = t; const double now = row->tailSeconds(); falls = falls && now <= told; told = now; }
            check (first > full - .05 && falls && told == 0 && last > .3 && last < first, std::string (rack ? "ON button" : "all units") + " off: the tail for the host counts down and covers what still rings", f ("%.1f s told, last sound at %.1f s", first, last));
        }
        auto off = std::make_unique<juice::Row>(); auto s = juice::startSettings(); off->prepare (48000, 480, s, true); check (off->tailSeconds() == 0, "off from the start: no tail");
    }
    std::printf ("%d passed, %d failed\n", passed, failed); return failed == 0 ? 0 : 1;
}
