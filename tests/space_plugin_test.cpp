// space_plugin_test.cpp - Blueberry Hall through the real JUCE wrapper, with its own art. Checks: tests/reverb_plugin_checks.h.
#include "space/SpaceModule.h"
#include "reverb_plugin_checks.h"

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
    reverbInWrapper<space::Module> (dynamic_cast<rack::UnitHost&> (*plugin).art(),
        "space.mix,space.decay,space.size,space.predelay,space.tone,space.bypass", "21 %,1.8 s,60 %,20 ms,60 %,Off",
        { "DECAY          1.8 S", "SIZE            60 %", "PRE-DELAY      20 MS", "TONE            60 %", " DCY  SIZ  PRE  TON " },
        "#2f7dff");
    freshPlugin<space::Module>();
    return summary();
}
