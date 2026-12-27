// Keypad.h - logic of a unit's SETTINGS screen (JUCE-free, tested in tests/unit_test.cpp). Rows, units and soft-key labels come from the unit's
// SettingsRow table.
// Soft keys select a row. CXL drops a typed value; with nothing typed it closes SETTINGS (as do Esc, a click on the
// SETTINGS title and a click outside the controls). Keypad: digits type a value (up to 3), +/- flips the sign (or flips
// the value at once when nothing is typed; ignored on rows without negative values), DEL deletes the last digit,
// ENT takes the typed value, +1 / -1 change the value at once by one step (1, or 0.1 on a row with decimals), counting
// from a typed value if there is one; the editor repeats them while held (KeyRepeat.h), except on a row
// whose rules say no. "." types a decimal point on rows
// with decimals (up to 3 digits in all, 1 after the point) and does nothing elsewhere. Values are clamped to the range.
// A row with its own rules (RowRules, UnitContract.h) decides itself what a typed number, +1 / -1 and "." mean and can change
// two host parameters at once. A typed number that means nothing there changes nothing: ENT drops it, the other keys leave it.
#pragma once
#include <string>
#include <vector>
#include "UnitContract.h"

namespace rack
{
class Keypad
{
public:
    // commit: set `param`; commit2 (rows with rules only): set `param2`, after the first one
    struct Result { bool commit = false; int param = -1; float value = 0.f; bool close = false; bool commit2 = false; int param2 = -1; float value2 = 0.f; };

    Keypad() = default;
    template <class M> static Keypad forUnit()
    {
        Keypad k;
        for (int r = 0; r < M::kNumRows; ++r) { k.rows.push_back (M::row (r)); k.info.push_back (M::param (M::row (r).param)); }
        for (auto& r : k.rows) k.info2.push_back (M::param (r.rules != nullptr ? r.rules->param2 : r.param));
        return k;
    }

    int numRows() const { return (int) rows.size(); }
    int paramOf (int r) const { return rows[(size_t) r].param; }
    int param2Of (int r) const { const auto* u = rows[(size_t) r].rules; return u != nullptr ? u->param2 : -1; }   // -1 = none
    const SettingsRow& rowInfo (int r) const { return rows[(size_t) r]; }

    int row = 0;
    bool editing = false, negative = false;
    std::string digits;

    void open() { row = 0; cancel(); }
    void cancel() { editing = false; negative = false; digits.clear(); }

    // `values` = current plain values, indexed by row. Rows with rules: `second` = values of their second parameters, also
    // indexed by row, and the tempo (0 = unknown).
    Result press (const std::string& key, const float* values, const float* second = nullptr, double tempo = 0.0)
    {
        Result r;
        const auto& t = info[(size_t) row];
        auto commitValue = [&] (float v) { r.commit = true; r.param = paramOf (row); r.value = clampParam (t, v); cancel(); };

        for (int i = 0; i < numRows(); ++i)
            if (key == rows[(size_t) i].soft) { cancel(); row = i; return r; }
        if (rows[(size_t) row].rules != nullptr && (key == "." || key == "ENT" || key == "+/-" || isStepKey (key)))
            return pressRuled (key, state (row, values, second, tempo));
        if (key.size() == 1 && key[0] >= '0' && key[0] <= '9')
        {
            if (! editing) { editing = true; negative = false; digits.clear(); }
            const auto dot = digits.find ('.');
            const auto* u = rows[(size_t) row].rules;
            const bool room = dot == std::string::npos ? digits.size() < (u != nullptr ? (size_t) u->maxDigits : 3) : digits.size() < 4 && digits.size() - dot < 2;
            if (room) digits += key;
            return r;
        }
        if (key == ".")
        {
            if (t.decimals == 0) return r;                                // whole numbers only on this row
            if (! editing) { editing = true; negative = false; digits.clear(); }
            if (digits.find ('.') == std::string::npos) digits += digits.empty() ? "0." : ".";
            return r;
        }
        if (key == "+/-")
        {
            if (t.min >= 0.f) return r;                                   // no sign on this row
            if (editing) negative = ! negative; else commitValue (-values[row]);
            return r;
        }
        if (key == "DEL") { if (editing) { if (! digits.empty()) digits.pop_back(); if (digits.empty() && ! negative) cancel(); } return r; }
        if (key == "CXL") { if (! editing) r.close = true; cancel(); return r; }   // drop typing, else close
        if (key == "ENT") { if (editing && ! digits.empty()) commitValue (typed()); else cancel(); return r; }
        if (isStepKey (key))
        {
            const float from = editing && ! digits.empty() ? clampParam (t, typed()) : values[row];
            commitValue (key == "+1" ? from + rowStep (t) : from - rowStep (t));
            return r;
        }
        return r;
    }

    bool holdRepeats() const { const auto* u = rows[(size_t) row].rules; return u == nullptr || u->holdRepeats; }   // of the active row, held +1 / -1

    static bool isStepKey (const std::string& key) { return key == "+1" || key == "-1"; }   // repeat while held

    const char* nextSoft() const { return rows[(size_t) ((row + 1) % numRows())].soft; }   // Tab

    // LCD text, `cols` wide: one line per row, then the soft-key labels centred in equal fields
    std::string line (int i, const float* values, int cols = 20, const float* second = nullptr, double tempo = 0.0) const
    {
        if (i == numRows())
        {
            const int f = cols / numRows(); std::string s;
            for (auto& rw : rows)
            {
                const int n = (int) std::string (rw.soft).size(), pad = f - n;
                const int left = pad / 2 + (pad & f & 1);                      // exactly Python's str.center
                s += std::string ((size_t) left, ' ') + rw.soft + std::string ((size_t) (pad - left), ' ');
            }
            return s.substr (0, (size_t) cols);
        }
        const auto& t = info[(size_t) i];
        std::string v;
        const auto* u = rows[(size_t) i].rules;
        if (editing && i == row)
        {
            v = (negative ? "-" : "") + digits + "_";
            if (u != nullptr && u->typedUnit != nullptr && ! digits.empty()) if (const auto* unit = u->typedUnit ((int) typed())) v += std::string (" ") + unit;
        }
        else if (u != nullptr) v = u->text (state (i, values, second, tempo));
        else v = valueText (t, values[i], t.min < 0.f);
        if (u == nullptr) v += std::string (" ") + rows[(size_t) i].lcdUnit;      // rules: the text has the unit in it
        std::string s = rows[(size_t) i].lcdName;
        const int gap = cols - (int) s.size() - (int) v.size();
        return s + std::string ((size_t) (gap > 1 ? gap : 1), ' ') + v;
    }

private:
    std::vector<SettingsRow> rows;
    std::vector<ParamInfo> info, info2;

    static RowState state (int r, const float* values, const float* second, double tempo)
    {
        RowState s; s.first = values[r]; s.second = second != nullptr ? second[r] : 0.f; s.tempo = tempo; return s;
    }

    // ENT, "." and +1 / -1 on a row with its own rules
    Result pressRuled (const std::string& key, RowState now)
    {
        Result r;
        now.first  = clampParam (info[(size_t) row], now.first);           // a host value can be a float step off a whole number
        now.second = clampParam (info2[(size_t) row], now.second);
        if (key == "+/-") return r;                                        // no signs on such a row
        const auto& u = *rows[(size_t) row].rules;
        RowState s = now;
        const bool number = editing && ! digits.empty(), known = ! number || u.enter ((int) typed(), s);
        if (key == "ENT") { cancel(); if (! number || ! known) return r; }
        else
        {
            if (! known) return r;                                         // "." and +1 / -1 count from the typed number
            if (key != ".") u.step (key == "+1" ? 1 : -1, s);
            else if (! u.point (s)) return r;
            cancel();
        }
        const auto differs = [] (float a, float b) { return a < b || b < a; };
        r.param  = paramOf (row);  r.value  = clampParam (info[(size_t) row], s.first);   r.commit  = differs (r.value, now.first);
        r.param2 = u.param2;       r.value2 = clampParam (info2[(size_t) row], s.second); r.commit2 = differs (r.value2, now.second);
        return r;
    }

    float typed() const   // digits with at most one point and one digit after it; no stof (locale)
    {
        int whole = 0, tenths = 0; bool frac = false;
        for (char c : digits)
            if (c == '.') frac = true;
            else if (frac) tenths = c - '0';
            else whole = whole * 10 + (c - '0');
        const float m = (float) (whole * 10 + tenths) / 10.f;
        return negative ? -m : m;
    }
};
} // namespace rack
