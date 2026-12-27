// unit_test.cpp - JUCE-free tests of what all units share: the module contract, the keypad of SETTINGS, the knob gestures, the area that closes
// SETTINGS, the knob readout; of the tables of every unit; and of the version number and the generated layouts. The sound has tests of its own.
// References: the tables of the units and the rules of the knob, written out here again, and the art generator's own text and geometry
// (tools/units/<id>.json and the layout files in Resources).
// Build: g++ -std=c++17 -O2 -ISource -Itests tests/unit_test.cpp -o unit_test && ./unit_test [repo root]
#include "detune/DetuneModule.h"
#include "space/SpaceModule.h"
#include "ambient/AmbientModule.h"
#include "gate/GateModule.h"
#include "delay/DelayModule.h"
#include "rack/Keypad.h"
#include "rack/KnobGesture.h"
#include "rack/UnitRunner.h"
#include "rack/KeyRepeat.h"
#include "rack/LcdFont.h"
#include "rack/Readout.h"
#include "rack/ReadoutFont.h"
#include "mini_json.h"
#include "toy_unit.h"
#include <clocale>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <string>
#include <vector>

#ifndef RACK_ROOT
#define RACK_ROOT "."
#endif

static int passed = 0, failed = 0;
static void check (bool ok, const std::string& name, const std::string& detail = {})
{
    (ok ? passed : failed)++;
    if (! ok || ! detail.empty()) std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}
// a row on a continuous 0-1 parameter would show "0" on the LCD: the contract check must refuse it
struct ContinuousRow : toy::OwnBypass
{
    static const rack::ParamInfo& param (int i) { static const rack::ParamInfo t { "decay", "Decay", 0, 1, 0.5f, "", false }; return i == 1 ? t : toy::OwnBypass::param (i); }
};
struct OffGrid : toy::OwnBypass
{
    static const rack::ParamInfo& param (int i) { static const rack::ParamInfo t { "decay", "Decay", 0.3f, 8, 1.85f, "s", false, 1 }; return i == 1 ? t : toy::OwnBypass::param (i); }
};
// a unit that breaks the contract (soft label of 2 characters)
struct BadUnit
{
    static constexpr const char* id = "x"; static constexpr const char* shortName = "X"; static constexpr const char* fullName = "X";
    static constexpr int kNumParams = 2;
    static const rack::ParamInfo& param (int i) { static const rack::ParamInfo t[2] = { { "a", "A", 0, 1, 0.5f, "", false }, { "b", "B", 0, 9, 3, "", true } }; return t[i]; }
    static constexpr int kNumRows = 1;
    static const rack::SettingsRow& row (int) { static const rack::SettingsRow r { 1, "B", "", "BB" }; return r; }
};
// a knob in dB without decimals would be shown as a percentage; a word for the minimum only works on the knob
struct PercentInDb : toy::Crossfade
{
    static const rack::ParamInfo& param (int i) { static const rack::ParamInfo t { "thr", "Thr", -80, -30, -60, "dB", false }; return i == 0 ? t : toy::Crossfade::param (i); }
};
struct OffOnRow : toy::Crossfade
{
    static const rack::ParamInfo& param (int i) { static const rack::ParamInfo t { "decay", "Decay", 0.3f, 8, 1.8f, "s", false, 1, "Off" }; return i == 1 ? t : toy::Crossfade::param (i); }
};
// words on a plain row would show as a number; a second parameter that has a row of its own would be shown twice
struct WordsOnPlainRow : delay::Module
{
    static const rack::SettingsRow& row (int i) { static const rack::SettingsRow r { delay::pMode, "MODE", "", "MDE" }; return i == 3 ? r : delay::Module::row (i); }
};
struct SecondTwice : delay::Module
{
    static const rack::SettingsRow& row (int i)
    {
        static const rack::RowRules u { delay::pTone, 1, delay::ModeRow::text, delay::ModeRow::enter, delay::ModeRow::step, delay::ModeRow::point };
        static const rack::SettingsRow r { delay::pMode, "MODE", "", "MDE", &u }; return i == 3 ? r : delay::Module::row (i);
    }
};
// One unit's knob and rows against its table, written out again here (rows in LCD order).
struct WantRow { const char* key; const char* unit; float min, max, def; const char* soft; const char* lcd; const char* lcdMax; };
// the generated geometry of one unit
static mj::Value layoutOf (const std::string& root, const std::string& id)
{
    return mj::load (root + "/Resources/" + id + "/layout.json");
}
template <class U>
static void checkUnitTable (const char* id, const char* shortName, const char* fullName, const WantRow (&want)[4])
{
    const std::string who = std::string (shortName) + ": ";
    check (rack::ContractCheck<U>::problems().empty(), who + "passes the contract check", rack::ContractCheck<U>::problems());
    check (std::string (U::id) == id && std::string (U::shortName) == shortName && std::string (U::fullName) == fullName, who + "identity");
    check (U::kNumParams == 5 && U::kNumRows == 4, who + "knob and four rows");
    auto k = rack::Keypad::forUnit<U>(); float now[4], top[4]; std::string bad, softs, ids;
    for (int r = 0; r < 4; ++r)
    {
        const auto& t = U::param (U::row (r).param); const auto& w = want[r]; const bool dec = std::string (w.unit) == "s";
        if (std::string (t.key) != w.key || std::string (t.unit) != w.unit || t.min != w.min || t.max != w.max || t.def != w.def || t.integer == dec || t.decimals != (dec ? 1 : 0)) bad += std::string (" ") + w.key;
        now[r] = t.def; top[r] = t.max; softs += std::string (" ") + w.soft + " "; ids += rack::paramId (U::id, t.key) + " ";
    }
    check (bad.empty(), who + "rows, ranges, defaults and units as specified; IDs " + ids, bad);
    for (int r = 0; r < 4; ++r)
    {
        if (k.line (r, now) != want[r].lcd) bad += " '" + k.line (r, now) + "'";
        if (k.line (r, top) != want[r].lcdMax) bad += " '" + k.line (r, top) + "'";
        for (char c : k.line (r, top) + k.line (r, now) + k.line (4, now)) if (c != ' ' && rack::lcdGlyph (c) == rack::lcdGlyph (' ')) bad += std::string (" no glyph for ") + c;
    }
    check (bad.empty() && k.line (4, now) == softs, who + "LCD lines at defaults and at maximum, 20 cells, every character in the LCD font", bad + "|" + k.line (4, now) + "|");
    // each soft key selects its own row; the typed value lands on that row's parameter
    for (int r = 0; r < 4; ++r)
    {
        k.press (want[r].soft, now); k.press ("9", now); k.press ("9", now); k.press ("9", now); const auto e = k.press ("ENT", now);
        if (! e.commit || e.param != U::row (r).param || std::string (U::param (e.param).key) != want[r].key || e.value != want[r].max) bad += std::string (" ") + want[r].soft;
        k.press ("0", now); const auto z = k.press ("ENT", now); if (z.value != want[r].min) bad += std::string (" ") + want[r].soft + " low";
        if (k.press ("+/-", now).commit) bad += std::string (" ") + want[r].soft + " +/-";
    }
    check (bad.empty(), who + "soft keys reach their rows; 999 and 0 clamp to the range; +/- does nothing", bad);
}
template <class U>
static void checkReverbUnit (const char* id, const char* shortName, const char* fullName, float mixDef, const WantRow (&want)[4])
{
    checkUnitTable<U> (id, shortName, fullName, want);
    const std::string who = std::string (shortName) + ": "; const auto& mix = U::param (0);
    check (std::string (mix.key) == "mix" && mix.min == 0.f && mix.max == 1.f && mix.def == mixDef && ! mix.integer && mix.decimals == 0, who + "knob = Mix 0-100 %, default as specified");
    auto k = rack::Keypad::forUnit<U>(); const float now[4] {};
    k.press ("DCY", now); k.press ("3", now); k.press (".", now); k.press ("5", now); const auto d = k.press ("ENT", now);
    check (d.commit && d.value == 3.5f, who + "DECAY takes 3.5 from the keypad");
}
static std::string str (float v) { char b[32]; std::snprintf (b, sizeof b, "%g", v); return b; }

// The unit file's texts, defaults and colours and the generated layout must fit the module: they are written by hand twice.
// extraKey = the bottom left key; clickable = false: drawn grey, not in the layout (no row could use it).
template <class U> static void checkArtData (const std::string& root, const std::string& extraKey, bool clickable)
{
    const std::string id = U::id; const auto A = mj::load (root + "/tools/units/" + id + ".json"), L = layoutOf (root, id);
    float v[U::kNumRows], v2[U::kNumRows] {}; for (int r = 0; r < U::kNumRows; ++r) { v[r] = U::param (U::row (r).param).def; if (U::row (r).rules != nullptr) v2[r] = U::param (U::row (r).rules->param2).def; }
    const auto k = rack::Keypad::forUnit<U>(); std::string bad; bool sign = false, point = false;
    for (int r = 0; r < U::kNumRows; ++r)
    {
        const std::string n = A["rows"][(size_t) r][(size_t) 0].str, t = A["rows"][(size_t) r][(size_t) 1].str; std::string line = n + std::string (20 - n.size() - t.size(), ' ') + t;
        if (line != k.line (r, v, 20, v2)) bad += " row '" + line + "'";
        if (A["soft"][(size_t) r].str != U::row (r).soft || L["softkeys"][(size_t) r]["id"].str != U::row (r).soft) bad += " soft key";
        const auto& p = U::param (U::row (r).param); sign = sign || p.min < 0; point = point || p.decimals == 1 || U::row (r).rules != nullptr;
    }
    if (std::fabs (A["knobShown"].num - rack::toPosition (U::param (0), U::param (0).def)) > 1e-6) bad += " knob position";
    std::string caps = U::fullName; for (auto& c : caps) c = (char) std::toupper (c); const std::string title = A["title"].str;       // DAW: "JF <title> <type>", panel: title
    if (caps.rfind ("JF " + title + " ", 0) != 0 || caps.find (' ', title.size() + 4) != std::string::npos || A["shortTitle"].str != U::shortName || A["product"].str != U::fullName) bad += " names";
    if (L["unit"].str != U::id || L["halo"]["colour"].str != A["palette"]["halo"].str) bad += " layout";
    if (A["extraKey"]["label"].str != extraKey || (extraKey == "." ? ! point : point) || (clickable && extraKey == "+/-" && ! sign)) bad += " extra key";
    int cells = 0, extra = 0; for (auto& q : L["keypad"].arr) { ++cells; extra += q["id"].str == extraKey; } if (extra != (clickable ? 1 : 0) || cells != 15 + extra) bad += " keypad";
    check (bad.empty(), std::string (U::shortName) + ": unit file and layout fit the module (rows, soft keys, defaults, names, keypad)", bad);
}

// The knob readout: every value the knob can have, against the rule written out in whole numbers (the gate in dB with
// OFF at the bottom, the others in %); every letter has a shape; the widest text sets the box and fits; the box lies in the gap of the ring.
template <class U> static void checkReadout (const std::string& root)
{
    const std::string id = U::id, who = std::string (U::shortName) + ": "; const auto& t = U::param (0); const bool db = std::string (t.unit) == "dB";
    const auto A = mj::load (root + "/tools/units/" + id + ".json"), L = layoutOf (root, id); const auto& O = L["readout"];
    int n = 0, bad = 0; std::string firstBad, widest; double most = 0; bool shapes = true;
    const auto width = [&] (const std::string& s) { double w = 0; for (char c : s) { bool found = false; for (const auto& q : rack::kReadoutGlyphs) if (q.ch == c) { w += q.advance; found = c == ' ' || std::strlen (q.shape) > 10; } shapes = shapes && found; } return w * O["size"].num / 1000; };
    for (int k = db ? -800 : 0; k <= (db ? -300 : 1000); ++k, ++n)       // tenths of a dB, tenths of a percent: the steps of the host parameter
    {
        const int a = std::abs (k), low = a / 10, rest = a % 10, whole = rest > 5 || (rest == 5 && low % 2 == 1) ? low + 1 : low;    // to the nearest, halves to even
        const std::string want = db && k == -800 ? "OFF" : (k < 0 ? "-" : "") + std::to_string (whole) + (db ? " dB" : " %");
        const auto got = rack::readoutText (t, db ? (float) k / 10.f : (float) k / 1000.f);
        // a float a hair beside a half may go either way in %: the host text is the judge there (plugin tests)
        if (got != want && (db || rest != 5)) { ++bad; if (firstBad.empty()) firstBad = got + " instead of " + want; }
        if (width (got) > most) { most = width (got); widest = got; }
    }
    check (bad == 0, who + "readout text for every knob value (" + std::to_string (n) + ")", firstBad);
    check (rack::readoutText (t, t.max + 9.f) == (db ? "-30 dB" : "100 %") && rack::readoutText (t, t.min - 9.f) == (db ? "OFF" : "0 %"), who + "readout stays within the range");
    check (A["readout"]["shown"].str == rack::readoutText (t, t.def) && std::fabs (width (A["readout"]["widest"].str) - most) < 1e-9 && shapes, who + "readout: unit file fits the module, every letter has a shape", widest);
    const double x = O["x"].num, w = O["w"].num, y = O["y"].num, h = O["h"].num, cx = L["wheel"]["cx"].num, cy = L["wheel"]["cy"].num, r = L["wheel"]["r"].num, R = L["halo"]["r"].num + 8;   // + 8: half of the ring's glow
    check (most + 18 <= w && most + 22 >= w && std::fabs (x + w / 2 - cx) < 1e-9, who + "readout box: centred, 9 to 11 units beside the widest text");
    bool clear = y > cy + r + 10 && y + h < 384 - 10;                    // under the wheel, above the frame line
    for (int deg = 135; deg <= 225; ++deg) { const double px = cx + R * std::sin (deg * 3.14159265358979 / 180), py = cy - R * std::cos (deg * 3.14159265358979 / 180); if (deg == 135 || deg == 225) clear = clear && ! (px > x && px < x + w && py > y - 8 && py < y + h); }
    check (clear, who + "readout box: free of wheel, ring ends and frame");
    check (std::fabs (O["lingerMs"].num - 1000) < 1e-9 && std::fabs (O["fadeMs"].num - 150) < 1e-9, who + "readout: stays 1 s, fades in 150 ms");
}

static void checkReadoutTimes()
{
    const auto is = [] (float a, float b) { return std::fabs (a - b) < 1e-6f; };
    rack::Readout o; check (is (o.level (0), 0) && is (o.level (1e9), 0), "readout: not there at the start");
    o.press(); check (is (o.level (0), 1) && is (o.level (60000), 1), "readout: there as long as the button is down, a minute too");
    o.release (60000); check (is (o.level (60000), 1) && is (o.level (60075), .5f) && is (o.level (60150), 0) && is (o.level (99999), 0), "readout: gone 150 ms after the release");
    o.flash (1000); check (is (o.level (1000), 1) && is (o.level (2000), 1) && is (o.level (2075), .5f) && is (o.level (2150), 0), "readout: mouse wheel or double-click: 1 s, then the fade");
    o.flash (5000); o.flash (5900); check (is (o.level (6900), 1) && is (o.level (7050), 0), "readout: turning on starts the second again");
    o.flash (10000); o.press(); o.release (10100); check (is (o.level (11000), 1) && is (o.level (11150), 0), "readout: a short press does not cut the second short");
    o.release (20000); check (is (o.level (20000), 0), "readout: a release without a press shows nothing");
    o.press(); o.hide(); check (is (o.level (20000), 0), "readout: hidden at once when SETTINGS opens"); o.release (20001); check (is (o.level (20001), 0), "readout: and not back when the button comes up");
}

int main (int argc, char** argv)
{
    const std::string root = argc > 1 ? argv[1] : RACK_ROOT;
    using namespace detune;
    using M = detune::Module;

    // ---- contract
    check (rack::ContractCheck<M>::hasIdentity && rack::ContractCheck<M>::problems().empty(), "Detune passes the contract check",
           rack::ContractCheck<M>::problems());
    check (std::string (M::id) == "detune" && std::string (M::shortName) == "DETUNE" && std::string (M::fullName) == "JF Lemon Twist Detune",
           "identity: host ID detune (never change it), DETUNE, Lemon Twist");
    check (rack::paramId (M::id, M::param (gMix).key) == "detune.mix" && rack::paramId (M::id, M::param (gLowCut).key) == "detune.lowcut",
           "host IDs (detune.mix ... detune.lowcut)");
    check (std::string (M::param (0).key) == "mix", "first parameter is the amount knob (Mix)");
    check (! rack::ContractCheck<BadUnit>::problems().empty(), "contract check catches a 2-character soft label", rack::ContractCheck<BadUnit>::problems());

    // ---- spec: +9/-9 ct, 3/25 ms, low cut 100 Hz, tone 8 kHz, window 20-100 ms default 50, whole cents
    const auto& P = M::param;
    check (P (gPitchL).def == 9.f && P (gPitchR).def == -9.f && P (gPitchL).integer && P (gPitchR).integer, "pitch defaults +9 / -9 ct, whole cents");
    check (P (gWindow).min == 20.f && P (gWindow).max == 100.f && P (gWindow).def == 50.f && P (gWindow).integer, "window 20-100 ms, default 50, whole ms");
    check (P (gLowCut).min == 20.f && P (gLowCut).max == 120.f && P (gLowCut).def == 100.f && P (gLowCut).integer, "low cut 20-120 Hz, default 100, whole Hz");
    check (P (gMix).min == 0.f && P (gMix).max == 1.f && P (gMix).def == 0.4f && ! P (gMix).integer, "mix 0-1, default 40 %");
    { const float pl[] = { 0.4f, 9.f, -9.f, 50.f, 100.f }; const auto p = engineParams (pl);
      check (p[detunedsp::pDelayL] == 3.f && p[detunedsp::pDelayR] == 25.f && p[detunedsp::pLowCut] == 100.f && p[detunedsp::pTone] == 8000.f
             && p[detunedsp::pFeedback] == 0.f && p[detunedsp::pInput] == 0.f && p[detunedsp::pOutput] == 0.f && p.windowMs == 50.f, "fixed engine settings"); }
    { const float pl[] = { 0.5f, 12.6f, -80.f, 7.f, 300.f }; const auto q = engineParams (pl);
      check (q[detunedsp::pPitchL] == 13.f && q[detunedsp::pPitchR] == -50.f && q.windowMs == 20.f && q[detunedsp::pLowCut] == 120.f, "rounding and clamping"); }

    // ---- keypad (generic, from the unit's rows)
    auto k = rack::Keypad::forUnit<M>(); float v[4] = { 9.f, -9.f, 50.f, 100.f };
    check (k.numRows() == 4 && k.paramOf (0) == gPitchL && k.paramOf (3) == gLowCut, "keypad rows from the unit table");
    auto type = [&] (std::initializer_list<const char*> keys) { rack::Keypad::Result last; for (auto* s : keys) { last = k.press (s, v); if (last.commit) v[k.row] = last.value; } return last; };
    k.open();
    auto r = type ({ "R", "1", "2", "+/-", "ENT" });
    check (r.commit && r.param == gPitchR && r.value == -12.f && v[1] == -12.f, "R, 1, 2, +/-, ENT -> Pitch R = -12");
    r = type ({ "L", "6", "0", "ENT" });            check (r.commit && r.value == 50.f, "typing 60 clamps to +50");
    r = type ({ "WIN", "1", "5", "ENT" });          check (r.commit && r.param == gWindow && r.value == 20.f, "window 15 clamps to 20");
    r = type ({ "WIN", "+/-" });                    check (! r.commit && v[2] == 20.f, "+/- does nothing on the window row");
    r = type ({ "L", "+/-" });                      check (r.commit && v[0] == -50.f, "+/- with nothing typed flips the value at once");
    r = type ({ "+1" });                            check (r.commit && v[0] == -49.f, "+1 changes the value at once");
    r = type ({ "4", "7", "DEL", "ENT" });          check (r.commit && v[0] == 4.f, "DEL removes the last digit");
    r = type ({ "3", "CXL", "ENT" });               check (! r.commit && v[0] == 4.f, "CXL drops the typed value");
    r = type ({ "1", "2", "3", "4", "ENT" });       check (v[0] == 50.f, "at most 3 digits (123 -> clamp 50)");
    r = type ({ "CUT", "1", "5", "0", "ENT" });     check (r.commit && r.param == gLowCut && v[3] == 120.f, "low cut 150 clamps to 120");
    r = type ({ "CUT", "8", "CXL" });               check (! r.close && v[3] == 120.f, "CXL with a typed value only drops it");
    r = type ({ "CXL" });                           check (r.close, "CXL with nothing typed closes");
    k.row = 3; check (std::string (k.nextSoft()) == "L", "Tab after the last row goes to the first");

    // ---- LCD lines = the generator's text (tools/units/detune.json rows, centred soft labels)
    const auto unit = mj::load (root + "/tools/units/detune.json");
    auto d = rack::Keypad::forUnit<M>(); float dv[4] = { 9.f, -9.f, 50.f, 100.f };
    bool same = unit["rows"].arr.size() == 4;
    std::string bad;
    for (int i = 0; i < 4 && same; ++i)
    {
        const auto n = unit["rows"][(size_t) i][0].str, val = unit["rows"][(size_t) i][1].str;
        const auto want = n + std::string (20 - n.size() - val.size(), ' ') + val;
        if (d.line (i, dv) != want) { same = false; bad = "'" + d.line (i, dv) + "' vs '" + want + "'"; }
    }
    check (same && d.line (4, dv) == "  L    R   WIN  CUT ", "LCD lines match the generator", bad);
    d.press ("R", dv); d.press ("1", dv); d.press ("+/-", dv);
    check (d.line (1, dv) == "PITCH R" + std::string (7, ' ') + "-1_ CT", "typing shows the entry with a cursor", "'" + d.line (1, dv) + "'");
    bool len = true; for (int i = 0; i < 5; ++i) len = len && d.line (i, dv).size() == 20;
    check (len, "every LCD line is 20 cells");

    // ---- layout data for the knob gestures and the exit area (made by tools/unit_art.py)
    const auto L = layoutOf (root, "detune");
    const auto& I = L["interaction"];
    check (I["holdMs"].num == 200 && I["hotspotScreenPx"].num == 26 && I["dragThreshold"].num == 3 && I["hoverAlpha"].num == 0.07,
           "layout.json: hold 200 ms, hotspot 26 px on screen, drag threshold 3, hover 7 %");
    check (I["dragR"].num == L["halo"]["r"].num + 8, "drag zone = halo radius + 8");

    rack::KnobGesture g;
    g.cfg.cx = L["wheel"]["cx"].f(); g.cfg.cy = L["wheel"]["cy"].f(); g.cfg.dragR = I["dragR"].f();
    g.cfg.hotspotScreenPx = I["hotspotScreenPx"].f(); g.cfg.holdMs = I["holdMs"].f(); g.cfg.dragThreshold = I["dragThreshold"].f();
    g.cfg.dragPxFull = I["dragPxFull"].f(); g.cfg.wheelStep = I["wheelStep"].f();
    const auto& nh = L["nameHotspot"]; g.cfg.name = { nh["x"].f(), nh["y"].f(), nh["w"].f(), nh["h"].f() };
    const float cx = g.cfg.cx, cy = g.cfg.cy;
    using Z = rack::KnobGesture::Zone;

    // hotspot keeps 26 px on screen at every scale
    g.scale = 1.f;   check (g.zoneAt (cx + 25.9f, cy) == Z::centre && g.zoneAt (cx + 26.1f, cy) == Z::wheel, "scale 1: hotspot radius 26");
    g.scale = 0.8f;  check (g.zoneAt (cx + 32.4f, cy) == Z::centre && g.zoneAt (cx + 32.6f, cy) == Z::wheel, "scale 0.8: hotspot 32.5 panel units = 26 px");
    g.scale = 2.f;   check (g.zoneAt (cx + 25.9f, cy) == Z::centre && g.zoneAt (cx + 26.1f, cy) == Z::wheel, "scale 2: hotspot scales with the drawing (26 panel units = 52 px)");
    g.scale = 1.f;
    check (g.zoneAt (cx, cy + 139.f) == Z::wheel && g.zoneAt (cx, cy + 141.f) == Z::none && g.zoneAt (180, 30) == Z::name, "zones: wheel to 140, name");

    // click = bypass, instant
    g.down (cx, cy, 1000, 0.4f);
    auto a = g.tick (1100);   check (! a.any(), "no action while the press is short");
    a = g.up (cx + 1, cy + 1, 1150);
    check (a.toggleBypass && ! a.openSettings && ! a.setAmount, "click the centre (150 ms, moved 1.4) = bypass toggle");
    g.down (cx, cy, 0, 0.4f); a = g.up (cx, cy, 199);
    check (a.toggleBypass && ! a.openSettings, "released at 199 ms = click");
    // hold = SETTINGS
    g.down (cx, cy, 0, 0.4f);
    check (std::abs (g.holdProgress (100) - 0.5f) < 1e-6f, "hold glow at 100 ms = half strength", str (g.holdProgress (100)));
    a = g.tick (199.9); check (! a.openSettings, "not open at 199.9 ms");
    a = g.tick (200);   check (a.openSettings, "hold 200 ms opens SETTINGS (while still pressed)");
    a = g.tick (250);   check (! a.openSettings, "opens once");
    a = g.up (cx, cy, 400); check (! a.toggleBypass && ! a.openSettings, "release after the hold does not toggle bypass");
    g.down (cx, cy, 0, 0.4f); a = g.up (cx, cy, 200);
    check (a.openSettings && ! a.toggleBypass, "released exactly at 200 ms = hold (SETTINGS), not a click");
    // drag from the centre
    g.down (cx, cy, 0, 0.4f);
    a = g.move (cx + 2, cy + 2, 20, false); check (! a.beginDrag && ! a.setAmount, "moved 2.8: still a click");
    a = g.move (cx + 4, cy, 30, false);
    check (a.beginDrag && a.setAmount && std::abs (a.amount - (0.4f + 4.f / 250.f)) < 1e-6f, "moved 4 from the centre: drag starts, amount follows", str (a.amount));
    check (g.holdProgress (100) < 0.f, "no hold glow while dragging");
    a = g.tick (500); check (! a.openSettings, "a drag never opens SETTINGS");
    a = g.up (cx + 4, cy, 600); check (a.endDrag && ! a.toggleBypass, "release after a drag: no bypass");
    // drag on the wheel: up/right = more, Shift = fine
    g.down (cx + 60, cy, 0, 0.2f);
    a = g.move (cx + 60, cy - 50, 50, false); check (a.setAmount && std::abs (a.amount - 0.4f) < 1e-6f, "drag up 50 on the wheel: +0.2", str (a.amount));
    a = g.move (cx + 60, cy - 50, 60, true);  check (std::abs (a.amount - 0.25f) < 1e-6f, "Shift: four times finer", str (a.amount));
    g.up (cx + 60, cy - 50, 70);
    g.down (cx + 200, cy, 0, 0.2f); a = g.move (cx + 260, cy, 10, false); check (! a.setAmount, "no drag outside the wheel"); g.up (cx + 260, cy, 20);
    // a press that leaves the centre without dragging does nothing
    g.down (cx + 25, cy, 0, 0.4f); a = g.up (cx + 27.5f, cy, 50); check (! a.any(), "press in the centre, release just outside: nothing");
    // double-click, mouse wheel, name
    check (g.doubleClick (cx + 60, cy).resetDefault && ! g.doubleClick (cx, cy).resetDefault && ! g.doubleClick (20, 380).resetDefault,
           "double-click on the wheel (not the centre) = default");
    a = g.wheel (cx, cy - 80, 0.5f, 0.4f); check (a.setAmount && std::abs (a.amount - 0.45f) < 1e-6f, "mouse wheel on the wheel: +0.1 per unit");
    check (! g.wheel (10, 390, 1.f, 0.4f).setAmount, "mouse wheel off the wheel: nothing");
    g.down (180, 30, 0, 0.4f); check (g.up (182, 31, 80).openCredits, "click the name = CREDITS");
    g.down (180, 30, 0, 0.4f); check (! g.up (180, 60, 80).openCredits, "press the name, release elsewhere: nothing");

    // ---- SETTINGS exit area: three blocks, margin 10
    rack::SettingsArea area;
    for (auto& b : L["settingsControls"]["blocks"].arr) area.blocks.push_back ({ b["x"].f(), b["y"].f(), b["w"].f(), b["h"].f() });
    const float blocks[3][4] = { { 63.88f, 40.83f, 232.24f, 106.34f }, { 78.66f, 146.17f, 202.68f, 58.f }, { 41.f, 203.17f, 278.f, 160.f } };
    bool blocksSame = area.blocks.size() == 3 && L["settingsControls"]["margin"].num == 10;
    for (size_t i = 0; i < area.blocks.size() && blocksSame; ++i)
    {
        const auto& b = area.blocks[i];
        blocksSame = std::abs (b.x - blocks[i][0]) < .01f && std::abs (b.y - blocks[i][1]) < .01f && std::abs (b.w - blocks[i][2]) < .01f && std::abs (b.h - blocks[i][3]) < .01f;
    }
    check (blocksSame, "controls area = three blocks (LCD; soft keys joined; keypad) with 10 px margin");
    bool keysInside = true;
    for (auto* list : { &L["softkeys"].arr, &L["keypad"].arr })
        for (auto& kk : *list)
            for (float fx : { 0.f, 1.f }) for (float fy : { 0.f, 1.f })
                keysInside = keysInside && area.inControls (kk["x"].f() + fx * kk["w"].f(), kk["y"].f() + fy * kk["h"].f());
    const auto& lc = L["lcd"];
    keysInside = keysInside && area.inControls (lc["x"].f(), lc["y"].f()) && area.inControls (lc["x"].f() + lc["w"].f(), lc["y"].f() + lc["h"].f());
    check (keysInside, "every key corner and the LCD lie inside the controls area");
    check (area.inControls (180, 190) && area.inControls (130, 167), "gaps between soft keys and towards the keypad are inside (no accidental exit)");
    check (! area.inControls (60, 167) && ! area.inControls (300, 167), "beside the soft-key block (the steps) is outside = exit");
    check (area.inControls (42, 250) && ! area.inControls (40, 250) && ! area.inControls (180, 380) && ! area.inControls (20, 20),
           "margin edge left of the keypad; below the keypad and corners are outside");
    const auto& th = L["titleHotspot"];
    check (! area.inControls (th["x"].f() + th["w"].f() / 2, th["y"].f() + th["h"].f() / 2), "the SETTINGS title is outside the controls (closes too)");

    // ---- window switching through the unit runner: the new window is used
    rack::UnitRunner<M> run; float pl[] = { 1.f, 9.f, -9.f, 50.f, 100.f };
    run.prepare (48000.0, 128, pl, false);
    std::vector<float> l (48000), rr (48000);
    for (size_t i = 0; i < l.size(); ++i) l[i] = rr[i] = 0.5f * (float) std::sin (2 * detunedsp::kPi * 220.0 * (double) i / 48000.0);
    for (size_t i = 0; i < l.size(); i += 128) { if (i == 12032) pl[gWindow] = 80.f; run.process (l.data() + i, rr.data() + i, 2, 128, pl, false); }
    check (run.getEngine().windowInUseMs() == 80.f && run.latencySamples() == 0 && run.tailSeconds() == 0.2, "window change reaches the engine; latency 0, tail 0.2 s");

    // ==== Space and Ambient
    const WantRow spaceRows[4] = {
        { "decay",    "s",  0.3f,   8.f, 1.8f, "DCY", "DECAY          1.8 S", "DECAY          8.0 S" },
        { "size",     "%",  0.f,  100.f, 60.f, "SIZ", "SIZE            60 %", "SIZE           100 %" },
        { "predelay", "ms", 0.f,  250.f, 20.f, "PRE", "PRE-DELAY      20 MS", "PRE-DELAY     250 MS" },
        { "tone",     "%",  0.f,  100.f, 60.f, "TON", "TONE            60 %", "TONE           100 %" } };
    const WantRow ambientRows[4] = {
        { "decay",    "s",  2.f,   60.f, 9.f,  "DCY", "DECAY          9.0 S", "DECAY         60.0 S" },
        { "tone",     "%",  0.f,  100.f, 55.f, "TON", "TONE            55 %", "TONE           100 %" },
        { "mod",      "%",  0.f,  100.f, 45.f, "MOD", "MOD             45 %", "MOD            100 %" },
        { "shimmer",  "%",  0.f,  100.f, 0.f,  "SHM", "SHIMMER          0 %", "SHIMMER        100 %" } };
    checkReverbUnit<space::Module> ("space", "SPACE", "JF Blueberry Hall Reverb", 0.21f, spaceRows);
    checkReverbUnit<ambient::Module> ("ambient", "AMBIENT", "JF Grape Escape Ambient", 0.41f, ambientRows);

    // ==== Gate
    {
        using G = gate::Module; const std::string who = "GATE: ";
        const WantRow rows[4] = {
            { "hold",    "ms", 0.f,  500.f, 10.f,  "HLD", "HOLD           10 MS", "HOLD          500 MS" },
            { "release", "ms", 10.f, 500.f, 50.f,  "REL", "RELEASE        50 MS", "RELEASE       500 MS" },
            { "range",   "dB", 6.f,  80.f,  50.f,  "RNG", "RANGE          50 DB", "RANGE          80 DB" },
            { "humcut",  "Hz", 20.f, 300.f, 100.f, "CUT", "HUM CUT       100 HZ", "HUM CUT       300 HZ" } };
        checkUnitTable<G> ("gate", "GATE", "JF Lime Out Gate", rows);
        const auto& t = G::param (0);
        check (std::string (t.key) == "threshold" && t.min == -80.f && t.max == -30.f && t.def == -65.f && rack::toPosition (t, t.def) == .3f && std::string (t.unit) == "dB", who + "knob = Threshold -80 to -30 dB, start value -65 = 30 % of the way");
        check (rack::hostText (t, -80.f) == "Off" && rack::hostText (t, -79.9f) == "-79.9 dB" && rack::hostText (t, -60.f) == "-60.0 dB" && rack::hostText (t, -30.f) == "-30.0 dB", who + "host text: Off, -79.9 dB ... -30.0 dB", rack::hostText (t, -79.9f));
        check (rack::isMinText (t, "off") && rack::isMinText (t, " OFF ") && ! rack::isMinText (t, "-60 dB") && ! rack::isMinText (t, "") && ! rack::isMinText (space::Module::param (1), ""), who + "typed \"off\" is understood");
        float gp[5] = { -80.f, 30, 120, 60, 100 }; const auto off = G::settings (gp); gp[0] = -79.9f; const auto on = G::settings (gp);
        check (off.off && ! on.off && on.thresholdDb == -79.9f && on.holdMs == 30 && on.releaseMs == 120 && on.rangeDb == 60 && on.humCutHz == 100, who + "fully left = off; every row reaches the engine");
        // the knob: 250 panel units for the whole range, whatever the unit's numbers
        rack::KnobGesture kg; auto drag = [&] (float from, float up, bool fine) { kg.down (cx + 60, cy, 0, rack::toPosition (t, from)); const auto m = kg.move (cx + 60, cy - up, 10, fine); kg.up (cx + 60, cy - up, 20); return rack::clampParam (t, rack::fromPosition (t, m.amount)); };
        check (drag (-60, 50, false) == -50.f && drag (-60, -50, false) == -70.f && drag (-60, 50, true) == -57.5f && drag (-60, -100, false) == -80.f && drag (-60, 999, false) == -30.f,
               who + "drag 50 up = +10 dB, Shift +2.5 dB, 100 down = off, stops at -30", str (drag (-60, 50, false)));
        const auto wh = kg.wheel (cx + 60, cy, 0.5f, rack::toPosition (t, -60)); check (rack::clampParam (t, rack::fromPosition (t, wh.amount)) == -57.5f, who + "mouse wheel: 0.1 of the range per unit");
        check (rack::HasOpenSignal<G::Engine>::value && ! rack::HasOpenSignal<M::Engine>::value && ! rack::HasOpenSignal<space::Module::Engine>::value, "only the gate has a gate-open signal");
        check (rack::UnitRunner<G>::hasKey && ! rack::UnitRunner<M>::hasKey && ! rack::UnitRunner<space::Module>::hasKey && ! rack::UnitRunner<ambient::Module>::hasKey && ! rack::UnitRunner<toy::Crossfade>::hasKey, "only the gate has a key (sidechain) input");
    }
    {
        bool exact = true; for (int i = 0; i <= 100000; ++i) { const float x = (float) i / 100000.f; exact = exact && rack::toPosition (P (gMix), x) == x && rack::fromPosition (P (gMix), x) == x; }
        check (exact && rack::fromPosition (P (gMix), 1.2f) == 1.f && rack::fromPosition (P (gMix), -0.1f) == 0.f, "Mix knobs: position = value, bit for bit");
        check (! rack::ContractCheck<PercentInDb>::problems().empty() && ! rack::ContractCheck<OffOnRow>::problems().empty(), "contract check refuses a dB knob shown in % and \"Off\" on a SETTINGS row", rack::ContractCheck<PercentInDb>::problems() + " / " + rack::ContractCheck<OffOnRow>::problems());
        rack::UnitRunner<M> gr; check (gr.signalOpen(), "units without that signal count as open");
    }

    // ==== Delay: table, the two rows with their own rules, tempo
    {
        using D = delay::Module; using namespace delay; const std::string who = "DELAY: ";
        check (rack::ContractCheck<D>::problems().empty(), who + "passes the contract check", rack::ContractCheck<D>::problems());
        check (std::string (D::id) == "delay" && std::string (D::shortName) == "DELAY" && std::string (D::fullName) == "JF Cherry Echo Delay", who + "identity");
        struct W { const char* key; float min, max, def; }; const W want[7] = { { "mix", 0, 1, .2f }, { "time", 20, 2000, 500 }, { "sync", 0, 8, 6 }, { "feedback", 0, 90, 35 }, { "tone", 0, 100, 70 }, { "mode", 0, 3, 0 }, { "duck", 0, 1, 0 } };
        std::string wrong; for (int i = 0; i < 7; ++i) { const auto& t = D::param (i); if (std::string (t.key) != want[i].key || t.min != want[i].min || t.max != want[i].max || t.def != want[i].def || t.integer == (i == 0)) wrong += std::string (" ") + t.key; }
        std::string words; for (int i : { 2, 5, 6 }) for (int w = 0; w <= (int) D::param (i).max; ++w) words += std::string (D::param (i).words[w]) + " ";
        check (D::kNumParams == 7 && wrong.empty() && words == "Off 1/16 1/8T 1/8 1/4T 1/8. 1/4 1/4. 1/2 Normal Ping-Pong Golden Dotted Off On ", who + "ranges, start values and host words as specified", wrong + " " + words);

        auto dk = rack::Keypad::forUnit<D>(); float a[4], b[4]; double bpm = 0; int n1 = 0, n2 = 0;      // a, b: first and second parameter by row
        const auto start = [&] { a[0] = 500; b[0] = 6; a[1] = 35; a[2] = 70; a[3] = 0; b[3] = 0; b[1] = b[2] = 0; dk.open(); };
        const auto say = [&] (std::initializer_list<const char*> keys) { rack::Keypad::Result last; for (auto* q : keys) { const int rw = dk.row; last = dk.press (q, a, b, bpm); if (last.commit) { a[rw] = last.value; ++n1; } if (last.commit2) { b[rw] = last.value2; ++n2; } } return last; };
        const auto show = [&] (int i) { return dk.line (i, a, 20, b, bpm); };
        const auto is = [&] (int rw, const char* text) { return show (rw) == text; };
        start();
        check (is (0, "TIME     1/4  500 MS") && is (1, "FEEDBACK        35 %") && is (2, "TONE            70 %") && is (3, "MODE          NORMAL") && is (4, " TIM  FBK  TON  MDE "), who + "LCD at the start", show (0) + "|" + show (3));
        a[3] = 1; b[3] = 1; check (is (3, "MODE  PING-PONG+DUCK"), who + "LCD: the longest MODE line fits", show (3)); a[3] = 0; b[3] = 0;
        // type a number: 2, 4, 8, 16 = note value; 20 to 2000 = ms; anything else nothing
        bpm = 120; const std::pair<const char*, const char*> notes[] = { { "2", "TIME     1/2 1000 MS" }, { "8", "TIME     1/8  250 MS" }, { "4", "TIME     1/4  500 MS" } }; std::string bad3;
        for (auto& q : notes) { say ({ "TIM", q.first, "ENT" }); if (! is (0, q.second) || a[0] != 500) bad3 += " " + show (0); }
        say ({ "1", "6", "ENT" }); if (! is (0, "TIME    1/16  125 MS")) bad3 += show (0);
        say ({ "3", "5", "0", "ENT" }); if (! is (0, "TIME          350 MS") || a[0] != 350 || b[0] != 0) bad3 += show (0);
        say ({ "2", "0", "0", "0", "ENT" }); if (! is (0, "TIME         2000 MS")) bad3 += show (0);
        say ({ "2", "0", "ENT" }); if (! is (0, "TIME           20 MS")) bad3 += show (0);
        check (bad3.empty(), who + "TIME: 2, 4, 8, 16 are note values, 20 and up milliseconds; the last one entered wins", bad3);
        start(); n1 = n2 = 0; int valid = 0; for (int n = 0; n <= 2500; ++n) { rack::RowState st; st.first = 500; st.second = 6; if (TimeRow::enter (n, st)) { ++valid; const bool note = n == 2 || n == 4 || n == 8 || n == 16; if (note ? st.first != 500 || st.second == 0 : st.first != (float) n || st.second != 0) valid += 10000; } }
        say ({ "5", "ENT" }); say ({ "1", "9", "ENT" }); say ({ "2", "0", "0", "1", "ENT" }); say ({ "0", "ENT" }); say ({ "ENT" }); say ({ "+/-" });
        check (valid == 1981 + 4 && n1 == 0 && n2 == 0 && ! dk.editing && is (0, "TIME     1/4  500 MS"), who + "TIME: 0, 5, 19, 2001 and +/- change nothing", str ((float) valid));
        say ({ "1", "2", "3", "4", "5" }); check (show (0) == "TIME        1234_ MS", who + "TIME takes four digits, with MS while typing", show (0)); say ({ "CXL", "8" }); check (show (0) == "TIME              8_", who + "a number that can only be a note value: no MS", show (0)); say ({ "DEL", "1", "2", "3", "4" }); say ({ "DEL", "DEL", "CXL" }); check (! dk.editing, who + "CXL drops them");
        // "." : straight, dotted, triplet
        std::string walk; start(); for (int i = 0; i < 3; ++i) { say ({ "." }); walk += show (0).substr (4, 8) + show (0).substr (12) + ";"; } say ({ "8", "ENT" }); for (int i = 0; i < 3; ++i) { say ({ "." }); walk += show (0).substr (4, 8) + show (0).substr (12) + ";"; }
        check (walk == "    1/4.  750 MS;    1/4T  333 MS;     1/4  500 MS;    1/8.  375 MS;    1/8T  167 MS;     1/8  250 MS;", who + "\".\" walks 1/4 and 1/8 through straight, dotted, triplet", walk);
        n1 = n2 = 0; say ({ "2", "ENT" }); n2 = 0; say ({ "." }); say ({ "1", "6", "ENT" }); n2 = 0; say ({ "." }); say ({ "3", "0", "0", "ENT" }); n1 = n2 = 0; say ({ "." }); check (n1 == 0 && n2 == 0, who + "\".\" does nothing on 1/2, 1/16 and milliseconds");
        say ({ "8", "." }); check (is (0, "TIME    1/8.  375 MS") && ! dk.editing, who + "8 then \".\" = 1/8 dotted at once", show (0));
        // +1 / -1: the next note value by length, or 1 ms
        start(); say ({ "1", "6", "ENT" }); walk.clear(); for (int i = 0; i < 9; ++i) { walk += show (0).substr (8, 5); say ({ "+1" }); } check (walk == "1/16 1/8T  1/8 1/4T 1/8.  1/4 1/4.  1/2  1/2 ", who + "+1 walks to the next longer note value and stops at 1/2", walk);
        for (int i = 0; i < 9; ++i) say ({ "-1" });
        check (b[0] == 1, who + "-1 back to 1/16, stops there");
        double lastMs = 0; bool up = true; for (int i = 1; i < 9; ++i) { const double ms = delaydsp::gapMs (i, 500, 100); up = up && ms > lastMs; lastMs = ms; } check (up, who + "the list runs from short to long");
        say ({ "3", "5", "0", "+1" }); check (a[0] == 351 && b[0] == 0, who + "350 then +1 = 351 ms"); say ({ "-1" }); say ({ "-1" }); check (a[0] == 349, who + "-1 on milliseconds");
        a[0] = 2000; say ({ "+1" }); check (a[0] == 2000, who + "stops at 2000 ms"); a[0] = 20; say ({ "-1" }); check (a[0] == 20, who + "stops at 20 ms");
        // the gap you hear, whatever the tempo
        start(); bpm = 0; check (is (0, "TIME     1/4  500 MS"), who + "no tempo yet: the stored time"); bpm = 90; check (is (0, "TIME     1/4  667 MS"), who + "90 BPM"); bpm = 25; check (is (0, "TIME     1/4 1200 MS"), who + "25 BPM: halved to fit", show (0));
        // MODE
        bpm = 120; start(); say ({ "MDE", "3", "ENT" }); check (is (3, "MODE          GOLDEN") && a[3] == 2, who + "MODE 3 = GOLDEN"); say ({ "." }); check (is (3, "MODE     GOLDEN+DUCK"), who + "\".\" switches ducking on"); say ({ "." }); check (b[3] == 0, who + "and off");
        say ({ "+1" }); check (is (3, "MODE          DOTTED"), who + "+1: next mode");
        {   // the round of eight
            const char* const eight[8] = { "NORMAL", "PING-PONG", "GOLDEN", "DOTTED", "NORMAL+DUCK", "PING-PONG+DUCK", "GOLDEN+DUCK", "DOTTED+DUCK" }; const auto reads = [&] (int i) { const std::string t = eight[i]; return is (3, ("MODE" + std::string (16 - t.size(), ' ') + t).c_str()); };
            a[3] = b[3] = 0; bool up = reads (0), dn = true, typed = true; for (int i = 1; i <= 8; ++i) { say ({ "+1" }); up = up && reads (i % 8); } for (int i = 7; i >= 0; --i) { say ({ "-1" }); dn = dn && reads (i); }
            check (up, who + "+1 goes round through the eight, the last four with ducking"); check (dn, who + "-1 the same way back, NORMAL to DOTTED+DUCK first");
            for (int from : { 1, 8 }) for (int i = 0; i < 8; ++i) { const std::string k = std::to_string (i + 1); say ({ from == 1 ? "1" : "8", "ENT" }); say ({ k.c_str(), "ENT" }); typed = typed && reads (i) && a[3] == (float) (i % 4) && b[3] == (float) (i / 4); } check (typed, who + "typing 1 to 8 gives each of them, 1 to 4 without ducking");
            say ({ "8", "+1" }); const bool wrap = reads (0); say ({ "1", "-1" }); check (wrap && reads (7), who + "+1 and -1 count from a typed number, round the corner too"); say ({ "." }); check (reads (3), who + "\".\" on DOTTED+DUCK = DOTTED"); a[3] = b[3] = 0;
            check (! D::row (3).rules->holdRepeats && D::row (0).rules->holdRepeats, who + "MODE takes one step per press; TIME runs on while held");
        }
        n1 = n2 = 0; say ({ "0", "ENT" }); say ({ "9", "+1" }); say ({ "CXL" }); check (n1 == 0 && n2 == 0, who + "MODE: 0 and 9 do nothing"); say ({ "2", "." }); check (a[3] == 1 && b[3] == 1, who + "2 then \".\" = PING-PONG with ducking");
        say ({ "FBK", ".", "9", "9", "9", "9", "ENT" }); check (a[1] == 90 && dk.row == 1, who + "the plain rows work as in the other units (\".\" ignored, three digits, clamped)");
        say ({ "TON", "4", "2", "ENT" }); check (a[2] == 42 && n1 > 0, who + "TONE 42");
        check (! rack::ContractCheck<WordsOnPlainRow>::problems().empty() && ! rack::ContractCheck<SecondTwice>::problems().empty(), "contract check refuses words on a plain row and one parameter in two rows", rack::ContractCheck<WordsOnPlainRow>::problems() + " / " + rack::ContractCheck<SecondTwice>::problems());
        std::string noGlyph; for (int m = 0; m < 4; ++m) for (int s8x = 0; s8x < 9; ++s8x) { a[3] = (float) m; b[3] = 1; b[0] = (float) s8x; for (int i = 0; i < 5; ++i) { const auto t = show (i); if (t.size() != 20) noGlyph += " length " + t; for (char c : t) if (c != ' ' && rack::lcdGlyph (c) == rack::lcdGlyph (' ')) noGlyph += c; } }
        check (noGlyph.empty(), who + "every LCD line has 20 cells and only characters the font has", noGlyph);
        // tempo through the runner
        check (rack::UnitRunner<D>::usesTempo && ! rack::UnitRunner<M>::usesTempo && ! rack::UnitRunner<space::Module>::usesTempo && ! rack::UnitRunner<ambient::Module>::usesTempo && ! rack::UnitRunner<gate::Module>::usesTempo, "only the delay follows the tempo");
        check (rack::UnitRunner<D>::ownBypass && ! rack::UnitRunner<D>::hasKey, who + "own bypass, no key input");
        rack::UnitRunner<D> tr; check (tr.tempo() == 0, "tempo: 0 until the host sends one"); tr.setTempo (128.5); for (double x : { 0.0, -3.0, 1e9, std::nan (""), HUGE_VAL }) tr.setTempo (x); check (tr.tempo() == 128.5, "tempo: 0, negative, absurd and NaN keep the last good one");
        float dp[7] = { .2f, 500.4f, 6, 95, 70.6f, 7, 1 }; delaydsp::Engine e; D::apply (e, dp); check (e.tailSeconds() > 9 && e.tailSeconds() < 150, who + "values off the grid or out of range are rounded and clamped", str ((float) e.tailSeconds()));
    }

    // ==== art data (tools/units/<id>.json and the generated layout) against the unit tables
    {   // one version number: CMakeLists.txt. The cards were drawn for it (else: run the art tools again), and every plugin uses it
        std::ifstream in (root + "/CMakeLists.txt"); std::string t ((std::istreambuf_iterator<char> (in)), {}), bad; const auto at = t.find ("\nproject("), v = t.find ("VERSION ", at) + 8;
        const std::string ver = t.substr (v, t.find_first_of (" )", v) - v); std::string shown = ver; if (std::count (shown.begin(), shown.end(), '.') == 2 && shown.substr (shown.rfind ('.')) == ".0") shown.resize (shown.rfind ('.'));
        for (auto* id : { "gate", "detune", "delay", "space", "ambient" }) if (layoutOf (root, id)["card"]["version"].str != shown) bad += std::string (id) + " ";
        int fixed = 0; for (size_t p = 0; (p = t.find ("VERSION ", p)) != std::string::npos; p += 8) fixed += std::isdigit ((unsigned char) t[p + 8]) != 0;
        check (bad.empty() && fixed == 2, "version " + ver + " stands in CMakeLists.txt only; the cards show " + shown, bad + std::to_string (fixed));      // 2: cmake_minimum_required and project
    }
    checkArtData<M> (root, "+/-", true); checkArtData<gate::Module> (root, "+/-", false); checkArtData<space::Module> (root, ".", true); checkArtData<ambient::Module> (root, ".", true); checkArtData<delay::Module> (root, ".", true);

    // ==== contract additions for the reverbs, on the test unit
    using T = toy::OwnBypass;
    check (rack::ContractCheck<T>::problems().empty(), "test unit with decimals passes the contract check", rack::ContractCheck<T>::problems());
    check (! rack::ContractCheck<ContinuousRow>::problems().empty(), "contract check refuses a row on a continuous parameter", rack::ContractCheck<ContinuousRow>::problems());
    check (! rack::ContractCheck<OffGrid>::problems().empty(), "contract check refuses a default off the 0.1 grid", rack::ContractCheck<OffGrid>::problems());

    // ---- keypad with decimals. tv = current values by row: decay, long, trim, pre-delay
    auto tk = rack::Keypad::forUnit<T>(); float tv[4] = { 1.8f, 9.f, 0.f, 20.f };
    auto tt = [&] (std::initializer_list<const char*> keys) { rack::Keypad::Result last; for (auto* s : keys) { last = tk.press (s, tv); if (last.commit) tv[tk.row] = last.value; } return last; };
    auto lcd = [&] (int i) { return tk.line (i, tv); };
    tk.open();
    check (lcd (0) == "DECAY          1.8 S" && lcd (1) == "LONG           9.0 S" && lcd (2) == "TRIM         +0.0 DB" && lcd (3) == "PRE-DELAY      20 MS", "LCD: one decimal, whole numbers unchanged",
           lcd (0) + "|" + lcd (1) + "|" + lcd (2));
    r = tt ({ "DCY", "2", ".", "5" });              check (! r.commit && lcd (0) == "DECAY         2.5_ S", "typing 2 . 5 shows 2.5_", lcd (0));
    r = tt ({ "ENT" });                             check (r.commit && r.param == 1 && tv[0] == 2.5f, "ENT takes 2.5");
    r = tt ({ "4", "ENT" });                        check (tv[0] == 4.f, "a whole number needs no point");
    r = tt ({ ".", "7", "ENT" });                   check (tv[0] == 0.7f, ". 7 = 0.7");
    r = tt ({ "3", ".", ".", "2", "9", "ENT" });    check (tv[0] == 3.2f, "one point, one digit after it");
    r = tt ({ "5", ".", "6", "DEL", "DEL", "ENT" }); check (tv[0] == 5.f, "DEL removes the digit, then the point");
    r = tt ({ "0", "ENT" });                        check (tv[0] == 0.3f, "0 clamps to 0.3");
    r = tt ({ "9", ".", "9", "ENT" });              check (tv[0] == 8.f, "9.9 clamps to 8.0");
    r = tt ({ "LNG", "1", "2", "3", ".", "4", "DEL", "DEL" }); check (lcd (1) == "LONG           12_ S", "3 digits in all", lcd (1));
    tt ({ "CXL" });
    r = tt ({ "TRM", "1", ".", "5", "+/-", "ENT" }); check (tv[2] == -1.5f && lcd (2) == "TRIM         -1.5 DB", "sign and decimals together", lcd (2));
    r = tt ({ "PRE", ".", "5", "ENT" });            check (tv[3] == 5.f, ". does nothing on a whole-number row");
    // every step of 0.1 up and down: exact values, no drift, stops at the ends
    tk.press ("LNG", tv); tv[1] = 2.f; int steps = 0; bool exact = true;
    while (tv[1] < 60.f && steps < 1000) { tt ({ "+1" }); ++steps; exact = exact && tv[1] == (float) (20 + steps) / 10.f; }
    check (steps == 580 && exact, "+1 from 2.0 to 60.0 = 580 steps of 0.1, no drift", str ((float) steps));
    tt ({ "+1" }); check (tv[1] == 60.f, "stops at the maximum");
    while (tv[1] > 2.f && steps > 0) { tt ({ "-1" }); --steps; exact = exact && tv[1] == (float) (20 + steps) / 10.f; }
    check (steps == 0 && exact, "and back down to 2.0");
    // typed value, then fine adjust without ENT (base value on the keypad, then +/-)
    r = tt ({ "DCY", "3", "+1" });                  check (r.commit && std::abs (tv[0] - 3.1f) < 1e-6f, "3 then +1 = 3.1 (counts from the typed value)", str (tv[0]));
    r = tt ({ "PRE", "8", "0", "-1" });             check (r.commit && tv[3] == 79.f, "80 then -1 = 79 on a whole-number row");
    v[0] = 9.f; r = type ({ "L", "2", "0", "+1" }); check (v[0] == 21.f, "whole numbers: 20 then +1 = 21");
    // a host program running with a comma locale must not change the display or the typing
    for (auto* loc : { "de_DE.UTF-8", "nl_NL.UTF-8", "German", "Dutch" })
        if (std::setlocale (LC_NUMERIC, loc) != nullptr)
        {
            char b[16]; std::snprintf (b, sizeof b, "%.1f", 1.5);
            tt ({ "DCY", "2", ".", "5", "ENT" });
            check (tv[0] == 2.5f && lcd (0) == "DECAY          2.5 S", std::string ("comma locale ") + loc + " (printf gives " + b + "): LCD and typing unchanged", lcd (0));
            break;
        }
    std::setlocale (LC_NUMERIC, "C");

    // ---- held +1 / -1: 400 ms, then every 65 ms
    check (I["keyRepeat"]["delayMs"].num == 400 && I["keyRepeat"]["intervalMs"].num == 65, "layout.json: key repeat 400 / 65 ms");
    {
        rack::KeyRepeat kr; int n = 0;
        check (! kr.tick (1e6, true), "no steps without a press");
        kr.down (1000); check (! kr.tick (1399, true) && kr.tick (1400, true) && ! kr.tick (1464, true) && kr.tick (1465, true), "first repeat at 400 ms, next 65 ms later");
        kr.down (0); for (double t = 0; t < 2350; t += 1000.0 / 60) n += kr.tick (t, true);
        check (n == 30, "60 Hz timer: 30 repeats in the 1950 ms after the delay (average rate kept)", str ((float) n));
        kr.down (0); check (kr.tick (5000, true) && ! kr.tick (5001, true) && kr.tick (5065, true), "after a 5 s stall: one step, not a jump");
        kr.down (0); check (! kr.tick (400, false) && ! kr.tick (465, false) && kr.tick (530, true), "pointer off the key: paused; back on: goes on");
        kr.up(); check (! kr.active() && ! kr.tick (1000, true), "release stops");
    }

    // ---- own bypass: impulse at 0; bypass from sample 250; a second impulse (0.8) at 320 while bypassed; back on at 650
    check (rack::UnitRunner<toy::OwnBypass>::ownBypass && ! rack::UnitRunner<toy::Crossfade>::ownBypass && ! rack::UnitRunner<M>::ownBypass,
           "own bypass only for engines with setBypassed; Detune keeps the crossfade");
    auto runToy = [] (auto& rn, int block, int outCh)
    {
        std::vector<float> a1 (1000, 0.f), b1; a1[0] = 1.f; a1[320] = 0.8f; b1 = a1; const float tp[5] = { 0.3f, 1.8f, 9.f, 0.f, 20.f };
        rn.prepare (48000.0, block, tp, false);
        for (int i = 0; i < 1000;)
        {
            const int edge = i < 250 ? 250 : i < 650 ? 650 : 1000, m = std::min (block, edge - i);
            rn.process (a1.data() + i, outCh == 2 ? b1.data() + i : nullptr, 2, m, tp, i >= 250 && i < 650); i += m;
        }
        return a1;
    };
    std::vector<float> want (1000, 0.f);
    for (int e = 0; e < 10; ++e) want[(size_t) (e * toy::kPeriod)] = std::pow (0.5f, (float) e);   // the first impulse rings on through the bypass
    want[320] += 0.8f;                                                                             // the second one: dry only, never echoed
    bool own = true;
    for (int block : { 1, 7, 64, 1000 }) for (int ch : { 1, 2 }) { rack::UnitRunner<toy::OwnBypass> rn; own = own && runToy (rn, block, ch) == want; }
    check (own, "own bypass: tail rings out at full level, new playing dry, not echoed afterwards (blocks 1/7/64/1000, mono and stereo out)");
    {
        rack::UnitRunner<toy::Crossfade> rn; const auto o = runToy (rn, 64, 2);
        check (o[200] == 0.25f && o[300] > 0.f && o[300] < 0.125f && o[700] > 0.f && o[720] > 0.f, "same engine without setBypassed: the 10 ms crossfade, as before");
    }
    {   // bypassed from the start: nothing enters the tank
        rack::UnitRunner<toy::OwnBypass> rn; const float tp[5] = { 0.3f, 1.8f, 9.f, 0.f, 20.f }; std::vector<float> a1 (400, 0.f), b1; a1[0] = 1.f; b1 = a1; const auto in = a1;
        rn.prepare (48000.0, 64, tp, true);
        for (int i = 0; i < 400; i += 50) rn.process (a1.data() + i, b1.data() + i, 2, 50, tp, true);
        check (a1 == in && b1 == in, "loaded while bypassed: output = input bit for bit");
    }

    // ---- the knob readout
    checkReadoutTimes();
    checkReadout<gate::Module> (root); checkReadout<detune::Module> (root); checkReadout<delay::Module> (root); checkReadout<space::Module> (root); checkReadout<ambient::Module> (root);

    std::printf ("%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
