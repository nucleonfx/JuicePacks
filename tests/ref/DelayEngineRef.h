// DelayEngineRef.h - FROZEN copy of Source/dsp/DelayEngine.h accepted 2026-12-25. Namespace delaydspref. Do not edit; refreeze with tests/run_ref.sh --freeze.
// needs: crossfades, bypass, a soft ceiling, moving settings.
//
// Per side:  line -> read at TIME (4-point, waver) -> high cut -> dirt -> low cut = the repeat you hear -> feedback -> soft ceiling -> line
// Every stage in that loop has a slope of at most 1 and the feedback is at most 90 %, so it can only lose level.
//
// Audio rate: reading, filters, dirt, feedback. Control rate (a tick of a third of a millisecond, counted in samples, so the block size
// does not matter): smoothing of every setting, the filter numbers while TONE moves, the ducking. No log, pow, exp, tan or sin
// per sample. Precision: float in the lines, double in the filters (100 Hz at 192 kHz) and the waver's phase.
#pragma once
#include "dsp/EffectTap.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

namespace delaydspref
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kGolden = 1.6180339887498949;             // MODE GOLDEN: right side = TIME x this
constexpr double kMinMs = 20.0, kMaxMs = 2000.0;           // TIME
constexpr double kFadeMs = 30.0;                           // any change of time: crossfade, no pitch sweep (estimate)
constexpr double kBypassMs = 10.0, kGlideMs = 12.0, kToneGlideMs = 40.0;
constexpr double kMaxTailSeconds = 120.0;
constexpr double kCeilingKnee = 0.5;                       // -6 dBFS: below it the ceiling does nothing

enum Mode { kNormal, kPingPong, kGoldenMode, kDotted };

// ---- note values, in the order of delay.sync: OFF, then from short to long
constexpr int kNumSyncs = 9;
inline double syncBeats (int sync)                         // length in quarter notes; 0 = OFF
{
    static const double b[kNumSyncs] = { 0.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0 };
    return b[std::clamp (sync, 0, kNumSyncs - 1)];
}

// The gap in ms: the set time, or the note value at this tempo. No tempo yet (0): the set time. Halved (or, above 750 BPM, doubled)
// until it fits. The panel and the engine both use this, so the display cannot disagree with the sound.
inline double gapMs (int sync, double setMs, double bpm)
{
    const double beats = syncBeats (sync);
    if (! (beats > 0.0) || ! (bpm > 0.0)) return std::clamp (setMs, kMinMs, kMaxMs);
    double ms = 60000.0 / bpm * beats;
    while (ms > kMaxMs + 1e-6) ms *= 0.5;
    while (ms < kMinMs - 1e-6) ms *= 2.0;
    return ms;
}

// ---- modes: how much longer the right side is; feedback belongs to the longer side, the shorter one gets more
inline double sideRatio (int mode) { return mode == kGoldenMode ? kGolden : mode == kDotted ? 0.75 : 1.0; }

struct Settings
{
    float mix = 0.2f;              // 0 to 1
    float timeMs = 500.f;
    int   sync = 6;                // index into the note values above
    float feedback = 0.35f;        // 0 to 0.9
    float tone = 0.7f;             // 0 to 1
    int   mode = kNormal;
    bool  duck = false;
    bool same (const Settings& o) const
    {
        const auto eq = [] (float a, float b) { return ! (a < b) && ! (b < a); };
        return eq (mix, o.mix) && eq (timeMs, o.timeMs) && eq (feedback, o.feedback) && eq (tone, o.tone) && sync == o.sync && mode == o.mode && duck == o.duck;
    }
};

// ---------------------------------------------------------------------------------------------------------------- building blocks
// A value that glides: one new target step per tick, a straight line in between. Stands still, exactly on its target, once arrived.
struct Glide
{
    double now = 0.0, next = 0.0, step = 0.0, target = 0.0;            // now -> next during this tick
    void snap (double v) { now = next = target = v; step = 0.0; }
    // once per tick; returns true while it moves
    bool tick (double k, double perSample, double close)
    {
        now = next;
        const double left = target - now;
        next = std::fabs (left) <= close ? target : now + k * left;
        step = (next - now) * perSample;
        return next < now || next > now;
    }
};

struct LowPass2                                            // Butterworth, 12 dB per octave (state-variable form: safe while it moves)
{
    double a = 0.0, b = 0.0;
    struct Numbers
    {
        double c1 = 1, c2 = 0, c3 = 0;
        void set (double hz, double fs)
        {
            const double g = std::tan (kPi * std::min (hz, 0.45 * fs) / fs);
            c1 = 1.0 / (1.0 + g * (g + 1.4142135623730951)); c2 = g * c1; c3 = g * c2;
        }
    };
    double tick (double x, const Numbers& n)
    {
        const double v3 = x - b, v1 = n.c1 * a + n.c2 * v3, v2 = b + n.c2 * a + n.c3 * v3;
        a = 2.0 * v1 - a; b = 2.0 * v2 - b;
        return v2;
    }
};

struct LowPass1                                            // 6 dB per octave; x - tick (x) is the matching high-pass
{
    double s = 0.0;
    static double number (double hz, double fs) { const double k = std::tan (kPi * std::min (hz, 0.45 * fs) / fs); return k / (1.0 + k); }
    double tick (double x, double g) { const double v = (x - s) * g, l = v + s; s = l + v; return l; }
};

// The delay line: a power of two long, the first few samples repeated behind the end, so a read of four never wraps.
class Line
{
public:
    void allocate (size_t samples) { size_t n = 16; while (n < samples) n *= 2; mask = n - 1; data.assign (n + kGuard, 0.f); at = 0; }
    void clear() { std::fill (data.begin(), data.end(), 0.f); at = 0; }
    void put (float x) { data[at] = x; if (at < kGuard) data[at + mask + 1] = x; at = (at + 1) & mask; }
    double whole (long d) const { return data[(at - (size_t) d) & mask]; }               // written d samples ago, d >= 1
    // between d and d + 1 samples ago; c: weights for d - 1, d, d + 1, d + 2
    double between (long d, const double (&c)[4]) const
    {
        const float* p = data.data() + ((at - (size_t) d - 2) & mask);
        return c[3] * p[0] + c[2] * p[1] + c[1] * p[2] + c[0] * p[3];
    }
private:
    static constexpr size_t kGuard = 4;
    std::vector<float> data; size_t mask = 0, at = 0;
};

inline void lagrange (double f, double (&c)[4])            // 4-point, 3rd order, 0 <= f < 1
{
    const double p = f + 1.0, m = f - 1.0, q = f - 2.0;
    c[0] = -f * m * q / 6.0; c[1] = p * m * q / 2.0; c[2] = -p * f * q / 2.0; c[3] = p * f * m / 6.0;
}

// Soft ceiling: exact below -6 dBFS, never reaches 0 dBFS, slope at most 1. A broken input (NaN, infinity) becomes silence, so it
// cannot go round and round.
inline double ceiling (double x)
{
    const double a = std::fabs (x);
    if (a <= kCeilingKnee) return x;
    if (! (a <= 1e9)) return 0.0;
    const double u = (a - kCeilingKnee) / (1.0 - kCeilingKnee), y = kCeilingKnee + (1.0 - kCeilingKnee) * u / std::sqrt (1.0 + u * u);
    return x < 0.0 ? -y : y;
}

// ---------------------------------------------------------------------------------------------------------------- TONE
struct ToneNumbers
{
    LowPass2::Numbers highCut;
    double lowCut = 0, dirtA = 0, dirtTb = 0, dirtCut = 0;       // dirt: drive, tanh (bias), one-pole high cut after it
    double slowDepth = 0, fastDepth = 0, slowSpeed = 0.35;       // waver: samples, samples, Hz
    double makeUp = 1;                                           // loudness of the repeats, outside the loop

    static double cents (double c) { return std::pow (2.0, c / 1200.0) - 1.0; }
    void set (double tone, double fs)
    {
        const double t = std::pow (tone, 1.357);
        highCut.set (1200.0 * std::pow (8000.0 / 1200.0, t), fs);
        lowCut = LowPass1::number (150.0 * std::pow (100.0 / 150.0, t), fs);
        const double dirt = std::max (0.0, 1.0 - tone / 0.3);
        dirtA = 0.72 * dirt; dirtTb = std::tanh (0.10 * dirt); dirtCut = LowPass1::number (3000.0 / std::max (dirt, 1e-3), fs);
        const double strength = zones (tone, 2, 1, .5, 0, .15, .40, .70);
        slowSpeed = 0.7 * zones (tone, 2, 1, .5, .5, .10, .30, .70);
        slowDepth = strength * cents (14) / (2 * kPi * slowSpeed) * fs;
        fastDepth = strength * cents (4)  / (2 * kPi * kFlutterHz) * fs;
        static const double at[] = { 0, .15, .3, .4, .6, .7, 1 }, dB[] = { 5.6, 4.3, 3, 2.3, 1, .6, 0 };
        double m = dB[6]; for (int i = 0; i < 6; ++i) if (tone < at[i + 1]) { m = dB[i] + (dB[i + 1] - dB[i]) * (tone - at[i]) / (at[i + 1] - at[i]); break; }
        makeUp = std::pow (10.0, m / 20.0);
    }
    static constexpr double kFlutterHz = 5.3;
private:
    static double zones (double tone, double z1, double z2, double z3, double z4, double m1, double m2, double m3)   // four values, glides 10 % wide around the marks
    {
        const auto g = [tone] (double mark) { return std::clamp ((tone - mark + .05) / .1, 0.0, 1.0); };
        return z1 + (z2 - z1) * g (m1) + (z3 - z2) * g (m2) + (z4 - z3) * g (m3);
    }
};

// Dirt: tanh with a little bias, its drive following the level, so soft and loud playing get the same. Same formula as the reference,
// (tanh (a y / e + bias) - tanh (bias)) e / a, rearranged so that it needs no tanh and stays exact when the drive goes to zero.
inline double dirtShape (double y, double e, double a, double tb)
{
    double u = a * y / e;
    if (u > 4.97 || u < -4.97) return ((u > 0 ? 1.0 : -1.0) * (1.0 - tb * tb) / (1.0 + (u > 0 ? tb : -tb))) * e / a;
    const double v = u * u, num = 135135.0 + v * (17325.0 + v * (378.0 + v)), den = 135135.0 + v * (62370.0 + v * (3150.0 + v * 28.0));   // tanh (u) = u num / den
    return y * (1.0 - tb * tb) * num / (den + tb * u * num);
}

// ---------------------------------------------------------------------------------------------------------------- ducking
// Follows the player: 16 dB on low playing, 2 dB on high playing, lets go on held notes. Listens to every sample, decides once per tick.
class Ducker
{
public:
    void prepare (double sampleRate, int tickSamples)
    {
        const auto pole = [&] (double seconds, double samples) { return 1.0 - std::exp (-samples / (seconds * sampleRate)); };
        const double n = tickSamples; tickSeconds = n / sampleRate;
        pa = pole (.03, 1); ha = pole (.008, 1);
        up = pole (.1, n); down = pole (.05, n); idle = pole (.5, n); attack = pole (.02, n); release = pole (.2, n);
        low.set (250, sampleRate); high = LowPass1::number (1500, sampleRate);
        stepTicks = std::max (1, (int) std::lround (.004 / tickSeconds)); stepSeconds = stepTicks * tickSeconds;
        reset();
    }
    void reset()
    {
        for (auto& f : lp) f = {};
        for (auto& f : hp) f = {};
        for (auto& r : ring) r = -120;
        pe = pl = key = s = 0; he = 1e-12; ref = -45; hmax = -120; since = 0; held = 1; count = 0; pos = 0;
    }
    void listen (double q)                                 // (left + right) / 2 of the player's own sound
    {
        if (! (std::fabs (q) <= 1e6)) q = 0;
        const double lo = lp[1].tick (lp[0].tick (q, low), low);
        pe += pa * (q * q - pe); pl += pa * (lo * lo - pl);
        double h = q - hp[0].tick (q, high); h -= hp[1].tick (h, high); he += ha * (h * h - he);
    }
    double tick (bool on)                                  // the new gain for the repeats
    {
        const double level = 10 * std::log10 (pe + 1e-12), share = 10 * std::log10 (pl + 1e-14) - level;
        if (level > std::max (-55.0, ref - 24)) { const double k = std::clamp ((share + 18) / 10, 0.0, 1.0); key += (k > key ? up : down) * (k - key); }
        else key += idle * (.3 - key);                     // silence: back to neutral
        ref = std::max ({ ref - 3.0 * tickSeconds, level, -45.0 });         // the player's own recent level, falls 3 dB per second
        const double playing = std::clamp ((level - ref + 18) / 12, 0.0, 1.0) * std::clamp ((level + 60) / 10, 0.0, 1.0);
        if (count++ % stepTicks == 0)                      // a new pick attack: above 1.5 kHz 6 dB up within 80 ms (also behind a high-gain amp)
        {
            const double e = 10 * std::log10 (he + 1e-12), least = std::min (e, *std::min_element (ring, ring + kRing));
            ring[pos] = e; pos = (pos + 1) % kRing; hmax = std::max (hmax - 3.0 * stepSeconds, e);
            since = (e - least > 6 && e > hmax - 25) ? 0 : since + stepSeconds;
            held = 1 - .85 * std::clamp ((since - .6) / 1.0, 0.0, 1.0);
            count = 1;
        }
        const double target = on ? playing * held * (2 + (16 - 2) * key) : 0;
        s += (target - s) * (target > s ? attack : release);
        if (! on && s < 1e-3) s = 0;
        return s > 0 ? std::pow (10.0, -s / 20) : 1.0;
    }
    bool resting() const { return ! (s > 0); }
private:
    static constexpr int kRing = 20;                       // 80 ms of steps
    LowPass2 lp[2]; LowPass1 hp[2]; LowPass2::Numbers low; double high = 0;
    double pa = 0, ha = 0, up = 0, down = 0, idle = 0, attack = 0, release = 0, tickSeconds = 0, stepSeconds = 0;
    double pe = 0, pl = 0, he = 1e-12, key = 0, s = 0, ref = -45, hmax = -120, since = 0, held = 1, ring[kRing] {};
    int stepTicks = 12, count = 0, pos = 0;
};

// ---------------------------------------------------------------------------------------------------------------- the unit
class Engine
{
public:
    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = sampleRate;
        tickSamples = std::max (1, (int) std::lround (fs / 3000.0)); perSample = 1.0 / tickSamples;
        const auto pole = [this] (double ms) { return 1.0 - std::exp (-tickSamples / (ms * 0.001 * fs)); };
        glideK = pole (kGlideMs / 3); toneK = pole (kToneGlideMs / 3);           // about 95 % of the way in that time
        riseK = 1.0 - std::exp (-1.0 / (0.010 * fs)); fallK = 1.0 - std::exp (-1.0 / (0.300 * fs));      // dirt: level follower
        fadeSamples = std::max (1, (int) std::lround (kFadeMs * 0.001 * fs)); bypassStep = 1.0 / (kBypassMs * 0.001 * fs);
        const auto longest = (size_t) std::ceil ((kMaxMs * kGolden + 10.0) * 0.001 * fs) + 8;
        for (auto& l : line) l.allocate (longest);
        ducker.prepare (fs, tickSamples); updateTail();
        fastTurn.set (2 * kPi * ToneNumbers::kFlutterHz / fs);
        reset();
    }

    void reset()
    {
        for (int k = 0; k < 2; ++k) { line[k].clear(); high[k] = {}; low[k] = {}; post[k] = {}; follow[k] = 0; }
        ducker.reset(); slowOsc = {}; fastOsc = {}; ticksLeft = 0; fadeLeft = 0; fresh = true;
    }

    // once per block (cheap when nothing changed)
    void set (const Settings& n) { if (n.same (s)) return; s = n; updateTail(); changed = true; }
    void setTempo (double newBpm)                                                          // 0 = not known: keep the last one
    {
        if (! (newBpm > 0.0) || ! (newBpm < bpm || newBpm > bpm)) return;
        bpm = newBpm; updateTail(); changed = true;
    }
    // own bypass (contract option): nothing new goes into the line, the repeats ring out, new playing passes dry
    void setBypassed (bool b) { if (b != bypassed) { bypassed = b; changed = true; } }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int done = 0; done < n;)
        {
            if (ticksLeft == 0) { tick(); ticksLeft = tickSamples; }
            const int m = std::min (n - done, ticksLeft);
            run (inL + done, inR + done, outL + done, outR + done, m, done);
            done += m; ticksLeft -= m;
        }
    }

    EffectTap tap;                                         // set before process: only the effect, separately (as many samples as process gets)
    int latencySamples() const { return 0; }
    double tailSeconds() const { return tail.load (std::memory_order_relaxed); }            // any thread
    int delaySamples (int side) const { return (int) time[side]; }                          // tests

private:
    struct Turn { double c = 1, s = 0; void set (double w) { c = std::cos (w); s = std::sin (w); } };
    struct Osc                                             // sine by rotation: keeps its phase when the speed changes
    {
        double c = 1, s = 0;
        void step (const Turn& t) { const double nc = c * t.c - s * t.s; s = c * t.s + s * t.c; c = nc; }
        void tidy() { const double g = 1.5 - 0.5 * (c * c + s * s); c *= g; s *= g; }        // stays on the unit circle
    };
    // into line k: own input, other input, own repeat, other repeat
    enum { gIn0, gIn1, gCross0, gCross1, gOwn0, gOwn1, gOther0, gOther1, gDry, gWet, gSlow, gFast, gDuck, kNumGlides };

    void targets()
    {
        const double fb = std::clamp ((double) s.feedback, 0.0, 0.9), r = sideRatio (s.mode), longer = std::max (1.0, r), mix = std::clamp ((double) s.mix, 0.0, 1.0);
        const bool pp = s.mode == kPingPong;
        g[gIn0].target  = pp ? 0.5 : 1.0;  g[gCross0].target = pp ? 0.5 : 0.0;
        g[gIn1].target  = pp ? 0.0 : 1.0;  g[gCross1].target = 0.0;
        g[gOwn0].target = pp ? 0.0 : std::pow (fb, 1.0 / longer); g[gOwn1].target = pp ? 0.0 : std::pow (fb, r / longer);
        g[gOther0].target = g[gOther1].target = pp ? fb : 0.0;
        g[gDry].target  = bypassed ? 1.0 : std::min (1.0, 2.0 * (1.0 - mix));               // own sound at full level up to halfway
        g[gWet].target  = std::min (1.0, 2.0 * mix) * numbers.makeUp;
        g[gSlow].target = numbers.slowDepth; g[gFast].target = numbers.fastDepth;
    }

    void tick()
    {
        if (changed || fresh)
        {
            const double samples = gapMs (s.sync, s.timeMs, bpm) * 0.001 * fs;
            want[0] = std::lround (samples); want[1] = std::lround (samples * sideRatio (s.mode));
            tone.target = std::clamp ((double) s.tone, 0.0, 1.0);
        }
        if (fresh)                                         // nothing played yet: start on the settings, no glides
        {
            for (int k = 0; k < 2; ++k) time[k] = want[k];
            tone.snap (tone.target); setTone (tone.target); targets();
            for (auto& q : g) q.snap (q.target);
            g[gDuck].snap (1.0); ducking = s.duck; send = bypassed ? 0.0 : 1.0;
        }
        // TIME, tempo, MODE: a crossfade to the new places to read from. A change during a crossfade waits until that one is done.
        else if (fadeLeft == 0 && (want[0] != time[0] || want[1] != time[1]))
        {
            for (int k = 0; k < 2; ++k) { old[k] = time[k]; time[k] = want[k]; }
            fadeLeft = fadeSamples;
        }
        const bool toneMoves = tone.tick (toneK, perSample, 1e-4);
        if (toneMoves) setTone (tone.next);
        if (toneMoves || changed) targets();
        changed = fresh = false;
        // ducking: works while it is on, and after that until its last 0.001 dB are gone
        if (s.duck && ! ducking) { ducker.reset(); ducking = true; }
        if (ducking) { g[gDuck].target = ducker.tick (s.duck); if (! s.duck && ducker.resting()) ducking = false; }
        moving = false;
        for (int i = 0; i < kNumGlides; ++i)               // waver and ducking are smooth already
            if (g[i].tick (i >= gSlow ? 1.0 : glideK, perSample, 1e-6)) moving = true;
        waving = g[gSlow].now > 0 || g[gFast].now > 0 || g[gSlow].next > 0 || g[gFast].next > 0;
        slowOsc.tidy(); fastOsc.tidy();
    }

    void setTone (double t) { numbers.set (t, fs); slowTurn.set (2 * kPi * numbers.slowSpeed / fs); }

    void run (const float* inL, const float* inR, float* outL, float* outR, int n, int at)
    {
        const double sendTarget = bypassed ? 0.0 : 1.0; const bool dirty = numbers.dirtA > 0;
        double v[kNumGlides]; for (int i = 0; i < kNumGlides; ++i) v[i] = g[i].now + g[i].step * (tickSamples - ticksLeft);
        for (int i = 0; i < n; ++i)
        {
            const double x0 = inL[i], x1 = inR[i]; double w[2];
            // read
            if (waving)
            {
                const double d = v[gSlow] * slowOsc.s + v[gFast] * fastOsc.s, whole = std::floor (d); double c[4]; lagrange (d - whole, c);
                const long off = (long) whole;
                for (int k = 0; k < 2; ++k) w[k] = line[k].between (time[k] + off, c);
                if (fadeLeft > 0) { const double o = oldShare(); for (int k = 0; k < 2; ++k) w[k] += o * (line[k].between (old[k] + off, c) - w[k]); --fadeLeft; }
                slowOsc.step (slowTurn); fastOsc.step (fastTurn);
            }
            else
            {
                for (int k = 0; k < 2; ++k) w[k] = line[k].whole (time[k]);
                if (fadeLeft > 0) { const double o = oldShare(); for (int k = 0; k < 2; ++k) w[k] += o * (line[k].whole (old[k]) - w[k]); --fadeLeft; }
            }
            // high cut, dirt, low cut
            for (int k = 0; k < 2; ++k)
            {
                double y = high[k].tick (w[k], numbers.highCut);
                const double q = 2 * y * y; follow[k] += (q > follow[k] ? riseK : fallK) * (q - follow[k]);
                if (dirty) y = post[k].tick (dirtShape (y, std::sqrt (follow[k]) + 1e-6, numbers.dirtA, numbers.dirtTb), numbers.dirtCut);
                else post[k].s = y;                        // ready for the moment TONE brings the dirt in
                w[k] = y - low[k].tick (y, numbers.lowCut);
            }
            // write
            if (send < sendTarget) send = std::min (sendTarget, send + bypassStep); else if (send > sendTarget) send = std::max (sendTarget, send - bypassStep);
            line[0].put ((float) ceiling (send * (v[gIn0] * x0 + v[gCross0] * x1) + v[gOwn0] * w[0] + v[gOther0] * w[1]));
            line[1].put ((float) ceiling (send * (v[gIn1] * x1 + v[gCross1] * x0) + v[gOwn1] * w[1] + v[gOther1] * w[0]));
            // out
            if (ducking) ducker.listen (0.5 * (x0 + x1));
            const double wet = v[gWet] * v[gDuck];
            outL[i] = (float) (v[gDry] * x0 + wet * w[0]);
            outR[i] = (float) (v[gDry] * x1 + wet * w[1]);
            if (tap.left != nullptr) { tap.left[at + i] = (float) (wet * w[0]); tap.right[at + i] = (float) (wet * w[1]); tap.own[at + i] = (float) v[gDry]; }
            if (moving) for (int q = 0; q < kNumGlides; ++q) v[q] += g[q].step;
        }
    }

    double oldShare() const { const double t = (double) fadeLeft / (fadeSamples + 1); return t * t * (3.0 - 2.0 * t); }   // straight sum of both = 1: cannot lift the loop

    void updateTail()
    {
        // until the repeats are 90 dB down; the longer side decides (the shorter one is gone at the same moment)
        const double gap = 0.001 * gapMs (s.sync, s.timeMs, bpm) * std::max (1.0, sideRatio (s.mode)), fb = std::clamp ((double) s.feedback, 0.0, 0.9);
        const double more = fb > 0 ? 90.0 / (-20.0 * std::log10 (fb)) : 0.0;
        tail.store (std::min (kMaxTailSeconds, gap * (1.0 + more)), std::memory_order_relaxed);
    }

    Settings s;
    double fs = 48000, perSample = 1.0 / 16, glideK = 1, toneK = 1, bypassStep = 1, send = 1, bpm = 0, riseK = 0, fallK = 0;
    int tickSamples = 16, ticksLeft = 0, fadeSamples = 1440, fadeLeft = 0;
    long time[2] { 1, 1 }, old[2] { 1, 1 }, want[2] { 1, 1 };      // samples
    bool bypassed = false, fresh = true, changed = true, moving = false, waving = false, ducking = false;
    ToneNumbers numbers; Glide tone, g[kNumGlides];
    Turn slowTurn, fastTurn; Osc slowOsc, fastOsc;
    Line line[2]; LowPass2 high[2]; LowPass1 low[2], post[2]; double follow[2] {};
    Ducker ducker;
    std::atomic<double> tail { 5.0 };
};
} // namespace delaydspref
