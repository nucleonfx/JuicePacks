// reverb_test.cpp - the Space and Ambient units measured from the outside (JUCE-free): panel values in, sound out,
// through rack::UnitRunner as the plugin runs them. References: the specification (ranges, fixed values, "must not"
// lists), the engine's presets, ISO 3382 decay measurement, superposition. Bit-exactness against the frozen engine:
// tests/compare_reverb.cpp. The engine's own tests: tests/reverb_engine_test.cpp. Table, keypad and LCD: tests/unit_test.cpp.
// Build: g++ -std=c++17 -O2 -ISource -Itests tests/reverb_test.cpp -o reverb_test && ./reverb_test
#include "space/SpaceModule.h"
#include "ambient/AmbientModule.h"
#include "rack/UnitRunner.h"
#include "reverb/ReverbPresets.h"
#include "denormals.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

using V = std::vector<float>;
using S = space::Module; using A = ambient::Module;
static const double PI = 3.14159265358979323846;
static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}
static std::string f (const char* fmt, double a, double b = 0, double c = 0) { char s[160]; std::snprintf (s, sizeof s, fmt, a, b, c); return s; }

struct St { V l, r; };
struct Set { float v[5]; bool byp = false; float& operator[] (int i) { return v[i]; } };
template <class M> static Set defaults() { Set s {}; for (int i = 0; i < 5; ++i) s.v[i] = M::param (i).def; return s; }
template <class M> static Set wet() { auto s = defaults<M>(); s[0] = 1.f; return s; }

// `move` may change the settings before each block (pos = first sample of the block)
template <class M> static St run (Set s, double fs, St x, int block, const std::function<void (Set&, size_t)>& move = {}, int in = 2, int out = 2)
{
    auto u = std::make_unique<rack::UnitRunner<M>>(); u->prepare (fs, block, s.v, s.byp);
    for (size_t i = 0; i < x.l.size(); i += (size_t) block)
    {
        const int m = (int) std::min ((size_t) block, x.l.size() - i);
        if (move) move (s, i);
        u->process (x.l.data() + i, out == 2 ? x.r.data() + i : nullptr, in, m, s.v, s.byp);
    }
    return x;
}
static St zeros (size_t n) { return { V (n, 0.f), V (n, 0.f) }; }
static St impulse (size_t n) { auto s = zeros (n); s.l[0] = s.r[0] = 1.f; return s; }
static St noise (size_t n, float amp, unsigned seed, size_t len = (size_t) -1)
{
    std::mt19937 g (seed); auto s = zeros (n);
    auto u = [&] { return amp * (float) ((double) g() / 4294967295.0 * 2.0 - 1.0); };
    for (size_t i = 0; i < std::min (n, len); ++i) { s.l[i] = u(); s.r[i] = u(); }
    return s;
}
static double db (double p) { return 10 * std::log10 (p + 1e-300); }
static double energy (const St& s, double fs, double t0, double t1)
{
    double e = 0; const size_t a = (size_t) (t0 * fs), b = std::min (s.l.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) e += (double) s.l[i] * s.l[i] + (double) s.r[i] * s.r[i];
    return e / std::max<size_t> (1, b - a);
}
static float peak (const St& s, size_t from = 0)
{
    float p = 0; for (size_t i = from; i < s.l.size(); ++i) { if (! std::isfinite (s.l[i]) || ! std::isfinite (s.r[i])) return INFINITY; p = std::max ({ p, std::fabs (s.l[i]), std::fabs (s.r[i]) }); }
    return p;
}
// one octave band, 6th order (three band-passes: a single one lets neighbouring octaves leak in, see reverb_engine_test.cpp)
static V octave (V x, double fs, double f0)
{
    const double w = 2 * PI * f0 / fs, al = std::sin (w) / (2 * 1.41), a0 = 1 + al, b0 = al / a0, a1 = -2 * std::cos (w) / a0, a2 = (1 - al) / a0;
    for (int k = 0; k < 3; ++k) { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (auto& v : x) { const double y = b0 * v - b0 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = v; y2 = y1; y1 = y; v = (float) y; } }
    return x;
}
// decay time to -60 dB from the backward-integrated energy, fitted -5 .. -25 dB (T20, ISO 3382)
static double rt60 (const St& s, double fs, double f0)
{
    const St b { octave (s.l, fs, f0), octave (s.r, fs, f0) }; std::vector<double> e (b.l.size()); double acc = 0;
    for (size_t i = e.size(); i-- > 0;) { acc += (double) b.l[i] * b.l[i] + (double) b.r[i] * b.r[i]; e[i] = acc; }
    size_t i5 = 0, i25 = 0;
    for (size_t i = 0; i < e.size(); ++i) { const double d = db (e[i] / e[0]); if (! i5 && d <= -5) i5 = i; if (d <= -25) { i25 = i; break; } }
    return i5 && i25 ? 3.0 * (double) (i25 - i5) / fs : -1;
}

template <class M> static void common (const std::string& who, int decayRow, std::initializer_list<float> decays)
{
    // ---- decay in seconds = what is on the LCD
    const auto& D = M::param (decayRow);
    {
        double worst = 0; int n = 0;
        for (int t = (int) std::lround (D.min * 10); t <= (int) std::lround (D.max * 10); ++t, ++n)
        {
            const int ch = std::string (M::id) == "ambient";
            worst = std::max (worst, std::fabs (reverbdsp::decaySeconds (reverbunit::decayPosition ((float) t / 10.f, ch), ch) / (t / 10.0) - 1));
        }
        check (worst < 2e-6, who + ": every 0.1 s step reaches the engine as that many seconds", f ("%.0f steps, worst error %.1g", n, worst));
    }
    for (float t : decays)
    {
        auto s = wet<M>(); s[decayRow] = t; const double fs = 48000;
        const double got = rt60 (run<M> (s, fs, impulse ((size_t) (fs * (t * 0.75 + 1.0))), 256), fs, 1000);
        check (got > 0 && std::fabs (got / t - 1) < 0.10, who + ": decay measured at 1 kHz = LCD value, other rows at default", f ("set %.1f s, measured %.2f s (%+.0f %%)", t, got, (got / t - 1) * 100));
    }
    // ---- knob and dry path
    {
        auto s = defaults<M>(); s[0] = 0.f; const auto x = noise (24000, 0.5f, 1); const auto y = run<M> (s, 48000, x, 64);
        check (y.l == x.l && y.r == x.r, who + ": mix 0 = input bit for bit");
        // the knob law of the delay, written out in plain words: up to halfway the own sound stays whole and the reverb
        // grows to full; from there the reverb stays and the own sound fades. The reverb alone comes from the knob fully right.
        {
            const auto rev = run<M> (wet<M>(), 48000, x, 64); double worst = 0; bool whole = true;
            for (int pc : { 5, 21, 41, 50, 60, 85, 100 })
            {
                s[0] = (float) pc / 100.f; const auto q = run<M> (s, 48000, x, 64); const double own = pc <= 50 ? 1.0 : (100 - pc) / 50.0, rv = pc >= 50 ? 1.0 : pc / 50.0;
                for (size_t i = 0; i < x.l.size(); ++i) worst = std::max ({ worst, std::fabs (q.l[i] - (own * x.l[i] + rv * rev.l[i])), std::fabs (q.r[i] - (own * x.r[i] + rv * rev.r[i])) });
                if (pc <= 50) for (size_t i = 0; i < 300; ++i) whole = whole && q.l[i] == x.l[i];      // before the first reflection
            }
            check (worst < 5e-7 && whole, who + ": knob law: own sound whole up to 50 %, reverb whole from 50 %", f ("7 positions, largest difference %.1g", worst));
            const double was = std::string (M::id) == "space" ? 0.30 : 0.45, now = M::param (0).def; check (std::fabs (2 * now - was / (1 - was)) < 0.01, who + ": the start value has the balance that was chosen by ear", f ("reverb / own sound %.3f, was %.3f", 2 * now, was / (1 - was)));
        }
        const auto z = run<M> (wet<M>(), 48000, zeros (24000), 64); check (peak (z) == 0.f, who + ": silence in = exact silence out");
        const auto w = run<M> (wet<M>(), 48000, impulse (24000), 64); size_t first = 0; while (first < 24000 && std::fabs (w.l[first]) < 1e-7f) ++first;
        check (first > 48, who + ": mix 100 % has no dry sound", f ("first reflection after %.1f ms", first / 48.0));
    }
    // ---- any block size, any rate, mono
    {
        auto s = defaults<M>(); const auto x = noise (20000, 0.3f, 7); const auto ref = run<M> (s, 48000, x, 64); bool same = true;
        for (int b : { 1, 7, 333, 4096 }) { const auto y = run<M> (s, 48000, x, b); same = same && y.l == ref.l && y.r == ref.r; }
        check (same, who + ": blocks 1, 7, 333, 4096 identical to 64");
        const auto mono = run<M> (s, 48000, x, 64, {}, 1, 1), st = run<M> (s, 48000, { x.l, x.l }, 64); bool ok = true;
        for (size_t i = 0; i < x.l.size(); ++i) ok = ok && mono.l[i] == 0.5f * (st.l[i] + st.r[i]);
        const auto ms = run<M> (s, 48000, x, 64, {}, 1, 2);
        check (ok && ms.l == st.l && ms.r == st.r, who + ": mono in = both sides fed; mono out = half the sum of both sides");
    }
    // ---- must not run away: everything at its extremes, +12 dBFS noise, then silence
    {
        float worst = 0; std::string where; double grow = -1000;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int hi = 0; hi < 2; ++hi)
        {
            Set s {}; for (int i = 0; i < 5; ++i) s[i] = hi ? M::param (i).max : M::param (i).min;
            s[0] = 1.f; s[decayRow] = D.max;
            const auto y = run<M> (s, fs, noise ((size_t) (fs * 8), 4.f, 11, (size_t) (fs * 4)), 512); const float p = peak (y);
            if (! (p <= worst)) { worst = p; where = f ("%.0f Hz, rows at %.0f", fs, hi); }
            grow = std::max (grow, db (energy (y, fs, 7, 8) / energy (y, fs, 4.5, 5.5)));
        }
        check (worst < 40.f && grow < 0, who + ": +12 dBFS noise at the longest decay stays bounded and falls once it stops", f ("largest peak %.1f (input 4.0), falls by %.1f dB in 2.5 s", worst, -grow) + ", " + where);
    }
    // ---- moving the controls makes no clicks
    for (int row = 0; row < 5; ++row)
    {
        const double fs = 48000; const size_t n = 48000 * 3; auto x = zeros (n);
        for (size_t i = 0; i < n; ++i) x.l[i] = x.r[i] = 0.3f * (float) std::sin (2 * PI * 220 * (double) i / fs);
        auto s = wet<M>(); if (row == 0) s[0] = 0.f;
        const auto y = run<M> (s, fs, x, 64, [row] (Set& q, size_t pos) { const auto& t = M::param (row); q[row] = (pos / 24000) % 2 ? t.max : t.min; });
        // A click is a jump far above the slope the tone itself can have. The pre-delay read moves by up to its smoother's
        // first step (250 ms / 50 ms = 5 samples per sample), which speeds the tone up 6 times while it glides.
        const bool glide = std::string (M::param (row).key) == "predelay";
        float step = 0, pk = 0; for (size_t i = 1; i < n; ++i) { step = std::max (step, std::fabs (y.l[i] - y.l[i - 1])); pk = std::max (pk, std::fabs (y.l[i])); }
        const double limit = (glide ? 6.0 : 1.0) * 3.0 * pk * 2 * PI * 220 / fs;
        check (step < limit, who + ": " + M::param (row).name + " jumping end to end every 0.5 s: no click", f ("largest step %.4f, limit %.4f", step, limit));
    }
    // ---- own bypass
    {
        const double fs = 48000; const size_t n = 48000 * 3, off = 48000, hit = 96000 + 5;
        const auto base = noise (n, 0.3f, 12, 24000); auto more = base; more.l[hit] += 0.5f; more.r[hit] -= 0.4f;
        auto byp = [=] (Set& q, size_t pos) { q.byp = pos >= off; };
        for (int block : { 1, 64, 333 })
        {
            const auto a = run<M> (defaults<M>(), fs, base, block, byp), b = run<M> (defaults<M>(), fs, more, block, byp); float worst = 0;
            for (size_t i = off + 24000; i < n; ++i)
                worst = std::max ({ worst, std::fabs (b.l[i] - a.l[i] - (i == hit ? 0.5f : 0.f)), std::fabs (b.r[i] - a.r[i] + (i == hit ? 0.4f : 0.f)) });
            check (worst < 1e-6f && energy (a, fs, 1.02, 1.2) > 1e-9, who + ": bypassed = tail rings on, new playing passes dry at full level, block " + std::to_string (block), f ("largest error %.1g", worst));
        }
        const auto a = run<M> (defaults<M>(), fs, base, 64, byp), c = run<M> (defaults<M>(), fs, base, 64);
        const double keep = db (energy (a, fs, 1.1, 1.5) / energy (c, fs, 1.1, 1.5));
        check (std::fabs (keep) < 0.01, who + ": the tail has the same level as without bypass", f ("%+.4f dB", keep));
        // Known: the pre-delay line keeps listening while bypassed, so the last moment before switching back on can enter the
        // reverb. Never more than the pre-delay plus the longest reflection (49.8 ms x scale 1.3 for Space, x 1.38 for Ambient).
        const float preMs = std::string (M::id) == "ambient" ? 30.f : M::param (3).def; const size_t reach = (size_t) ((preMs + 70) * 48);
        auto old = zeros (n); for (size_t i = 60000; i < hit - reach; ++i) old.l[i] = old.r[i] = base.l[i % 24000];
        auto late = old; for (size_t i = hit - reach; i < hit; ++i) late.l[i] = late.r[i] = 0.3f;
        auto back = [=] (Set& q, size_t pos) { q.byp = pos < hit; };
        check (peak (run<M> (defaults<M>(), fs, old, 64, back), hit + 64) == 0.f && peak (run<M> (defaults<M>(), fs, late, 64, back), hit + 64) > 0.f,
               who + ": back on, playing from the bypassed time enters only from the last moment", f ("nothing older than %.0f ms", preMs + 70));
        auto s = defaults<M>(); s.byp = true; const auto x = noise (24000, 0.5f, 2), y = run<M> (s, fs, x, 64);
        check (x.l == y.l && x.r == y.r, who + ": loaded while bypassed = input bit for bit");
        const auto q = run<M> (wet<M>(), fs, zeros (48000), 64, [] (Set& z, size_t pos) { z.byp = pos / 6400 % 2; });
        check (peak (q) == 0.f, who + ": switching bypass in silence stays silent");
    }
    // ---- the tail told to the host
    {
        auto s = wet<M>(); const float t = D.min + (std::string (M::id) == "ambient" ? 1.f : 0.7f); s[decayRow] = t;
        rack::UnitRunner<M> u; u.prepare (48000, 64, s.v, false); const double tail = u.tailSeconds(), fs = 48000;
        const auto y = run<M> (s, fs, noise ((size_t) (fs * (2 + tail + 0.5)), 1.f, 3, (size_t) (fs * 2)), 256);
        const double left = db (energy (y, fs, 2 + tail, 2 + tail + 0.5) / energy (y, fs, 1.5, 2));
        check (left < -85 && tail < 2.5 * t + 1, who + ": tail told to the host covers what is audible", f ("decay %.1f s: %.2f s, then %.0f dB left", t, tail, left));
        check (u.latencySamples() == 0, who + ": no latency");
    }
}

// a held 1 kHz note: spread of its instantaneous frequency in cents, energy-weighted
template <class M> static double wobbleCents (Set s)
{
    const double fs = 48000, w = 2 * PI * 1000 / fs, k = 1 - std::exp (-2 * PI * 40 / fs); const size_t n = 48000 * 12, from = 48000 * 6;
    auto x = zeros (n); for (size_t i = 0; i < n; ++i) x.l[i] = x.r[i] = 0.2f * (float) std::sin (w * (double) i);
    const auto y = run<M> (s, fs, x, 256); double a = 0, b = 0, a2 = 0, b2 = 0, pr = 0, pi = 0, num = 0, den = 0;
    for (size_t i = 0; i < n; ++i)
    {
        a += k * (y.l[i] * std::cos (w * (double) i) - a); b += k * (-y.l[i] * std::sin (w * (double) i) - b); a2 += k * (a - a2); b2 += k * (b - b2);
        if (i > from) { const double e = a2 * a2 + b2 * b2, d = std::atan2 (b2 * pr - a2 * pi, a2 * pr + b2 * pi) * fs / (2 * PI); num += e * d * d; den += e; }
        pr = a2; pi = b2;
    }
    return 1200 * std::log2 (1 + std::sqrt (num / den) / 1000);
}
// time until the reflections are as dense as noise (normalised echo density >= 0.9, Abel & Huang)
template <class M> static double denseMs (Set s)
{
    const auto y = run<M> (s, 48000, impulse (48000), 256); const int W = 960;
    for (size_t c = 0; c + W < y.l.size(); c += 96)
    {
        double e = 0; int n = 0; for (int i = 0; i < W; ++i) e += (double) y.l[c + (size_t) i] * y.l[c + (size_t) i];
        const double sd = std::sqrt (e / W); if (sd <= 0) continue;
        for (int i = 0; i < W; ++i) n += std::fabs (y.l[c + (size_t) i]) > sd;
        if (n / (double) W / 0.3173 >= 0.9) return ((double) c + W / 2.0) / 48.0;
    }
    return 1e9;
}

int main()
{
    flushDenormals();
    // ---- fixed values = the engine's presets ("Hall", "Ambient Wash"); defaults too, decay within 0.3 s
    {
        auto val = [] (const char* preset, const char* id) { for (const auto& v : reverbdsp::presets::find (preset)->values) if (std::string (v.id) == id) return v.value; return -1.f; };
        rack::UnitRunner<S> s; rack::UnitRunner<A> a; auto ds = defaults<S>(); auto da = defaults<A>(); s.prepare (48000, 64, ds.v, false); a.prepare (48000, 64, da.v, false);
        auto same = [&] (const reverbdsp::Parameters& p, const char* n)
        {
            return /* mix: own knob law */ p.size == val (n, "size") && p.preDelayMs == val (n, "predelay") && p.tone == val (n, "tone") && p.diffusion == val (n, "diffusion")
                && p.modulation == val (n, "mod") && p.shimmer == val (n, "shimmer") && p.character == (int) val (n, "character") && ! p.freeze && p.power
                && std::fabs (reverbdsp::decaySeconds (p.decay, p.character) - reverbdsp::decaySeconds (val (n, "decay"), p.character)) < 0.3f;
        };
        check (same (s.getEngine().reverb.getParameters(), "Hall"), "Space starts as engine preset Hall (diffusion 70 %, modulation 20 %, no shimmer)");
        check (same (a.getEngine().reverb.getParameters(), "Ambient Wash"), "Ambient starts as engine preset Ambient Wash (pre-delay 30 ms, size 60 %, diffusion 80 %)");
    }
    common<S> ("Space", space::pDecay, { 0.3f, 0.8f, 1.8f, 4.f, 8.f });
    common<A> ("Ambient", ambient::pDecay, { 2.f, 9.f, 25.f, 60.f });

    // ---- rows do what they say
    {
        for (float ms : { 0.f, 20.f, 250.f })
        {
            auto s = wet<S>(); s[space::pPreDelay] = ms; const auto y = run<S> (s, 48000, impulse (24000), 64); size_t i = 0; while (i < 24000 && std::fabs (y.l[i]) < 1e-7f && std::fabs (y.r[i]) < 1e-7f) ++i;
            check (i >= ms * 48 && i <= (ms + 5) * 48, "Space: PRE-DELAY moves the first reflection", f ("%.0f ms: heard after %.1f ms", ms, i / 48.0));
        }
        // size scale 0.5 .. 1.3; the earliest reflection sits at 3.1 ms at scale 1
        bool ok = true; std::string d;
        for (float size : { 0.f, 60.f, 100.f })
        {
            auto s = wet<S>(); s[space::pSize] = size; s[space::pPreDelay] = 0; const auto y = run<S> (s, 192000, impulse (4800), 64); size_t i = 0; while (i < 4800 && std::fabs (y.l[i]) < 1e-7f) ++i;
            const double want = 3.1 * (0.5 + 0.8 * size / 100), got = (double) i / 192; ok = ok && std::fabs (got - want) < 0.02; d += f ("%.0f %%: %.2f ms (want %.2f)  ", size, got, want);
        }
        check (ok, "Space: SIZE stretches the reflections", d);
    }
    // TONE 100 % = treble decays as long as 1 kHz (flat); 0 % = much shorter (< 0.4 x)
    auto treble = [] (auto tag, int row, float tone) { using M = decltype (tag); auto s = wet<M>(); s[row] = tone; const auto y = run<M> (s, 48000, impulse (48000 * 8), 256); return rt60 (y, 48000, 6000) / rt60 (y, 48000, 1000); };
    {
        const double a = treble (S(), space::pTone, 0), b = treble (S(), space::pTone, 60), c = treble (S(), space::pTone, 100);
        check (a < 0.4 && a < b && b < c && c > 0.9, "Space: TONE, treble (6 kHz) decay re 1 kHz grows from dark to flat", f ("x%.2f / x%.2f / x%.2f at 0 / 60 / 100 %%", a, b, c));
        const double d = treble (A(), ambient::pTone, 0), e = treble (A(), ambient::pTone, 55), g = treble (A(), ambient::pTone, 100);
        check (d < 0.4 && d < e && e < g && g > 0.9, "Ambient: TONE, treble (6 kHz) decay re 1 kHz grows from dark to flat", f ("x%.2f / x%.2f / x%.2f at 0 / 55 / 100 %%", d, e, g));
    }
    {
        double w[3]; int k = 0; for (float m : { 0.f, 45.f, 100.f }) { auto s = wet<A>(); s[ambient::pMod] = m; w[k++] = wobbleCents<A> (s); }
        check (w[0] < w[1] && w[1] < w[2], "Ambient: MOD adds movement", f ("held note spreads %.1f / %.1f / %.1f cents at 0 / 45 / 100 %%", w[0], w[1], w[2]));
    }
    {   // octaves above a 300 Hz band against the band itself
        double g[3] {}; int k = 0;
        for (float sh : { 0.f, 50.f, 100.f })
        {
            auto s = wet<A>(); s[ambient::pShimmer] = sh; auto x = noise (48000 * 5, 1.f, 17, 48000); x.l = x.r = octave (x.l, 48000, 300);
            const auto y = run<A> (s, 48000, x, 256); auto band = [&] (double fq) { const auto b = octave (y.l, 48000, fq); double e = 0; for (size_t i = 96000; i < b.size(); ++i) e += (double) b[i] * b[i]; return e; };
            g[k++] = db ((band (600) + band (1200) + band (2400)) / band (300));
        }
        check (g[1] > g[0] + 3 && g[2] > g[1], "Ambient: SHIMMER adds octaves above", f ("%.0f / %.0f / %.0f dB re the played band at 0 / 50 / 100 %%", g[0], g[1], g[2]));
    }
    // ---- what the reverbs must not do, as far as they can be measured
    // Reflections: a real room turns dense after about sqrt (volume in m3) ms (Polack): 100 ms for a 10 000 m3 hall, 224 ms
    // for a 50 000 m3 cathedral, the largest this unit claims to be. Whether drums sound metallic: listening.
    for (float size : { 0.f, 60.f, 100.f })
    {
        auto s = wet<S>(); s[space::pSize] = size; s[space::pPreDelay] = 0; const double c = wobbleCents<S> (s), d = denseMs<S> (s);
        check (c < 5, "Space must not wobble in pitch: a held note spreads less than 5 cents", f ("SIZE %.0f %%: %.1f cents", size, c));
        check (d < 224, "Space must not sound metallic: reflections as dense as noise no later than in a cathedral (224 ms)", f ("SIZE %.0f %%: %.0f ms", size, d));
    }
    for (float t : { 9.f, 60.f }) for (float tone : { 0.f, 55.f })
    {
        auto s = wet<A>(); s[ambient::pDecay] = t; s[ambient::pTone] = tone; const auto y = run<A> (s, 48000, impulse ((size_t) (48000 * (t * 0.75 + 1))), 256);
        const double lo = rt60 (y, 48000, 100), mid = rt60 (y, 48000, 1000);
        check (lo > 0 && lo < mid, "Ambient must not drone: bass dies away before the middle", f ("DECAY %.0f s, TONE %.0f %%: 100 Hz x%.2f", t, tone, lo / mid));
    }
    std::printf ("%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
