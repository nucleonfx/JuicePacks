// delay_test.cpp - the Delay unit (Cherry Echo; JUCE-free): panel values in, sound out, through rack::UnitRunner as the plugin runs it.
// References: the offline reference (tests/ref/delay_offline.cpp, compiled in here and run on the same input), the numbers of
// the specification written out again, the analytic filter responses. Keypad, LCD and table: tests/unit_test.cpp.
// Build: g++ -std=c++17 -O2 -ISource -Itests tests/delay_test.cpp -o delay_test && ./delay_test   (writes two small files while it runs)
#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS 1
#endif
#include "delay/DelayModule.h"
#include "rack/UnitRunner.h"
#include "test_signals.h"
#include "denormals.h"
#include <cstdlib>
#include <map>
#define main offlineMain
#include "ref/delay_offline.cpp"
#undef main
#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <string>
using gs::V; using gs::lin; using gs::db; using gs::peak;
using M = delay::Module;
using Runner = rack::UnitRunner<M>;

static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}
static std::string f (const char* fmt, double a, double b = 0, double c = 0, double d = 0) { char s[240]; std::snprintf (s, sizeof s, fmt, a, b, c, d); return s; }

struct Set { float v[7]; bool byp = false; double bpm = 0; };          // mix, time, sync, feedback, tone, mode, duck
static Set with (float mix, float ms, float fb, float tone, int mode = 1, bool duck = false) { return { { mix / 100.f, ms, 0.f, fb, tone, (float) (mode - 1), duck ? 1.f : 0.f } }; }
static Set note (float mix, int sync, double bpm, float fb, float tone, int mode = 1) { Set s = with (mix, 500, fb, tone, mode); s.v[2] = (float) sync; s.bpm = bpm; return s; }
struct Out { V l, r; };
using Move = std::function<void (Set&, size_t)>;
static Out run (Set s, double fs, V l, V r, int block = 64, const Move& move = {}, int in = 2, int out = 2, double* tail = nullptr)
{
    auto u = std::make_unique<Runner>(); u->prepare (fs, block, s.v, s.byp);
    for (size_t i = 0; i < l.size(); i += (size_t) block)
    {
        if (move) move (s, i);
        u->setTempo (s.bpm);
        u->process (l.data() + i, out == 2 ? r.data() + i : nullptr, in, (int) std::min ((size_t) block, l.size() - i), s.v, s.byp);
    }
    if (tail != nullptr) *tail = u->tailSeconds();
    return { std::move (l), std::move (r) };
}
static double worst (const V& a, const V& b, size_t from = 0, size_t to = (size_t) -1) { double w = 0; for (size_t i = from; i < std::min (to, a.size()); ++i) w = std::max (w, std::fabs ((double) a[i] - b[i])); return w; }
static double rms (const V& x, size_t a, size_t b) { return std::sqrt (gs::energy (x, a, b) / (double) (std::min (b, x.size()) - a)); }
static V click (size_t n, float level = 0.4f) { V x (n, 0.f); x[0] = level; return x; }
static long first (const V& x, size_t from) { for (size_t i = from; i < x.size(); ++i) if (std::fabs (x[i]) > 1e-9f) return (long) i; return -1; }
static V sine (double fs, double seconds, double hz, double level) { V x ((size_t) (fs * seconds)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (level * std::sin (2 * gs::kPi * hz * (double) i / fs)); return x; }
// a short riff: low and high plucked notes, left and right different
static void riff (double fs, double seconds, double peakDb, V& l, V& r)
{
    const size_t n = (size_t) (fs * seconds); l.assign (n, 0.f); r.assign (n, 0.f);
    const double notes[] = { 82.4, 164.8, 659.3, 110, 880, 98, 392, 82.4 };
    for (int i = 0; (double) i * .3 < seconds - .5; ++i) { const V p = gs::pluck (fs, 1.2, notes[i % 8], 1.5, -6, .28 + .3 * (i % 3)); gs::add (l, p, (size_t) (i * .3 * fs)); gs::add (r, p, (size_t) ((i * .3 + .002) * fs), .7); }
    const double g = lin (peakDb) / std::max (peak (l), peak (r)); for (auto* x : { &l, &r }) for (auto& v : *x) v = (float) (v * g);
}
static Out offline (double fs, const V& l, const V& r, double ms, double fb, double tone, int mode, bool duck, double mix)
{
    V x (l.size() * 2); for (size_t i = 0; i < l.size(); ++i) { x[2 * i] = l[i]; x[2 * i + 1] = r[i]; }
    const char* in = "delay_test_in.tmp"; const char* out = "delay_test_out.tmp";
    FILE* h = std::fopen (in, "wb"); std::fwrite (x.data(), 4, x.size(), h); std::fclose (h);
    std::vector<std::string> a { "offline", in, out, f ("fs=%.17g", fs), f ("time=%.17g", ms), f ("feedback=%.17g", fb), f ("tone=%.17g", tone), f ("mode=%g", mode), f ("duck=%g", duck), f ("mix=%.17g", mix) };
    std::vector<char*> p; for (auto& s : a) p.push_back (&s[0]);
    offlineMain ((int) p.size(), p.data());
    h = std::fopen (out, "rb"); const size_t got = std::fread (x.data(), 4, x.size(), h); std::fclose (h); std::remove (in); std::remove (out);
    Out o; for (size_t i = 0; i < got / 2; ++i) { o.l.push_back (x[2 * i]); o.r.push_back (x[2 * i + 1]); } return o;
}
static double gainAt (const V& x, double fs, double hz, size_t a, size_t b)      // amplitude of one frequency in a stretch (rectangular window)
{
    std::complex<double> z; for (size_t i = a; i < b; ++i) z += (double) x[i] * std::polar (1.0, -2 * gs::kPi * hz * (double) i / fs); return std::abs (z);
}
// what a click sounds like: energy above about 5 kHz (three one-pole high-passes), peak
static double sharpest (const V& x, double fs, size_t a, size_t b)
{
    double s[3] {}, p = 0; const double k = 1 - std::exp (-2 * gs::kPi * 5000 / fs);
    for (size_t i = a > 2000 ? a - 2000 : 0; i < b; ++i) { double v = x[i]; for (auto& q : s) { q += k * (v - q); v -= q; } if (i >= a) p = std::max (p, std::fabs (v)); }
    return p;
}

int main()
{
    flushDenormals();
    const double fs = 48000; V l, r;

    // ==== 1. the approved sound: engine = offline reference, at steady settings
    {
        double plain = 0, ducked = 0; int n = 0; std::string where, whereD; riff (fs, 4, -14, l, r);
        for (int mode : { 1, 2, 3, 4 }) for (float tone : { 0.f, 10.f, 22.f, 30.f, 50.f, 70.f, 100.f }) for (bool duck : { false, true })
        {
            const float fb = tone < 25 ? 60.f : 35.f, mix = mode == 2 ? 70.f : 20.f, ms = mode == 3 ? 211.f : 500.f; ++n;
            const auto a = run (with (mix, ms, fb, tone, mode, duck), fs, l, r), b = offline (fs, l, r, ms, fb, tone, mode, duck, mix);
            const double w = db (std::max (worst (a.l, b.l), worst (a.r, b.r))); auto& t = duck ? ducked : plain;
            if (t > -1e-9 || w > t) { t = w; (duck ? whereD : where) = f (" (mode %g, TONE %g)", mode, tone); }
        }
        check (plain < -100, f ("engine = offline reference, %g cases without ducking: largest difference %.1f dBFS", n / 2, plain) + where);
        check (ducked < -55, f ("with ducking (decided 3000 times a second instead of at every sample): %.1f dBFS", ducked) + whereD);
        plain = 0; where.clear();
        for (double q : { 44100.0, 88200.0, 96000.0, 192000.0 }) for (float tone : { 5.f, 40.f, 100.f })
        {
            riff (q, 2, -14, l, r); const auto a = run (with (50, 333, 50, tone, 3), q, l, r), b = offline (q, l, r, 333, 50, tone, 3, false, 50);
            const double w = db (std::max (worst (a.l, b.l), worst (a.r, b.r))); if (plain > -1e-9 || w > plain) { plain = w; where = f (" (%g Hz, TONE %g)", q, tone); }
        }
        check (plain < -100, f ("the same at 44.1, 88.2, 96 and 192 kHz: %.1f dBFS", plain) + where);
    }

    // ==== 2. time, to the sample. The first sound after a click; own numbers for the note values
    {
        std::string bad; int n = 0;
        for (double q : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (float ms : { 20.f, 21.f, 137.f, 500.f, 1999.f, 2000.f }) for (int mode : { 1, 2, 3, 4 })
        {
            const auto a = run (with (100, ms, 0, 100, mode), q, click ((size_t) (q * ms * .001 * 2.2) + 99), click ((size_t) (q * ms * .001 * 2.2) + 99)); ++n;
            const long wl = std::lround (q * ms / 1000), wr = mode == 3 ? std::lround (q * ms / 1000 * (1 + std::sqrt (5.0)) / 2) : mode == 4 ? std::lround (q * ms / 1000 * .75) : mode == 2 ? -1 : wl;
            if (first (a.l, 0) != wl || first (a.r, 0) != wr) bad += f (" [%g Hz %g ms mode %g: %g", q, ms, mode, (double) first (a.l, 0)) + f (" / %g]", (double) first (a.r, 0));
        }
        check (bad.empty(), f ("%g cases: the first repeat comes on the exact sample, left and right, 20 to 2000 ms (GOLDEN to 3236), 44.1-192 kHz", n), bad.substr (0, 200));
        // ping-pong: 1, 3, 5 left and 2, 4, 6 right, from a sound on the right only
        const auto p = run (with (100, 100, 50, 100, 2), fs, V (40000, 0.f), click (40000)); bool ok = true;
        for (int k = 1; k <= 6; ++k) { const V& on = k % 2 ? p.l : p.r; const V& off = k % 2 ? p.r : p.l; const size_t at = (size_t) (4800 * k); ok = ok && peak (on, at, at + 200) > 1e-3 && peak (off, at - 30, at + 200) < .02 * peak (on, at, at + 200); }
        check (ok, "PING-PONG: repeats 1, 3, 5 left, 2, 4, 6 right, also for a sound that is only on the right");
        const double beats[9] = { 0, .25, 1 / 3., .5, 2 / 3., .75, 1, 1.5, 2 }; bad.clear(); n = 0;
        for (double bpm : { 40.0, 61.5, 90.0, 120.0, 133.33, 174.0, 240.0, 999.0 }) for (int sync = 1; sync < 9; ++sync)
        {
            double ms = 60000 / bpm * beats[sync]; if (ms > 2000) ms /= 2; if (ms < 20) ms *= 2; ++n;
            const auto a = run (note (100, sync, bpm, 0, 100), fs, click (100000), click (100000)); if (first (a.l, 0) != std::lround (ms * 48)) bad += f (" [%g BPM, value %g: %g, expected %g]", bpm, sync, (double) first (a.l, 0), (double) std::lround (ms * 48));
        }
        check (bad.empty(), f ("%g note values at 40 to 999 BPM: exact; 1/2 at 40 BPM is halved to fit, 1/16 at 999 BPM doubled", n), bad.substr (0, 200));
        check (first (run (note (100, 5, 0, 0, 100), fs, click (60000), click (60000)).l, 0) == 24000, "no tempo ever received: the stored time (500 ms)");
        check (delaydsp::gapMs (8, 500, 20) == 1500 && delaydsp::gapMs (8, 500, 10) == 1500 && delaydsp::gapMs (8, 500, 30) == 2000 && delaydsp::gapMs (6, 500, 30) == 2000, "very slow tempos: halved until at most 2000 ms, exactly 2000 stays");
    }

    // ==== 3. levels and filters against the formulas
    {
        // 500 Hz bursts, TONE 100: each repeat = feedback x one more pass through both filters
        const auto pass = [] (double hz, double hc, double lc) { const double k = std::tan (gs::kPi * hz / 48000) / std::tan (gs::kPi * hc / 48000), m = std::tan (gs::kPi * hz / 48000) / std::tan (gs::kPi * lc / 48000); return 1 / std::sqrt (1 + k * k * k * k) * m / std::sqrt (1 + m * m); };
        const double h = pass (500, 8000, 100); V b (480000, 0.f); for (int i = 0; i < 4800; ++i) b[(size_t) i] = (float) (.3 * std::sin (2 * gs::kPi * 500 * i / fs) * std::pow (std::sin (gs::kPi * i / 4800), 2)); double w = 0; std::string d;
        for (float fb : { 0.f, 35.f, 70.f, 90.f })
        {
            const auto a = run (with (100, 500, fb, 100), fs, b, b); const double in = gainAt (b, fs, 500, 0, 9600);
            for (int k = 1; k <= 6; ++k) { const double got = gainAt (a.l, fs, 500, (size_t) (24000 * k), (size_t) (24000 * k + 9600)) / in, want = std::pow (fb / 100, k - 1) * std::pow (h, k); if (fb == 0 && k > 1) w = std::max (w, got > 1e-6 ? 99. : 0.); else w = std::max (w, std::fabs (db (got / want))); }
            const double n3 = db (gainAt (a.l, fs, 500, 72000, 81600) / in); if (fb == 35.f) d = f ("third repeat at 35 %%: %.1f dB", n3);
        }
        check (w < .02, f ("repeat levels at FEEDBACK 0, 35, 70, 90 %% within %.3f dB of the formula", w), d);
        // GOLDEN and DOTTED: both sides lose the same number of dB per second
        for (int mode : { 3, 4 })
        {
            const auto a = run (with (100, 300, 60, 100, mode), fs, b, b); const double tl = 300, tr = mode == 3 ? 300 * 1.6180339887 : 225;
            const auto rate = [&] (const V& x, double ms) { const size_t p1 = (size_t) std::lround (ms * 48), p5 = (size_t) std::lround (ms * 48 * 5); return (db (gainAt (x, fs, 500, p5, p5 + 4800)) - db (gainAt (x, fs, 500, p1, p1 + 4800)) - 4 * db (h)) / (4 * ms / 1000); };
            const double longer = std::max (tl, tr), want = db (.6) / (longer / 1000), rl = rate (a.l, tl), rr = rate (a.r, tr);
            check (std::fabs (rl - want) < .1 && std::fabs (rr - want) < .1, f (mode == 3 ? "GOLDEN: left %.2f, right %.2f dB per second (longer side: %.2f), gone at the same moment" : "DOTTED: left %.2f, right %.2f dB per second (longer side: %.2f), gone at the same moment", rl, rr, want));
        }
        // the first repeat of a click = the response of high cut and low cut; the specified corner frequencies
        w = 0; for (auto q : { std::pair<float, double> { 100.f, 8000 }, { 80.f, 4854 }, { 70.f, 3862 }, { 50.f, 2516 }, { 30.f, 1737 } })
        {
            const double t = std::pow (q.first / 100, 1.357), lc = 150 * std::pow (100 / 150., t); const auto a = run (with (100, 500, 0, q.first), fs, click (72000), click (72000));
            for (double hz : { 60., 150., 500., 1000., 2000., 4000., 7000. }) { static const double mk[] = { 0, .30, .40, .60, .70, 1 }, md[] = { 3, 3, 2.3, 1, .6, 0 }; double m = 0; const double tn = q.first / 100; for (int i = 0; i < 5; ++i) if (tn >= mk[i] - 1e-6 && tn <= mk[i + 1] + 1e-6) m = md[i] + (md[i + 1] - md[i]) * (tn - mk[i]) / (mk[i + 1] - mk[i]);
                w = std::max (w, std::fabs (db (gainAt (a.l, fs, hz, 23900, 72000) / .4 / pass (hz, q.second, lc)) - m)); }
        }
        check (w < .1, f ("TONE 30 to 100: high cut 1.7, 2.5, 3.9, 4.9, 8 kHz, low cut and loudness make-up within %.3f dB of the formula, 60 Hz to 7 kHz", w));
        // waver: pitch swing of a steady 1 kHz tone, from its phase
        std::string got; bool ok = true; const V tone = sine (fs, 8, 1000, .2);
        for (auto q : { std::pair<float, double> { 0.f, 36 }, { 15.f, 27 }, { 30.f, 18 }, { 50.f, 9 }, { 70.f, 4.5 }, { 75.f, 0 }, { 100.f, 0 } })
        {
            const auto a = run (with (100, 100, 0, q.first), fs, tone, tone); double top = 0, last = 0; const size_t win = 480;
            for (size_t i = 24000; i + win < tone.size(); i += 96)
            {
                std::complex<double> z; for (size_t j = 0; j < win; ++j) z += (double) a.l[i + j] * std::polar (1 - std::cos (2 * gs::kPi * (double) j / win), -2 * gs::kPi * 1000 * (double) (i + j) / fs);
                const double ph = std::arg (z); if (i > 24000) { double dp = ph - last; dp -= 2 * gs::kPi * std::round (dp / (2 * gs::kPi)); top = std::max (top, std::fabs (dp / (2 * gs::kPi) / 96 * fs / 1000)); } last = ph;
            }
            const double c = 1200 * std::log2 (1 + top); got += f (" %.1f", c); ok = ok && std::fabs (c - q.second) < .05 * q.second + .02;
        }
        check (ok, "waver, largest swing in cents at TONE 0, 15, 30, 50, 70, 75, 100:" + got + " (wanted: 36, 27, 18, 9, 5, 0, 0)");
        // dirt: the same for soft and loud playing, about 4 % at TONE 0, none from 30 on
        const auto grit = [&] (float t, double level)      // harmonics 2 to 5 against the note, waver included (+-25 Hz around each)
        {
            const auto a = run (with (100, 100, 0, t), fs, sine (fs, 6, 300, level), sine (fs, 6, 300, level)); const size_t len = 96000;
            std::vector<double> window (len); for (size_t i = 0; i < len; ++i) window[i] = .5 - .5 * std::cos (2 * gs::kPi * (double) i / (double) len);
            const auto band = [&] (double c)
            {
                double e = 0;
                for (double q = c - 25; q <= c + 25; q += .5)
                {
                    std::complex<double> z, turn (1, 0); const auto step = std::polar (1.0, -2 * gs::kPi * q / fs);
                    for (size_t i = 0; i < len; ++i) { z += window[i] * a.l[96000 + i] * turn; turn *= step; }
                    e += std::norm (z);
                }
                return e;
            };
            double hs = 0; for (int k = 2; k <= 5; ++k) hs += band (300. * k);
            return 100 * std::sqrt (hs / band (300));
        };
        const double g0 = grit (0, .2), gs0 = grit (0, .004), g30 = grit (30, .2);
        check (g0 > 2.5 && g0 < 6 && std::fabs (gs0 - g0) < .1 && g30 < .01, f ("dirt on a single note: %.2f %% loud, %.2f %% 34 dB softer; %.4f %% at TONE 30", g0, gs0, g30));
    }

    // ==== 4. it can never run away
    {
        double steep = 0, most = 0, off = 0, e = .1;
        for (double a : { .01, .2, .72 }) for (double y = -2; y < 2; y += 1e-4) { const double tb = std::tanh (.1 * a / .72), z = delaydsp::dirtShape (y, e, a, tb), z1 = delaydsp::dirtShape (y + 1e-4, e, a, tb); steep = std::max (steep, std::fabs (z1 - z) / 1e-4); most = std::max (most, std::fabs (z) - std::fabs (y));
            off = std::max (off, std::fabs (z - (std::tanh (a * y / e + .1 * a / .72) - tb) * e / a)); }
        check (steep < 1.0005 && most < 1e-9 && off < 2e-5, f ("dirt: slope at most %.5f, never louder than its input, within %.1e of the tanh formula", steep, off));
        steep = 0; bool exact = true; for (double x = -4; x < 4; x += 1e-4) { const double y = delaydsp::ceiling (x); steep = std::max (steep, std::fabs (delaydsp::ceiling (x + 1e-4) - y) / 1e-4); exact = exact && (std::fabs (x) > .5 || y == x) && std::fabs (y) < 1; }
        check (exact && steep < 1.0001 && delaydsp::ceiling (std::nan ("")) == 0 && delaydsp::ceiling (std::numeric_limits<double>::infinity()) == 0, f ("ceiling: exact below -6 dBFS, below 0 dBFS always, slope at most %.5f, NaN and infinity become silence", steep));
        std::string bad; double loudest = 0;
        V x = gs::hiss (192000, -6, 9), y = gs::hiss (192000, -6, 10); x.resize (816000); y.resize (816000);      // 4 s, then 13 s of silence
        for (int mode : { 1, 2, 3, 4 }) for (float tone : { 0.f, 20.f, 60.f, 100.f }) for (float ms : { 20.f, 333.f })
        {
            const auto a = run (with (100, ms, 90, tone, mode), fs, x, y); loudest = std::max ({ loudest, peak (a.l), peak (a.r) }); double before = 1e9;
            for (int s = 5; s < 16; s += 3) { const double now = std::max (rms (a.l, (size_t) (s * fs), (size_t) ((s + 2) * fs)), rms (a.r, (size_t) (s * fs), (size_t) ((s + 2) * fs))); if (! (now < before * .75 || now < 1e-9)) bad += f (" [mode %g TONE %g %g ms after %g s]", mode, tone, ms, s); before = now; }
        }
        check (bad.empty(), f ("FEEDBACK 90, loud noise, then silence: the level falls in all 32 cases (loudest peak %.2f)", loudest), bad.substr (0, 200));
        // a held note that piles up, and an input far above full scale: held near 0 dBFS (the filters behind the ceiling can lift the peaks of a rounded wave a little)
        const V held = sine (fs, 20, 220, .7), hot = sine (fs, 4, 220, 8); const auto a = run (with (100, 1000 / 220.f * 22, 90, 100), fs, held, held), c = run (with (100, 100, 90, 100), fs, hot, hot);
        check (peak (a.l) < 1.25 && peak (a.l) > .8 && peak (c.l, 9600) < 1.8, f ("a held note at FEEDBACK 90 levels out at %.2f, an input of +18 dBFS gives repeats of %.2f", peak (a.l), peak (c.l, 9600)));
        // settings thrown around at every block at 90 %: finite, bounded, and it still dies away
        std::mt19937 g (4); const auto u = [&g] { return (float) ((double) g() / 4294967296.0); }; x = gs::hiss (480000, -12, 3); x.resize (960000); y = x;
        const auto z = run (with (100, 300, 90, 0), fs, x, y, 64, [&] (Set& s, size_t) { s.v[1] = 20 + 300 * u(); s.v[4] = 100 * u(); s.v[5] = std::floor (4 * u()); s.v[6] = std::floor (2 * u()); s.v[2] = std::floor (9 * u()); s.bpm = 60 + 200 * u(); });
        check (peak (z.l) < 2.2 && rms (z.l, 900000, 960000) < 1e-3 * rms (z.l, 400000, 480000), f ("every setting jumping at every block, FEEDBACK 90: peak %.2f, 10 s after the last sound %.0f dB down", peak (z.l), db (rms (z.l, 900000, 960000) / rms (z.l, 400000, 480000))));
        V nan = click (96000); nan[4000] = std::nanf (""); nan[4001] = std::numeric_limits<float>::infinity(); const auto q = run (with (50, 100, 60, 30, 2, true), fs, nan, nan); bool fin = true; for (size_t i = 4002; i < q.l.size(); ++i) fin = fin && std::isfinite (q.l[i]) && std::isfinite (q.r[i]);
        check (fin && peak (q.l, 4800, 5200) > .01, "one broken sample (NaN, infinity) in the input: gone after that sample, the delay goes on");
    }

    // ==== 5. block sizes, channels
    {
        riff (fs, 3, -10, l, r); bool same = true; int n = 0;
        for (int mode : { 1, 2, 3, 4 }) for (float tone : { 5.f, 70.f }) { const Set s = with (40, 250, 50, tone, mode, mode != 1); const auto a = run (s, fs, l, r, 512); for (int block : { 1, 7, 64, 333 }) { const auto b = run (s, fs, l, r, block); same = same && a.l == b.l && a.r == b.r; ++n; } }
        check (same, f ("blocks 1, 7, 64, 333 = 512, bit for bit (%g cases, ducking included)", n));
        const Set s = with (40, 250, 50, 40, 2); const auto a = run (s, fs, l, l), b = run (s, fs, l, V (l.size(), 9.f), 64, {}, 1, 2), c = run (s, fs, l, {}, 64, {}, 1, 1); bool avg = true; for (size_t i = 0; i < l.size(); ++i) avg = avg && std::fabs (c.l[i] - .5f * (a.l[i] + a.r[i])) < 1e-6f;
        check (a.l == b.l && a.r == b.r && a.l != a.r, "mono in, stereo out: as the same sound on both sides; the modes work"); check (avg, "mono out: the average of both sides");
        bool fine = true; for (double q : { 44100., 96000., 192000. }) for (int block : { 1, 7, 64 }) { riff (q, 1, -6, l, r); const auto o = run (with (50, 120, 70, 0, 3, true), q, l, r, block); const double p = std::max (peak (o.l), peak (o.r)); fine = fine && std::isfinite (p) && p > .3 && p < 2; }
        check (fine, "44.1-192 kHz with blocks 1, 7, 64: sane level");
        const auto dry = run (with (0, 250, 60, 40), fs, l, r); check (dry.l == l && dry.r == r, "Mix 0 %: the input, bit for bit");
        const V steady = sine (fs, 1, 300, .25); bool law = true; for (float m : { 10.f, 50.f, 60.f, 75.f, 100.f }) { const double g = peak (run (with (m, 2000, 0, 100), fs, steady, steady).l, 24000) / .25; law = law && std::fabs (g - std::min (1., 2. * (1 - m / 100))) < 2e-3; }
        check (law, "Mix: own sound at full level up to halfway, half at 75 %, gone at 100 %");
    }

    // ==== 6. changes while playing: TIME, tempo, MODE, everything else
    {
        // a new TIME from sample 48000 on: the repeats of a click that comes after it, on the exact sample, and the sound settles within 30 ms
        V x (150000, 0.f); x[60000] = .4f; const Move toTwo = [] (Set& s, size_t i) { if (i >= 48000) s.v[1] = 200; };
        const auto a = run (with (100, 500, 0, 100), fs, x, x, 64, toTwo); check (first (a.l, 0) == 60000 + 9600, "TIME 500 to 200 ms while playing: the next note comes back after exactly 200 ms");
        const Move tempo = [] (Set& s, size_t i) { s.bpm = i < 48000 ? 120 : i < 96000 ? 150 : 0; }; V y (200000, 0.f); y[110000] = .4f;
        const auto b = run (note (100, 6, 120, 0, 100), fs, y, y, 64, tempo); check (first (b.l, 0) == 110000 + 19200, "tempo 120 to 150, then the host stops telling: 1/4 = 400 ms, the last tempo stays");
        // no pitch sweep and no click: a tone through each change stays that tone. Compared with an ordinary moment before the change
        const V tone = sine (fs, 4, 440, .3); std::string bad; double top = 0;
        const std::pair<const char*, Move> changes[] = {
            { "TIME", [] (Set& s, size_t i) { if (i >= 96000) s.v[1] = 303; } }, { "tempo", [] (Set& s, size_t i) { s.v[2] = 6; s.bpm = i >= 96000 ? 131 : 120; } }, { "MODE 2", [] (Set& s, size_t i) { if (i >= 96000) s.v[5] = 1; } },
            { "MODE 3", [] (Set& s, size_t i) { if (i >= 96000) s.v[5] = 2; } }, { "MODE 4", [] (Set& s, size_t i) { if (i >= 96000) s.v[5] = 3; } }, { "FEEDBACK", [] (Set& s, size_t i) { if (i >= 96000) s.v[3] = 90; } },
            { "TONE 0", [] (Set& s, size_t i) { if (i >= 96000) s.v[4] = 0; } }, { "TONE 100", [] (Set& s, size_t i) { if (i >= 96000) s.v[4] = 100; } }, { "Mix", [] (Set& s, size_t i) { if (i >= 96000) s.v[0] = .1f; } },
            { "ducking on", [] (Set& s, size_t i) { if (i >= 96000) s.v[6] = 1; } }, { "ducking off", [] (Set& s, size_t i) { s.v[6] = i < 96000 ? 1.f : 0.f; } }, { "bypass", [] (Set& s, size_t i) { s.byp = i >= 96000 && i < 120000; } },
            { "tempo ramp", [] (Set& s, size_t i) { s.v[2] = 6; s.bpm = 120 + (double) i / 4800; } }, { "TIME drawn in the DAW", [] (Set& s, size_t i) { s.v[1] = 500 - 300 * std::min (1.f, (float) i / 150000.f); } } };
        for (auto& c : changes) for (float t : { 20.f, 70.f }) { const auto o = run (with (60, 500, 40, t), fs, tone, tone, 64, c.second); const double q = db (std::max (sharpest (o.l, fs, 95000, 170000), sharpest (o.r, fs, 95000, 170000))); if (q > top || top == 0) top = q; if (q > -52) bad += std::string (" ") + c.first + f (" %.0f", q); }
        const V jump = [&] { V j = tone; for (size_t i = 100000; i < j.size(); ++i) j[i] = -j[i] * .5f; return j; }(); const double plant = db (sharpest (jump, fs, 95000, 170000));
        check (bad.empty() && plant > -30, f ("no clicks in 28 changes on a steady tone: sharpest %.0f dBFS (a real jump measures %.0f)", top, plant), bad);
        // pitch during a TIME change: 30 ms, then nothing left of the old place. Beyond the fade: identical to having had the new time all along
        const auto late = run (with (100, 300, 0, 100), fs, tone, tone, 64, [] (Set& s, size_t i) { if (i >= 96000) s.v[1] = 203; }), always = run (with (100, 203, 0, 100), fs, tone, tone);
        size_t until = 96000; for (size_t i = 96000; i < 190000; ++i) if (std::fabs (late.l[i] - always.l[i]) > 1e-4f) until = i;
        check (until > 96900 && until < 96000 + 1440 + 16 + 200, f ("crossfade: %.1f ms after a TIME change it is the new time and nothing else", (double) (until - 96000) / 48));
        // a note value is set: delay.time does nothing
        riff (fs, 2, -10, l, r); const auto n1 = run (note (40, 3, 140, 50, 50), fs, l, r), n2 = run (note (40, 3, 140, 50, 50), fs, l, r, 64, [] (Set& s, size_t i) { s.v[1] = 20 + (float) (i % 1900); });
        check (n1.l == n2.l && n1.r == n2.r, "while a note value is set, automation of delay.time does nothing, bit for bit");
    }

    // ==== 7. bypass
    {
        riff (fs, 6, -14, l, r); std::string bad; const size_t at = 96000, back = 192000;
        for (float mix : { 20.f, 100.f }) for (int mode : { 1, 2 })
        {
            V sl = l, sr = r; for (size_t i = at; i < sl.size(); ++i) { const float g = (float) std::max (0., 1 - (double) (i - at + 1) / 480); sl[i] *= g; sr[i] *= g; }      // the same playing, stopped at the switch
            const Set s = with (mix, 400, 60, 50, mode); const auto a = run (s, fs, l, r, 64, [&] (Set& q, size_t i) { q.byp = i >= at && i < back; }), b = run (s, fs, sl, sr); double w = 0;
            for (size_t i = at + 2400; i < back; ++i) w = std::max ({ w, std::fabs ((double) a.l[i] - l[i] - b.l[i]), std::fabs ((double) a.r[i] - r[i] - b.r[i]) });
            if (w > 1e-5) bad += f (" [Mix %g mode %g: %.1e]", mix, mode, w);
        }
        check (bad.empty(), "bypass on: repeats ring out at the same level, new playing is dry and adds no repeats (Mix 20 and 100, NORMAL and PING-PONG)", bad);
        V x (300000, 0.f); x[100000] = .5f; x[250000] = .25f; const auto c = run (with (50, 500, 80, 100), fs, x, x, 64, [] (Set& s, size_t i) { s.byp = i >= 48000 && i < 110016; });
        check (first (c.l, 100001) == 250000 && first (c.l, 250001) == 274000, "nothing played during bypass comes back after it; new playing repeats again");
        Set s = with (100, 200, 60, 0, 3, true); s.byp = true; const auto d = run (s, fs, l, r); check (d.l == l && d.r == r, "loaded while bypassed: output = input, bit for bit, also at Mix 100 %");
    }

    // ==== 8. ducking: the wanted numbers
    {
        const auto play = [&] (double hz, double every, double level) { V x ((size_t) (fs * 5), 0.f); for (double t = 0; t < 4.9; t += every) gs::add (x, gs::pluck (fs, std::min (4., 5 - t), hz, 3, level, every * .96), (size_t) (t * fs)); return x; };
        const auto depth = [&] (const V& x, double a, double b) { const auto on = run (with (100, 90, 0, 100, 1, true), fs, x, x), no = run (with (100, 90, 0, 100, 1, false), fs, x, x); return -db (rms (on.l, (size_t) (a * fs), (size_t) (b * fs)) / rms (no.l, (size_t) (a * fs), (size_t) (b * fs))); };
        const double low = depth (play (82.4, .25, -12), 2, 4), quiet = depth (play (82.4, .25, -32), 2, 4), high = depth (play (880, .25, -12), 2, 4);
        check (low > 13 && low < 16.5 && std::fabs (quiet - low) < 1 && high > 1 && high < 4, f ("ducking: low riff %.1f dB, the same 20 dB softer %.1f dB, high playing %.1f dB (wanted: 16, 16, 2)", low, quiet, high));
        V x = gs::pluck (fs, 5, 82.4, 12, -12); const double early = depth (x, .2, .5), late = depth (x, 2.2, 3); check (early > 10 && late < early * .3, f ("a held low note: %.1f dB at first, %.1f dB after 2.2 s: its repeats come back", early, late));
        V amped = gs::amp (gs::pluck (fs, 5, 82.4, 12, -12), fs, 45, -12); const double ea = depth (amped, .2, .5), la = depth (amped, 2.2, 3); check (la < ea * .4 && ea > 6, f ("the same behind a high-gain amp: %.1f, then %.1f dB", ea, la));
    }

    // ==== 9. tail and latency as told to the host
    {
        const auto told = [&] (Set s) { double t = 0; run (s, fs, V (64, 0.f), V (64, 0.f), 64, {}, 2, 2, &t); return t; };
        const double start = told (with (20, 500, 35, 70)); check (start > 4.9 && start < 5.9, f ("tail at the start values %.2f s (wanted: about 5)", start));
        V b (480000, 0.f); for (int i = 0; i < 4800; ++i) b[(size_t) i] = (float) (.5 * std::sin (2 * gs::kPi * 700 * i / fs)); std::string d; bool ok = true;
        for (int mode : { 1, 2, 3, 4 }) { const Set s = with (100, 300, 50, 100, mode); const auto a = run (s, fs, b, b); const size_t end = 4800 + (size_t) (told (s) * fs); const double p = db (std::max (peak (a.l, end), peak (a.r, end)) / std::max (peak (a.l), peak (a.r))); ok = ok && p < -90; d += f (" %.0f", p); }
        check (ok, "what is left after the tail, in dB, modes 1 to 4:" + d);
        check (told (with (20, 300, 0, 70)) == .3 && told (with (20, 2000, 90, 70, 3)) == 120 && std::fabs (told (with (20, 300, 0, 70, 3)) - .4854) < 1e-3, "tail: one repeat at FEEDBACK 0, never more than 120 s, GOLDEN counts the longer side");
        Runner u; check (u.latencySamples() == 0, "latency 0");
    }

    // ==== 10. cost
    {
        riff (fs, 6, -12, l, r);
        const auto cost = [&] (Set s, const char* name) { auto u = std::make_unique<Runner>(); u->prepare (fs, 128, s.v, false); double best = 1e9; for (int k = 0; k < 5; ++k) { V a = l, b = r; const auto t = std::chrono::steady_clock::now(); for (size_t i = 0; i + 128 <= a.size(); i += 128) { u->setTempo (120); u->process (a.data() + i, b.data() + i, 2, 128, s.v, false); } best = std::min (best, std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t).count() / (double) a.size()); } std::printf ("CPU %s: %.0f ns per stereo frame, %.2f %% of a core at 48 kHz\n", name, best, best * 48000 / 1e7); };
        cost (with (20, 500, 35, 70), "start values"); cost (with (20, 500, 35, 100, 2), "TONE 100"); cost (with (20, 500, 60, 0, 3, true), "TONE 0, GOLDEN, ducking");
    }
    std::printf ("%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
