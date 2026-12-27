// DetuneEngineRef.h - FROZEN copy of Source/dsp/DetuneEngine.h accepted 2026-12-25. Namespace detunedspref. Do not edit; refreeze with tests/run_ref.sh --freeze.
// Header-only; builds and tests with plain g++ -std=c++17 -O2.
//
// Signal flow (per voice, L and R):
//   mono = (inL + inR) / 2 * inGain  ->  Low Cut (2-pole high-pass, wet path only)
//   voice in = mono + feedback * softclip(previous voice out)
//   rotating two-tap pitch shifter on a delay line: tap delay = 2 + Delay + W*q, q moves at (1 - ratio)/W per sample,
//   tap gains sin^2(pi q) and cos^2(pi q) (sum exactly 1), so each splice happens where that tap is silent.
//   Tone low-pass  ->  wet   (Low Cut and Tone frequencies glide in log frequency at control rate, ~30 ms)
//   out = dry * cos(mix*pi/2) + wet * sin(mix*pi/2), times outGain. Left voice -> left out, right voice -> right out.
//
// Control-rate work (pow, cos, tan, dB) runs every kTick samples, independent of host block size.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace detunedspref
{
constexpr int    kTick         = 16;      // control-rate interval in samples (fixed, block-size independent)
constexpr float  kMaxCents     = 50.f;
constexpr float  kMaxDelayMs   = 100.f;
constexpr float  kMaxWindowMs  = 100.f;
constexpr float  kMaxFeedback  = 0.70f;
constexpr double kPi           = 3.14159265358979323846;

// ---- Parameter table (single source for host params, presets and tests) -------------------------------------------
enum ParamId { pPitchL, pPitchR, pDelayL, pDelayR, pFeedback, pLowCut, pTone, pMix, pInput, pOutput, kNumParams };

struct ParamInfo { const char* id; const char* name; float min, max, def; const char* unit; bool inPresets; };

inline const ParamInfo& paramInfo (int i)
{
    static const ParamInfo t[kNumParams] = {
        { "pitchL",   "Pitch L",   -kMaxCents,  kMaxCents,   9.f,    "ct", true  },
        { "pitchR",   "Pitch R",   -kMaxCents,  kMaxCents,  -9.f,    "ct", true  },
        { "delayL",   "Delay L",    0.f,        kMaxDelayMs,  0.f,   "ms", true  },   // added to the window's W/2 (25 ms)
        { "delayR",   "Delay R",    0.f,        kMaxDelayMs, 10.f,   "ms", true  },
        { "feedback", "Feedback",   0.f,        kMaxFeedback, 0.f,   "",   true  },
        { "lowcut",   "Low Cut",    20.f,       400.f,     120.f,    "Hz", true  },
        { "tone",     "Tone",       2000.f,     16000.f,  12000.f,   "Hz", true  },
        { "mix",      "Mix",        0.f,        1.f,         0.40f,  "",   true  },
        { "input",    "Input",     -12.f,       12.f,        0.f,    "dB", false },
        { "output",   "Output",    -12.f,       12.f,        0.f,    "dB", false },
    };
    return t[i];
}

struct Params
{
    float v[kNumParams];
    float windowMs = 50.f;   // splice window, 20-100 ms. Mean delay W/2;
                             // 50 ms covers notes down to 40 Hz. A change switches under a 12 ms wet fade (no chirp).
    Params() { for (int i = 0; i < kNumParams; ++i) v[i] = paramInfo (i).def; }
    float& operator[] (int i) { return v[i]; }
    float  operator[] (int i) const { return v[i]; }
};

// ---- Small helpers --------------------------------------------------------------------------------------------------
// Pade approximant of tanh, exact at 0, monotonic, clamped to +-1 beyond |x| = 3.
inline float softclip (float x)
{
    x = std::clamp (x, -3.f, 3.f);
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

// 2-pole TPT state-variable low-pass (Q = 0.7071), coefficients set at control rate.
struct SvfLp
{
    float g = 0, k = 1.41421356f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double fc, double fs)
    {
        fc = std::min (fc, 0.45 * fs);
        g  = (float) std::tan (kPi * fc / fs);
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }
    float process (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2;
        return v2;
    }
};

// 2-pole TPT state-variable high-pass (Q = 0.7071), same structure.
struct SvfHp
{
    float g = 0, k = 1.41421356f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double fc, double fs)
    {
        fc = std::min (fc, 0.45 * fs);
        g  = (float) std::tan (kPi * fc / fs);
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }
    float process (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2;
        return v0 - k * v1 - v2;
    }
};

// sin^2(pi q) over q in [0,1], built once from the exact formula; linear interpolation with stored differences.
struct HannTable
{
    static constexpr int N = 4096;
    float y[N + 1], dy[N];
    HannTable()
    {
        for (int i = 0; i <= N; ++i) { const double s = std::sin (kPi * i / N); y[i] = (float) (s * s); }
        for (int i = 0; i < N; ++i) dy[i] = y[i + 1] - y[i];
    }
    float operator() (float q) const   // q in [0,1)
    {
        const float x = q * N; int i = (int) x; if (i >= N) i = N - 1;
        return y[i] + dy[i] * (x - (float) i);
    }
};
inline const HannTable& hann() { static const HannTable t; return t; }

// ---- One detune voice -----------------------------------------------------------------------------------------------
class Voice
{
public:
    void prepare (double fs)
    {
        const int need = (int) std::ceil ((kMaxDelayMs + kMaxWindowMs) * 1e-3 * fs) + 8;
        int size = 1; while (size < need) size <<= 1;
        buf.assign ((size_t) size, 0.f); mask = size - 1;
        reset();
    }
    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.f);
        w = 0; q = 0.5; last = 0.f;   // q = 0.5: at 0 cents one tap sits at full gain, the other silent
        delayS = delayTarget; winS = winTarget; dq = (double) step / (double) winS;
    }
    // Control rate. ratio = 2^(cents/1200). All in samples.
    void setTargets (double ratio, float delaySamples, float windowSamples)
    {
        delayTarget = delaySamples; winTarget = windowSamples; step = (float) (1.0 - ratio);
    }
    void snapWindow() { winS = winTarget; dq = (double) step / (double) winS; }   // only while the wet path is silent
    void tickSmooth (float coef)   // one-pole glide of delay and window, once per tick
    {
        delayS += coef * (delayTarget - delayS);
        winS   += coef * (winTarget - winS);
        dq = (double) step / (double) winS;   // phase step per sample, recomputed at control rate (no per-sample divide)
    }
    float process (float x, float fb)
    {
        buf[(size_t) w] = x + fb * softclip (last);
        // move q; dq per sample = (1 - ratio) / W
        q += dq;                                  // double: the step can be ~1e-7, below float resolution near 0.5
        if (q >= 1.0) q -= 1.0; else if (q < 0.0) q += 1.0;
        const float q1 = (float) q;
        float q2 = q1 + 0.5f; if (q2 >= 1.f) q2 -= 1.f;
       #ifdef DETUNEREF_PLANT_HARD_SPLICE   // test-only planted fault: switch taps instead of crossfading
        const float g1 = q1 < 0.5f ? 0.f : 1.f, g2 = 1.f - g1;
       #else
        const HannTable& h = hann();
        const float g1 = h (q1), g2 = h (q2);
       #endif
        const double base = 2.0 + (double) delayS;
        const float y = g1 * read (base + (double) winS * q) + g2 * read (base + (double) winS * (double) q2);
        w = (w + 1) & mask;
        last = y;
        return y;
    }
private:
    float read (double d) const   // 4-point cubic Hermite, d >= 2 samples behind the newest write
    {
        // split the delay into whole samples and a fraction, so precision does not depend on the buffer index
        const int    di = (int) d;                       // d > 0: truncation is floor
        const float  fr = (float) (d - (double) di);
        const int    i  = w - di - 1;                    // sample just older than the read point
        const float  f  = 1.f - fr;                      // position after x0, in (0, 1]
        const float xm1 = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)];
        const float x1  = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    std::vector<float> buf; int mask = 0, w = 0;
    double q = 0.5, dq = 0.0;
    float step = 0.f, last = 0.f;
    float delayS = 0, delayTarget = 0, winS = 1, winTarget = 1;
};

// ---- Engine ---------------------------------------------------------------------------------------------------------
class Engine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        hann();                                          // builds the table now, not during the first block of sound
        for (auto& v : voice) v.prepare (fs);
        smoothCoef = (float) (1.0 - std::exp (-kTick / (0.030 * fs)));   // ~30 ms glide for all controls
        duckStep   = (float) (1.0 / (0.012 * fs));                          // window switch: 12 ms fade out, 12 ms in (per sample)
        computeTargets();
        reset();
    }
    void reset()
    {
        for (auto& v : voice) v.reset();
        for (auto& f : tone) f.reset();
        lowCut.reset();
        tickCount = 0;
        winMsCur = winMsTarget; duck = 1.f; duckState = 0; computeTargets(); for (auto& v : voice) v.snapWindow();
        gDry = gDryT; gWet = gWetT; gIn = gInT; gOut = gOutT; fbS = fbT;
        lcLog = lcLogT; toneLog = toneLogT; applyFilters();
    }
    void setParams (const Params& p) { par = p; computeTargets(); }   // control rate: once per host block is fine

    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (tickCount == 0) tick();
            tickCount = (tickCount + 1) % kTick;

            const float dl = inL[i], dr = inR[i];
            const float mono = lowCut.process (0.5f * (dl + dr) * gIn);
            float wl = voice[0].process (mono, fbS);
            float wr = voice[1].process (mono, fbS);
            wl = tone[0].process (wl);
            wr = tone[1].process (wr);
            if (duckState != 0) { duckAdvance(); wl *= duck; wr *= duck; }   // only while the window switches (bit-neutral otherwise)

            outL[i] = (dl * gIn * gDry + wl * gWet) * gOut;
            outR[i] = (dr * gIn * gDry + wr * gWet) * gOut;
        }
    }

private:
    void computeTargets()
    {
        const double msToS = fs * 1e-3;
        winMsTarget = std::clamp (par.windowMs, 5.f, kMaxWindowMs);
        const float  win   = (float) (winMsCur * msToS);   // the window in use; a new one is taken over by tick()
        for (int c = 0; c < 2; ++c)
        {
            const float cents = std::clamp (par[c == 0 ? pPitchL : pPitchR], -kMaxCents, kMaxCents);
            const float dms   = std::clamp (par[c == 0 ? pDelayL : pDelayR], 0.f, kMaxDelayMs);
            voice[c].setTargets (std::pow (2.0, cents / 1200.0), (float) (dms * msToS), win);
        }
        const double mix = std::clamp (par[pMix], 0.f, 1.f);
        gDryT = (float) std::cos (mix * kPi * 0.5);
        gWetT = (float) (std::sin (mix * kPi * 0.5) * kWetMakeup);
        gInT  = (float) std::pow (10.0, par[pInput]  / 20.0);
        gOutT = (float) std::pow (10.0, par[pOutput] / 20.0);
        fbT   = std::clamp (par[pFeedback], 0.f, kMaxFeedback);
        // Low Cut and Tone glide in log frequency at control rate (tick), so automation does not step per host block
        lcLogT   = std::log ((double) std::clamp (par[pLowCut], 20.f, 400.f));
        toneLogT = std::log ((double) std::clamp (par[pTone], 2000.f, 16000.f));
    }
    void applyFilters()
    {
        for (auto& f : tone) f.set (std::exp (toneLog), fs);
        lowCut.set (std::exp (lcLog), fs);
    }
    // one-pole glide in the log domain; snaps when within 1e-6 (about 0.0001 %) and then stops costing anything
    static bool glide (double& v, double target, double coef)
    {
        if (v == target) return false;   // exact on purpose: the glide stops once it has snapped
        v += coef * (target - v);
        if (std::abs (target - v) < 1e-6) v = target;
        return true;
    }
    void duckAdvance()   // per sample while the window switches: fade out, take the new window while silent, fade in
    {
        if (duckState == 1 && (duck -= duckStep) <= 0.f)
        {
            duck = 0.f; winMsCur = winMsTarget; computeTargets();
            for (auto& v : voice) v.snapWindow();
            duckState = 2;
        }
        else if (duckState == 2 && (duck += duckStep) >= 1.f) { duck = 1.f; duckState = 0; }
    }
    void tick()
    {
        if (duckState == 0 && winMsTarget != winMsCur) duckState = 1;          // exact compare on purpose: a typed value changed
        for (auto& v : voice) v.tickSmooth (smoothCoef);
        gDry += smoothCoef * (gDryT - gDry);
        gWet += smoothCoef * (gWetT - gWet);
        gIn  += smoothCoef * (gInT - gIn);
        gOut += smoothCoef * (gOutT - gOut);
        fbS  += smoothCoef * (fbT - fbS);
        const bool a = glide (lcLog, lcLogT, smoothCoef);
        const bool b = glide (toneLog, toneLogT, smoothCoef);
        if (a || b) applyFilters();
    }

    // sin^2/cos^2 tap gains keep amplitude for correlated taps but lose power on uncorrelated material: mean of
    // sin^4 + cos^4 = 3/4, i.e. -1.25 dB. Measured on a guitar DI: -1.3 dB. Make-up = 1/sqrt(3/4).
    static constexpr double kWetMakeup = 1.1547005383792515;
    double fs = 44100.0;
    Params par;
    Voice voice[2];
    SvfLp tone[2];
    SvfHp lowCut;
    int tickCount = 0;
    float smoothCoef = 0.01f;
    float gDry = 1, gWet = 0, gIn = 1, gOut = 1, fbS = 0;
    double lcLog = std::log (120.0), lcLogT = std::log (120.0), toneLog = std::log (12000.0), toneLogT = std::log (12000.0);
    float gDryT = 1, gWetT = 0, gInT = 1, gOutT = 1, fbT = 0;
    float winMsCur = 50.f, winMsTarget = 50.f, duck = 1.f, duckStep = .03f;
    int duckState = 0;                                                         // 0 idle, 1 fading out, 2 fading in
public:
    float windowInUseMs() const { return winMsCur; }
};
} // namespace detunedspref
