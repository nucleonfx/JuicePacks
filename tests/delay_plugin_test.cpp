// delay_plugin_test.cpp - Cherry Echo through the real JUCE wrapper, with its own art: host parameters, tempo from the play head, the TIME
// and MODE rows on the panel, held keys, state, bypass. References: the unit on rack::UnitRunner (its sound: tests/delay_test.cpp),
// texts and numbers written out here.
#include "delay/DelayModule.h"
#include "plugin_checks.h"
#include <map>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using M = delay::Module; using P = rack::UnitProcessor<M>;

struct Head : juce::AudioPlayHead
{
    double bpm = 0;                                                       // 0: the host gives a position without a tempo
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; if (bpm > 0) i.setBpm (bpm); return i; }
};
static void play (P& p, juce::AudioBuffer<float>& b, int block, int from = 0, int to = -1)
{
    juce::MidiBuffer midi; if (to < 0) to = b.getNumSamples();
    for (int s = from; s < to; s += block) { juce::AudioBuffer<float> x (b.getArrayOfWritePointers(), b.getNumChannels(), s, juce::jmin (block, to - s)); p.processBlock (x, midi); }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::String who = "Cherry Echo: ";
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter()); const auto art = dynamic_cast<rack::UnitHost&> (*plugin).art();
    ownArt<M> (art, who, "#ff2740");
    P p (art); juce::StringArray ids, txt;
    for (auto* q : p.getParameters()) { ids.add (dynamic_cast<juce::RangedAudioParameter*> (q)->getParameterID()); txt.add (q->getText (q->getValue(), 16)); }
    check (ids.joinIntoString (",") == "delay.mix,delay.time,delay.sync,delay.feedback,delay.tone,delay.mode,delay.duck,delay.bypass" && p.getName() == "JF Cherry Echo Delay", who + "host IDs", ids.joinIntoString (","));
    check (txt.joinIntoString (",") == "20 %,500 ms,1/4,35 %,70 %,Normal,Off,Off", who + "host value texts at default", txt.joinIntoString (","));
    {
        juce::String all, back; for (int i : { 2, 5, 6 }) { auto* q = p.param (i); const int top = (int) M::param (i).max; for (int k = 0; k <= top; ++k) { const auto t = q->getText ((float) k / (float) top, 16); all << t << " "; if (juce::roundToInt (q->getValueForText (t) * (float) top) != k) back << t << " "; } }
        check (all == "Off 1/16 1/8T 1/8 1/4T 1/8. 1/4 1/4. 1/2 Normal Ping-Pong Golden Dotted Off On " && back.isEmpty(), who + "note values, modes and ducking are words in the host, and typing them works", all + back);
        check (p.param (2)->getNumSteps() == 9 && p.param (5)->getNumSteps() == 4 && p.param (6)->isBoolean(), who + "lists of 9 and 4 steps, a switch");
    }
    Head head; p.setPlayHead (&head); p.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> quiet (2, 256); quiet.clear();
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel(); auto& set = panel.getSettings(); panel.showSettings (true);
        const rack::UnitResources res (art); std::map<juce::String, juce::Point<float>> at; for (auto* n : { "softkeys", "keypad" }) for (auto& q : *res.layout[n].getArray()) at[q["id"].toString()] = rack::UnitResources::rect (q).getCentre();
        const auto click = [&] (std::initializer_list<const char*> keys) { for (auto* k : keys) set.click (at.at (k)); };
        juce::StringArray got; for (int i = 0; i < 5; ++i) got.add (set.lcdLine (i));
        check (got.joinIntoString ("|") == "TIME     1/4  500 MS|FEEDBACK        35 %|TONE            70 %|MODE          NORMAL| TIM  FBK  TON  MDE ", who + "SETTINGS LCD, no tempo yet", got.joinIntoString ("|"));
        play (p, quiet, 128); check (set.lcdLine (0) == "TIME     1/4  500 MS", who + "a host without a tempo: the stored time");
        head.bpm = 90; play (p, quiet, 128); check (set.lcdLine (0) == "TIME     1/4  667 MS", who + "tempo from the play head: the display follows", set.lcdLine (0)); head.bpm = 120; play (p, quiet, 128);
        click ({ "TIM", "8", "ENT" }); check (set.lcdLine (0) == "TIME     1/8  250 MS" && p.getPlain (1) == 500.f && p.getPlain (2) == 3.f, who + "clicking TIM 8 ENT = 1/8", set.lcdLine (0));
        click ({ "." }); check (set.lcdLine (0) == "TIME    1/8.  375 MS", who + "clicking \".\" = dotted", set.lcdLine (0));
        click ({ "3", "5", "0", "ENT" }); check (set.lcdLine (0) == "TIME          350 MS" && p.getPlain (1) == 350.f && p.getPlain (2) == 0.f, who + "clicking 3 5 0 ENT = 350 ms, note value off", set.lcdLine (0));
        for (auto c : { '1', '6' }) set.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), (juce::juce_wchar) c)); set.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); check (set.lcdLine (0) == "TIME    1/16  125 MS", who + "computer keyboard: 16 Enter", set.lcdLine (0));
        click ({ "MDE", "2", "ENT", "." }); check (set.lcdLine (3) == "MODE  PING-PONG+DUCK" && p.getPlain (5) == 1.f && p.getPlain (6) == 1.f, who + "clicking MDE 2 ENT \".\" = PING-PONG with ducking", set.lcdLine (3));
        { HostLog mode (*p.param (5)), duck (*p.param (6)); click ({ "MDE", "7", "ENT" }); check (set.lcdLine (3) == "MODE     GOLDEN+DUCK" && mode.changes == 1 && duck.changes == 0 && duck.begins == 0, who + "clicking 7 ENT = GOLDEN with ducking, only what changes reaches the host", set.lcdLine (3)); click ({ "3", "ENT" }); check (set.lcdLine (3) == "MODE          GOLDEN" && duck.changes == 1, who + "3 = GOLDEN without"); }
        { click ({ "4", "ENT" }); HostLog mode (*p.param (5)), duck (*p.param (6)); set.pointerDown (at["+1"], 0); for (double t = 0; t < 3000; t += 16) set.pointerTick (t); set.pointerUp (at["+1"]);
          check (set.lcdLine (3) == "MODE     NORMAL+DUCK" && mode.begins == 1 && mode.ends == 1 && duck.begins == 1 && duck.ends == 1, who + "+1 held for three seconds on MODE: one step, 4 to 5", set.lcdLine (3)); click ({ "-1" }); click ({ "1", "ENT", "-1" }); const auto last = set.lcdLine (3); click ({ "+1" }); check (last == "MODE     DOTTED+DUCK" && set.lcdLine (3) == "MODE          NORMAL", who + "-1 before 1 = 8, +1 after 8 = 1", last); }
        for (int i = 0; i < 9; ++i) set.keyPressed (juce::KeyPress (juce::KeyPress::upKey)); check (set.lcdLine (3) == "MODE       PING-PONG", who + "nine presses of the arrow key: once round and one further", set.lcdLine (3)); click ({ "6", "ENT" });
        // one change on the panel = one change gesture in the host, only on what changes
        { HostLog time (*p.param (1)), sync (*p.param (2)); click ({ "TIM", "4", "ENT" }); check (time.changes == 0 && time.begins == 0 && sync.changes == 1 && sync.begins == 1 && sync.ends == 1, who + "a note value touches delay.sync only"); click ({ "7", "0", "0", "ENT" }); check (time.changes == 1 && time.ends == 1 && sync.changes == 2 && sync.ends == 2, who + "milliseconds touch delay.time and delay.sync once each"); click ({ "5", "ENT" }); check (time.changes == 1 && sync.changes == 2, who + "5 touches nothing"); }
        // +1 held: one gesture however long, on milliseconds and on note values
        { HostLog time (*p.param (1)), sync (*p.param (2)); set.pointerDown (at["+1"], 0); for (double t = 0; t < 1000; t += 16) set.pointerTick (t); set.pointerUp (at["+1"]); check (time.begins == 1 && time.ends == 1 && time.changes == 11 && sync.begins == 0 && p.getPlain (1) == 711.f, who + "+1 held for a second at 700 ms: 711 ms, one gesture", juce::String (p.getPlain (1)) + " " + juce::String (time.changes)); }
        { click ({ "1", "6", "ENT" }); HostLog time (*p.param (1)), sync (*p.param (2)); set.pointerDown (at["+1"], 0); for (double t = 0; t < 1000; t += 16) set.pointerTick (t); set.pointerUp (at["+1"]); check (sync.begins == 1 && sync.ends == 1 && sync.changes == 7 && time.begins == 0 && p.getPlain (2) == 8.f, who + "+1 held on a note value: up to 1/2 and no further, one gesture"); }
        { HostLog time (*p.param (1)), sync (*p.param (2)); click ({ "3", "5", "0" }); set.pointerDown (at["+1"], 0); set.pointerUp (at["+1"]); check (p.getPlain (1) == 351.f && p.getPlain (2) == 0.f && time.begins == time.ends && sync.begins == sync.ends && sync.begins == 1, who + "350 then +1 = 351 ms, gestures closed"); }
        { HostLog bright (*p.param (4)); click ({ "TON" }); set.pointerDown (at["-1"], 0); set.pointerUp (at["-1"]); check (p.getPlain (4) == 69.f && bright.begins == 1 && bright.ends == 1 && bright.changes == 1, who + "a plain row still works as in the other units"); }
        // every time and note value, by the panel and by automation
        int wrong = 0, n = 0; for (int ms = 20; ms <= 2000; ++ms) for (int how = 0; how < 2; ++how) { p.setPlain (2, 0); if (how == 0) p.setPlain (1, (float) ms); else p.param (1)->setValueNotifyingHost ((float) (ms - 20) / 1980.f); ++n; wrong += ! set.lcdLine (0).endsWith (" " + juce::String (ms) + " MS"); }
        for (int s = 1; s < 9; ++s) { p.param (2)->setValueNotifyingHost ((float) s / 8.f); ++n; wrong += ! set.lcdLine (0).contains (" " + juce::String (delay::kSyncWords[s]) + " "); }
        check (wrong == 0, who + "TIME shows every value exactly (" + juce::String (n) + ", panel and automation)", juce::String (wrong) + " wrong");
    }
    everyValueShown (p, who); readoutOnPanel (p, who);
    // state: round trip, and an older or foreign state
    p.setPlain (0, .8f); p.setPlain (1, 345); p.setPlain (2, 5); p.setPlain (3, 61); p.setPlain (4, 7); p.setPlain (5, 3); p.setPlain (6, 1);
    {
        juce::MemoryBlock mb; p.getStateInformation (mb); P q (art); q.setStateInformation (mb.getData(), (int) mb.getSize()); juce::String bad; for (int i = 0; i < M::kNumParams; ++i) if (rack::clampParam (M::param (i), q.getPlain (i)) != rack::clampParam (M::param (i), p.getPlain (i))) bad << M::param (i).key << " ";
        check (bad.isEmpty(), who + "state round trip, all seven values", bad);
        juce::XmlElement x ("delay"); for (auto [id, v] : { std::pair<const char*, double> { "delay.time", 777 }, { "delay.unknown", 3 } }) { auto* e = x.createNewChildElement ("PARAM"); e->setAttribute ("id", id); e->setAttribute ("value", v); }
        juce::MemoryBlock old; P::copyXmlToBinary (x, old); q.setStateInformation (old.getData(), (int) old.getSize());
        check (q.getPlain (1) == 777.f && q.getPlain (2) == 6.f && q.getPlain (5) == 0.f && q.getPlain (0) == .2f, who + "a state with missing and unknown entries: missing ones at their start value");
    }
    // the plugin = the unit on the runner, bit for bit, through tempo changes and a bypass
    {
        const auto in = signal (48000.0, 96000); juce::AudioBuffer<float> a (in), b (in); juce::MidiBuffer midi; auto run = std::make_unique<rack::UnitRunner<M>>(); float v[M::kNumParams]; for (int i = 0; i < M::kNumParams; ++i) v[i] = p.getPlain (i);
        P q (art); juce::MemoryBlock mb; p.getStateInformation (mb); q.setStateInformation (mb.getData(), (int) mb.getSize()); for (int i = 0; i < M::kNumParams; ++i) v[i] = q.getPlain (i);
        Head h2; q.setPlayHead (&h2); q.prepareToPlay (48000.0, 128); run->prepare (48000.0, 128, v, false);
        for (int s = 0; s < 96000; s += 128)
        {
            const bool byp = s >= 57600 && s < 76800; if (byp != q.isBypassed()) q.setBypassed (byp); h2.bpm = s < 24000 ? 0 : s < 48000 ? 131 : s < 60000 ? 98.5 : 0;
            juce::AudioBuffer<float> x (a.getArrayOfWritePointers(), 2, s, 128); q.processBlock (x, midi); juce::ScopedNoDenormals nd; run->setTempo (h2.bpm); run->process (b.getWritePointer (0, s), b.getWritePointer (1, s), 2, 128, v, byp);
        }
        bool eq = true; for (int c : { 0, 1 }) for (int i = 0; i < 96000; ++i) eq = eq && juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i));
        check (eq && a.getSample (0, 90000) != in.getSample (0, 90000) && q.tempo() == 98.5, who + "plugin output = unit output, bit for bit, through tempo changes and a bypass on and off");
        check (q.getLatencySamples() == 0 && q.getTailLengthSeconds() == run->tailSeconds() && q.getTailLengthSeconds() > 3, who + "latency 0; tail follows the settings", juce::String (q.getTailLengthSeconds()) + " s");
    }
    // the first repeat through the plugin, on the exact sample: 1/4. at 137 BPM
    {
        P q (art); Head h2; h2.bpm = 137; q.setPlayHead (&h2); q.setPlain (0, 1); q.setPlain (2, 7); q.setPlain (4, 100); bool ok = true;
        for (double fs : { 44100.0, 96000.0 }) for (int block : { 1, 7, 64 }) { const int want = juce::roundToInt (60.0 / 137 * 1.5 * fs), n = want + 200; q.prepareToPlay (fs, block); juce::AudioBuffer<float> x (2, n); x.clear(); x.setSample (0, 0, .4f); play (q, x, block); int at = 0; while (at < n && std::abs (x.getSample (0, at)) < 1e-8f) ++at; ok = ok && at == want; }
        check (ok, who + "a dotted 1/4 at 137 BPM through the plugin, 44.1 and 96 kHz, blocks 1, 7, 64: exact");
    }
    // layouts
    {
        using Set = juce::AudioChannelSet; bool ok = true; for (auto io : { std::pair<Set, Set> { Set::stereo(), Set::stereo() }, { Set::mono(), Set::stereo() }, { Set::mono(), Set::mono() } })
        {
            P q (art); juce::AudioProcessor::BusesLayout l; l.inputBuses.add (io.first); l.outputBuses.add (io.second); ok = ok && q.setBusesLayout (l); q.setPlain (0, 1); q.setPlain (5, 1); q.setPlain (4, 100); q.setPlain (2, 0); q.setPlain (1, 100); q.prepareToPlay (48000, 64);
            juce::AudioBuffer<float> x (io.second.size(), 12000); x.clear(); x.setSample (0, 0, .5f); play (q, x, 64); ok = ok && x.getMagnitude (0, 4800, 100) > 1e-3f; if (io.second.size() == 2) ok = ok && x.getMagnitude (1, 4800, 100) < 1e-5f && x.getMagnitude (1, 9600, 100) > 1e-4f;
        }
        check (ok && p.getBusCount (true) == 1, who + "stereo, mono to stereo, mono: PING-PONG works in each; no key input");
    }
    freshPlugin<delay::Module>();
    return summary();
}
