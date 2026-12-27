// DelayModule.h - the Delay unit (Cherry Echo) on the module contract, JUCE-free. TIME and MODE are rows with their own rules. Host IDs,
// fixed from the first release: delay.mix, delay.time, delay.sync, delay.feedback, delay.tone, delay.mode, delay.duck.
#pragma once
#include "../dsp/DelayEngine.h"
#include "../rack/UnitContract.h"

namespace delay
{
enum ParamId { pMix, pTime, pSync, pFeedback, pTone, pMode, pDuck, kNumParams };

// Note values in the order of delay.sync, short to long; the engine's lengths: delaydsp::syncBeats
enum Sync { sOff, s16, s8T, s8, s4T, s8D, s4, s4D, s2 };
inline constexpr const char* kSyncWords[] = { "Off", "1/16", "1/8T", "1/8", "1/4T", "1/8.", "1/4", "1/4.", "1/2" };
inline constexpr const char* kModeWords[] = { "Normal", "Ping-Pong", "Golden", "Dotted" };
inline constexpr const char* kDuckWords[] = { "Off", "On" };

// TIME: first = delay.time (ms), second = delay.sync
struct TimeRow
{
    static int sync (const rack::RowState& s) { return (int) s.second; }
    static std::string text (const rack::RowState& s)      // always the gap you hear, the note value in front: "1/4  500 MS"
    {
        const std::string ms = std::to_string (std::lround (delaydsp::gapMs (sync (s), s.first, s.tempo)));
        const std::string note = sync (s) == sOff ? "" : kSyncWords[sync (s)];
        return note + std::string (5 - ms.size(), ' ') + ms + " MS";
    }
    static bool enter (int n, rack::RowState& s)
    {
        const int note = n == 2 ? s2 : n == 4 ? s4 : n == 8 ? s8 : n == 16 ? s16 : sOff;
        if (note == sOff && (n < 20 || n > 2000)) return false;
        s.second = (float) note;
        if (note == sOff) s.first = (float) n;
        return true;
    }
    static void step (int direction, rack::RowState& s)    // next note value, or 1 ms
    {
        if (sync (s) == sOff) s.first = std::clamp (s.first + (float) direction, 20.f, 2000.f);
        else s.second = (float) std::clamp (sync (s) + direction, (int) s16, (int) s2);
    }
    static const char* typedUnit (int n) { return n >= 20 ? "MS" : nullptr; }      // below 20 a number can only be a note value
    static bool point (rack::RowState& s)                  // straight, dotted, triplet
    {
        switch (sync (s))
        {
            case s8:  s.second = (float) s8D; return true;
            case s8D: s.second = (float) s8T; return true;
            case s8T: s.second = (float) s8;  return true;
            case s4:  s.second = (float) s4D; return true;
            case s4D: s.second = (float) s4T; return true;
            case s4T: s.second = (float) s4;  return true;
            default:  return false;                        // 1/16, 1/2 and milliseconds
        }
    }
};

// MODE: first = delay.mode, second = delay.duck
struct ModeRow
{
    static std::string text (const rack::RowState& s)
    {
        static const char* const lcd[] = { "NORMAL", "PING-PONG", "GOLDEN", "DOTTED" };
        return std::string (lcd[std::clamp ((int) s.first, 0, 3)]) + (s.second > 0.5f ? "+DUCK" : "");
    }
    // The eight in a round: 1 NORMAL, 2 PING-PONG, 3 GOLDEN, 4 DOTTED, 5 to 8 the same four with ducking
    static int  number (const rack::RowState& s) { return std::clamp ((int) s.first, 0, 3) + (s.second > 0.5f ? 5 : 1); }
    static void choose (int n, rack::RowState& s) { s.first = (float) ((n - 1) % 4); s.second = n > 4 ? 1.f : 0.f; }
    static bool enter (int n, rack::RowState& s) { if (n < 1 || n > 8) return false; choose (n, s); return true; }
    static void step (int direction, rack::RowState& s) { choose ((number (s) - 1 + direction + 8) % 8 + 1, s); }
    static bool point (rack::RowState& s) { s.second = s.second > 0.5f ? 0.f : 1.f; return true; }
};

struct Module
{
    static constexpr const char* id        = "delay";
    static constexpr const char* shortName = "DELAY";
    static constexpr const char* fullName  = "JF Cherry Echo Delay";

    static constexpr int kNumParams = delay::kNumParams;
    static const rack::ParamInfo& param (int i)
    {
        static const rack::ParamInfo t[kNumParams] = {
            { "mix",      "Mix",       0.f,     1.f, 0.20f, "",   false },     // amount knob; shown in %
            { "time",     "Time",     20.f,  2000.f, 500.f, "ms", true  },     // used while Sync is Off or no tempo is known
            { "sync",     "Sync",      0.f,     8.f, 6.f,   "",   true, 0, nullptr, kSyncWords },
            { "feedback", "Feedback",  0.f,    90.f, 35.f,  "%",  true  },
            { "tone",     "Tone",      0.f,   100.f, 70.f,  "%",  true  },
            { "mode",     "Mode",      0.f,     3.f, 0.f,   "",   true, 0, nullptr, kModeWords },
            { "duck",     "Ducking",   0.f,     1.f, 0.f,   "",   true, 0, nullptr, kDuckWords },
        };
        return t[i];
    }

    static constexpr int kNumRows = 4;
    static const rack::SettingsRow& row (int i)
    {
        static const rack::RowRules time { pSync, 4, TimeRow::text, TimeRow::enter, TimeRow::step, TimeRow::point, true, TimeRow::typedUnit };
        static const rack::RowRules mode { pDuck, 1, ModeRow::text, ModeRow::enter, ModeRow::step, ModeRow::point, false };
        static const rack::SettingsRow r[kNumRows] = {
            { pTime,     "TIME",     "",  "TIM", &time },
            { pFeedback, "FEEDBACK", "%", "FBK" },
            { pTone,     "TONE",     "%", "TON" },
            { pMode,     "MODE",     "",  "MDE", &mode },
        };
        return r[i];
    }

    using Engine = delaydsp::Engine;

    static void apply (Engine& e, const float* plain)
    {
        const auto v = [plain] (int i) { return rack::clampParam (param (i), plain[i]); };
        delaydsp::Settings s;
        s.mix      = v (pMix);
        s.timeMs   = v (pTime);
        s.sync     = (int) v (pSync);
        s.feedback = v (pFeedback) / 100.f;
        s.tone     = v (pTone) / 100.f;
        s.mode     = (int) v (pMode);
        s.duck     = v (pDuck) > 0.5f;
        e.set (s);
    }
};
} // namespace delay
