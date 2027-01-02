// juice_plugin_test.cpp - Juice Factory through the real plugin: host parameters, presets (factory and on disk), project state, sound, window in both
// formats. Its sound: tests/rack_test.cpp. References: the preset table, the rules of the panel (outline of a unit bright while it is on, logo
// lit as soon as one is on, everything dim when all is off), the geometry in Resources/juice/layout.json. Writes presets into a temporary folder.
#include "juice/JuiceEditor.h"
#include "rack/LcdText.h"
#include "rack/ScaledImage.h"
#include "plugin_checks.h"
#include <thread>
using juice::Processor; using juice::Settings;

static Settings read (Processor& p) { auto s = p.current(); for (int u = 0; u < 4; ++u) for (int i = 0; i < juice::kCount[u]; ++i) s.at (u, i) = rack::clampParam (juice::info (u, i), s.at (u, i)); return s; }
static bool equal (const Settings& a, const Settings& b) { for (int i = 0; i < juice::kValues; ++i) if (std::abs (a.value[i] - b.value[i]) > 1e-5f * std::fmax (1.f, std::abs (a.value[i]))) return false; for (int u = 0; u < 4; ++u) if (a.on[u] != b.on[u]) return false; return a.parallel == b.parallel; }
static float brightest (const juce::Image& im, juce::Rectangle<int> r) { float b = 0; for (int y = r.getY(); y < r.getBottom(); ++y) for (int x = r.getX(); x < r.getRight(); ++x) b = std::fmax (b, im.getPixelAt (x, y).getBrightness()); return b; }
static void click (juice::View& v, juce::Point<float> at)      // a real click, through the mouse callbacks
{
    const auto now = juce::Time::getCurrentTime(); const juce::MouseEvent e { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.f, 0.f, 0.f, 0.f, 0.f, &v, &v, now, at, now, 1, false }; v.mouseDown (e); v.mouseUp (e);
}

static void parameters()
{
    Processor p; juce::StringArray ids, names, texts; for (auto* q : p.getParameters()) { ids.add (dynamic_cast<juce::RangedAudioParameter*> (q)->getParameterID()); names.add (q->getName (64)); texts.add (q->getText (q->getValue(), 32)); }
    check (ids.joinIntoString (" ") == "detune.on detune.mix detune.pitchL detune.pitchR detune.window detune.lowcut delay.on delay.mix delay.time delay.sync delay.feedback delay.tone delay.mode delay.duck "
           "space.on space.mix space.decay space.size space.predelay space.tone ambient.on ambient.mix ambient.decay ambient.tone ambient.mod ambient.shimmer juice.bypass juice.parallel", "host IDs", ids.joinIntoString (" "));
    check (names.joinIntoString (",") == "Lemon On,Lemon Mix,Lemon Pitch L,Lemon Pitch R,Lemon Window,Lemon Low Cut,Cherry On,Cherry Mix,Cherry Time,Cherry Sync,Cherry Feedback,Cherry Tone,Cherry Mode,Cherry Ducking,"
           "Blueberry On,Blueberry Mix,Blueberry Decay,Blueberry Size,Blueberry Pre-delay,Blueberry Tone,Grape On,Grape Mix,Grape Decay,Grape Tone,Grape Mod,Grape Shimmer,Bypass,Routing", "names in the DAW start with the fruit", names.joinIntoString (","));
    check (texts.joinIntoString (",") == "On,40 %,+9 ct,-9 ct,50 ms,100 Hz,On,20 %,500 ms,1/4,35 %,70 %,Normal,Off,On,21 %,1.8 s,60 %,20 ms,60 %,Off,41 %,9.0 s,55 %,45 %,0 %,Off,Series", "values at the start as the DAW shows them", texts.joinIntoString (","));
    check (p.getBypassParameter() == p.getParameters()[26] && p.getParameters().size() == 28 && dynamic_cast<juce::RangedAudioParameter*> (p.getBypassParameter())->getParameterID() == "juice.bypass" && p.getLatencySamples() == 0 && p.getName() == "Juice Factory", "the ON button is the host's bypass; latency 0");
    using S = juce::AudioChannelSet; const auto l = [] (S in, S out) { juce::AudioProcessor::BusesLayout b; b.inputBuses.add (in); b.outputBuses.add (out); return b; };
    check (p.checkBusesLayoutSupported (l (S::stereo(), S::stereo())) && p.checkBusesLayoutSupported (l (S::mono(), S::stereo())) && p.checkBusesLayoutSupported (l (S::mono(), S::mono())) && ! p.checkBusesLayoutSupported (l (S::stereo(), S::mono())) && ! p.checkBusesLayoutSupported (l (S::quadraphonic(), S::quadraphonic())), "mono, mono to stereo and stereo; four channels refused");
}

static void presets()
{
    Processor p; bool all = true, clean = true; for (int k = 0; k < juice::kNumPresets; ++k) { all = all && p.loadPreset ({ juice::kPresets[k].name, {} }) && equal (read (p), juice::settingsOf (juice::kPresets[k])); clean = clean && ! p.presetChanged() && p.presetName() == juice::kPresets[k].name; }
    check (all && clean, "every factory preset sets all 27 values, shown as unchanged");
    juce::StringArray seen; p.loadPreset ({ "Freshly Squeezed", {} }); for (int i = 0; i < 9; ++i) { seen.add (p.presetLine (27, p.presets())); p.stepPreset (1); } p.stepPreset (-1); p.stepPreset (-1); seen.add (p.presetLine (27, p.presets()));
    check (seen[0] == "01  FRESHLY SQUEEZED" && seen[7] == "08  CONCENTRATE" && seen[8] == seen[0] && seen[9] == "08  CONCENTRATE", "> goes round through the eight, < back", seen.joinIntoString (" | "));
    p.loadPreset ({ "Freshly Squeezed", {} }); p.unit (1).setPlain (3, 60.f); const bool star = p.presetLine (27, p.presets()) == "01  FRESHLY SQUEEZED*"; p.unit (1).setPlain (3, 35.f); const bool gone = ! p.presetChanged(); p.setUnitOn (3, true); const bool sw = p.presetChanged(); p.setRackOn (false); p.setUnitOn (3, false);
    check (star && gone && sw && ! p.presetChanged(), "* after a change, gone when it is undone; a unit switched on counts, the ON button does not"); p.setRackOn (true);
    p.setParallel (true); const bool marks = p.presetChanged() && p.presetLine (27, p.presets()).endsWith ("*"); p.setParallel (false); check (marks && ! p.presetChanged(), "series / parallel is part of the preset: * after a change");
    p.setParallel (true); bool series = true; for (const auto& f : juice::kPresets) { p.setParallel (true); series = series && p.loadPreset ({ f.name, {} }) && ! p.parallel(); } check (series, "all eight factory presets: series"); p.loadPreset ({ "Freshly Squeezed", {} }); p.setParallel (true);
    // own presets
    p.unit (0).setPlain (0, 0.333f); p.unit (0).setPlain (1, -17.f); p.unit (2).setPlain (1, 3.7f); p.setUnitOn (0, false); p.unit (1).setPlain (2, 3.f); const auto mine = read (p);
    check (p.savePreset ("  Slow: jam / 1 ") && p.presetName() == "Slow jam  1" && ! p.presetChanged() && p.presetLine (27, p.presets()) == "09  SLOW JAM  1", "saved under a name the disk accepts, listed as 09", p.presetLine (27, p.presets()));
    check (p.savePreset ("concentrate") && p.presetName() == "concentrate (mine)" && p.presets().size() == 10, "a factory name is not taken over"); check (! p.savePreset ("   ") && ! p.savePreset ("///"), "no name: not saved");
    p.loadPreset ({ "Slow Drip", {} }); const auto list = p.presets(); check (p.loadPreset (list[9]) && equal (read (p), mine) && p.parallel(), "own preset back from disk: every value, parallel too", list[9].name);
    const auto dir = Processor::userPresetFolder(); dir.getChildFile ("Broken.juice").replaceWithText ("<JuiceFactoryPreset version=\"1\"><P id=\"detu"); dir.getChildFile ("Other.juice").replaceWithText ("<SomeOtherPreset/>");
    dir.getChildFile ("Wild.juice").replaceWithText ("<JuiceFactoryPreset version=\"9\"><P id=\"detune.mix\" value=\"7\"/><P id=\"space.decay\" value=\"nan\"/><P id=\"delay.sync\" value=\"-3\"/><P id=\"banana.mix\" value=\"1\"/><P id=\"ambient.on\" value=\"1\"/></JuiceFactoryPreset>");
    const auto more = p.presets(); int refused = 0; for (auto& r : more) if (r.name == "Broken" || r.name == "Other") refused += ! p.loadPreset (r); check (refused == 2 && equal (read (p), mine), "damaged and foreign files are refused, nothing changes");
    Settings want = juice::startSettings(); want.at (0, 0) = 1.f; want.at (1, 2) = 0.f; want.on[3] = true; for (auto& r : more) if (r.name == "Wild") check (p.loadPreset (r) && equal (read (p), want), "a file with odd values: limited to the range, missing = start value, unknown ignored");
    p.loadPreset ({ "Concentrate", {} }); juce::StringArray walk; for (int i = 0; i < 4; ++i) { p.stepPreset (1); walk.add (p.presetName()); } check (walk.joinIntoString (",") == "concentrate (mine),Slow jam  1,Wild,Freshly Squeezed", "> passes over files that cannot be read", walk.joinIntoString (","));
    p.savePreset ("A very long name for a preset that does not fit"); p.unit (0).setPlain (0, 0.1f); const auto cut = p.presetLine (21, p.presets()); check (cut.length() == 21 && cut.endsWith ("..*"), "a long name is cut to the display", cut);
    juce::String odd; for (int c = 32; c < 127; ++c) if (rack::lcdGlyph ((char) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) c)) == rack::lcdGlyph (' ') && c != ' ') odd << juce::String::charToString ((juce::juce_wchar) c); check (! odd.containsAnyOf ("ABCXYZabcxyz0189!&'()+,-.#?*:"), "the display knows letters, digits and the usual signs", "blank: " + odd);
}

static void state()
{
    Processor p; p.loadPreset ({ "Grape Soda", {} }); p.unit (3).setPlain (1, 33.3f); p.setParallel (true); p.setRackOn (false); p.setWindow ("3u", 0.65f); juce::MemoryBlock mb; p.getStateInformation (mb);
    Processor q; q.setWindow ("2u", 1.f); q.setStateInformation (mb.getData(), (int) mb.getSize());
    check (equal (read (p), read (q)) && ! q.rackOn() && q.presetName() == "Grape Soda" && q.presetChanged() && q.format() == "3u" && std::abs (q.scale() - 0.65f) < 1e-5f && q.stateCount() == 1, "project state: all values, ON button, preset name and *, format and size");
    q.unit (3).setPlain (1, 12.f); const bool still = q.presetChanged(); q.setParallel (false); check (still && ! q.presetChanged(), "after loading a project the * still knows the preset"); { Processor r; r.setWindow ("3u", 0.7f); } Processor s; check (s.format() == "3u" && std::abs (s.scale() - 0.7f) < 1e-5f, "a new rack opens in the format and size used last");
    juce::ValueTree old ("juice"); old.setProperty ("stateVersion", 1, nullptr); juce::ValueTree c ("PARAM"); c.setProperty ("id", "space.mix", nullptr); c.setProperty ("value", 0.5, nullptr); old.appendChild (c, nullptr); juce::ValueTree d ("PARAM"); d.setProperty ("id", "melon.mix", nullptr); d.setProperty ("value", 1, nullptr); old.appendChild (d, nullptr);
    juce::MemoryBlock ob; juce::AudioProcessor::copyXmlToBinary (*old.createXml(), ob); q.setStateInformation (ob.getData(), (int) ob.getSize()); Settings want = juice::startSettings(); want.at (2, 0) = 0.5f; check (equal (read (q), want) && q.rackOn() && ! q.parallel(), "a state with missing and unknown parameters (an old project): start values, series, no complaints");
    {   // a project as version 1.0 writes it, letter by letter: these names may never change
        const char* text = "<juice stateVersion=\"1\" preset=\"Mine\" format=\"3u\" scale=\"0.7\"><PARAM id=\"detune.on\" value=\"0.0\"/><PARAM id=\"detune.pitchL\" value=\"13.0\"/><PARAM id=\"delay.sync\" value=\"5.0\"/><PARAM id=\"space.decay\" value=\"3.3\"/><PARAM id=\"ambient.on\" value=\"1.0\"/><PARAM id=\"juice.parallel\" value=\"1.0\"/>"
            "<LOADED detune_on=\"0\" detune_pitchL=\"13\" delay_sync=\"5\" space_decay=\"3.3\" ambient_on=\"1\" parallel=\"1\"/></juice>";
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (text), m); Processor o; o.setStateInformation (m.getData(), (int) m.getSize());
        Settings w = juice::startSettings(); w.on[0] = false; w.at (0, 1) = 13; w.at (1, 2) = 5; w.at (2, 1) = 3.3f; w.on[3] = true; w.parallel = true;
        check (equal (read (o), w) && o.presetName() == "Mine" && ! o.presetChanged() && o.format() == "3u" && std::abs (o.scale() - .7f) < 1e-5f, "a project of version 1.0: every name in it is still understood"); }
    const auto before = read (q); q.setStateInformation ("rubbish", 7); juce::MemoryBlock gb; juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("detune"), gb); q.setStateInformation (gb.getData(), (int) gb.getSize()); check (equal (before, read (q)), "a foreign state changes nothing"); q.setWindow ("2u", 0.8f);
}

// A real window on a virtual screen without a window manager: Xlib would end the program at the first question about it
static void quietXlib()
{
   #if JUCE_LINUX
    using Handler = int (*) (void*, void*); static juce::DynamicLibrary x ("libX11.so.6");
    if (auto* set = reinterpret_cast<Handler (*) (Handler)> (x.getFunction ("XSetErrorHandler"))) set ([] (void*, void*) { return 0; });
   #endif
}

// text typed in the host, damaged projects, no old sound after a stop, broken samples
static void robust()
{
    Processor p; int wrong = 0, n = 0; juce::String first;
    for (auto* q : p.getParameters()) for (int s = 0; s <= 100; ++s) for (bool small : { false, true })
    {
        const auto text = q->getText ((float) s / 100.f, 64), typed = small ? " " + text.toLowerCase() + " " : text; const auto back = q->getText (q->getValueForText (typed), 64); ++n;
        if (back != text) { ++wrong; if (first.isEmpty()) first = q->getName (32) + ": '" + typed + "' gives " + back; }
    }
    const auto value = [&p] (const char* id, const char* s) { auto* q = p.apvts.getParameter (id); return q->getText (q->getValueForText (s), 64); };
    check (wrong == 0, "every value typed in the DAW as the plugin shows it, in small letters too (" + juce::String (n) + ")", first);
    check (value ("detune.pitchL", "+12") == "+12 ct" && value ("detune.pitchL", "7,4") == "+7 ct" && value ("detune.pitchR", "-99") == "-50 ct" && value ("delay.mode", "ping pong") == "Ping-Pong" && value ("delay.mode", "gold") == "Golden" && value ("juice.parallel", "par") == "Parallel" && value ("space.on", "1") == "On",
           "typed: +12, a comma, out of range, words without capitals or hyphen, the start of a word");
    juce::MemoryBlock mb; p.getStateInformation (mb); auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()); int bad = 0;
    for (const char* v : { "nan", "inf", "1e300" }) { for (auto* e : xml->getChildWithTagNameIterator ("PARAM")) e->setAttribute ("value", v); xml->setAttribute ("scale", v); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*xml, m); Processor q; q.loadPreset ({ "Concentrate", {} }); q.setStateInformation (m.getData(), (int) m.getSize()); bad += ! equal (read (q), juice::startSettings()) || ! (q.scale() >= .5f && q.scale() <= 1.5f); }
    check (bad == 0, "a damaged project: every broken number becomes the start value");
    Processor w; { std::unique_ptr<juce::AudioProcessorEditor> ed (w.createEditor()); auto& v = dynamic_cast<juice::Editor&> (*ed).getView(); HostLog h (*w.apvts.getParameter ("delay.mix")); v.panel (1).pointerDown ({ 240.f, 211.f }, 0); v.panel (1).pointerMove ({ 240.f, 190.f }, 40, false); quietXlib(); v.press ("save"); const bool open = v.dialogOpen() && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 1; ed.reset(); juce::Timer::callAfterDelay (100, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); }); juce::MessageManager::getInstance()->runDispatchLoop();
        check (h.begins == 1 && h.ends == 1 && open && juce::ModalComponentManager::getInstance()->getNumModalComponents() == 0, "window closed in the middle of a turn, with the save dialog open: the knob is let go, the dialog is gone"); }
    Processor c; c.loadPreset ({ "Concentrate", {} }); for (int route = 0; route < 2; ++route) { c.setParallel (route == 1); cleanSound (c, route ? "parallel: " : "series: "); c.setRackOn (false); auto b = signal (48000.0, 480); b.setSample (0, 5, std::nanf ("")); juce::MidiBuffer midi; c.processBlock (b, midi); auto d = signal (48000.0, 480); c.processBlock (d, midi); check (std::isfinite (d.getMagnitude (0, 480)), "a broken sample while the rack is off"); c.setRackOn (true); }
}

static void sound()
{
    struct Head : juce::AudioPlayHead { double bpm = 150; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); return i; } } head;
    int bad = 0, n = 0; for (double fs : { 44100.0, 48000.0, 96000.0 }) for (int block : { 1, 64, 480 }) for (int k : { 0, 3, 7 })
    {
        Processor p; p.loadPreset ({ juice::kPresets[k].name, {} }); p.setPlayHead (&head); p.prepareToPlay (fs, block); auto a = signal (fs, 24000); auto b = a; juce::MidiBuffer midi; auto row = std::make_unique<juice::Row>(); row->prepare (fs, block, p.current(), false);
        for (int s = 0; s < 24000; s += block)
        {
            if (s / 6000 != (s - block) / 6000 && s > 0) { p.setUnitOn (s / 6000 % 4, ! p.unitOn (s / 6000 % 4)); p.unit (1).setPlain (0, 0.1f + 0.2f * (float) (s / 6000)); p.setRackOn (s / 6000 != 2); p.setParallel (s / 6000 == 1 || (s / 6000 == 3 && k == 7)); }
            juce::AudioBuffer<float> x (a.getArrayOfWritePointers(), 2, s, juce::jmin (block, 24000 - s)); p.processBlock (x, midi); juce::ScopedNoDenormals nd; row->setTempo (150); row->process (b.getWritePointer (0, s), b.getWritePointer (1, s), 2, x.getNumSamples(), p.current(), ! p.rackOn());
        }
        bool same = true; for (int c : { 0, 1 }) for (int i = 0; i < 24000; ++i) same = same && a.getSample (c, i) == b.getSample (c, i); bad += ! same; ++n; p.setPlayHead (nullptr);
    }
    check (bad == 0, "plugin = the audio row, bit for bit, with the host's tempo and switches while playing (" + juce::String (n) + " cases)");
    // presets chosen while audio runs on another thread
    Processor p; p.prepareToPlay (48000.0, 64); std::atomic<bool> stop { false }; std::atomic<int> blocks { 0 }; bool finite = true; std::thread t ([&] { juce::MidiBuffer midi; auto x = signal (48000.0, 64); while (! stop) { auto y = x; p.processBlock (y, midi); finite = finite && std::isfinite (y.getMagnitude (0, 64)) && y.getMagnitude (0, 64) < 20.f; ++blocks; } });
    for (int i = 0; i < 400; ++i) { p.stepPreset (i % 3 ? 1 : -1); if (i % 7 == 0) { juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize()); } } while (blocks < 2000) std::this_thread::yield(); stop = true; t.join(); check (finite, "400 preset changes and states while audio runs: no trouble", juce::String (blocks.load()) + " blocks");
}

static void window()
{
    Processor p; p.setWindow ("2u", 0.8f); p.loadPreset ({ "Freshly Squeezed", {} }); std::unique_ptr<juce::AudioProcessorEditor> own (p.createEditor()); auto& ed = dynamic_cast<juice::Editor&> (*own); auto& v = ed.getView(); const auto shot = [&] { v.refresh(); return ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.f); };
    check (ed.getWidth() == 1648 && ed.getHeight() == 309, "opens in 2U at 1648 x 309 (needs a screen of 1920: xvfb-run -s \"-screen 0 1920x1080x24\"; on a smaller one it opens to fit)");
    for (const char* f : { "2u", "3u" })
    {
        const juce::String who = juce::String (f).toUpperCase() + ": "; if (v.format() != f) click (v, v.buttonArea ("format").getCentre());
        const float s = (float) ed.getWidth() / (float) v.getWidth(); check (v.format() == f && p.format() == f && std::abs (s - 0.8f) < 1e-3f && std::abs (ed.getHeight() - 0.8f * (float) v.getHeight()) < 1.f, who + "window has the shape and size that belong to it", juce::String (ed.getWidth()) + " x " + juce::String (ed.getHeight()));
        const auto px = [&] (juce::Rectangle<float> r) { return (r * s).getSmallestIntegerContainer(); };
        const auto line = [&] (int u) { const auto b = v.panel (u).getBounds().toFloat(); return px ({ b.getX() + 13, b.getY() + 190, 6, 20 }); };       // left side of the unit's outline
        const auto outline = [&] (const juce::Image& i, int u) { return brightest (i, line (u)); }; const auto logo = [&] (const juce::Image& i) { float c = 0; const auto r = px (v.logoArea()); for (int y = r.getY(); y < r.getBottom(); y += 2) for (int x = r.getX(); x < r.getRight(); x += 2) { const auto q = i.getPixelAt (x, y); if (q.getSaturation() > .5f && q.getBrightness() > .6f) ++c; } return c; };
        int wrong = 0; juce::String where; for (int bits = 0; bits < 32; ++bits)      // every combination of the four units and the ON button
        {
            for (int u = 0; u < 4; ++u) if (p.unitOn (u) != ((bits >> u & 1) != 0)) p.setUnitOn (u, (bits >> u & 1) != 0);
            if (p.rackOn() != (bits < 16)) p.setRackOn (bits < 16); const auto im = shot(); bool ok = true; for (int u = 0; u < 4; ++u) { const bool on = bits < 16 && (bits >> u & 1); const float b = outline (im, u); ok = ok && (on ? b > .8f : b < .55f && b > .15f); }
            const bool any = bits < 16 && (bits & 15) != 0; ok = ok && (any ? logo (im) > 300 : logo (im) == 0); if (! ok) { ++wrong; where << bits << " "; }
        }
        check (wrong == 0, who + "outline bright = unit on, dim = off; logo filled as soon as one is on, empty when all is off (32 combinations)", where);
        p.setRackOn (true); for (int u = 0; u < 4; ++u) if (! p.unitOn (u)) p.setUnitOn (u, true); const juce::Point<float> c (180.f, 211.f), w (240.f, 211.f);
        bool centre = true, turn = true, scroll = true; for (int u = 0; u < 4; ++u)
        {
            auto& q = v.panel (u); HostLog on (*p.apvts.getParameter (juce::String (juice::kNames[u].id) + ".on")); q.pointerDown (c, 0); q.pointerUp (c, 100); centre = centre && ! p.unitOn (u) && on.begins == 1 && on.ends == 1; q.pointerDown (c, 1000); q.pointerUp (c, 1100); centre = centre && p.unitOn (u);
            const float a = p.unit (u).getPlain (0); q.pointerDown (w, 2000); q.pointerMove (w.translated (0, -25), 2050, false); q.pointerUp (w.translated (0, -25), 2100); turn = turn && std::abs (p.unit (u).getPlain (0) - a - 0.1f) < 2e-3f; scroll = scroll && hiddenKnobStays (q, [&p, u] { return p.unit (u).getPlain (0); });
        }
        check (centre && turn && scroll, who + "each unit: centre = on / off, drag = its own Mix, scrolling never turns a hidden knob");
        p.setRackOn (false); p.setUnitOn (2, false); v.panel (2).pointerDown (c, 0); v.panel (2).pointerUp (c, 50); check (p.rackOn() && p.unitOn (2), who + "rack off, click on a unit: the rack goes on with that unit on");
        // SETTINGS of one unit, the others untouched; the keys stand where the picture shows them
        const auto shut = shot(); v.panel (1).pointerDown (c, 0); v.panel (1).pointerTick (250); v.panel (1).pointerUp (c, 300); const auto open = shot(); const auto col = px (v.panel (1).getBounds().toFloat().getIntersection (v.getLocalBounds().toFloat())); int in = 0, out = 0; for (int y = 0; y < open.getHeight(); ++y) for (int x = 0; x < open.getWidth(); ++x) if (open.getPixelAt (x, y) != shut.getPixelAt (x, y)) ++(col.contains (x, y) ? in : out);
        check (v.panel (1).getSettings().isVisible() && ! v.panel (0).getSettings().isVisible() && in > 20000 && out == 0, who + "hold the centre: SETTINGS of that unit only"); auto& set = v.panel (1).getSettings(); for (auto* k : { "TIM", "8", "ENT", "FBK", "5", "0", "ENT" }) set.press (k); check (p.unit (1).getPlain (2) == 3.f && p.unit (1).getPlain (3) == 50.f && set.lcdLine (0).startsWith ("TIME"), who + "its keypad works"); v.panel (1).showSettings (false);
        const auto base = shot(); v.panel (3).showCredits (true); const auto cr = shot(); v.panel (3).showCredits (false); click (v, v.logoArea().getCentre()); const bool shown = v.creditsVisible(); const auto rc = shot(); check (shown && brightest (cr, px (v.panel (3).getBounds().toFloat().reduced (60, 120))) > .8f && (rc.getPixelAt (40, ed.getHeight() / 2) != base.getPixelAt (40, ed.getHeight() / 2)) == (v.format() == "3u"), who + "click a name: its card; click the logo: the rack's card, in 3U everything behind it darker, in 2U only the logo's column");
        check (cardLinkOpens (v.card(), "https://github.com/nucleonfx/JuiceFactory"), who + "the link on the rack's card opens the page of the project, a click beside it closes the card");
        {   // the rack's card stands as high as the cards of the units: same rows of the picture changed to the outline's brightness
            const auto edge = [&] (const juce::Image& im, float x) { const int X = px ({ x, 0, 1, 1 }).getX(); int first = -1, last = -1; for (int y = 0; y < im.getHeight(); ++y) if (im.getPixelAt (X, y) != base.getPixelAt (X, y) && im.getPixelAt (X, y).getBrightness() > .8f && (first < 0 || y - last < 400)) { if (first < 0) first = y; last = y; } return std::pair<int, int> (first, last); };
            const float cx = v.panel (3).getBounds().toFloat().getCentreX() + 100, rx = (v.format() == "3u" ? (float) v.getWidth() / 2 : v.logoArea().getCentreX()) + 100; const auto a1 = edge (cr, cx), a2 = edge (rc, rx);
            check (a1.first > 0 && std::abs (a1.first - a2.first) <= 2 && std::abs (a1.second - a2.second) <= 2, who + "the rack's card is as high as the others", juce::String (a1.first) + " to " + juce::String (a1.second) + ", " + juce::String (a2.first) + " to " + juce::String (a2.second));
        } v.getChildComponent (v.getNumChildComponents() - 1)->setVisible (false);
        p.loadPreset ({ "Freshly Squeezed", {} }); click (v, v.buttonArea ("next").getCentre()); const auto n1 = v.displayText(); click (v, v.buttonArea ("prev").getCentre()); click (v, v.buttonArea ("prev").getCentre()); const auto n2 = v.displayText(); check (n1 == "02  EXTRA PULP" && n2.isNotEmpty() && n2 != n1, who + "< and > change the preset, the display follows", n1 + " | " + n2);
        p.loadPreset ({ "Freshly Squeezed", {} }); click (v, v.buttonArea ("power").getCentre()); const bool off = ! p.rackOn(); click (v, v.buttonArea ("power").getCentre()); check (off && p.rackOn(), who + "ON button");
        {   // SER / PAR: a click switches, the button shows the present state, and automation moves it too
            const auto face = [&] { const auto im = shot(); const auto r = px (v.buttonArea ("route").reduced (3)); juce::MemoryBlock m; for (int y = r.getY(); y < r.getBottom(); ++y) for (int x = r.getX(); x < r.getRight(); ++x) { const auto q = im.getPixelAt (x, y).getARGB(); m.append (&q, 4); } return m; };
            HostLog h (*p.apvts.getParameter ("juice.parallel")); const auto ser = face(); click (v, v.buttonArea ("route").getCentre()); const auto par = face(); const bool on = p.parallel(); click (v, v.buttonArea ("route").getCentre()); const bool back = ! p.parallel() && face() == ser; p.apvts.getParameter ("juice.parallel")->setValueNotifyingHost (1.f); check (on && back && par != ser && face() == par && h.begins == 2 && h.ends == 2, who + "SER / PAR button: switches, shows the present state, follows automation"); p.setParallel (false);
            juce::StringArray items; bool file = false; auto menu = v.presetMenu(); for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) { const auto& q = i.getItem(); if (! q.isSeparator) items.add (q.text); file = file || (q.itemID == juice::View::kLoadFile && q.isEnabled); } check (file && items[items.size() - 2] == "Load a file..." && items[1] == "01  Freshly Squeezed" && v.buttonArea ("load").isEmpty(), who + "LOAD is in the menu behind the preset name", items.joinIntoString (" | "));
        } bool inside = true; for (auto* b : { "prev", "next", "save", "route", "format", "power" }) { const auto r = v.buttonArea (b); inside = inside && ! r.isEmpty() && v.getLocalBounds().toFloat().contains (r) && ! r.intersects (v.displayArea()); for (int u = 0; u < 4; ++u) inside = inside && ! r.intersects (v.panel (u).getBounds().toFloat().withTrimmedTop (22)); } check (inside, who + "buttons inside the window, clear of display and units");
    }
    for (int u = 0; u < 4; ++u) { auto& q = v.panel (u); q.showSettings (true); displayClicks (q.getSettings(), juce::JSON::parse (juce::String::fromUTF8 (juice::art().unitLayout[u].data, juice::art().unitLayout[u].size)), "rack, " + juce::String (juice::kNames[u].title) + ": "); q.showSettings (false); }
    // sizes
    bool shape = true; for (int w : { 800, 1000, 1280, 1600, 2000, 2400 }) { ed.setSize (w, juce::roundToInt (w * 442.0 / 1600)); const auto im = shot(); shape = shape && im.getWidth() == ed.getWidth() && std::abs ((float) v.getWidth() * v.getTransform().mat00 - (float) w) < 1.f; } check (shape, "3U drawn from 800 to 2400 wide");
    juce::MemoryBlock mb; { Processor other; other.setWindow ("2u", 1.f); other.getStateInformation (mb); } p.setStateInformation (mb.getData(), (int) mb.getSize()); ed.testTick(); check (v.format() == "2u" && ed.getWidth() == 2060 && ed.getHeight() == 386, "a project loaded while the window is open: the window follows", juce::String (ed.getWidth()) + " x " + juce::String (ed.getHeight()));
    ed.setSize (2060, 386); shot(); const int before = v.picturesMade(); for (int i = 0; i < 40; ++i) ed.testTick(); shot(); check (v.picturesMade() == before, "a window that stands still: the pictures are not made again");
    {   // names with accents on the display; a file put in the folder is found by the menu
        p.savePreset (juce::CharPointer_UTF8 ("Caf\xc3\xa9 \xc3\x91" "and\xc3\xba")); v.readPresets(); v.refresh(); juce::String dots; rack::lcdDots (v.displayText(), 40, [&dots] (int i, int x, int y) { dots << i << x << y << " "; });
        const auto want = v.displayText().upToFirstOccurrenceOf ("  ", true, false) + "CAFE NANDU"; juce::String plain; rack::lcdDots (want, 40, [&plain] (int i, int x, int y) { plain << i << x << y << " "; }); check (dots == plain, "the display shows letters with an accent without it", v.displayText()); }
    ed.setSize (1236, 232); for (int i = 0; i < 20; ++i) ed.testTick(); check (std::abs (p.scale() - 0.6f) < 2e-3f, "a new size is remembered once the window stands still", juce::String (p.scale(), 3));
}

static void scaling()
{
    juce::Image a (juce::Image::ARGB, 700, 300, true); { juce::Graphics g (a); g.fillAll (juce::Colour (0xff6e4614)); } const auto b = rack::resampled (a, 233, 97); bool flat = true; for (int y = 0; y < 97; ++y) for (int x = 0; x < 233; ++x) flat = flat && b.getPixelAt (x, y) == juce::Colour (0xff6e4614); check (flat && b.getWidth() == 233, "scaling: an even colour stays exactly that colour");
    // fine rings, the pattern that made spokes: at 0.4 they must become even grey
    juce::Image r (juce::Image::RGB, 800, 800, true, juce::SoftwareImageType()); for (int y = 0; y < 800; ++y) for (int x = 0; x < 800; ++x) { const float d = std::hypot ((float) x - 400, (float) y - 400), v = .5f + .5f * std::sin (d * 2.f * juce::MathConstants<float>::pi / 3.f); r.setPixelAt (x, y, juce::Colour::greyLevel (v)); }
    const auto uneven = [] (const juce::Image& i) { float lo = 1, hi = 0; for (int k = 0; k < 720; ++k) { const float t = (float) k * juce::MathConstants<float>::pi / 360.f; float m = 0; for (int q = 60; q < 140; ++q) m += i.getPixelAt (160 + (int) ((float) q * std::cos (t)), 160 + (int) ((float) q * std::sin (t))).getBrightness() / 80; lo = std::fmin (lo, m); hi = std::fmax (hi, m); } return hi - lo; };
    const auto good = rack::resampled (r, 320, 320); juce::Image plain (juce::Image::RGB, 320, 320, true, juce::SoftwareImageType()); { juce::Graphics g (plain); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (r, plain.getBounds().toFloat()); } check (uneven (good) < .02f && uneven (plain) > 3 * uneven (good), "scaling: no spokes from fine grooves", "unevenness " + juce::String (uneven (good), 3) + ", drawn directly " + juce::String (uneven (plain), 3));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui; const auto dir = juce::File::createTempFile ("juicetest"); dir.createDirectory(); Processor::testFolder() = dir;
    parameters(); presets(); dir.deleteRecursively(); dir.createDirectory(); state(); sound(); window(); scaling(); robust(); dir.deleteRecursively();
    return summary();
}
