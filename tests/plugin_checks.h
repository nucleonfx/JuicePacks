// plugin_checks.h - shared by the plugin tests (tests/<id>_plugin_test.cpp): counting, a test signal, what the host sees of a
// parameter, the check that the LCD shows every value of every row, and the knob readout on the panel.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "rack/UnitProcessor.h"
#include "rack/UnitEditor.h"
#include "rack/ScaledImage.h"
#include <cstdio>
#include <functional>

static int passed = 0, failed = 0;
static void check (bool ok, const juce::String& name, const juce::String& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : "  -- ", detail.toRawUTF8());
}
static int summary() { std::printf ("%d passed, %d failed\n", passed, failed); return failed == 0 ? 0 : 1; }
[[maybe_unused]] static juce::AudioBuffer<float> signal (double fs, int n)
{
    juce::AudioBuffer<float> b (2, n); juce::Random rnd (3);
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 110.0 * i / fs) + 0.05f * (rnd.nextFloat() - .5f);
        b.setSample (0, i, s); b.setSample (1, i, 0.8f * s);
    }
    return b;
}

// counts what the host sees of one parameter
struct HostLog : juce::AudioProcessorParameter::Listener
{
    juce::AudioProcessorParameter& p; int begins = 0, ends = 0, changes = 0;
    explicit HostLog (juce::AudioProcessorParameter& q) : p (q) { p.addListener (this); }
    ~HostLog() override { p.removeListener (this); }
    void parameterValueChanged (int, float) override { ++changes; }
    void parameterGestureChanged (int, bool on) override { ++(on ? begins : ends); }
};

// Every value of every plain row (rows with their own rules have tests of their own), set by the panel, by host automation (0-1) and as a saved project would load it: the LCD shows it.
template <class P> static void everyValueShown (P& p, const juce::String& who)
{
    auto k = p.makeKeypad(); int n = 0, bad = 0; juce::String first;
    const juce::MemoryBlock before = [&p] { juce::MemoryBlock m; p.getStateInformation (m); return m; }();
    for (int r = 0; r < k.numRows(); ++r)
    {
        if (k.param2Of (r) >= 0) continue;
        const int i = k.paramOf (r); const auto& t = p.info (i); const double grid = t.decimals == 1 ? 10.0 : 1.0;
        for (int s = (int) std::lround (t.min * grid); s <= (int) std::lround (t.max * grid); ++s)
            for (int how = 0; how < 2; ++how)
            {
                const float v = (float) (s / grid);
                if (how == 0) p.setPlain (i, v);
                else { auto* q = p.param (i); q->setValueNotifyingHost (0.5f); q->setValueNotifyingHost ((float) ((v - t.min) / (t.max - t.min))); }
                float now[8] {}; now[r] = p.getPlain (i);
                char want[24]; if (t.decimals == 1) std::snprintf (want, sizeof want, "%d.%d ", s / 10, s % 10); else std::snprintf (want, sizeof want, t.min < 0 ? "%+d " : "%d ", s);
                const auto line = k.line (r, now); const auto at = line.find (std::string (" ") + want); ++n;
                if (at == std::string::npos) { ++bad; if (first.isEmpty()) first << t.key << " " << want << (how ? "(automation)" : "(panel)") << ": raw " << juce::String (now[r], 6) << ", LCD '" << line << "'"; }
            }
    }
    p.setStateInformation (before.getData(), (int) before.getSize());
    check (bad == 0, who + "LCD shows every row value exactly (" + juce::String (n) + " set by panel and by automation)", bad ? juce::String (bad) + " wrong, first: " + first : juce::String());
}

// The art and layout compiled into the plugin belong to this unit
template <class M> static void ownArt (const rack::UnitArt& art, const juce::String& who, const char* haloColour)
{
    const rack::UnitResources res (art); const auto& L = res.layout; juce::String soft, want;
    for (auto& k : *L["softkeys"].getArray()) soft << k["id"].toString() << " ";
    for (int r = 0; r < M::kNumRows; ++r) want << M::row (r).soft << " ";
    check (L["unit"].toString() == M::id && L["halo"]["colour"].toString() == haloColour && soft == want && res.panel.original().getWidth() == 720 && res.settings.original().getHeight() == 800
           && res.dimple.original().isValid() && res.credits.original().getHeight() == 2 * ((int) L["card"]["h"] + 2 * (int) L["card"]["margin"]) && L["card"]["version"].toString().isNotEmpty(), who + "its own art: unit, ring colour, soft keys, four pictures", soft + L["halo"]["colour"].toString());
}

// A turn of the mouse wheel over a component, as JUCE delivers it
[[maybe_unused]] static void scrollOver (juce::Component& c, juce::Point<float> at, float delta)
{
    const auto now = juce::Time::getCurrentTime(); const juce::MouseWheelDetails w { 0.f, delta, false, false, false };
    c.mouseWheelMove ({ juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, now, at, now, 1, false }, w);
}
// Scrolling turns the knob, but not the hidden one below an open SETTINGS or CREDITS screen
[[maybe_unused]] static bool hiddenKnobStays (rack::UnitPanel& panel, const std::function<float()>& knob)
{
    const juce::Point<float> w (240.f, 211.f); const float a = knob(); scrollOver (panel, w, 0.3f); const bool turns = std::abs (knob() - a) > 1e-3f; scrollOver (panel, w, -0.3f); const float b = knob();
    panel.showSettings (true); scrollOver (panel.getSettings(), w, 0.3f); scrollOver (panel, w, 0.3f); panel.showSettings (false); const bool set = juce::exactlyEqual (knob(), b);
    panel.showCredits (true); scrollOver (*panel.getChildComponent (panel.getNumChildComponents() - 1), w, 0.3f); const bool cred = panel.creditsVisible() && juce::exactlyEqual (knob(), b); panel.showCredits (false); return turns && set && cred;
}

// The link on a card opens the project's page (the test catches it instead of the browser) and leaves the card open; a click beside it closes the card
[[maybe_unused]] static bool cardLinkOpens (rack::CardOverlay& card, const juce::String& page)
{
    juce::StringArray opened; const auto real = rack::CardOverlay::openPage(); rack::CardOverlay::openPage() = [&opened] (const juce::String& u) { opened.add (u); };
    const auto up = [&card] (juce::Point<float> at)
    {
        const auto now = juce::Time::getCurrentTime();
        card.mouseUp ({ juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &card, &card, now, at, now, 1, false });
    };
    const auto link = card.linkArea(); card.setVisible (true); up (link.getCentre()); const bool open = card.isVisible() && opened == juce::StringArray (page);
    up ({ link.getCentreX(), link.getY() - 6.f }); const bool shut = ! card.isVisible() && opened.size() == 1;
    rack::CardOverlay::openPage() = real; return open && shut && card.getLocalBounds().toFloat().contains (link);
}

// The wheel at a smaller window: the picture is made smaller properly, no spokes
template <class P> static void sharpWheel (P& p, const juce::String& who)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel(); const rack::UnitResources res (p.art());
    const float s = 0.8f; const int w = 288, h = 320; const auto got = panel.createComponentSnapshot (panel.getLocalBounds(), true, s), want = rack::resampled (res.panel.original(), w, h); int differ = 0; long n = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)     // the part of the wheel right of the centre, where nothing moves
    { const float dx = (float) x / s - 180.f, dy = (float) y / s - 211.f; if (dx < 32.f || dx * dx + dy * dy > 112.f * 112.f || std::abs (dy) > 50.f) continue; ++n; const auto a = got.getPixelAt (x, y), b = want.getPixelAt (x, y); differ += std::abs (a.getRed() - b.getRed()) > 1; }
    check (n > 4000 && differ == 0 && got.getWidth() == w, who + "the wheel in a smaller window is the properly reduced picture", juce::String (differ) + " of " + juce::String ((int) n) + " pixels differ");
    // while the window on screen changes size nothing is computed; once it stands still: once
    rack::UnitResources r (p.art()); const auto draw = [&r] (float k) { juce::Image i (juce::Image::RGB, juce::roundToInt (360 * k), juce::roundToInt (400 * k), true); juce::Graphics g (i); g.addTransform (juce::AffineTransform::scale (k)); r.draw (g, r.panel, { 0, 0, 360, 400 }, true); };
    const double t = juce::Time::getMillisecondCounterHiRes(); auto& ps = *r.scale; const auto later = [] (double ms) { return juce::Time::getMillisecondCounterHiRes() + ms; };
    draw (1.f); const bool calm = ! ps.settle (t + 1000); draw (.9f); draw (.8f); const bool waits = ! ps.settle (later (20)) && ps.round() == 1, then = ps.settle (later (400)), once = ! ps.settle (later (800)) && ps.round() == 2;
    check (calm && waits && then && once, who + "a window being dragged: new pictures once, when it stands still");
}

// The window: its size is in the project, a damaged size opens as designed, and closing it in the middle of a turn lets go of the knob
template <class P> static void windowAndHost (P& p, const juce::String& who)
{
    const auto open = [&p] { return std::unique_ptr<juce::AudioProcessorEditor> (p.createEditor()); };
    juce::MemoryBlock state; { auto a = open(); const bool start = a->getWidth() == 360 && a->getHeight() == 400; a->setSize (540, 600); a.reset(); auto b = open(); p.getStateInformation (state);
    check (start && b->getWidth() == 540 && b->getHeight() == 600, who + "window: opens as designed, and again in the size it had", juce::String (b->getWidth()) + " x " + juce::String (b->getHeight())); }
    p.setWindowScale (1.f); p.setStateInformation (state.getData(), (int) state.getSize()); { auto c = open(); check (c->getWidth() == 540, who + "window: the project remembers the size"); }
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()); bool safe = true;
    for (const char* s : { "nan", "0", "-3", "1e30", "x" }) { xml->setAttribute ("scale", s); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*xml, m); p.setStateInformation (m.getData(), (int) m.getSize()); safe = safe && p.windowScale() >= 0.8f && p.windowScale() <= 2.f; }
    // damaged numbers in a project: the start value, for every parameter
    int bad = 0; for (const char* v : { "nan", "inf", "-inf", "1e300" }) { for (auto* e : xml->getChildWithTagNameIterator ("PARAM")) e->setAttribute ("value", v); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*xml, m); p.setPlain (0, p.info (0).max); p.setStateInformation (m.getData(), (int) m.getSize());
        for (int i = 0; i < p.numParams(); ++i) bad += ! (std::abs (p.getPlain (i) - p.info (i).def) < 1e-4f * std::fmax (1.f, std::abs (p.info (i).def))); }
    check (safe && bad == 0, who + "a damaged project: every broken number becomes the start value", juce::String (bad) + " wrong"); p.setWindowScale (1.f);
    HostLog h (*p.param (0)); { auto d = open(); auto& panel = dynamic_cast<rack::UnitEditor*> (d.get())->getPanel(); panel.pointerDown ({ 240.f, 211.f }, 0); panel.pointerMove ({ 240.f, 180.f }, 50, false); } check (h.begins == 1 && h.ends == 1, who + "window closed in the middle of a turn: the host hears that the knob is let go");
    // text typed in the host: the plugin's own text of every value comes back as that value, with and without its unit
    int wrong = 0, n = 0; juce::String first; for (int i = 0; i < p.numParams(); ++i) { auto* q = p.param (i); const auto& t = p.info (i); const int steps = t.integer ? (int) (t.max - t.min) : 100;
        for (int s = 0; s <= steps; ++s) for (int how = 0; how < 3; ++how) { const float v = (float) s / (float) steps; const auto text = q->getText (v, 64); if (how == 1 && t.words != nullptr) continue; const auto typed = how == 0 ? text : how == 1 ? text.upToFirstOccurrenceOf (" ", false, false) : "  " + text.toLowerCase() + " "; ++n;
            const auto back = q->getText (q->getValueForText (typed), 64); if (back != text) { ++wrong; if (first.isEmpty()) first = "'" + typed + "' gives " + back; } } }
    check (wrong == 0, who + "every value typed in the host as the plugin shows it, also without its unit or in small letters (" + juce::String (n) + ")", first);
}

// No old sound after the host has stopped and asked for a clean start; a broken sample (NaN, infinity, absurdly loud) is gone at once
template <class P> static void cleanSound (P& p, const juce::String& who)
{
    const int N = 48000; juce::MidiBuffer midi; const auto run = [&] (juce::AudioBuffer<float>& b) { for (int s = 0; s < b.getNumSamples(); s += 480) { juce::AudioBuffer<float> x (b.getArrayOfWritePointers(), b.getNumChannels(), s, 480); p.processBlock (x, midi); } };
    const int ch = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); const auto quiet = [&] { juce::AudioBuffer<float> b (ch, N); b.clear(); return b; }; const auto loud = [&] { auto b = quiet(); auto s = signal (48000.0, N); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, s, c, 0, N); return b; };
    if constexpr (std::is_base_of_v<rack::UnitHost, P>) p.setPlain (0, p.info (0).max); p.prepareToPlay (48000.0, 480); auto a = loud(); run (a); p.reset(); auto b = quiet(); run (b); check (b.getMagnitude (0, N) == 0.f, who + "stop, reset, start: no leftover of the old sound");
    auto c = loud(); c.setSample (0, 100, std::nanf ("")); c.setSample (1, 101, std::numeric_limits<float>::infinity()); c.setSample (0, 102, 1e30f); run (c); bool fine = true; for (int k = 0; k < 2; ++k) for (int i = 0; i < N; ++i) fine = fine && std::isfinite (c.getSample (k, i)) && std::abs (c.getSample (k, i)) < 4.f;
    auto d = loud(); run (d); check (fine && d.getMagnitude (0, N) > .05f, who + "broken samples in the input: silence for those samples, then the plugin goes on");
}

// all of the above on a fresh plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
template <class M> [[maybe_unused]] static void freshPlugin()
{
    const juce::String who = juce::String (M::shortName) + ": "; const auto fresh = [] { return std::unique_ptr<juce::AudioProcessor> (createPluginFilter()); };
    auto a = fresh(); windowAndHost (dynamic_cast<rack::UnitProcessor<M>&> (*a), who); auto b = fresh(); cleanSound (dynamic_cast<rack::UnitProcessor<M>&> (*b), who);
}

// The display as push buttons: a click anywhere on a line, or on a short name in the bottom line, does what the button of that line does,
// also to a number that is being typed; it does not close SETTINGS and it changes no value. `at` = middle of each key by name.
[[maybe_unused]] static void displayClicks (rack::SettingsView& set, const juce::var& layout, const juce::String& who)
{
    const auto& L = layout["lcd"]; const auto box = rack::UnitResources::rect (L); const float pitch = (float) L["dot"] * 1.18f; const int rows = set.keypad.numRows(); const auto row = [&] (int i) { return box.getY() + 6.f + ((float) i * 9.f + 3.5f) * pitch; };
    const auto soft = *layout["softkeys"].getArray(); const auto key = [&] (int i) { return rack::UnitResources::rect (soft[i]).getCentre(); }; const auto was = set.onClose; bool closed = false; set.onClose = [&closed] { closed = true; };
    int bad = 0, n = 0; juce::StringArray before; for (int i = 0; i < rows; ++i) before.add (set.lcdLine (i));
    for (int i = 0; i < rows; ++i) for (int from = 0; from < rows; ++from) for (int typing = 0; typing < 2; ++typing)
    {
        const auto after = [&] (juce::Point<float> p) { set.click (key (from)); if (typing) { set.press ("4"); set.press ("2"); } set.click (p); return std::make_tuple (set.keypad.row, set.keypad.editing, set.lcdLine (set.keypad.row)); };
        const auto want = after (key (i)); for (float x : { .02f, .3f, .5f, .98f }) { ++n; bad += after ({ box.getX() + x * box.getWidth(), row (i) }) != want; }
        const auto name = after ({ key (i).x, row (rows) }); ++n; bad += name != want || std::get<0> (want) != i;                       // the buttons stand under their names
    }
    juce::StringArray now; for (int i = 0; i < rows; ++i) now.add (set.lcdLine (i));
    check (bad == 0 && ! closed && now == before, who + "a click on a line or a short name in the display = its push button (" + juce::String (n) + " clicks)", juce::String (bad) + " wrong");
    // pressed on one line, released on another: nothing, as with the buttons
    set.click (key (0)); set.pointerDown ({ box.getCentreX(), row (1) }, 0); set.pointerUp ({ box.getCentreX(), row (2) }); check (set.keypad.row == 0, who + "pressed on one line and released on another: nothing"); set.onClose = was;
}

// The knob readout on the real panel: when it is there (explicit times), what it says, and that it is drawn in its box and nowhere else.
template <class P> static void readoutOnPanel (P& p, const juce::String& who)
{
    { std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto& q = dynamic_cast<rack::UnitEditor*> (e.get())->getPanel(); q.showSettings (true); const rack::UnitResources r (p.art()); displayClicks (q.getSettings(), r.layout, who); }
    sharpWheel (p, who);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel();
    const rack::UnitResources res (p.art()); const auto box = rack::UnitResources::rect (res.layout["readout"]);
    const juce::Point<float> c (180.f, 211.f), w (240.f, 211.f); const auto lv = [&] (double t) { return juce::roundToInt (100.f * panel.readoutLevel (t)); };
    const float def = p.info (0).def; auto* prm = p.param (0); juce::MemoryBlock before; p.getStateInformation (before); p.setPlain (0, def);
    // what it says: the host's own text, for every step of the host parameter (dB: the host has a decimal, the panel not)
    int n = 0, bad = 0; juce::String first; const bool db = juce::String (p.info (0).unit) == "dB"; const int steps = db ? 500 : 1000;
    for (int s = 0; s <= steps; ++s, ++n)
    {
        prm->setValueNotifyingHost ((float) s / (float) steps); const auto h = prm->getText (prm->getValue(), 32), r = panel.readoutNow();
        const bool ok = ! db ? h == r : s == 0 ? h == "Off" && r == "OFF" : r.endsWith (" dB") && r.upToFirstOccurrenceOf (" ", false, false) == juce::String (r.getIntValue()) && std::abs (h.getDoubleValue() - r.getIntValue()) <= 0.5001;
        if (! ok) { ++bad; if (first.isEmpty()) first = h + " / " + r; }
    }
    check (bad == 0, who + "readout = the host's text of the knob (" + juce::String (n) + " steps)", first);
    p.setPlain (0, def); const auto start = panel.readoutNow();
    const bool none = lv (0) == 0;
    panel.pointerDown (w, 1000); const bool down = lv (1000) == 100 && lv (9000) == 100;
    panel.pointerMove (w.translated (0.f, -50.f), 1100, false); const auto turned = panel.readoutNow(); const bool drag = lv (9000) == 100 && turned != start;
    panel.pointerUp (w.translated (0.f, -50.f), 1200); check (none && down && drag && lv (1200) == 100 && lv (1350) == 0, who + "readout: there while the wheel is pressed and turned, gone after the release", start + " -> " + turned);
    panel.pointerDouble (w, 3000); check (panel.readoutNow() == start && lv (4000) == 100 && lv (4150) == 0, who + "readout: double-click shows the start value for 1 s", panel.readoutNow());
    panel.pointerWheel (w, 0.4f, 6000); check (panel.readoutNow() != start && lv (7000) == 100 && lv (7150) == 0, who + "readout: mouse wheel shows the new value for 1 s", panel.readoutNow());
    auto* card = dynamic_cast<rack::CardOverlay*> (panel.getChildComponent (panel.getNumChildComponents() - 1));
    check (card != nullptr && cardLinkOpens (*card, "https://github.com/rutgerockhorst/JuicePacks"), who + "the link on the card opens the page of the project, a click beside it closes the card");
    check (hiddenKnobStays (panel, [&p] { return p.getPlain (0); }), who + "scrolling turns the knob, but not while SETTINGS or CREDITS is open");
    const bool byp = p.isBypassed(); panel.pointerDown (c, 10000); const bool a1 = lv (10000) == 0; panel.pointerUp (c, 10100); const bool a2 = lv (10100) == 0 && p.isBypassed() != byp; p.setBypassed (byp);
    panel.pointerDown (c, 11000); panel.pointerMove (c.translated (0.f, -20.f), 11050, false); const bool a3 = lv (11060) == 100; panel.pointerUp (c.translated (0.f, -20.f), 11100);
    panel.pointerDown (c, 12000); panel.pointerTick (12250); const bool a4 = lv (12250) == 0 && panel.getSettings().isVisible(); panel.pointerUp (c, 12300); panel.showSettings (false); const bool a5 = lv (12300) == 0;
    check (a1 && a2 && a4 && a5, who + "readout: a click on the centre (bypass) or holding it (SETTINGS) shows none"); check (a3, who + "readout: a drag that starts on the centre does");
    p.setPlain (0, p.info (0).max); panel.refresh(); check (lv (13000) == 0, who + "readout: automation shows none");
    // drawn: only the box changes; other value, other letters; the box itself stands still
    const auto shot = [&] (float level) { panel.testReadout (level); return panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.f); };
    const auto off = shot (0.f), on = shot (1.f), half = shot (.5f); const auto area = box.expanded (1.f) * 2.f; int inside = 0, outside = 0, halfway = 0;
    for (int y = 0; y < off.getHeight(); ++y) for (int x = 0; x < off.getWidth(); ++x)
    {
        const auto o = off.getPixelAt (x, y), q = on.getPixelAt (x, y), m = half.getPixelAt (x, y);
        if (o != q) { ++(area.contains ((float) x + .5f, (float) y + .5f) ? inside : outside); halfway += m != o && m != q; }
    }
    check (inside > 1500 && outside == 0 && halfway > inside / 2, who + "readout: drawn inside its box only, half there halfway the fade", juce::String (inside) + " pixels");
    const auto mid = [&] (const juce::Image& im) { return im.getPixelAt (360, juce::roundToInt (2.f * box.getY())); };
    const auto rim = mid (on); const juce::Colour halo ((juce::uint32) (0xff000000u | (juce::uint32) res.layout["halo"]["colour"].toString().substring (1).getHexValue32()));
    check (std::abs (rim.getHue() - halo.getHue()) < 0.03f && rim.getBrightness() > 0.5f, who + "readout: its line has the colour of the ring", rim.toDisplayString (false));
    p.setPlain (0, p.info (0).min); const auto low = shot (1.f); int moved = 0; for (int x = (int) area.getX(); x < (int) area.getRight(); ++x) moved += low.getPixelAt (x, (int) (2 * box.getY())) != on.getPixelAt (x, (int) (2 * box.getY()));
    check (moved == 0, who + "readout: the box keeps its place and width at the other end of the knob", panel.readoutNow());
    p.setStateInformation (before.getData(), (int) before.getSize());
}
