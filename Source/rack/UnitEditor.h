// UnitEditor.h - generic front panel of a unit (native JUCE, renders headlessly). Everything comes from the unit's layout.json and 2x art
// (tools/unit_art.py); drawn in code: the lit halo (amount; dimmed while a gate is shut, more so while bypassed), the dimple at the knob angle, the
// centre hover highlight, the hold glow, the knob readout (rack::Readout), the lamp of a compressor, LCD characters, key pressed states.
// Interaction (rack::KnobGesture): click the centre = bypass, hold = SETTINGS, drag = amount, double-click the wheel = default, click the name =
// CREDITS. SETTINGS closes with CXL (nothing typed), Esc, a click on its title or a click outside the controls area (rack::SettingsArea). There a
// click on a line of the display is the push button of that line, and so is a click on a short name in its bottom line.
// The window can be resized by the host in proportion, and the project remembers its size; the centre hotspot keeps its on-screen size.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "UnitHost.h"
#include "KnobGesture.h"
#include "KeyRepeat.h"
#include "Readout.h"
#include "GlyphText.h"
#include "ScaledImage.h"

namespace rack
{
// Layout and pictures of one unit. A single plugin fills them from its art; the rack (Juice Factory) fills in the parts itself.
struct UnitResources
{
    UnitResources() = default;
    explicit UnitResources (const UnitArt&);

    juce::var layout;
    ScaledPicture panel, settings, credits, dimple;
    std::shared_ptr<PictureScale> scale = std::make_shared<PictureScale>();                  // one per window: the units of a rack share it
    // In a rack the panels stand on one large picture that the rack draws; `panel` and `settings` stay empty. This draws the unit's part of the
    // rack's SETTINGS picture, in panel coordinates.
    std::function<void (juce::Graphics&)> rackSettings;
    bool inRack() const { return rackSettings != nullptr; }

    void draw (juce::Graphics&, ScaledPicture&, juce::Rectangle<float> at, bool onScreen);
    void drawCard (juce::Graphics&, bool onScreen);
    static juce::Rectangle<float> rect (const juce::var& e) { return { (float) e["x"], (float) e["y"], (float) e["w"], (float) e["h"] }; }
};

// A card (after a click on a name) with its margin for glow and shadow, centred on x and on the wheel of a panel that starts at `top`
juce::Rectangle<float> cardArea (const juce::var& layoutOfUnit, float x, float top);

// A card on top of everything. A click closes it, except on its link ("card": "link" in the layout): that opens the project's page
class CardOverlay : public juce::Component
{
public:
    CardOverlay (const juce::var& card, std::function<void (juce::Graphics&)> drawCard, std::function<juce::Rectangle<float>()> whereItIs)
        : draw (std::move (drawCard)), area (std::move (whereItIs)), link (card["link"]) { setWantsKeyboardFocus (true); }
    juce::Rectangle<float> linkArea() const
    {
        const auto at = area(); if (! link.isObject()) return {};
        return { at.getX() + (float) link["x"], at.getY() + (float) link["y"], (float) link["w"], (float) link["h"] };
    }
    void paint (juce::Graphics& g) override { draw (g); }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (linkArea().contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseUp (const juce::MouseEvent& e) override { if (linkArea().contains (e.position)) openPage() (link["url"].toString()); else setVisible (false); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k != juce::KeyPress::escapeKey) return false;
        setVisible (false); return true;
    }
    // what opens a page: the browser; the tests put something else here
    static std::function<void (const juce::String&)>& openPage()
    {
        static std::function<void (const juce::String&)> f = [] (const juce::String& url) { juce::URL (url).launchInDefaultBrowser(); };
        return f;
    }
private:
    std::function<void (juce::Graphics&)> draw; std::function<juce::Rectangle<float>()> area; juce::var link;
};

class SettingsView;

class UnitPanel : public juce::Component, private juce::Timer
{
public:
    UnitPanel (UnitHost&, std::shared_ptr<UnitResources>);
    ~UnitPanel() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void setScale (float s) { gesture.scale = s; }
    float getScale() const { return gesture.scale; }
    void refresh();                                   // ~30 Hz from the editor: repaint on host automation
    void showSettings (bool);
    void showCredits (bool);
    SettingsView& getSettings() { return *settingsView; }
    bool creditsVisible() const;

    // pointer handling with explicit times (the mouse callbacks call these; tests call them directly)
    void pointerDown (juce::Point<float> p, double tMs);
    void pointerMove (juce::Point<float> p, double tMs, bool fine);
    void pointerUp (juce::Point<float> p, double tMs);
    void pointerTick (double tMs);
    void pointerDouble (juce::Point<float> p, double tMs);
    void pointerDouble (juce::Point<float> p) { pointerDouble (p, now()); }
    void pointerWheel (juce::Point<float> p, float deltaY, double tMs);
    juce::String readoutNow() const { return readoutText (host.info (0), host.getPlain (0)); }
    float readoutLevel (double tMs) const { return readout.level (tMs); }
    const KnobGesture& getGesture() const { return gesture; }
   #ifdef RACK_TEST_HOOKS
    void testHover (bool h) { hoverCentre = h; repaint(); }
    void testHold (float progress) { testHoldProgress = progress; repaint(); }
    void testReadout (float level) { testReadoutLevel = level; repaint(); }   // -1 = as it is
   #endif

private:
    void timerCallback() override;
    void apply (const KnobGesture::Actions&, double tMs);
    void drawReadout (juce::Graphics&, float level) const;
    void setAmount (float position);                  // 0-1, clamped here
    void endGesture();
    float amount() const { return toPosition (host.info (0), host.getPlain (0)); }
    static double now() { return juce::Time::getMillisecondCounterHiRes(); }

    UnitHost& host;
    std::shared_ptr<UnitResources> res;
    std::unique_ptr<SettingsView> settingsView;
    std::unique_ptr<CardOverlay> creditsView;
    KnobGesture gesture;
    float r = 118, haloR = 132, holdGlowScreenPx = 30, hoverAlpha = 0.07f;
    std::vector<std::pair<float, float>> holdGlow;   // stroke width, alpha at full hold
    Readout readout;
    GlyphText letters;
    struct { juce::Rectangle<float> box; float radius = 6, line = 1, size = 19, baseline = 363.5f; juce::Colour fill, ink; } ro;
    struct { float x = 0, y = 0, r = 0; } lamp;       // r = 0: this unit has none
    float lampLevel() const;                          // 0 = dark, 1 = full
    float lastLamp = 0;
    float lastReadout = 0, testReadoutLevel = -1;
    juce::Colour halo { 0xffffd23a };
    float lastAmount = -1, testHoldProgress = -1;
    int fadeMs = 120;
    bool hoverCentre = false, lastBypass = false, lastOpen = true, gestureOpen = false;
};

class SettingsView : public juce::Component, private juce::Timer
{
public:
    SettingsView (UnitHost&, std::shared_ptr<UnitResources>);
    ~SettingsView() override { endHold(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void visibilityChanged() override { if (! isVisible()) endHold(); }
    bool keyPressed (const juce::KeyPress&) override;
    void press (const juce::String& key);                         // as if the key was clicked
    void refresh();                                               // about 30 times a second: draws again when the display has changed
    // pointer handling with explicit times, as UnitPanel. +1 / -1 act on the press and repeat while held (one host
    // change gesture per hold); every other key acts on the release.
    void pointerDown (juce::Point<float> p, double tMs);
    void pointerMove (juce::Point<float> p);
    void pointerTick (double tMs);
    void pointerUp (juce::Point<float> p);
    void click (juce::Point<float> p);                            // down + up at one point (tests)
    juce::String lcdLine (int i) const;
    std::function<void()> onClose;
    Keypad keypad;
    const SettingsArea& area() const { return controls; }

private:
    struct Key { juce::String id; juce::Rectangle<float> r; };
    const Key* keyAt (juce::Point<float>) const;
    struct Values { float first[16] {}, second[16] {}; double tempo = 0; };   // by row; second: rows with two parameters
    Values values() const;
    void timerCallback() override;
    void stepHeld();
    void endHold();
    KeyRepeat repeat;
    juce::RangedAudioParameter* heldParam[2] {};   // their change gestures are open while +1 / -1 is held (second: rows with two)
    void openHeld (int which, int param);
    bool overKey = false;
    int arrowDown = 0;                                            // key code of an arrow key held on a row that takes one step per press
    UnitHost& host;
    std::shared_ptr<UnitResources> res;
    std::vector<Key> keys, screen;                                // screen: lines and short names of the display, with the id of their push button
    juce::String down;
    juce::Rectangle<float> lcd, title;
    SettingsArea controls;
    int cols = 20, rows = 5;
    float dot = 1.4f, inkOffset = 0.f;
    juce::Colour on, bg;
    juce::String shown;                                           // the display as refresh saw it last
};

class UnitEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    UnitEditor (juce::AudioProcessor&, UnitHost&);
    ~UnitEditor() override { stopTimer(); }
    void resized() override;
    UnitPanel& getPanel() { return panel; }
private:
    void timerCallback() override;
    void setScale (float);
    UnitHost& host;
    std::shared_ptr<UnitResources> res;
    UnitPanel panel;
    int baseW = 360, baseH = 400;
    float seenScale = 1.f;                            // the size as the project has it
    bool ready = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnitEditor)
};
} // namespace rack
