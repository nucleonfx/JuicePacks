// KnobGesture.h - click logic of a unit's front panel as a JUCE-free state machine, tested in tests/unit_test.cpp with
// explicit times.
//   click the centre (released before the hold time, moved <= the drag threshold) = bypass toggle, instant
//   press and hold the centre for the hold time                                       = open SETTINGS
//   drag anywhere on the wheel (also starting on the centre, once moved > threshold)  = amount; Shift = fine
//   double-click outside the centre (on the wheel)                                    = amount to default
//   mouse wheel on the wheel                                                          = amount
//   click the name                                                                    = CREDITS
// The amount is the knob's position, 0-1 over the full turn; the panel converts it to the unit's value (UnitContract.h,
// toPosition / fromPosition).
// Coordinates are panel units (the layout's 1x units). The centre hotspot never gets smaller than hotspotScreenPx ON SCREEN
// (below 1x: hotspotScreenPx / scale panel units); from 1x up it scales with the drawing. Times are milliseconds from any fixed origin.
// Also here: the SETTINGS exit test (a click outside the stepped controls area closes SETTINGS).
#pragma once
#include <cmath>
#include <vector>

namespace rack
{
struct Rect { float x = 0, y = 0, w = 0, h = 0; bool contains (float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };

struct GestureConfig
{
    float cx = 180, cy = 211;          // wheel centre
    float dragR = 140;                 // drag / mouse-wheel zone radius (halo radius + 8)
    float hotspotScreenPx = 26;        // centre hotspot radius on screen
    float holdMs = 200;                // press-and-hold time for SETTINGS
    float dragThreshold = 3;           // panel units moved before a press becomes a drag
    float dragPxFull = 250;            // panel units of (dx - dy) for the full amount range; Shift: x4
    float wheelStep = 0.1f;            // amount per mouse-wheel unit (JUCE deltaY)
    Rect name;                         // name hotspot (CREDITS)
};

class KnobGesture
{
public:
    enum class Zone { none, centre, wheel, name };

    struct Actions
    {
        bool toggleBypass = false, openSettings = false, openCredits = false, resetDefault = false;
        bool beginDrag = false, endDrag = false;
        bool setAmount = false; float amount = 0.f;    // unclamped; the host clamps
        bool any() const { return toggleBypass || openSettings || openCredits || resetDefault || beginDrag || endDrag || setAmount; }
    };

    GestureConfig cfg;
    float scale = 1.f;                 // on-screen pixels per panel unit

    float hotspotR() const { return cfg.hotspotScreenPx / std::fmin (scale, 1.f); }   // 26 px on screen below 1x; scales with the drawing above 1x

    Zone zoneAt (float x, float y) const
    {
        if (cfg.name.contains (x, y)) return Zone::name;
        const float r = std::hypot (x - cfg.cx, y - cfg.cy);
        if (r <= hotspotR()) return Zone::centre;
        if (r <= cfg.dragR) return Zone::wheel;
        return Zone::none;
    }

    Actions down (float x, float y, double tMs, float currentAmount)
    {
        Actions a;
        st = {}; st.active = true; st.x0 = x; st.y0 = y; st.t0 = tMs; st.zone = zoneAt (x, y); st.startAmount = currentAmount;
        return a;
    }

    Actions move (float x, float y, double tMs, bool fine)
    {
        Actions a = tick (tMs);
        if (! st.active || st.consumed) return a;
        const bool dragZone = st.zone == Zone::centre || st.zone == Zone::wheel;
        if (! st.dragging && dragZone && std::hypot (x - st.x0, y - st.y0) > cfg.dragThreshold) { st.dragging = true; a.beginDrag = true; }
        if (st.dragging)
        {
            a.setAmount = true;
            a.amount = st.startAmount + ((x - st.x0) - (y - st.y0)) / (cfg.dragPxFull * (fine ? 4.f : 1.f));   // up or right = more
        }
        return a;
    }

    // call regularly while a button is down (the editor's timer); opens SETTINGS once the hold time has passed
    Actions tick (double tMs)
    {
        Actions a;
        if (st.active && ! st.dragging && ! st.consumed && st.zone == Zone::centre && tMs - st.t0 >= cfg.holdMs)
        { st.consumed = true; a.openSettings = true; }
        return a;
    }

    Actions up (float x, float y, double tMs)
    {
        Actions a = tick (tMs);
        if (! st.active) return a;
        const auto s = st; st = {};
        if (s.dragging) { a.endDrag = true; return a; }
        if (s.consumed || a.openSettings) return a;
        if (zoneAt (x, y) != s.zone) return a;
        if (s.zone == Zone::centre) a.toggleBypass = true;
        else if (s.zone == Zone::name) a.openCredits = true;
        return a;
    }

    void cancel() { st = {}; }

    Actions doubleClick (float x, float y) const
    {
        Actions a;
        if (zoneAt (x, y) == Zone::wheel) a.resetDefault = true;
        return a;
    }

    Actions wheel (float x, float y, float deltaY, float currentAmount) const
    {
        Actions a;
        const auto z = zoneAt (x, y);
        if (z == Zone::centre || z == Zone::wheel) { a.setAmount = true; a.amount = currentAmount + deltaY * cfg.wheelStep; }
        return a;
    }

    // 0..1 while the centre is held (hold glow strength), -1 otherwise
    float holdProgress (double tMs) const
    {
        if (! st.active || st.dragging || st.consumed || st.zone != Zone::centre) return -1.f;
        return (float) std::fmin (1.0, std::fmax (0.0, (tMs - st.t0) / cfg.holdMs));
    }
    bool pressed() const { return st.active; }
    bool dragging() const { return st.dragging; }

private:
    struct State { bool active = false, dragging = false, consumed = false; float x0 = 0, y0 = 0, startAmount = 0; double t0 = 0; Zone zone = Zone::none; };
    State st;
};

// SETTINGS controls area: the union of the layout's blocks (LCD; soft keys joined to LCD and keypad; keypad), margin
// already applied by the generator. A click outside it (and outside the keys) closes SETTINGS. Not marked on screen.
struct SettingsArea
{
    std::vector<Rect> blocks;
    bool inControls (float x, float y) const { for (auto& b : blocks) if (b.contains (x, y)) return true; return false; }
};
} // namespace rack
