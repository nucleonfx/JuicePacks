// JuicePlugin.cpp - Juice Factory: which compiled-in art belongs to it, and the plugin's entry point. CMake: juce_add_plugin (JuiceFactory ...).
#include "JuiceEditor.h"
#include "JuiceFactoryBinary.h"

const juice::Art& juice::art()
{
    using namespace JuiceFactoryBinary;
    static const Art a = []
    {
        Art r;
       #define JUICE_FILE(name) Art::File { name, name##Size }
        r.layout = JUICE_FILE (layout_json);
        r.dimple = JUICE_FILE (dimple_png);
        r.creditsRack = JUICE_FILE (credits_juice_png);
        r.unitLayout[uLemon]      = JUICE_FILE (unit_detune_json);
        r.unitLayout[uCherry]     = JUICE_FILE (unit_delay_json);
        r.unitLayout[uBlueberry]  = JUICE_FILE (unit_space_json);
        r.unitLayout[uGrape]      = JUICE_FILE (unit_ambient_json);
        r.creditsUnit[uLemon]     = JUICE_FILE (credits_detune_png);
        r.creditsUnit[uCherry]    = JUICE_FILE (credits_delay_png);
        r.creditsUnit[uBlueberry] = JUICE_FILE (credits_space_png);
        r.creditsUnit[uGrape]     = JUICE_FILE (credits_ambient_png);
        // [2u, 3u] [dim, lit] [wheels, SETTINGS]
        r.rack[0][0][0] = JUICE_FILE (_2u_off_jpg);  r.rack[0][0][1] = JUICE_FILE (_2u_off_set_jpg);
        r.rack[0][1][0] = JUICE_FILE (_2u_on_jpg);   r.rack[0][1][1] = JUICE_FILE (_2u_on_set_jpg);
        r.rack[1][0][0] = JUICE_FILE (_3u_off_jpg);  r.rack[1][0][1] = JUICE_FILE (_3u_off_set_jpg);
        r.rack[1][1][0] = JUICE_FILE (_3u_on_jpg);   r.rack[1][1][1] = JUICE_FILE (_3u_on_set_jpg);
       #undef JUICE_FILE
        return r;
    }();
    return a;
}

// also used by the JUCE test and render tools
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new juice::Processor(); }
