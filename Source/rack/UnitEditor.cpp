#include "UnitEditor.h"
#include "LcdText.h"

namespace rack
{
static constexpr float kShutDim = 0.55f;      // halo while a gate is shut (bypassed: 0.3)

UnitResources::UnitResources (const UnitArt& a)
{
    const auto picture = [] (const char* data, int size) { return ScaledPicture (juce::ImageCache::getFromMemory (data, size)); };
    layout   = juce::JSON::parse (juce::String::fromUTF8 (a.layoutJson, a.layoutJsonSize));
    panel    = picture (a.panel,    a.panelSize);
    dimple   = picture (a.dimple,   a.dimpleSize);
    settings = picture (a.settings, a.settingsSize);
    credits  = picture (a.credits,  a.creditsSize);
}

void UnitResources::draw (juce::Graphics& g, ScaledPicture& p, juce::Rectangle<float> at, bool onScreen)
{
    scale->see (g, onScreen);
    p.draw (g, at, *scale);
}

juce::Rectangle<float> cardArea (const juce::var& L, float x, float top)
{
    const auto& c = L["card"]; const float margins = 2 * (float) c["margin"], w = (float) c["w"] + margins, h = (float) c["h"] + margins;
    return { x - w / 2, top + (float) L["wheel"]["cy"] - h / 2, w, h };
}

// the card over the panel; what lies behind it gets darker, except the outline and the name
void UnitResources::drawCard (juce::Graphics& g, bool onScreen)
{
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (0, 42, 360, 358); g.setColour (juce::Colours::black.withAlpha ((float) layout["card"]["dim"]));
        g.fillRoundedRectangle (17.5f, 31.5f, 325.f, 351.f, 13.f);
    }
    g.setOpacity (1.f); draw (g, credits, cardArea (layout, (float) layout["wheel"]["cx"], 0.f), onScreen);
}

juce::AudioProcessorEditor* createUnitEditor (juce::AudioProcessor& p, UnitHost& h) { return new UnitEditor (p, h); }

//==============================================================================
UnitPanel::UnitPanel (UnitHost& h, std::shared_ptr<UnitResources> rs) : host (h), res (std::move (rs))
{
    const auto& L = res->layout;
    setSize ((int) L["size"][0], (int) L["size"][1]);
    auto& c = gesture.cfg;
    c.cx = (float) L["wheel"]["cx"]; c.cy = (float) L["wheel"]["cy"]; r = (float) L["wheel"]["r"];
    haloR = (float) L["halo"]["r"];
    halo = colourOf (L["halo"]["colour"]);
    const auto& I = L["interaction"];
    c.dragR           = (float) I["dragR"];
    c.hotspotScreenPx = (float) I["hotspotScreenPx"];
    c.holdMs          = (float) I["holdMs"];
    c.dragThreshold   = (float) I["dragThreshold"];
    c.dragPxFull      = (float) I["dragPxFull"];
    c.wheelStep       = (float) I["wheelStep"];
    hoverAlpha        = (float) I["hoverAlpha"];
    fadeMs            = (int) I["settingsFadeMs"];
    holdGlowScreenPx  = (float) I["holdGlow"]["rScreenPx"];
    if (auto* ls = I["holdGlow"]["layers"].getArray())
        for (auto& l : *ls) holdGlow.push_back ({ (float) l[0], (float) l[1] });
    const auto& O = L["readout"];
    ro.box = UnitResources::rect (O); ro.radius = (float) O["radius"]; ro.line = (float) O["line"];
    ro.size = (float) O["size"]; ro.baseline = (float) O["baseline"]; ro.fill = colourOf (O["fill"]); ro.ink = colourOf (O["ink"]);
    readout.lingerMs = (double) O["lingerMs"]; readout.fadeMs = (double) O["fadeMs"];
    if (const auto& l = L["lamp"]; l.isObject()) lamp = { (float) l["x"], (float) l["y"], (float) l["r"] };
    const auto n = UnitResources::rect (L["nameHotspot"]);
    c.name = { n.getX(), n.getY(), n.getWidth(), n.getHeight() };
    setOpaque (! res->inRack());

    settingsView = std::make_unique<SettingsView> (host, res);
    settingsView->onClose = [this] { showSettings (false); };
    addChildComponent (*settingsView);
    settingsView->setBounds (getLocalBounds());
    creditsView = std::make_unique<CardOverlay> (res->layout["card"],
        [this] (juce::Graphics& g) { g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); res->drawCard (g, creditsView->isShowing()); },
        [this] { return cardArea (res->layout, (float) res->layout["wheel"]["cx"], 0.f); });
    addChildComponent (*creditsView);
    creditsView->setBounds (getLocalBounds());
}

UnitPanel::~UnitPanel() { stopTimer(); endGesture(); }        // closed in the middle of a turn: tell the host that the knob is let go

void UnitPanel::endGesture()
{
    if (gestureOpen) { host.param (0)->endChangeGesture(); gestureOpen = false; }
}

bool UnitPanel::creditsVisible() const { return creditsView->isVisible(); }

void UnitPanel::paint (juce::Graphics& g)
{
    const auto& c = gesture.cfg;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    if (! res->inRack()) res->draw (g, res->panel, getLocalBounds().toFloat(), isShowing());

    // halo: lit from the start of the sweep to the amount; dimmed while bypassed, half dimmed while a gate is shut
    const float v = amount();
    const float a0 = juce::degreesToRadians (-135.f), a1 = juce::degreesToRadians (-135.f + 270.f * v);
    const float dim = host.isBypassed() ? 0.3f : host.signalOpen() ? 1.f : kShutDim;
    if (v > 0.0005f)
    {
        juce::Path arc; arc.addCentredArc (c.cx, c.cy, haloR, haloR, 0.f, a0, a1, true);
        const std::pair<float, float> layers[] = { { 16.f, .08f }, { 11.f, .14f }, { 7.f, .30f } };
        for (auto [w, al] : layers)
        {
            g.setColour (halo.withAlpha (al * dim));
            g.strokePath (arc, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (halo.interpolatedWith (juce::Colours::white, .35f).withAlpha (dim));
        g.strokePath (arc, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // dimple at the knob angle (the sprite is lit from above: the same image at every position)
    const auto& D = res->layout["dimple"];
    const float rad = (float) D["pos"] * r, half = (float) D["spriteHalf"];
    const float fx = c.cx + rad * std::sin (a1), fy = c.cy - rad * std::cos (a1);
    // The ring's last colour also sets how solid an image is drawn. Bypassed, the dimple fades with the ring; while a gate is shut it stays solid,
    // otherwise it would flicker with every stop in a riff.
    if (! host.isBypassed()) g.setOpacity (1.f);
    res->draw (g, res->dimple, { fx - half, fy - half, 2 * half, 2 * half }, isShowing());

    if (const float level = lampLevel(); level > 0.f)     // the unlit lamp is in the picture
    {
        const float glow = 2.7f * lamp.r;
        g.setGradientFill ({ halo.withAlpha (.55f * level), lamp.x, lamp.y, halo.withAlpha (0.f), lamp.x + glow, lamp.y, true });
        g.fillEllipse (lamp.x - glow, lamp.y - glow, 2 * glow, 2 * glow);
        g.setColour (halo.interpolatedWith (juce::Colours::white, .25f * level).withAlpha (level));
        g.fillEllipse (lamp.x - lamp.r, lamp.y - lamp.r, 2 * lamp.r, 2 * lamp.r);
    }

    if (settingsView->isVisible()) return;
    drawReadout (g, testReadoutLevel >= 0.f ? testReadoutLevel : readout.level (now()));
    // centre hover highlight: a faint disc over the click zone
    const float hr = gesture.hotspotR();
    if (hoverCentre)
    {
        g.setColour (juce::Colours::white.withAlpha (hoverAlpha));
        g.fillEllipse (c.cx - hr, c.cy - hr, 2 * hr, 2 * hr);
    }
    // hold glow: a soft full circle just outside the click zone, fading in over the hold time
    float prog = gesture.holdProgress (now());
    if (testHoldProgress >= 0.f) prog = testHoldProgress;
    if (prog > 0.f)
    {
        prog = 1.f - (1.f - prog) * (1.f - prog);                 // ease: visible early, full at the hold time
        const float rr = holdGlowScreenPx / std::fmin (gesture.scale, 1.f);   // same rule as the click zone
        for (auto [w, al] : holdGlow)
        {
            g.setColour (halo.withAlpha (al * prog));
            g.drawEllipse (c.cx - rr, c.cy - rr, 2 * rr, 2 * rr, w);
        }
    }
}

// The value in the gap of the ring: a box of one width per unit (its widest text), so that it stands still while the number changes.
void UnitPanel::drawReadout (juce::Graphics& g, float level) const
{
    if (level <= 0.f) return;
    const auto text = readoutText (host.info (0), host.getPlain (0));
    g.setColour (ro.fill.withAlpha (level));  g.fillRoundedRectangle (ro.box, ro.radius);
    g.setColour (halo.withAlpha (level));     g.drawRoundedRectangle (ro.box, ro.radius, ro.line);
    g.setColour (ro.ink.withAlpha (level));   letters.draw (g, text, ro.box.getCentreX(), ro.baseline, ro.size);
}

// dark below 1 dB, full from 12 dB on, in 32 steps so that the panel is not drawn again for nothing
float UnitPanel::lampLevel() const
{
    if (lamp.r <= 0.f || host.isBypassed()) return 0.f;
    const float down = -20.f * std::log10 (juce::jmax (0.01f, 1.f - host.working()));
    return std::round (32.f * juce::jlimit (0.f, 1.f, (down - 1.f) / 11.f)) / 32.f;
}

void UnitPanel::mouseMove (const juce::MouseEvent& e)
{
    const auto z = gesture.zoneAt (e.position.x, e.position.y);
    const bool c = z == KnobGesture::Zone::centre;
    if (c != hoverCentre) { hoverCentre = c; repaint(); }
    setMouseCursor (c || z == KnobGesture::Zone::name ? juce::MouseCursor::PointingHandCursor
                    : z == KnobGesture::Zone::wheel ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void UnitPanel::mouseExit (const juce::MouseEvent&) { if (hoverCentre) { hoverCentre = false; repaint(); } }
void UnitPanel::mouseDown (const juce::MouseEvent& e)  { pointerDown (e.position, now()); }
void UnitPanel::mouseDrag (const juce::MouseEvent& e)  { pointerMove (e.position, now(), e.mods.isShiftDown()); }
void UnitPanel::mouseUp (const juce::MouseEvent& e)    { pointerUp (e.position, now()); }
void UnitPanel::mouseDoubleClick (const juce::MouseEvent& e) { pointerDouble (e.position, now()); }

void UnitPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // SETTINGS and CREDITS hand a scroll on to the panel below them: the hidden knob must not turn
    if (! settingsView->isVisible() && ! creditsView->isVisible()) pointerWheel (e.position, w.deltaY, now());
}

void UnitPanel::pointerWheel (juce::Point<float> p, float deltaY, double t)
{
    const auto a = gesture.wheel (p.x, p.y, deltaY, amount());
    if (a.setAmount)
    {
        auto* prm = host.param (0);
        prm->beginChangeGesture(); setAmount (a.amount); prm->endChangeGesture();
        readout.flash (t);
    }
}

void UnitPanel::pointerDown (juce::Point<float> p, double t)
{
    apply (gesture.down (p.x, p.y, t, amount()), t);
    const auto z = gesture.zoneAt (p.x, p.y);
    if (z == KnobGesture::Zone::centre) startTimerHz (60);   // hold timer + ring
    if (z == KnobGesture::Zone::wheel) { readout.press(); repaint(); }
}
void UnitPanel::pointerMove (juce::Point<float> p, double t, bool fine) { apply (gesture.move (p.x, p.y, t, fine), t); }
void UnitPanel::pointerTick (double t) { apply (gesture.tick (t), t); }
void UnitPanel::pointerUp (juce::Point<float> p, double t) { apply (gesture.up (p.x, p.y, t), t); readout.release (t); stopTimer(); repaint(); }
void UnitPanel::pointerDouble (juce::Point<float> p, double t) { apply (gesture.doubleClick (p.x, p.y), t); }

void UnitPanel::timerCallback()
{
    pointerTick (now());
    repaint();
    if (! gesture.pressed() || gesture.dragging()) stopTimer();
}

void UnitPanel::setAmount (float position)
{
    auto* prm = host.param (0);
    prm->setValueNotifyingHost (prm->convertTo0to1 (fromPosition (host.info (0), position)));
    repaint();
}

void UnitPanel::apply (const KnobGesture::Actions& a, double t)
{
    if (a.beginDrag) { readout.press(); host.param (0)->beginChangeGesture(); gestureOpen = true; }
    if (a.setAmount) setAmount (a.amount);
    if (a.endDrag) endGesture();
    if (a.toggleBypass) { host.setBypassed (! host.isBypassed()); repaint(); }
    if (a.resetDefault) { host.setPlain (0, host.info (0).def); readout.flash (t); repaint(); }
    if (a.openSettings) { stopTimer(); showSettings (true); }
    if (a.openCredits) showCredits (true);
}

void UnitPanel::refresh()
{
    const float m = host.getPlain (0);
    const bool b = host.isBypassed(), o = host.signalOpen();
    if (! juce::exactlyEqual (m, lastAmount) || b != lastBypass || o != lastOpen) { lastAmount = m; lastBypass = b; lastOpen = o; repaint(); }
    if (settingsView->isVisible()) settingsView->refresh();
    const float w = lampLevel();
    if (! juce::exactlyEqual (w, lastLamp)) { lastLamp = w; const float e = 3.f * lamp.r; repaint (juce::Rectangle<float> (lamp.x - e, lamp.y - e, 2 * e, 2 * e).getSmallestIntegerContainer()); }
    const float v = readout.level (now());                 // until it has faded out
    if (! juce::exactlyEqual (v, lastReadout)) { lastReadout = v; repaint (ro.box.expanded (2.f).getSmallestIntegerContainer()); }
}

void UnitPanel::showSettings (bool show)
{
    if (show)
    {
        gesture.cancel(); readout.hide();
        settingsView->keypad.open(); settingsView->toFront (false);
        if (isShowing())   // fade in (the hold glow carries into SETTINGS); headless: at once
        {
            juce::Desktop::getInstance().getAnimator().fadeIn (settingsView.get(), fadeMs);
            settingsView->grabKeyboardFocus();
        }
        else settingsView->setVisible (true);
    }
    else settingsView->setVisible (false);
    hoverCentre = false;
    repaint();
}

void UnitPanel::showCredits (bool show)
{
    creditsView->setVisible (show);
    if (show) { creditsView->toFront (true); if (isShowing()) creditsView->grabKeyboardFocus(); }
}

//==============================================================================
SettingsView::SettingsView (UnitHost& h, std::shared_ptr<UnitResources> rs) : keypad (h.makeKeypad()), host (h), res (std::move (rs))
{
    const auto& L = res->layout;
    const auto& lc = L["lcd"];
    lcd = UnitResources::rect (lc);
    cols = (int) lc["cols"]; rows = (int) lc["rows"]; dot = (float) lc["dot"]; inkOffset = (float) lc["inkOffset"];
    title = UnitResources::rect (L["titleHotspot"]);
    on = colourOf (L["lcdColours"]["on"]); bg = colourOf (L["lcdColours"]["bg"]);
    for (auto* list : { L["softkeys"].getArray(), L["keypad"].getArray() })
        if (list != nullptr)
            for (auto& k : *list) keys.push_back ({ k["id"].toString(), UnitResources::rect (k) });
    if (auto* blocks = L["settingsControls"]["blocks"].getArray())
        for (auto& b : *blocks) controls.blocks.push_back ({ (float) b["x"], (float) b["y"], (float) b["w"], (float) b["h"] });
    // the display as push buttons: its lines, and the short names in the bottom line (rows of 9 dots, characters of 6, as in paint)
    {
        const float pitch = dot * 1.18f, high = 9.f * pitch, top = lcd.getY() + 6.f - pitch, left = lcd.getX() + 7.f; const int n = keypad.numRows();
        for (int i = 0; i < n; ++i)
        {
            const float y0 = i == 0 ? lcd.getY() : top + (float) i * high, y1 = top + (float) (i + 1) * high;
            screen.push_back ({ keypad.rowInfo (i).soft, { lcd.getX(), y0, lcd.getWidth(), y1 - y0 } });
        }
        const float field = (float) (cols / n) * 6.f * pitch, y0 = top + (float) n * high;
        for (int i = 0; i < n; ++i)
        {
            const float x0 = i == 0 ? lcd.getX() : left + (float) i * field, x1 = i == n - 1 ? lcd.getRight() : left + (float) (i + 1) * field;
            screen.push_back ({ keypad.rowInfo (i).soft, { x0, y0, x1 - x0, lcd.getBottom() - y0 } });
        }
    }
    const auto& kr = L["interaction"]["keyRepeat"];
    repeat.delayMs = (double) kr["delayMs"]; repeat.intervalMs = (double) kr["intervalMs"];
    setWantsKeyboardFocus (true);
    setOpaque (! res->inRack());
}

SettingsView::Values SettingsView::values() const
{
    Values v; v.tempo = host.tempo();
    for (int i = 0; i < keypad.numRows(); ++i)
    {
        v.first[i] = host.getPlain (keypad.paramOf (i));
        if (keypad.param2Of (i) >= 0) v.second[i] = host.getPlain (keypad.param2Of (i));
    }
    return v;
}

juce::String SettingsView::lcdLine (int i) const
{
    const auto v = values();
    return keypad.line (i, v.first, cols, v.second, v.tempo);
}

void SettingsView::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    if (res->inRack()) res->rackSettings (g); else res->draw (g, res->settings, getLocalBounds().toFloat(), isShowing());
    // LCD: same geometry as Painter.lcd in tools/painter.py (5x7 dots, pitch 1.18 x dot, cell 6 x 9)
    const float pitchD = dot * 1.18f, cw = 6.f * pitchD, chh = 9.f * pitchD;
    for (int rw = 0; rw < rows; ++rw)
    {
        const bool inv = rw == keypad.row;
        if (inv) { g.setColour (on); g.fillRect (lcd.getX() + 5.f, lcd.getY() + 6.f + (float) rw * chh - pitchD, (float) cols * cw + 2.f, chh); }
        g.setColour (inv ? bg : on);
        const float x0 = lcd.getX() + 7.f, y0 = lcd.getY() + 6.f + (float) rw * chh;
        lcdDots (lcdLine (rw), cols, [&] (int i, int x, int y) { g.fillRect (x0 + (float) i * cw + inkOffset + (float) x * pitchD, y0 + (float) y * pitchD, dot, dot); });
    }
    for (auto& k : keys)
        if (k.id == down)
        {
            g.setColour (juce::Colours::black.withAlpha (0.32f));
            g.fillRoundedRectangle (k.r, 3.f);
        }
}

void SettingsView::refresh()
{
    juce::String now (keypad.row); for (int i = 0; i < rows; ++i) now << "\n" << lcdLine (i);
    if (now != shown) { shown = now; repaint(); }
}

const SettingsView::Key* SettingsView::keyAt (juce::Point<float> p) const
{
    for (auto& k : keys) if (k.r.expanded (2.f).contains (p)) return &k;
    for (auto& k : screen) if (k.r.contains (p)) return &k;
    return nullptr;
}

void SettingsView::mouseDown (const juce::MouseEvent& e) { pointerDown (e.position, juce::Time::getMillisecondCounterHiRes()); }
void SettingsView::mouseDrag (const juce::MouseEvent& e) { pointerMove (e.position); }
void SettingsView::mouseUp (const juce::MouseEvent& e)   { pointerUp (e.position); }

void SettingsView::pointerDown (juce::Point<float> p, double t)
{
    endHold();
    if (auto* k = keyAt (p))
    {
        down = k->id; repaint();
        if (Keypad::isStepKey (down.toStdString()))
        {
            if (keypad.param2Of (keypad.row) < 0) openHeld (0, keypad.paramOf (keypad.row));   // else: the one that changes
            overKey = true; repeat.down (t); stepHeld();
            startTimerHz (60);
        }
        return;
    }
    const bool exit = title.contains (p) || ! controls.inControls (p.x, p.y);
    if (exit && onClose) onClose();                        // the SETTINGS title or anywhere outside the controls
}

void SettingsView::pointerMove (juce::Point<float> p)
{
    if (! repeat.active()) return;
    const auto* k = keyAt (p);
    overKey = k != nullptr && k->id == down;
}

void SettingsView::pointerTick (double t) { if (keypad.holdRepeats() && repeat.tick (t, overKey)) stepHeld(); }

void SettingsView::timerCallback()
{
    if (arrowDown != 0 && ! juce::KeyPress::isKeyCurrentlyDown (arrowDown)) arrowDown = 0;
    if (repeat.active()) pointerTick (juce::Time::getMillisecondCounterHiRes()); else if (arrowDown == 0) stopTimer();
}

// one step of the held key, inside the gesture opened by the press
void SettingsView::stepHeld()
{
    const auto v = values();
    const auto r = keypad.press (down.toStdString(), v.first, v.second, v.tempo);
    const auto set = [this] (int which, int param, float value)
    {
        openHeld (which, param);
        heldParam[which]->setValueNotifyingHost (heldParam[which]->convertTo0to1 (value));
    };
    if (r.commit && ! juce::exactlyEqual (r.value, v.first[keypad.row])) set (0, r.param, r.value);
    if (r.commit2) set (1, r.param2, r.value2);
    repaint();
}

void SettingsView::openHeld (int which, int param)
{
    if (heldParam[which] != nullptr) return;
    heldParam[which] = host.param (param);
    heldParam[which]->beginChangeGesture();
}

void SettingsView::endHold()
{
    const bool wasHeld = repeat.active();
    stopTimer(); repeat.up();
    for (auto*& p : heldParam) if (p != nullptr) { p->endChangeGesture(); p = nullptr; }
    if (wasHeld) down.clear();
}

void SettingsView::pointerUp (juce::Point<float> p)
{
    if (repeat.active()) { endHold(); repaint(); return; }
    const auto* k = keyAt (p);
    const juce::String hit = (k != nullptr && k->id == down) ? down : juce::String();
    down.clear(); repaint();
    if (hit.isNotEmpty()) press (hit);
}

void SettingsView::click (juce::Point<float> p) { pointerDown (p, 0); if (isVisible()) pointerUp (p); }

void SettingsView::press (const juce::String& key)
{
    endHold();                                             // a typed key (Tab, digits) ends a held +1 / -1
    const auto v = values();
    const auto r = keypad.press (key.toStdString(), v.first, v.second, v.tempo);
    if (r.commit)  host.setPlain (r.param, r.value);
    if (r.commit2) host.setPlain (r.param2, r.value2);
    repaint();
    if (r.close && onClose) onClose();
}

bool SettingsView::keyPressed (const juce::KeyPress& k)
{
    const auto c = k.getTextCharacter();
    if (c >= '0' && c <= '9') { press (juce::String::charToString (c)); return true; }
    if (c == '-' || c == '+') { press ("+/-"); return true; }
    if (c == '.' || c == ',') { press ("."); return true; }        // the comma too: decimal key on many keyboards
    if (k == juce::KeyPress::returnKey)    { press ("ENT"); return true; }
    if (k == juce::KeyPress::backspaceKey) { press ("DEL"); return true; }
    if (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey)
    {
        const int code = k.getKeyCode(); const bool still = arrowDown == code && juce::KeyPress::isKeyCurrentlyDown (code);     // the keyboard's own repeat
        if (still && ! keypad.holdRepeats()) return true;
        press (k == juce::KeyPress::upKey ? "+1" : "-1");
        if (! keypad.holdRepeats()) { arrowDown = code; startTimerHz (60); }
        return true;
    }
    if (k == juce::KeyPress::tabKey)       { press (keypad.nextSoft()); return true; }
    if (k == juce::KeyPress::escapeKey)    { press ("CXL"); return true; }   // drops typing, else closes
    return false;
}

//==============================================================================
UnitEditor::UnitEditor (juce::AudioProcessor& p, UnitHost& h)
    : juce::AudioProcessorEditor (p), host (h), res (std::make_shared<UnitResources> (h.art())), panel (h, res)
{
    baseW = panel.getWidth(); baseH = panel.getHeight();
    addAndMakeVisible (panel);
    // the host may resize by dragging, in proportion (0.8x to 2x); opens in the size the project has, if the screen allows
    setResizable (true, false);   // host edge only: no corner grip drawn over the art
    setResizeLimits (juce::roundToInt (baseW * 0.8), juce::roundToInt (baseH * 0.8), baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);
    float s = host.windowScale();
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) s = juce::jmin (s, 0.9f * (float) d->userBounds.getHeight() / (float) baseH);
    setScale (juce::jmax (0.8f, s));
    seenScale = host.windowScale(); ready = true;
    startTimerHz (30);
}

void UnitEditor::setScale (float s) { setSize (juce::roundToInt ((float) baseW * s), juce::roundToInt ((float) baseH * s)); }

void UnitEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    panel.setTransform (juce::AffineTransform::scale (s));
    panel.setBounds (0, 0, baseW, baseH);
    panel.setScale (s);
    if (ready) { host.setWindowScale (s); seenScale = host.windowScale(); }
}

void UnitEditor::timerCallback()
{
    if (std::abs (host.windowScale() - seenScale) > 1e-4f) { seenScale = host.windowScale(); setScale (seenScale); }      // a project was loaded while the window is open
    panel.refresh();
    if (res->scale->settle (juce::Time::getMillisecondCounterHiRes())) panel.repaint();
}
} // namespace rack
