// render_juice.cpp - headless pictures of the Juice Factory window. Usage: juice_render --out file.png [flags]
//   --format 2u|3u   --size W (window width)   --scale S (pixels per point, default 1)   --set id=value (host ID, plain value: detune.on=0 delay.mix=0.4 juice.bypass=1)
//   --preset "Slow Drip"   --settings u,u (0 to 3: SETTINGS open)   --readout u,u   --credits u | rack   --print (the display text)
#include "juice/JuiceEditor.h"
#include <iostream>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::StringArray a; for (int i = 1; i < argc; ++i) a.add (argv[i]);
    const auto arg = [&] (const char* k) { const int i = a.indexOf (k); return i >= 0 && i + 1 < a.size() ? a[i + 1] : juce::String(); };
    juice::Processor::testFolder() = juce::File::createTempFile ("juice"); std::unique_ptr<juce::AudioProcessor> own (createPluginFilter()); auto& p = dynamic_cast<juice::Processor&> (*own);
    if (arg ("--format").isNotEmpty()) p.setWindow (arg ("--format"), 0.8f);
    if (arg ("--preset").isNotEmpty() && ! p.loadPreset ({ arg ("--preset"), {} })) { std::cerr << "no such preset\n"; return 2; }
    for (int i = 0; i + 1 < a.size(); ++i) if (a[i] == "--set")
    {
        auto* q = p.apvts.getParameter (a[i + 1].upToFirstOccurrenceOf ("=", false, false)); if (q == nullptr) { std::cerr << "unknown " << a[i + 1] << "\n"; return 2; }
        q->setValueNotifyingHost (q->convertTo0to1 (a[i + 1].fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditorAndMakeActive()); auto& v = dynamic_cast<juice::Editor&> (*ed).getView();
    if (arg ("--size").isNotEmpty()) { const int w = arg ("--size").getIntValue(); ed->setSize (w, juce::roundToInt ((double) w * v.getHeight() / v.getWidth())); }
    juce::StringArray l; l.addTokens (arg ("--settings"), ",", {}); for (auto& u : l) if (u.isNotEmpty()) v.panel (u.getIntValue()).showSettings (true);
    l.clear(); l.addTokens (arg ("--readout"), ",", {}); for (auto& u : l) if (u.isNotEmpty()) v.panel (u.getIntValue()).testReadout (1.f);
    if (arg ("--credits") == "rack") v.press ("logo"); else if (arg ("--credits").isNotEmpty()) v.panel (arg ("--credits").getIntValue()).showCredits (true);
    v.refresh(); if (a.contains ("--print")) std::cout << "|" << v.displayText() << "|\n";
    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, arg ("--scale").isEmpty() ? 1.f : arg ("--scale").getFloatValue());
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (arg ("--out")); out.deleteFile(); juce::FileOutputStream os (out); juce::PNGImageFormat png;
    if (! os.openedOk() || ! png.writeImageToStream (img, os)) return 1;
    std::cout << "wrote " << out.getFileName() << " (" << img.getWidth() << " x " << img.getHeight() << ")\n"; ed.reset(); return 0;
}
