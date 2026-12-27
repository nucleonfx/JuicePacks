// reverb_plugin_checks.h - Blueberry Hall and Grape Escape through the real JUCE wrapper; used by tests/space_plugin_test.cpp and
// tests/ambient_plugin_test.cpp. References: the unit on rack::UnitRunner (its sound: tests/reverb_test.cpp), texts written out here.
#pragma once
#include "plugin_checks.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

template <class M>
static void reverbInWrapper (const rack::UnitArt& art, const juce::String& idList, const juce::String& texts, const juce::StringArray& lcd, const char* haloColour)
{
    using P = rack::UnitProcessor<M>; const juce::String who = juce::String (M::fullName) + ": ";
    ownArt<M> (art, who, haloColour);
    P p (art); juce::StringArray ids, txt;
    for (auto* q : p.getParameters()) { ids.add (dynamic_cast<juce::RangedAudioParameter*> (q)->getParameterID()); txt.add (q->getText (q->getValue(), 16)); }
    check (ids.joinIntoString (",") == idList && p.getName() == M::fullName, who + "host IDs", ids.joinIntoString (","));
    check (txt.joinIntoString (",") == texts, who + "host value texts at default", txt.joinIntoString (","));
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto& panel = dynamic_cast<rack::UnitEditor*> (ed.get())->getPanel(); auto& set = panel.getSettings(); panel.showSettings (true);
        juce::StringArray got; for (int i = 0; i < 5; ++i) got.add (set.lcdLine (i));
        check (got == lcd, who + "SETTINGS LCD", got.joinIntoString ("|"));
        const rack::UnitResources res (art);
        for (auto* k : { "3", ".", "7", "ENT" }) for (auto& q : *res.layout["keypad"].getArray())     // on the panel's own keys
            if (q["id"].toString() == k) set.click (rack::UnitResources::rect (q).getCentre());
        check (std::abs (p.getPlain (1) - 3.7f) < 1e-6f, who + "clicking 3 . 7 ENT on the panel sets DECAY", juce::String (p.getPlain (1)));
        for (auto c : { '6', '.', '4' }) set.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), (juce::juce_wchar) c));
        set.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        check (std::abs (p.getPlain (1) - 6.4f) < 1e-6f, who + "6.4 Enter sets DECAY", juce::String (p.getPlain (1)));
    }
    everyValueShown (p, who); readoutOnPanel (p, who);
    p.setPlain (0, 0.8f); p.setPlain (4, 77.f);
    juce::MemoryBlock mb; p.getStateInformation (mb); P q (art); q.setStateInformation (mb.getData(), (int) mb.getSize());
    // compared as the engine sees them: the host's 0-1 value can come back one float step off (60.000004 %), apply() rounds it
    bool same = true; juce::String raw; for (int i = 0; i < M::kNumParams; ++i)
    {
        same = same && rack::clampParam (M::param (i), q.getPlain (i)) == rack::clampParam (M::param (i), p.getPlain (i));
        if (q.getPlain (i) != p.getPlain (i)) raw << M::param (i).key << " " << juce::String (p.getPlain (i), 8) << " -> " << juce::String (q.getPlain (i), 8) << " ";
    }
    check (same, who + "state round trip (engine values identical)", raw);
    // the plugin = the unit on the runner, bit for bit, including bypass on and off; tail and latency as the unit says
    const auto in = signal (48000.0, 48000); juce::AudioBuffer<float> a (in), b (in); juce::MidiBuffer midi;
    auto run = std::make_unique<rack::UnitRunner<M>>(); float v[M::kNumParams]; for (int i = 0; i < M::kNumParams; ++i) v[i] = p.getPlain (i);
    p.prepareToPlay (48000.0, 128); run->prepare (48000.0, 128, v, false);
    for (int s = 0; s < 48000; s += 128)
    {
        const bool byp = s >= 19200 && s < 32000; if (byp != p.isBypassed()) p.setBypassed (byp);
        juce::AudioBuffer<float> x (a.getArrayOfWritePointers(), 2, s, juce::jmin (128, 48000 - s)); p.processBlock (x, midi);
        juce::ScopedNoDenormals nd; run->process (b.getWritePointer (0, s), b.getWritePointer (1, s), 2, x.getNumSamples(), v, byp);
    }
    bool eq = true; for (int c : { 0, 1 }) for (int i = 0; i < 48000; ++i) eq = eq && a.getSample (c, i) == b.getSample (c, i);
    check (eq && a.getSample (0, 47000) != in.getSample (0, 47000), who + "plugin output = unit output, bit for bit, through a bypass on and off");
    check (p.getLatencySamples() == 0 && p.getTailLengthSeconds() == run->tailSeconds() && p.getTailLengthSeconds() > 6.4, who + "latency 0; tail follows DECAY", juce::String (p.getTailLengthSeconds()) + " s at 6.4 s");
    bool rates = true;
    for (double fs : { 44100.0, 96000.0, 192000.0 }) for (int block : { 1, 7, 64 })
    {
        P r (art); r.prepareToPlay (fs, block); auto y = signal (fs, 8192);
        for (int s = 0; s < 8192; s += block) { juce::AudioBuffer<float> x (y.getArrayOfWritePointers(), 2, s, juce::jmin (block, 8192 - s)); r.processBlock (x, midi); }
        const float m = y.getMagnitude (0, 8192); rates = rates && std::isfinite (m) && m > 0.05f && m < 2.f;
    }
    check (rates, who + "44.1-192 kHz with blocks 1, 7, 64: finite, sane level");
    check (p.getBusCount (true) == 1 && p.getBusCount (false) == 1, who + "one input bus, one output bus, no key");
}
