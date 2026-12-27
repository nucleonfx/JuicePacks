// detune_plugin_test.cpp - Lemon Twist through the real JUCE wrapper (rack::UnitProcessor / UnitEditor).
// References: golden output hashes of its first release (tests/ref/detune_golden.txt), the
// JUCE-free engine with the spec's fixed values, plain input copies, the generator's LCD text and layout geometry.
#include <juce_audio_processors/juce_audio_processors.h>
#include "rack/UnitProcessor.h"
#include "rack/UnitEditor.h"
#include "detune/DetuneModule.h"
#include "ref/detune_golden.h"
#include "plugin_checks.h"
#include "toy_unit.h"
#include <fstream>
#include <map>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using Proc = rack::UnitProcessor<detune::Module>;

static std::unique_ptr<Proc> make() { return std::unique_ptr<Proc> (dynamic_cast<Proc*> (createPluginFilter())); }
static juce::RangedAudioParameter* prm (Proc& p, const char* key) { return p.apvts.getParameter (juce::String ("detune.") + key); }
static float plain (Proc& p, const char* key) { auto* r = prm (p, key); return r->convertFrom0to1 (r->getValue()); }
static void setPlain (Proc& p, const char* key, float v) { auto* r = prm (p, key); r->setValueNotifyingHost (r->convertTo0to1 (v)); }
static juce::AudioBuffer<float> run (Proc& p, const juce::AudioBuffer<float>& in, double fs, int block)
{
    p.prepareToPlay (fs, block);
    juce::AudioBuffer<float> out (in); juce::MidiBuffer midi;
    for (int s = 0; s < in.getNumSamples(); s += block)
    {
        juce::AudioBuffer<float> v (out.getArrayOfWritePointers(), out.getNumChannels(), s, juce::jmin (block, in.getNumSamples() - s));
        p.processBlock (v, midi);
    }
    return out;
}

struct PluginHost : golden::Host
{
    std::unique_ptr<Proc> p;
    const char* keys[6] = { "mix", "pitchL", "pitchR", "window", "lowcut", "bypass" };
    bool setLayout (int i, int o) override
    {
        p = make();
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (i == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        l.outputBuses.add (o == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        return p->setBusesLayout (l);
    }
    void set (int k, float v) override { setPlain (*p, keys[k], v); }
    void prepare (double fs, int b) override { p->prepareToPlay (fs, b); }
    void process (float* const* ch, int n, int m) override { juce::AudioBuffer<float> b (ch, n, m); juce::MidiBuffer mi; p->processBlock (b, mi); }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root = argc > 1 ? juce::File (argv[1]) : juce::File::getCurrentWorkingDirectory();
    {
        auto p = make();
        check (p->getParameters().size() == 6 && plain (*p, "lowcut") == 100.f && plain (*p, "pitchL") == 9.f && plain (*p, "pitchR") == -9.f
               && plain (*p, "window") == 50.f && std::abs (plain (*p, "mix") - 0.4f) < 1e-4f && ! p->isBypassed(),
               "host parameters and defaults (mix 40 %, +9/-9, 50 ms, 100 Hz, not bypassed)");
        juce::StringArray ids; for (auto* q : p->getParameters()) ids.add (dynamic_cast<juce::RangedAudioParameter*> (q)->getParameterID());
        check (ids.joinIntoString (",") == "detune.mix,detune.pitchL,detune.pitchR,detune.window,detune.lowcut,detune.bypass",
               "host IDs prefixed with the unit", ids.joinIntoString (","));
        auto* pl = prm (*p, "pitchL"); auto* w = prm (*p, "window"); auto* m = prm (*p, "mix");
        check (pl->getText (pl->getValue(), 16) == "+9 ct" && w->getText (w->getValue(), 16) == "50 ms" && m->getText (m->getValue(), 16) == "40 %",
               "host value text", pl->getText (pl->getValue(), 16) + " / " + w->getText (w->getValue(), 16) + " / " + m->getText (m->getValue(), 16));
        setPlain (*p, "pitchL", 12.4f);
        check (plain (*p, "pitchL") == 12.f, "pitch is whole cents");
        check (p->getLatencySamples() == 0 && p->getTailLengthSeconds() == 0.2 && p->getName() == "JF Lemon Twist Detune", "latency 0, tail 0.2 s, name");
    }
    // ---- audio: bit-identical to the golden hashes
    {
        std::map<std::string, std::string> want;
        std::ifstream f (root.getChildFile ("tests/ref/detune_golden.txt").getFullPathName().toStdString());
        for (std::string line; std::getline (f, line);) if (! line.empty() && line[0] != '#') want[line.substr (0, line.rfind (' '))] = line.substr (line.rfind (' ') + 1);
        PluginHost h; int n = 0, bad = 0; juce::String firstBad;
        for (auto& c : golden::cases())
        {
            char hex[20]; std::snprintf (hex, sizeof hex, "%016llx", (unsigned long long) golden::runCase (h, c.fs, c.block, c.scen, c.inCh, c.outCh));
            ++n; if (want[c.name()] != hex) { ++bad; if (firstBad.isEmpty()) firstBad = c.name() + " " + hex + " want " + want[c.name()]; }
        }
        check (want.size() == 54 && bad == 0, "output = the frozen golden hashes, bit for bit (" + juce::String (n) + " golden cases: moves, window switches, bypass, 44.1-192 kHz, blocks 1/7/64/333, mono)", firstBad);
    }
    {
        auto p = make(); setPlain (*p, "mix", 0.7f); setPlain (*p, "pitchR", -14.f); setPlain (*p, "window", 36.f);
        const auto in = signal (48000.0, 24000);
        const auto out = run (*p, in, 48000.0, 128);
        detunedsp::Engine e; const float pl[] = { plain (*p, "mix"), 9.f, -14.f, 36.f, 100.f }; e.setParams (detune::engineParams (pl)); e.prepare (48000.0);
        std::vector<float> l (24000), r (24000);
        for (int s = 0; s < 24000; s += 128) e.process (in.getReadPointer (0, s), in.getReadPointer (1, s), l.data() + s, r.data() + s, juce::jmin (128, 24000 - s));
        bool same = true; for (int i = 0; i < 24000; ++i) same = same && out.getSample (0, i) == l[(size_t) i] && out.getSample (1, i) == r[(size_t) i];
        check (same && p->getRunner().getEngine().windowInUseMs() == 36.f, "output = engine with 3/25 ms, 100 Hz, 8 kHz, typed pitch and window (bit exact)");
    }
    // ---- state
    {
        auto a = make(); setPlain (*a, "mix", 0.65f); setPlain (*a, "pitchL", 17.f); setPlain (*a, "window", 80.f); setPlain (*a, "bypass", 1.f);
        juce::MemoryBlock mb; a->getStateInformation (mb);
        auto b = make(); b->setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true; for (auto* q : a->getParameters()) same = same && std::abs (q->getValue() - b->getParameters()[q->getParameterIndex()]->getValue()) < 1e-6f;
        check (same, "state round trip (mix, pitch, window, bypass)");
        const char* old = "<detune stateVersion=\"1\"><PARAM id=\"detune.mix\" value=\"0.2\"/><PARAM id=\"detune.colour\" value=\"3\"/></detune>";
        auto c = make(); setPlain (*c, "window", 90.f); setPlain (*c, "pitchR", 30.f);
        juce::MemoryBlock ob; juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (old), ob);
        c->setStateInformation (ob.getData(), (int) ob.getSize());
        check (std::abs (plain (*c, "mix") - 0.2f) < 1e-4f && plain (*c, "window") == 50.f && plain (*c, "pitchR") == -9.f,
               "older state: missing parameters at default, unknown ID ignored");
    }
    // ---- bypass, rates x blocks, layouts
    {
        auto p = make(); setPlain (*p, "bypass", 1.f);
        const auto in = signal (48000.0, 9600); const auto out = run (*p, in, 48000.0, 64);
        bool same = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < 9600; ++i) same = same && out.getSample (c, i) == in.getSample (c, i);
        check (same && p->getBypassParameter() == prm (*p, "bypass"), "host bypass (detune.bypass): input bit for bit");
        bool ok = true; juce::String where;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const auto sig = signal (fs, (int) (fs * 0.4));
            auto r0 = make(); const auto ref = run (*r0, sig, fs, 64);
            for (int block : { 1, 7, 4096 })
            {
                auto q = make(); const auto o = run (*q, sig, fs, block);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < sig.getNumSamples(); ++i)
                    if (o.getSample (c, i) != ref.getSample (c, i)) { ok = false; where = juce::String (fs) + "/" + juce::String (block); }
            }
        }
        check (ok, "44.1-192 kHz: blocks 1, 7, 4096 identical to 64", where);
        juce::AudioProcessor::BusesLayout ms; ms.inputBuses.add (juce::AudioChannelSet::mono()); ms.outputBuses.add (juce::AudioChannelSet::stereo());
        auto m = make(); check (m->checkBusesLayoutSupported (ms) && m->setBusesLayout (ms), "mono in / stereo out");
    }
    // ---- editor: knob gestures through the real panel (explicit times), SETTINGS keys and exit area
    {
        auto p = make();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* ue = dynamic_cast<rack::UnitEditor*> (ed.get());
        auto& panel = ue->getPanel();
        check (ed->getWidth() == 360 && ed->getHeight() == 400 && ed->isResizable(), "editor 360 x 400, resizable in proportion");
        const juce::Point<float> c (180.f, 211.f);
        panel.pointerDown (c, 0); panel.pointerUp (c, 120);
        check (p->isBypassed() && ! panel.getSettings().isVisible(), "click the centre: bypass on (host bypass parameter)");
        panel.pointerDown (c, 1000); panel.pointerUp (c, 1090);
        check (! p->isBypassed(), "click again: bypass off");
        panel.pointerDown (c, 2000); panel.pointerTick (2150);
        check (! panel.getSettings().isVisible(), "held 150 ms: SETTINGS not yet open");
        panel.pointerTick (2200);
        check (panel.getSettings().isVisible() && ! p->isBypassed(), "held 200 ms: SETTINGS open, bypass unchanged");
        panel.pointerUp (c, 2400);
        check (panel.getSettings().isVisible() && ! p->isBypassed(), "release after the hold: SETTINGS stays, no bypass toggle");
        auto& set = panel.getSettings();
        check (set.lcdLine (0) == "PITCH L        +9 CT" && set.lcdLine (3) == "LOW CUT       100 HZ" && set.lcdLine (4) == "  L    R   WIN  CUT ",
               "SETTINGS LCD = generator text (preview_settings.png)");
        for (auto* k : { "R", "2", "1", "+/-", "ENT", "WIN", "3", "0", "ENT", "CUT", "6", "0", "ENT" }) set.press (k);
        check (plain (*p, "pitchR") == -21.f && plain (*p, "window") == 30.f && plain (*p, "lowcut") == 60.f,
               "keypad sets Pitch R -21, Window 30, Low Cut 60 through the host parameters");
        set.click ({ 180.f, 190.f });     check (set.isVisible(), "click between soft keys and keypad: stays open");
        set.click ({ 278.f, 223.f });     check (set.isVisible() && set.keypad.row == 3, "click a keypad key (+1): stays open");
        set.click ({ 60.f, 167.f });      check (! set.isVisible(), "click beside the soft-key block (outside the controls): closes");
        panel.showSettings (true); set.click ({ 180.f, 380.f }); check (! set.isVisible(), "click below the keypad: closes");
        panel.showSettings (true); set.click ({ 180.f, 27.f });  check (! set.isVisible(), "click the SETTINGS title: closes");
        panel.showSettings (true); set.press ("4"); set.press ("CXL"); check (set.isVisible(), "CXL with a typed value keeps SETTINGS open");
        set.press ("CXL"); check (! set.isVisible(), "CXL with nothing typed closes SETTINGS");
        // drag and default
        setPlain (*p, "mix", 0.4f);
        panel.pointerDown (c, 5000); panel.pointerMove (c.translated (0.f, -50.f), 5050, false); panel.pointerTick (5400); panel.pointerUp (c.translated (0.f, -50.f), 5450);
        check (std::abs (plain (*p, "mix") - 0.6f) < 0.002f && ! panel.getSettings().isVisible() && ! p->isBypassed(),
               "drag up 50 from the centre: mix 40 -> 60 %, no SETTINGS, no bypass", juce::String (plain (*p, "mix")));
        panel.pointerDouble ({ 240.f, 211.f });
        check (std::abs (plain (*p, "mix") - 0.4f) < 0.002f, "double-click the wheel: mix back to 40 %");
        panel.pointerDown ({ 180.f, 30.f }, 6000); panel.pointerUp ({ 180.f, 30.f }, 6050);
        check (panel.creditsVisible(), "click the name: CREDITS");
        // resized by the host: hotspot keeps 26 px on screen
        ed->setSize (288, 320);
        check (std::abs (panel.getScale() - 0.8f) < 1e-6f && std::abs (panel.getGesture().hotspotR() - 32.5f) < 1e-4f,
               "host resize to 0.8x: panel scale 0.8, hotspot 32.5 panel units (26 px)");
        ed->setSize (720, 800);
        check (std::abs (panel.getScale() - 2.f) < 1e-6f && std::abs (panel.getGesture().hotspotR() - 26.f) < 1e-4f, "host resize to 2x: hotspot scales with the drawing (26 panel units)");
    }
    // ---- held +1 / -1 in the real panel (explicit times)
    {
        auto p = make();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel();
        auto& set = panel.getSettings(); panel.showSettings (true);
        const juce::Point<float> plus (278.f, 223.f), minus (278.f, 261.f), off (246.f, 223.f);
        set.press ("WIN");
        { HostLog h (*prm (*p, "window"));
          set.pointerDown (plus, 0); const float first = plain (*p, "window");
          for (int t = 10; t < 400; t += 10) set.pointerTick (t);
          const float before = plain (*p, "window");
          for (int t = 400; t <= 1050; t += 10) set.pointerTick (t);
          const float held = plain (*p, "window"); set.pointerUp (plus);
          for (int t = 1060; t < 2000; t += 10) set.pointerTick (t);
          check (first == 51.f && before == 51.f && held == 62.f && plain (*p, "window") == 62.f, "+1 held 1.05 s on WINDOW: 50 -> 51 at once, 62 at release, then still", juce::String (held));
          check (h.begins == 1 && h.ends == 1 && h.changes == 12, "the host sees one change gesture for the whole hold", juce::String (h.begins) + "/" + juce::String (h.ends) + ", " + juce::String (h.changes) + " changes"); }
        { set.pointerDown (minus, 0); set.pointerUp (minus); check (plain (*p, "window") == 61.f, "a short click on -1 is one step"); }
        { set.pointerDown (plus, 0); set.pointerMove (off); for (int t = 400; t < 800; t += 10) set.pointerTick (t);
          check (plain (*p, "window") == 62.f, "pointer slid off the key: no more steps"); set.pointerUp (off); }
        { for (auto* k : { "9", "8", "ENT" }) set.press (k); HostLog h (*prm (*p, "window"));
          set.pointerDown (plus, 0); for (int t = 400; t < 1400; t += 10) set.pointerTick (t); set.pointerUp (plus);
          check (plain (*p, "window") == 100.f && h.changes == 2 && h.ends == 1, "held at the maximum: stops at 100, no repeated values to the host", juce::String (h.changes)); }
        { HostLog w (*prm (*p, "window")), c (*prm (*p, "lowcut")); const float cut = plain (*p, "lowcut");
          set.pointerDown (minus, 0); set.keyPressed (juce::KeyPress (juce::KeyPress::tabKey)); for (int t = 400; t < 900; t += 10) set.pointerTick (t); set.pointerUp (minus);
          check (plain (*p, "window") == 99.f && plain (*p, "lowcut") == cut && w.begins == 1 && w.ends == 1 && c.changes == 0, "Tab during a hold ends it: neither row runs on"); }
        { set.press ("WIN"); HostLog h (*prm (*p, "window")); set.pointerDown (minus, 0); panel.showSettings (false);
          check (h.begins == 1 && h.ends == 1, "SETTINGS closed during a hold: the gesture is closed too");
          panel.showSettings (true); set.press ("WIN"); set.pointerDown (minus, 0); ed.reset(); check (h.begins == 2 && h.ends == 2, "editor closed during a hold: same"); }
    }
    // ---- contract additions through the wrapper, on the test unit (with the art of Lemon Twist)
    {
        using ToyProc = rack::UnitProcessor<toy::OwnBypass>;
        auto g = make(); ToyProc p (g->art());
        auto* dec = p.param (1); auto* lng = p.param (2);
        check (dec->getText (dec->getValue(), 16) == "1.8 s" && std::abs (dec->convertFrom0to1 (dec->getValueForText ("2,5 s")) - 2.5f) < 1e-6f
               && std::abs (dec->convertFrom0to1 (dec->getValueForText ("0.7")) - 0.7f) < 1e-6f, "decimal host parameter: text 1.8 s; reads 2,5 s and 0.7", dec->getText (dec->getValue(), 16));
        p.setPlain (2, 33.33f); check (std::abs (p.getPlain (2) - 33.3f) < 1e-5f && lng->getText (lng->getValue(), 16) == "33.3 s", "host value lands on the 0.1 grid", lng->getText (lng->getValue(), 16));
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel(); auto& set = panel.getSettings(); panel.showSettings (true);
        for (auto c : { '2', ',', '5' }) set.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), (juce::juce_wchar) c));
        set.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        check (std::abs (p.getPlain (1) - 2.5f) < 1e-6f && set.lcdLine (0) == "DECAY          2.5 S", "computer keyboard: 2,5 Enter (comma or point)", set.lcdLine (0));
        set.pointerDown ({ 278.f, 223.f }, 0); for (int t = 400; t <= 1050; t += 10) set.pointerTick (t); set.pointerUp ({ 278.f, 223.f });
        check (set.lcdLine (0) == "DECAY          3.7 S", "+1 held 1.05 s on DECAY: 2.5 -> 3.7 in steps of 0.1", set.lcdLine (0));
        juce::MemoryBlock mb; p.getStateInformation (mb); ToyProc q (g->art()); q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getPlain (1) == p.getPlain (1) && q.getPlain (2) == p.getPlain (2), "decimals survive the state round trip");
        // own bypass through processBlock: impulse, bypass at 256, impulse while bypassed
        p.prepareToPlay (48000.0, 64); juce::AudioBuffer<float> b (2, 1024); b.clear(); juce::MidiBuffer midi;
        for (int c : { 0, 1 }) { b.setSample (c, 0, 1.f); b.setSample (c, 340, 0.8f); }
        for (int s = 0; s < 1024; s += 64) { if (s == 256) p.setBypassed (true); juce::AudioBuffer<float> v (b.getArrayOfWritePointers(), 2, s, 64); p.processBlock (v, midi); }
        check (b.getSample (0, 300) == 0.125f && b.getSample (1, 500) == 0.03125f && b.getSample (0, 340) == 0.8f && b.getSample (0, 440) == 0.f,
               "own bypass through the plugin: tail rings out, new input dry and without echo");
    }
    { auto g = make(); everyValueShown (*g, "Lemon Twist: "); readoutOnPanel (*g, "Lemon Twist: "); }
    {   // the key input of Lime Out must not change the buses of the other units
        auto g = make(); juce::AudioProcessor::BusesLayout quad; quad.inputBuses.add (juce::AudioChannelSet::quadraphonic()); quad.outputBuses.add (juce::AudioChannelSet::quadraphonic());
        check (g->getBusCount (true) == 1 && g->getBusCount (false) == 1 && ! g->checkBusesLayoutSupported (quad), "one input bus, one output bus, no key; quad refused");
    }
    freshPlugin<detune::Module>();
    return summary();
}
