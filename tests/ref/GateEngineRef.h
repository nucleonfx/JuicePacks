// GateEngineRef.h - FROZEN copy of Source/dsp/GateEngine.h accepted 2026-12-25. Namespace gatedspref. Do not edit; refreeze with tests/run_ref.sh --freeze.
//   Detector   listens to a signal and writes a gain curve (one gain per sample, 1 = open)
//   GainStage  multiplies a signal by that curve
// Engine (below) runs both on the same signal, or listens to its key (sidechain) input. They can also be used apart: listen to the clean guitar,
// turn down after the amp.
//
// Detector: high-pass (HUM CUT; Butterworth, 12 dB per octave; only in the detector, never in the sound), then the louder
// of left and right. Opens on a peak at the threshold. Stays open as long as peaks reach the threshold - 6 dB
// (hysteresis). Closes when none has done so for 12 ms (kWindowMs: bridges the gaps between the peaks of a low string)
// plus HOLD. So the time to react to a stop is the same after a loud and after a soft note.
// Gain: opens within 1 ms (straight line), closes in a straight line in dB: RANGE dB in RELEASE ms, and stays there.
// Everything is counted in samples, so the block size does not matter. No log, exp or pow per sample.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace gatedspref
{
constexpr double kHysteresisDb = 6.0, kOpenMs = 1.0, kWindowMs = 12.0;

struct Settings
{
    float thresholdDb = -60.f;      // peak level, dBFS
    bool  off = false;              // always open
    float holdMs = 30.f, releaseMs = 120.f, rangeDb = 60.f, humCutHz = 100.f;
    bool same (const Settings& o) const
    {
        const auto eq = [] (float a, float b) { return ! (a < b) && ! (b < a); };
        return off == o.off && eq (thresholdDb, o.thresholdDb) && eq (holdMs, o.holdMs) && eq (releaseMs, o.releaseMs)
               && eq (rangeDb, o.rangeDb) && eq (humCutHz, o.humCutHz);
    }
};

class Detector
{
public:
    void prepare (double sampleRate) { fs = sampleRate; update(); reset(); }

    // once per block; costs nothing when nothing changed. Never makes the gain jump: it moves on from where it is.
    void set (const Settings& n) { if (n.same (s)) return; s = n; update(); }

    // starts closed, or open when the gate is off
    void reset()
    {
        for (auto& c : hp) c = {};
        open = s.off; wait = 0; gain = open ? 1.0 : floorGain;
        openNow.store (open, std::memory_order_relaxed);
    }

    void process (const float* inL, const float* inR, float* gainOut, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double level = std::max (std::fabs (hp[0].tick (inL[i], *this)), std::fabs (hp[1].tick (inR[i], *this)));
            if (level >= openLevel) { open = true; wait = waitSamples; }
            else if (open)
            {
                if (level >= closeLevel) wait = waitSamples;
                else if (--wait <= 0) open = false;
            }
            if (open)                  { if (gain < 1.0) gain = std::min (1.0, gain + openStep); }
            else if (gain > floorGain) gain = std::max (floorGain, gain * closeFactor);
            else if (gain < floorGain) gain = std::min (floorGain, gain + openStep);       // RANGE made smaller while shut
            gainOut[i] = (float) gain;
        }
        for (auto& c : hp) if (! std::isfinite (c.a) || ! std::isfinite (c.b)) c = {};     // a broken input must not stick
        openNow.store (open, std::memory_order_relaxed);
    }

    // another signal follows: forget the old one in the high-pass, so that the jump between the two does not look like a
    // note. Gain, open state and hold go on from where they are: no click.
    void newSource() { for (auto& c : hp) c = {}; }

    // for the panel, from any thread: false from the moment the gate starts to close
    bool isOpen() const { return openNow.load (std::memory_order_relaxed); }

private:
    // state-variable high-pass (trapezoidal); double, because a 20 Hz filter at 192 kHz loses small steps in float
    struct HighPass
    {
        double a = 0, b = 0;
        double tick (double x, const Detector& d)
        {
            const double v3 = x - b, v1 = d.c1 * a + d.c2 * v3, v2 = b + d.c2 * a + d.c3 * v3;
            a = 2 * v1 - a; b = 2 * v2 - b;
            return x - kDamp * v1 - v2;
        }
    };
    static constexpr double kDamp = 1.4142135623730951;

    void update()
    {
        const auto lin = [] (double dB) { return std::pow (10.0, dB / 20.0); };
        const double g = std::tan (3.14159265358979323846 * std::min ((double) s.humCutHz, 0.45 * fs) / fs);
        c1 = 1.0 / (1.0 + g * (g + kDamp)); c2 = g * c1; c3 = g * c2;
        openLevel   = s.off ? 0.0 : lin (s.thresholdDb);          // 0: every sample opens it, silence too
        closeLevel  = s.off ? 0.0 : lin (s.thresholdDb - kHysteresisDb);
        waitSamples = std::max (1, (int) std::lround ((kWindowMs + s.holdMs) * 0.001 * fs));
        wait        = std::min (wait, waitSamples);               // a shorter HOLD counts at once
        floorGain   = lin (-s.rangeDb);
        openStep    = 1.0 / (kOpenMs * 0.001 * fs);
        closeFactor = lin (-s.rangeDb / (s.releaseMs * 0.001 * fs));
    }

    Settings s;
    double fs = 48000.0;
    HighPass hp[2];
    double c1 = 1, c2 = 0, c3 = 0, openLevel = 1, closeLevel = 1, floorGain = 0, openStep = 1, closeFactor = 1, gain = 0;
    int waitSamples = 1, wait = 0;
    bool open = false;
    std::atomic<bool> openNow { false };
};

struct GainStage
{
    // gain 1 passes the sample bit for bit
    static void process (const float* gain, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i) { outL[i] = inL[i] * gain[i]; outR[i] = inR[i] * gain[i]; }
    }
};

// Both parts together, in the shape the module contract asks for (Source/rack/UnitContract.h).
// With a key input (processKeyed): the detector listens to the main signal until the first key sample that is not zero, from
// that sample on to the key, until prepare() is called again. Reason: hosts keep a key bus switched on and fill it with zeros
// when nothing is connected, so "there is a key bus" says nothing.
struct Engine
{
    Detector detector;

    void prepare (double fs, int /*maxBlock*/) { detector.prepare (fs); onKey = false; }
    void set (const Settings& s) { detector.set (s); }
    void reset() { detector.reset(); }
    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            detector.process (inL + start, inR + start, curve, m);
            GainStage::process (curve, inL + start, inR + start, outL + start, outR + start, m);
        }
    }
    void processKeyed (const float* inL, const float* inR, const float* keyL, const float* keyR, float* outL, float* outR, int n)
    {
        for (int start = 0; start < n; start += kChunk)
        {
            const int m = std::min (kChunk, n - start);
            const float* l = inL + start; const float* r = inR + start; const float* kl = keyL + start; const float* kr = keyR + start;
            int at = 0;                                         // from this sample on the key counts
            if (! onKey)
            {
                while (at < m && ! isSignal (kl[at]) && ! isSignal (kr[at])) ++at;
                detector.process (l, r, curve, at);
                if (at < m) { onKey = true; detector.newSource(); }
            }
            detector.process (kl + at, kr + at, curve + at, m - at);
            GainStage::process (curve, l, r, outL + start, outR + start, m);
        }
    }
    bool listensToKey() const { return onKey; }     // audio thread and tests
    bool isOpen() const { return detector.isOpen(); }
    int latencySamples() const { return 0; }
    double tailSeconds() const { return 0.0; }      // silence in = silence out

private:
    static bool isSignal (float x) { const float a = std::fabs (x); return a > 0.f && a <= std::numeric_limits<float>::max(); }   // not zero, inf or NaN
    static constexpr int kChunk = 256;
    float curve[kChunk] {};
    bool onKey = false;
};
} // namespace gatedspref
