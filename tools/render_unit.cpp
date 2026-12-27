// render_unit.cpp - headless editor screenshots of a unit's single plugin (no window, no message loop).
// Built per unit by rack_add_unit_plugin with RACK_BUILD_TOOLS=ON: <id>_render.
// Usage: <id>_render --out file.png [flags]
//   --set key=value   plain value (repeatable, key without the unit prefix): mix=0.7 pitchL=12 bypass=1
//   --play            half a second of a loud note first (a gate is open then; without it the gate is shut)
//   --hover           centre hover highlight      --hold P   hold glow at progress P (0..1)
//   --readout         knob readout, as while the knob is turned
//   --credits         credits overlay             --settings SETTINGS screen
//   --keys K,K        press SETTINGS keys in order (e.g. R,1,2,+/-), implies --settings
//   --print           print the LCD lines
//   --size W          editor width as the host would resize it (height in proportion; default 360)
//   --scale S         snapshot scale (default 2 = the art's own resolution at size 360)
#include <juce_gui_basics/juce_gui_basics.h>
#include "rack/UnitEditor.h"
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray a; for (int i = 1; i < argc; ++i) a.add (argv[i]);
    auto arg = [&] (const char* k) { const int i = a.indexOf (k); return i >= 0 && i + 1 < a.size() ? a[i + 1] : juce::String(); };
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    proc->prepareToPlay (48000.0, 512);
    auto* host = dynamic_cast<rack::UnitHost*> (proc.get());
    const juce::String prefix = proc->getParameters().isEmpty() ? juce::String()
        : dynamic_cast<juce::RangedAudioParameter*> (proc->getParameters()[0])->getParameterID().upToFirstOccurrenceOf (".", true, false);
    for (int i = 0; i < a.size(); ++i)
        if (a[i] == "--set" && i + 1 < a.size())
        {
            const auto id = prefix + a[i + 1].upToFirstOccurrenceOf ("=", false, false);
            juce::RangedAudioParameter* prm = nullptr;
            for (auto* q : proc->getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q)) if (r->getParameterID() == id) prm = r;
            if (prm == nullptr) { std::cerr << "unknown parameter " << id << "\n"; return 2; }
            prm->setValueNotifyingHost (prm->convertTo0to1 (a[i + 1].fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        }
    if (a.contains ("--play"))
        for (int b = 0; b < 47; ++b)
        {
            juce::AudioBuffer<float> x (juce::jmax (proc->getTotalNumInputChannels(), proc->getTotalNumOutputChannels()), 512); x.clear(); juce::MidiBuffer midi;
            for (int c = 0; c < juce::jmin (2, x.getNumChannels()); ++c) for (int i = 0; i < 512; ++i) x.setSample (c, i, 0.2f * std::sin (0.05f * (float) (b * 512 + i)));
            proc->processBlock (x, midi);
        }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorAndMakeActive());   // destroyed before proc
    auto& panel = dynamic_cast<rack::UnitEditor&> (*ed).getPanel();
    if (arg ("--size").isNotEmpty()) { const int w = arg ("--size").getIntValue(); ed->setSize (w, juce::roundToInt (w * 400.0 / 360.0)); }
    if (a.contains ("--hover")) panel.testHover (true);
    if (arg ("--hold").isNotEmpty()) panel.testHold (arg ("--hold").getFloatValue());
    if (a.contains ("--readout")) panel.testReadout (1.f);
    if (a.contains ("--credits")) panel.showCredits (true);
    if (a.contains ("--settings") || a.contains ("--keys"))
    {
        panel.showSettings (true);
        juce::StringArray keys; keys.addTokens (arg ("--keys"), ",", {});
        for (auto& k : keys) if (k.isNotEmpty()) panel.getSettings().press (k);
    }
    if (a.contains ("--print"))
        for (int i = 0; i <= panel.getSettings().keypad.numRows(); ++i) std::cout << "|" << panel.getSettings().lcdLine (i) << "|\n";
    const float scale = arg ("--scale").isEmpty() ? 2.f : arg ("--scale").getFloatValue();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (arg ("--out").isEmpty() ? "unit.png" : arg ("--out"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat png;
    if (! os.openedOk() || ! png.writeImageToStream (img, os)) { std::cerr << "cannot write\n"; return 1; }
    std::cout << "wrote " << out.getFullPathName() << " (" << img.getWidth() << " x " << img.getHeight() << ")\n";
    (void) host;
    return 0;
}
