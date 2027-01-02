// UnitContract.h - the module contract, JUCE-free. Every unit of the rack supplies one struct
// with the same parts, so one wrapper serves every unit (single plugin, rack, tests). A new unit = fill in this list +
// tests; no new wrapper code.
//
//   struct MyUnit
//   {
//       // identity
//       static constexpr const char* id        = "delay";           // host ID prefix: "delay.mix"; never change it after a release
//       static constexpr const char* shortName = "DELAY";           // short name
//       static constexpr const char* fullName  = "JF Cherry Echo Delay";  // single-plugin product name
//       // parameter table: the first entry is the amount knob
//       static constexpr int kNumParams = ...;
//       static const rack::ParamInfo& param (int i);
//       // SETTINGS rows (LCD + keypad), in LCD order; soft-key labels 1 or 3 characters
//       static constexpr int kNumRows = ...;
//       static const rack::SettingsRow& row (int i);
//       // engine (header-only, JUCE-free) and the mapping from plain parameter values to it
//       struct Engine { void prepare (double fs, int maxBlock); void process (const float* inL, const float* inR,
//                       float* outL, float* outR, int n); void reset(); int latencySamples() const;
//                       double tailSeconds() const; };
//       static void apply (Engine&, const float* plain);           // once per block, before process
//   };
//
// Optional: an Engine with `void setBypassed (bool)` handles its own bypass (reverbs: input muted, tail rings out, new
// playing stays dry). The runner calls it once per block after apply and then leaves the engine's output alone; without
// it the runner crossfades to the dry signal in 10 ms (HandlesOwnBypass below).
//
// Optional: an Engine with `bool isOpen() const` (gate; callable from any thread) tells the panel when it is shut: the halo dims.
//
// Optional: an Engine with `float working() const` (compressor; callable from any thread) says how much it turns the sound down: 0 = not at all,
// 0.5 = to half. The panel shows it with a lamp, if the unit's art has one ("lamp" in tools/units/<id>.json).
//
// Optional: an Engine with `void processKeyed (const float* inL, const float* inR, const float* keyL, const float* keyR,
// float* outL, float* outR, int n)` can listen to a second signal (gate: key / sidechain). Only then does the plugin get a
// second input bus, "Key". The runner calls processKeyed while the host has that bus switched on, process otherwise. Hosts
// may keep the bus on and fill it with zeros, so the engine itself decides whether anything is connected.
//
// Optional: an Engine with `void setTempo (double bpm)` (delay) gets the host's tempo once per block, before process. The runner
// checks the number, keeps the last good one and passes 0 as long as the host has never sent any.
//
// Optional: a SETTINGS row can follow its own rules (RowRules below): words instead of a number, two host parameters in one
// row, up to four typed digits, an own meaning for "." (delay: TIME = time + note value, MODE = mode + ducking).
//
// Values are whole numbers (integer), steps of 0.1 (decimals = 1) or continuous 0-1 shown in % (neither; knob only). A knob
// with another range (gate: dB) uses decimals = 1; its lowest value can have a word instead of a number (minText = "Off").
// A whole number from 0 can stand for a list of words (words): the host shows the words, on a row it needs RowRules.
//
// Art data (palette, names, rows, soft labels) lives in tools/units/<id>.json, read by tools/unit_art.py, which writes
// Resources/<id>/layout.json and the 2x art that the editor reads.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>

namespace rack
{
struct ParamInfo
{
    const char* key;      // without the unit prefix; host ID = "<unit>.<key>"
    const char* name;     // host name (the wrapper prefixes nothing: names are short and unique within a unit)
    float min, max, def;
    const char* unit;     // "" (shown in %), "ct", "ms", "Hz", ...
    bool integer;
    int decimals = 0;     // 1 = steps of 0.1 (decay in seconds); only with integer = false
    const char* minText = nullptr;   // host text at the minimum, e.g. "Off" (knob with decimals = 1 only)
    const char* const* words = nullptr;   // integer from 0: one word per value; the host shows a list (0 to 1: a switch)
};

// What a row with its own rules works on: its one or two parameters (plain values) and the tempo.
struct RowState
{
    float first = 0.f, second = 0.f;      // SettingsRow::param and RowRules::param2
    double tempo = 0.0;                   // BPM as last received from the host, 0 = never
};

// The rules of such a row. Functions that return false: "this does nothing here", the state is then not used.
struct RowRules
{
    int param2;                                       // the row's second host parameter; the row's own one again = there is no second
    int maxDigits;                                    // 1 to 4 typed digits
    std::string (*text)  (const RowState&);           // right part of the LCD line, unit included
    bool        (*enter) (int number, RowState&);     // a typed whole number
    void        (*step)  (int direction, RowState&);  // +1 / -1
    bool        (*point) (RowState&);                 // the "." key
    bool holdRepeats = true;                          // false: +1 / -1 takes one step per press, however long it is held
    const char* (*typedUnit) (int number) = nullptr;  // the unit behind a number while it is being typed; none: nothing
};

struct SettingsRow
{
    int param;            // index into the parameter table
    const char* lcdName;  // left part of the LCD line, e.g. "PITCH L"
    const char* lcdUnit;  // right part, e.g. "CT"
    const char* soft;     // soft-key label, 1 or 3 characters (centred on the key)
    const RowRules* rules = nullptr;   // own rules; without them the row is a plain number
};

inline std::string paramId (const char* unitId, const char* key) { return std::string (unitId) + "." + key; }

inline float clampParam (const ParamInfo& t, float v)
{
    v = std::clamp (v, t.min, t.max);
    if (t.decimals == 1) return std::round (v * 10.f) / 10.f;
    return t.integer ? std::round (v) : v;
}

// One press of +1 / -1 on a SETTINGS row
inline float rowStep (const ParamInfo& t) { return t.decimals == 1 ? 0.1f : 1.f; }

// The number as the LCD and the host show it. Built from whole tenths, not with "%.1f": printf and stof follow the
// host program's locale and would show or read "1,8" on some systems.
inline std::string valueText (const ParamInfo& t, float v, bool plusSign)
{
    if (t.decimals != 1) { char b[16]; std::snprintf (b, sizeof b, plusSign ? "%+d" : "%d", (int) v); return b; }
    const int tenths = (int) std::lround (v * 10.f), a = std::abs (tenths);
    return std::string (tenths < 0 ? "-" : plusSign ? "+" : "") + std::to_string (a / 10) + "." + std::to_string (a % 10);
}

// A parameter with decimals = 1 as the host shows it ("1.8 s", "-60.0 dB", "Off") and reads it back from typed text
inline std::string hostText (const ParamInfo& t, float v)
{
    if (t.minText != nullptr && clampParam (t, v) <= t.min) return t.minText;
    return valueText (t, v, t.min < 0.f) + " " + t.unit;
}
inline bool isMinText (const ParamInfo& t, const std::string& typed)     // "off", " OFF ", ...
{
    if (t.minText == nullptr) return false;
    std::string a; for (char c : typed) if (c != ' ') a += (char) (c >= 'A' && c <= 'Z' ? c + 32 : c);
    std::string b; for (const char* c = t.minText; *c != 0; ++c) b += (char) (*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
    return a == b;
}

// The knob works on its 0-1 position (KnobGesture.h), whatever the range of the value. For a 0-1 value both are the value itself.
inline float toPosition   (const ParamInfo& t, float plain)    { return (plain - t.min) / (t.max - t.min); }
inline float fromPosition (const ParamInfo& t, float position) { return std::clamp (t.min + position * (t.max - t.min), t.min, t.max); }

// true if the unit's engine has isOpen(), i.e. can be shut (gate)
template <class Engine, class = void> struct HasOpenSignal : std::false_type {};
template <class Engine>
struct HasOpenSignal<Engine, std::void_t<decltype (static_cast<bool> (std::declval<const Engine&>().isOpen()))>> : std::true_type {};

// true if the unit's engine has working(), i.e. shows how hard it works (compressor)
template <class Engine, class = void> struct HasWorkSignal : std::false_type {};
template <class Engine>
struct HasWorkSignal<Engine, std::void_t<decltype (static_cast<float> (std::declval<const Engine&>().working()))>> : std::true_type {};

// true if the unit's engine has processKeyed, i.e. can listen to a key (sidechain) input
template <class Engine, class = void> struct HasKeyInput : std::false_type {};
template <class Engine>
struct HasKeyInput<Engine, std::void_t<decltype (std::declval<Engine&>().processKeyed (std::declval<const float*>(), std::declval<const float*>(),
    std::declval<const float*>(), std::declval<const float*>(), std::declval<float*>(), std::declval<float*>(), 0))>> : std::true_type {};

// true if the unit's engine has setTempo (double), i.e. follows the host's tempo
template <class Engine, class = void> struct FollowsTempo : std::false_type {};
template <class Engine>
struct FollowsTempo<Engine, std::void_t<decltype (std::declval<Engine&>().setTempo (120.0))>> : std::true_type {};

// true if the unit's engine has setBypassed (bool), i.e. handles its own bypass
template <class Engine, class = void> struct HandlesOwnBypass : std::false_type {};
template <class Engine>
struct HandlesOwnBypass<Engine, std::void_t<decltype (std::declval<Engine&>().setBypassed (true))>> : std::true_type {};

// Compile-time and run-time checks every unit must pass (used by tests/unit_test.cpp for each unit).
template <class M>
struct ContractCheck
{
    static constexpr bool hasIdentity = sizeof (M::id) > 0 && sizeof (M::shortName) > 0 && sizeof (M::fullName) > 0;

    // empty string = ok, otherwise the first problem found
    static std::string problems()
    {
        if (M::kNumParams < 1) return "no parameters";
        for (int i = 0; i < M::kNumParams; ++i)
        {
            const auto& t = M::param (i);
            if (! (t.min < t.max) || t.def < t.min || t.def > t.max) return std::string ("range/default of ") + t.key;
            if (t.decimals < 0 || t.decimals > 1 || (t.integer && t.decimals != 0)) return std::string ("decimals of ") + t.key;
            for (float v : { t.min, t.max, t.def })
                if (std::fabs (clampParam (t, v) - v) > 1e-6f * std::fabs (v)) return std::string ("range/default off the step grid: ") + t.key;
            if (t.minText != nullptr && (i != 0 || t.decimals != 1)) return std::string ("minText is for a knob with decimals = 1: ") + t.key;
            if (i == 0 && ! t.integer && t.decimals == 0 && (t.min < 0.f || t.max > 1.f)) return std::string ("a knob shown in % must stay within 0-1: ") + t.key;
            if (t.words != nullptr && (! t.integer || t.min < 0.f || t.min > 0.f)) return std::string ("words need whole numbers from 0: ") + t.key;
            if (std::strchr (t.key, '.') != nullptr) return std::string ("key with a dot: ") + t.key;
            for (int j = 0; j < i; ++j) if (std::strcmp (t.key, M::param (j).key) == 0) return std::string ("duplicate key ") + t.key;
            if (std::strcmp (t.key, "bypass") == 0 || std::strcmp (t.key, "on") == 0) return "bypass/on is added by the wrapper";
        }
        for (int r = 0; r < M::kNumRows; ++r)
        {
            const auto& row = M::row (r);
            if (row.param < 1 || row.param >= M::kNumParams) return std::string ("row ") + row.lcdName + " maps to no SETTINGS parameter";
            if (! M::param (row.param).integer && M::param (row.param).decimals == 0)
                return std::string ("row ") + row.lcdName + " needs whole numbers or decimals = 1";
            const auto n = std::strlen (row.soft);
            if (n != 1 && n != 3) return std::string ("soft label must be 1 or 3 characters: ") + row.soft;
            for (int q = 0; q < r; ++q) if (M::row (q).param == row.param) return "two rows for one parameter";
            if (row.rules == nullptr)
            {
                if (M::param (row.param).words != nullptr) return std::string ("a row with words needs rules: ") + row.lcdName;
                continue;
            }
            const auto& u = *row.rules;
            if (u.param2 < 1 || u.param2 >= M::kNumParams || ! M::param (u.param2).integer) return std::string ("second parameter of row ") + row.lcdName;
            for (int q = 0; q < M::kNumRows; ++q)
                if ((q != r && M::row (q).param == u.param2) || (q != r && M::row (q).rules != nullptr && M::row (q).rules->param2 == u.param2)) return "two rows for one parameter";
            if (u.maxDigits < 1 || u.maxDigits > 4 || u.text == nullptr || u.enter == nullptr || u.step == nullptr || u.point == nullptr)
                return std::string ("rules of row ") + row.lcdName;
        }
        return {};
    }
};
} // namespace rack
