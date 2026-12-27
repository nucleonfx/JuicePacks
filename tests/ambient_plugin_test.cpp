// ambient_plugin_test.cpp - Grape Escape through the real JUCE wrapper, with its own art. Checks: tests/reverb_plugin_checks.h.
#include "ambient/AmbientModule.h"
#include "reverb_plugin_checks.h"

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
    reverbInWrapper<ambient::Module> (dynamic_cast<rack::UnitHost&> (*plugin).art(),
        "ambient.mix,ambient.decay,ambient.tone,ambient.mod,ambient.shimmer,ambient.bypass", "41 %,9.0 s,55 %,45 %,0 %,Off",
        { "DECAY          9.0 S", "TONE            55 %", "MOD             45 %", "SHIMMER          0 %", " DCY  TON  MOD  SHM " },
        "#b42dff");
    freshPlugin<ambient::Module>();
    return summary();
}
