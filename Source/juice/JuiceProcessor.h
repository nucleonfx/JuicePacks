// JuiceProcessor.h - Juice Factory as a plugin: the audio row (JuiceRow.h) with its host parameters, presets and project state.
// Host parameters, fixed from the first release: for each unit <unit>.on and <unit>.<key> (as in the single plugins), juice.bypass, the ON button
// (true = off, as JUCE requires), and juice.parallel (Series / Parallel; last in the list). The names in the DAW start with the fruit: "Lemon Mix",
// "Cherry Time". Also fixed: the names in the saved state ("juice", "LOADED", ...) and in the preset files (.juice).
#pragma once
#include <array>
#include <atomic>
#include <memory>
#include "../rack/PluginBase.h"
#include "../rack/UnitHost.h"
#include "JuicePresets.h"

namespace juice
{
class Processor : public rack::PluginBase
{
public:
    static constexpr int kStateVersion = 1;
    static constexpr const char* kFileType = ".juice";

    Processor();
    ~Processor() override = default;

    // ---- audio
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void reset() override { row.reset(); }                               // the host stops and wants no old sound at the next start
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using rack::PluginBase::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    double getTailLengthSeconds() const override { return row.tailSeconds(); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return power; }

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Juice Factory"; }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- the rest: message thread, for the panel
    rack::UnitHost& unit (int u) { return *hosts[(size_t) u]; }
    bool rackOn() const { return ! power->get(); }
    void setRackOn (bool);
    bool unitOn (int u) const { return on[(size_t) u]->get(); }          // its own switch, whatever the rack does
    void setUnitOn (int u, bool);
    bool parallel() const { return routing->get(); }
    void setParallel (bool);
    bool anythingOn() const;                                             // the logo is lit

    struct PresetRef
    {
        juce::String name; juce::File file;
        bool factory() const { return file == juce::File(); }
    };
    using PresetList = juce::Array<PresetRef>;
    PresetList presets() const;                                          // the factory presets, then the user's own by name; reads the disk
    juce::String presetName() const;                                     // of the preset loaded last, saved with the project
    bool presetChanged() const;                                          // something was turned since
    juce::String presetLine (int columns, const PresetList&) const;      // for the display: "01  FRESHLY SQUEEZED*"
    bool loadPreset (const PresetRef&);
    void stepPreset (int direction);                                     // round and round through presets()
    bool savePreset (const juce::String& name);
    static juce::File userPresetFolder();

    // window: format and scale, saved with the project; a new instance starts with those used last
    static constexpr float kMinScale = 0.5f, kMaxScale = 1.5f, kStartScale = 0.8f;
    juce::String format() const { const juce::ScopedLock sl (textLock); return windowFormat; }
    float scale() const { return windowScale.load(); }
    void setWindow (const juce::String& newFormat, float newScale);
    int stateCount() const { return stateLoads.load(); }                 // goes up when the host loads a state: the panel follows

    Settings current() const;                                            // what the panel shows
    juce::AudioProcessorValueTreeState apvts;
   #ifdef RACK_TEST_HOOKS
    static juce::File& testFolder() { static juce::File f; return f; }   // instead of the user's own folder
   #endif

private:
    class Host;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::File ownFolder();
    static std::unique_ptr<juce::PropertiesFile> lastUsed();
    static juce::String knownFormat (const juce::String& f) { return f == "3u" ? "3u" : "2u"; }
    static float knownScale (double s) { return std::isfinite (s) ? juce::jlimit (kMinScale, kMaxScale, (float) s) : kStartScale; }
    void apply (const Settings&, const juce::String& name);
    static bool readFile (const juce::File&, Settings&, juce::String& name);
    static bool sameValues (const Settings&, const Settings&);

    Row row;
    Settings audio;                                                      // audio thread: the settings of the last block
    std::atomic<int> applying { 0 };                                     // > 0: a preset is being written, keep the settings of the last block
    std::array<std::atomic<float>*, (size_t) kValues> raw {};
    std::array<juce::AudioParameterBool*, (size_t) kUnits> on {};
    juce::AudioParameterBool *power = nullptr, *routing = nullptr;
    std::array<std::unique_ptr<rack::UnitHost>, (size_t) kUnits> hosts;

    juce::CriticalSection textLock;                                      // names and `loaded`: hosts may load a state on any thread
    juce::String preset, windowFormat { "2u" };
    Settings loaded;                                                     // the preset as it was loaded
    std::atomic<float> windowScale { kStartScale };
    std::atomic<int> stateLoads { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace juice
