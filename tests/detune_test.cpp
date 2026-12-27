// detune_test.cpp - detune engine tests against independent references.
// g++ -std=c++17 -O2 -I../Source/dsp detune_test.cpp -o detune_test && ./detune_test
#include "DetuneEngine.h"
#include "detune/DetunePresets.h"
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

using namespace detunedsp;
static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = "")
{
    if (ok) ++passed; else { ++failed; std::printf ("FAIL  %s  %s\n", name.c_str(), detail.c_str()); }
}
static std::string fmt (const char* f, double a, double b = 0) { char s[200]; std::snprintf (s, sizeof s, f, a, b); return s; }

// ---- references ---------------------------------------------------------------------------------------------------
// Median over 50 ms frames of the zero-crossing frequency (linear interpolation of each crossing). The median ignores
// the few frames that fall in a splice crossfade, so this measures the pitch the ear follows, not the comb of splice lines.
static double medianZcFreq (const std::vector<float>& x, size_t start, double fs)
{
    std::vector<double> t; for (size_t i = start + 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0) t.push_back ((double) (i - 1) + x[i - 1] / (x[i - 1] - x[i]));
    std::vector<double> f; const double frame = 0.05 * fs;
    for (size_t a = 0; a < t.size();) { size_t b = a; while (b + 1 < t.size() && t[b + 1] - t[a] < frame) ++b;
        if (b > a) f.push_back ((double) (b - a) * fs / (t[b] - t[a]));
        a = b + 1; }
    std::sort (f.begin(), f.end()); return f.empty() ? 0 : f[f.size() / 2];
}
static double rmsDb (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return 10 * std::log10 (s / (double) (b - a) + 1e-30);
}
// 4th-order Butterworth high-pass as two cascaded biquads (RBJ formulas) - independent of engine code.
static std::vector<float> highpass (const std::vector<float>& x, double fc, double fs)
{
    std::vector<double> y (x.begin(), x.end());
    for (double Q : { 0.5411961, 1.3065630 })
    {
        const double w0 = 2 * kPi * fc / fs, al = std::sin (w0) / (2 * Q), cw = std::cos (w0), a0 = 1 + al;
        const double b0 = (1 + cw) / 2 / a0, b1 = -(1 + cw) / a0, b2 = b0, a1 = -2 * cw / a0, a2 = (1 - al) / a0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : y) { const double o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = v; y2 = y1; y1 = o; v = o; }
    }
    return std::vector<float> (y.begin(), y.end());
}
static double hfDb (const std::vector<float>& x, size_t a, size_t b, double fc, double fs) { return rmsDb (highpass (x, fc, fs), a, b); }
static std::vector<float> sine (double f, double fs, size_t n, float amp = 0.5f)
{
    std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = amp * (float) std::sin (2 * kPi * f * (double) i / fs); return x;
}
static std::vector<float> pink (size_t n, unsigned seed = 1)   // Paul Kellet's refined pink filter on white noise
{
    std::mt19937 g (seed); std::normal_distribution<float> d (0, 1);
    std::vector<float> x (n); float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for (auto& v : x) { const float w = d (g);
        b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f; b2 = 0.96900f * b2 + w * 0.1538520f;
        b3 = 0.86650f * b3 + w * 0.3104856f; b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
        v = 0.05f * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f); b6 = w * 0.115926f; }
    return x;
}
static std::vector<float> plucks (double fs, size_t n)   // Karplus-Strong plucks, deterministic
{
    std::vector<float> x (n, 0.f); std::mt19937 g (7); std::uniform_real_distribution<float> u (-1, 1);
    const double notes[] = { 82.41, 110.0, 146.8, 196.0, 246.9, 329.6 };
    for (int k = 0; k < 6; ++k)
    {
        const size_t start = (size_t) (k * 0.4 * fs); const int L = (int) (fs / notes[k]);
        std::vector<float> d (L); for (auto& v : d) v = 0.3f * u (g);
        for (size_t i = start, j = 0; i < n; ++i, ++j) { const int a = (int) (j % L), b = (int) ((j + 1) % L);
            const float o = d[a]; d[a] = 0.996f * 0.5f * (d[a] + d[b]); x[i] += o; }
    }
    return x;
}
struct Out { std::vector<float> l, r; };
static Out run (const Params& p, const std::vector<float>& inL, const std::vector<float>& inR, double fs, int block = 256)
{
    Engine e; e.setParams (p); e.prepare (fs);
    Out o; o.l.resize (inL.size()); o.r.resize (inL.size());
    for (size_t i = 0; i < inL.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, inL.size() - i);
        e.process (inL.data() + i, inR.data() + i, o.l.data() + i, o.r.data() + i, n);
    }
    return o;
}
static Params wetOnly()
{
    Params p; p[pMix] = 1.f; p[pLowCut] = 20.f; p[pTone] = 16000.f; p[pFeedback] = 0.f; return p;
}

int main()
{
    // 1. parameter table sanity
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& t = paramInfo (i);
        check (t.def >= t.min && t.def <= t.max && t.min < t.max, std::string ("param range ") + t.id);
    }

    // 2. pitch accuracy. (a) 440 Hz: with a 50 ms window both taps (25 ms apart) and every splice jump are whole cycles
    //    apart, so the output must be exactly f * 2^(cents/1200). (b) 450 Hz: taps out of phase; a splicing shifter then lands on the
    //    nearest line of a comb spaced at the splice rate |1-r|*fs/W, so the error must stay within half that spacing.
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double f : { 440.0, 450.0 })
            for (float cents : { -50.f, -9.f, -1.f, 1.f, 9.f, 50.f })
            {
                auto x = sine (f, fs, (size_t) (fs * 6.0));
                Params p = wetOnly(); p[pPitchL] = cents; p[pPitchR] = -cents;
                auto o = run (p, x, x, fs);
                const double fl = medianZcFreq (o.l, (size_t) (fs * 0.5), fs), fr = medianZcFreq (o.r, (size_t) (fs * 0.5), fs);
                const double r = std::pow (2.0, cents / 1200.0), ideal = f * r;
                const double cyc = f * p.windowMs * 0.5e-3; const bool aligned = std::abs (cyc - std::round (cyc)) < 1e-9;
                const double tolHz = aligned ? f * (std::pow (2.0, 0.05 / 1200.0) - 1)
                                                  : 0.5 * std::abs (1 - r) / (p.windowMs * 1e-3) * 1.05 + f * (std::pow (2.0, 0.05 / 1200.0) - 1);
                const double idealR = f / r;
                check (std::abs (fl - ideal) <= tolHz && std::abs (fr - idealR) <= tolHz, "pitch " + fmt ("%.0f Hz rate, %.0f Hz in, ", fs, f) + fmt ("%+.0f ct", cents),
                       fmt ("L %+.3f R %+.3f ct", 1200 * std::log2 (fl / f), 1200 * std::log2 (fr / f)));
            }

    // 3. delay: at 0 cents an impulse comes out after 2 + Delay + Window/2 samples (one tap at full gain)
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (float dms : { 0.f, 12.f, 100.f })
        {
            Params p = wetOnly(); p[pPitchL] = p[pPitchR] = 0.f; p[pDelayL] = p[pDelayR] = dms;
            const size_t n = (size_t) (fs * 0.3); std::vector<float> x (n, 0.f); x[100] = 1.f;
            auto o = run (p, x, x, fs);
            size_t k = 0; for (size_t i = 0; i < n; ++i) if (std::abs (o.l[i]) > std::abs (o.l[k])) k = i;
            // plus the Tone filter's group delay: 2-pole Butterworth low-pass at 16 kHz, sqrt(2)/w0 at DC
            const double expect = 100 + 2 + dms * 1e-3 * fs + 0.5 * p.windowMs * 1e-3 * fs + std::sqrt (2.0) / (2 * kPi * 16000.0) * fs;
            check (std::abs ((double) k - expect) <= 1.0, "delay " + fmt ("%.0f Hz, %.0f ms", fs, dms), fmt ("peak at %.0f, expected %.1f", (double) k, expect));
        }

    // 4. splices are click-free: energy above 4 kHz on a 220 Hz sine at the fastest splice rate (+-50 ct)
    {
        const double fs = 48000; auto x = sine (220, fs, (size_t) (fs * 4));
        Params p = wetOnly(); p[pPitchL] = 50.f; p[pPitchR] = -50.f;
        auto o = run (p, x, x, fs);
        const double tot = rmsDb (o.l, 24000, o.l.size()), hl = hfDb (o.l, 24000, o.l.size(), 4000, fs) - tot,
                     hr = hfDb (o.r, 24000, o.r.size(), 4000, fs) - tot;
        check (hl < -80 && hr < -80, "splice clicks above 4 kHz", fmt ("L %.1f dB, R %.1f dB re signal", hl, hr));
        std::printf ("info  splice HF residue: L %.1f dB, R %.1f dB re signal\n", hl, hr);
    }

    // 5. mix keeps level (mix law alone, Low Cut at 20 Hz): pink noise, default voices; mix 0 / 0.5 / 1 within 1 dB
    {
        const double fs = 48000; auto x = highpass (pink ((size_t) (fs * 6)), 40.0, fs);   // no content the Low Cut would remove
        double lv[3]; int k = 0;
        for (float m : { 0.f, 0.5f, 1.f }) { Params p; p[pLowCut] = 20.f; p[pMix] = m; auto o = run (p, x, x, fs);
            lv[k++] = 0.5 * (rmsDb (o.l, 48000, o.l.size()) + rmsDb (o.r, 48000, o.r.size())); }
        check (std::abs (lv[1] - lv[0]) < 1.0 && std::abs (lv[2] - lv[0]) < 1.0, "mix level",
               fmt ("mix .5: %+.2f dB, ", lv[1] - lv[0]) + fmt ("mix 1: %+.2f dB", lv[2] - lv[0]));
        std::printf ("info  pink-noise level vs dry: mix 0.5 %+.2f dB, mix 1 %+.2f dB\n", lv[1] - lv[0], lv[2] - lv[0]);
    }

    // 6. mix 0 passes the dry signal bit for bit (stereo input kept)
    {
        const double fs = 48000; auto a = pink (48000, 2), b = pink (48000, 3);
        Params p; p[pMix] = 0.f; auto o = run (p, a, b, fs);
        bool same = true; for (size_t i = 0; i < a.size(); ++i) same &= (o.l[i] == a[i] && o.r[i] == b[i]);
        check (same, "mix 0 is bit-exact dry");
    }

    // 7. silence in, silence out (exact zeros), every setting extreme
    {
        std::vector<float> z (48000, 0.f); Params p; p[pFeedback] = kMaxFeedback; p[pMix] = 1; p[pPitchL] = 50; p[pPitchR] = -50;
        auto o = run (p, z, z, 48000); bool zero = true; for (size_t i = 0; i < z.size(); ++i) zero &= (o.l[i] == 0.f && o.r[i] == 0.f);
        check (zero, "silence stays silent");
    }

    // 8. stability: max feedback, +12 dB input, full-scale noise, extreme pitch and Low Cut: finite and bounded
    for (float lc : { 20.f, 400.f })
        for (float c : { 50.f, 0.f, -50.f })
        {
            std::mt19937 g (5); std::uniform_real_distribution<float> u (-1, 1);
            std::vector<float> x (96000); for (auto& v : x) v = u (g);
            Params p; p[pLowCut] = lc; p[pFeedback] = kMaxFeedback; p[pInput] = 12.f; p[pMix] = 1.f; p[pPitchL] = c; p[pPitchR] = -c; p[pDelayL] = 0; p[pDelayR] = 0;
            auto o = run (p, x, x, 48000); float mx = 0; bool fin = true;
            for (size_t i = 0; i < x.size(); ++i) { fin &= std::isfinite (o.l[i]) && std::isfinite (o.r[i]); mx = std::max ({ mx, std::abs (o.l[i]), std::abs (o.r[i]) }); }
            check (fin && mx < 16.f, "stability " + fmt ("low cut %.0f Hz, %+.0f ct", lc, c), fmt ("max %.2f", mx));
        }

    // 9. feedback decays: impulse with max feedback is 60 dB down after 3 s
    {
        const double fs = 48000; std::vector<float> x ((size_t) (fs * 4), 0.f); x[10] = 0.5f;
        Params p = wetOnly(); p[pFeedback] = kMaxFeedback; auto o = run (p, x, x, fs);
        float peak = 0, tail = 0; for (size_t i = 0; i < x.size(); ++i) { peak = std::max (peak, std::abs (o.l[i])); if (i > 3 * fs) tail = std::max (tail, std::abs (o.l[i])); }
        check (20 * std::log10 (tail / peak + 1e-30) < -60, "feedback decays", fmt ("tail %.1f dB", 20 * std::log10 (tail / peak + 1e-30)));
    }

    // 10. block-size independence: blocks of 1, 7, 64, 4096 give identical output
    {
        const double fs = 48000; auto x = plucks (fs, (size_t) (fs * 3));
        Params p; p[pFeedback] = 0.3f; auto ref = run (p, x, x, fs, 64);
        for (int b : { 1, 7, 4096 }) { auto o = run (p, x, x, fs, b); bool same = o.l == ref.l && o.r == ref.r;
            check (same, "block size " + std::to_string (b) + " identical to 64"); }
    }

    // 11. Low Cut follows the analytic 2nd-order Butterworth high-pass |H|^2 = x^4 / (1 + x^4), x = f / fc,
    //     measured on steady sines at 0 ct (pure delay), relative to 2 kHz; every sample rate
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (float fc : { 20.f, 120.f, 400.f })
        {
            auto level = [&] (double f) { auto x = sine (f, fs, (size_t) (fs * 1.5)); Params p = wetOnly(); p[pPitchL] = p[pPitchR] = 0.f; p[pLowCut] = fc;
                                          auto o = run (p, x, x, fs); return rmsDb (o.l, (size_t) (fs * 1.0), o.l.size()); };
            const double ref = level (2000.0); double worst = 0;
            for (double f : { 0.25 * fc, 0.5 * fc, (double) fc, 2.0 * fc })
            {
                if (f < 10) continue;
                const double x = f / fc, expect = 10 * std::log10 (std::pow (x, 4) / (1 + std::pow (x, 4)))
                                                 - 10 * std::log10 (std::pow (2000.0 / fc, 4) / (1 + std::pow (2000.0 / fc, 4)));
                worst = std::max (worst, std::abs ((level (f) - ref) - expect));
            }
            check (worst < 0.3, "low cut " + fmt ("%.0f Hz rate, fc %.0f Hz", fs, fc), fmt ("worst error %.2f dB", worst));
        }

    // 13. Low Cut / Tone glide (automation): a step moves the filter over ~30 ms in log frequency, not in one jump, and the
    //     result does not depend on the host block size (the change lands on a block boundary common to both runs)
    {
        const double fs = 48000; auto x = pink ((size_t) (fs * 1.0), 3);
        auto stepRun = [&] (int block, float lcAfter, float toneAfter, bool step)
        {
            Engine e; Params p = wetOnly(); p[pPitchL] = p[pPitchR] = 0.f; p[pLowCut] = 20.f; p[pTone] = 16000.f;
            if (! step) { p[pLowCut] = lcAfter; p[pTone] = toneAfter; }
            e.setParams (p); e.prepare (fs);
            Out o; o.l.resize (x.size()); o.r.resize (x.size());
            for (size_t i = 0; i < x.size(); i += (size_t) block)
            {
                if (step && i == 8192) { p[pLowCut] = lcAfter; p[pTone] = toneAfter; e.setParams (p); }
                const int n = (int) std::min ((size_t) block, x.size() - i);
                e.process (x.data() + i, x.data() + i, o.l.data() + i, o.r.data() + i, n);
            }
            return o;
        };
        const auto a = stepRun (64, 400.f, 2000.f, true), b = stepRun (4096, 400.f, 2000.f, true), ref = stepRun (64, 400.f, 2000.f, false);
        check (a.l == b.l && a.r == b.r, "filter glide: block 4096 identical to 64 across a step");
        auto diffDb = [&] (size_t s0, size_t s1) { std::vector<float> d (s1 - s0); for (size_t i = s0; i < s1; ++i) d[i - s0] = a.l[i] - ref.l[i];
                                                   return rmsDb (d, 0, d.size()) - rmsDb (ref.l, s0, s1); };
        // Tone 16 kHz -> 2 kHz: 1-5 ms after the step a glide is still near 13 kHz, so content above 6 kHz stays far above
        // the 2 kHz target's (an instant jump would match the target within ~0.3 ms)
        const size_t e0 = 8192 + 48, e1 = 8192 + 240;
        const double hfExcess = hfDb (a.l, e0, e1, 6000, fs) - hfDb (ref.l, e0, e1, 6000, fs);
        const double late = diffDb (8192 + (size_t) (0.3 * fs), 8192 + (size_t) (0.4 * fs));
        check (hfExcess > 10.0 && late < -60.0, "filter glide: still moving 1-5 ms after a step, settled after 300 ms",
               fmt ("HF above 6 kHz %+.1f dB vs target early; diff to target %.1f dB late", hfExcess, late));
        std::printf ("info  filter glide: HF excess %+.1f dB at 1-5 ms, residual %.1f dB at 300-400 ms\n", hfExcess, late);
    }

    // 14. factory presets: names unique and short enough, values inside the table's ranges, start-up preset = defaults
    {
        bool ok = true, unique = true;
        for (const auto& fp : factoryPresets())
        {
            ok = ok && std::string (fp.name).size() <= 15 && findPreset (fp.name) >= 0;
            int same = 0; for (const auto& q : factoryPresets()) same += std::string (q.name) == fp.name;
            unique = unique && same == 1;
            for (const auto& v : fp.values)
            {
                int idx = -1; for (int i = 0; i < kNumParams; ++i) if (std::string (v.id) == paramInfo (i).id) idx = i;
                ok = ok && idx >= 0 && paramInfo (idx).inPresets && v.value >= paramInfo (idx).min && v.value <= paramInfo (idx).max;
            }
        }
        check (ok && unique, "presets: unique names <= 15 chars, known preset IDs, values in range");
        const int s = findPreset (startupPresetName());
        bool def = s >= 0;
        if (def) { const Params p = presetParams (factoryPresets()[(size_t) s]), d; for (int i = 0; i < kNumParams; ++i) def = def && p[i] == d[i]; }
        check (def, "start-up preset equals the parameter defaults");
        bool stable = true;
        for (const auto& fp : factoryPresets()) { auto x = plucks (48000, 48000 * 3); auto o = run (presetParams (fp), x, x, 48000);
            for (float v : o.l) stable = stable && std::isfinite (v) && std::abs (v) < 4.f; }
        check (stable, "every preset stable and bounded on plucks");
    }

    // 15. window parameter: at 0 cents the full-gain tap sits at W/2, so an impulse comes out W/2 + delay later
    //     (plus the interpolator's 2 samples); a switch while playing fades the wet path, no step, no chirp
    {
        const double fs = 48000; bool ok = true; std::string det;
        for (float wms : { 20.f, 50.f, 100.f })
        {
            Engine e; Params p = wetOnly(); p[pPitchL] = p[pPitchR] = 0.f; p[pDelayL] = 3.f; p[pDelayR] = 3.f;
            p[pLowCut] = 20.f; p[pTone] = 16000.f; p.windowMs = wms;
            e.setParams (p); e.prepare (fs);
            std::vector<float> x (24000, 0.f), l (24000), r (24000); x[100] = 1.f;
            e.process (x.data(), x.data(), l.data(), r.data(), 24000);
            size_t pk = 0; for (size_t i = 0; i < l.size(); ++i) if (std::abs (l[i]) > std::abs (l[pk])) pk = i;
            const double expect = 100 + 2 + (wms / 2 + 3) * fs * 1e-3;
            ok = ok && std::abs ((double) pk - expect) <= 3.0;
            det += fmt ("W %.0f: peak %.0f ", wms, (double) pk) + fmt ("(expect %.0f)  ", expect);
        }
        check (ok, "window: impulse delay = W/2 + delay", det);

        std::vector<float> x ((size_t) fs * 2);                                   // steady sine: no steps of its own
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * (float) std::sin (2 * kPi * 220.0 * (double) i / fs);
        Engine e; Params p = wetOnly(); p.windowMs = 50.f; e.setParams (p); e.prepare (fs);
        std::vector<float> l (x.size()), r (x.size());
        float stepSwitch = 0, stepSteady = 0;
        for (size_t i = 0; i < x.size(); i += 64)
        {
            if (i == 48000) { p.windowMs = 20.f; e.setParams (p); }
            e.process (x.data() + i, x.data() + i, l.data() + i, r.data() + i, (int) std::min ((size_t) 64, x.size() - i));
        }
        for (size_t i = 1; i < x.size(); ++i)
        {
            const float d = std::abs (l[i] - l[i - 1]);
            if (i >= 48000 && i < 48000 + 2400) stepSwitch = std::max (stepSwitch, d); else if (i > 4800) stepSteady = std::max (stepSteady, d);
        }
        check (stepSwitch <= 1.05f * stepSteady && e.windowInUseMs() == 20.f, "window switch while playing: no step beyond normal, new window in use",
               fmt ("max step %.4f in the switch, %.4f elsewhere", stepSwitch, stepSteady));
    }

    // 12. CPU: default preset at 48 kHz
    {
        const double fs = 48000; auto x = plucks (fs, (size_t) (fs * 10)); Params p;
        Engine e; e.setParams (p); e.prepare (fs); std::vector<float> l (512), r (512);
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i + 512 <= x.size(); i += 512) e.process (x.data() + i, x.data() + i, l.data(), r.data(), 512);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double ns = s * 1e9 / (double) x.size();
        std::printf ("info  CPU: %.1f ns per stereo frame, %.2f %% of one core at 48 kHz\n", ns, ns * 48000 * 1e-9 * 100);
    }

    std::printf ("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
