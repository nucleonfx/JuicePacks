// UnitProcessor.h - the single-plugin wrapper: any unit on the module contract (UnitContract.h) as a JUCE plugin.
// Host parameters "<unit>.<key>" from the unit's table plus "<unit>.bypass" (the host bypass parameter; the centre click toggles it). No presets:
// the state is the project, with the size of the window. Audio: rack::UnitRunner (the engine runs while bypassed; 10 ms bypass crossfade, or the
// unit's own bypass).
// A unit that can listen to a key (rack::HasKeyInput: the gate) gets a second input bus "Key" (sidechain); the buses of all other units stay as
// they are.
// Never change: M::id. It is the front part of the host IDs and the name of the saved state, so projects are found by it.
#pragma once
#include <array>
#include <atomic>
#include "HostParameters.h"
#include "PluginBase.h"
#include "UnitContract.h"
#include "UnitHost.h"
#include "UnitRunner.h"

namespace rack
{
juce::AudioProcessorEditor* createUnitEditor (juce::AudioProcessor&, UnitHost&);   // UnitEditor.cpp

template <class M>
class UnitProcessor : public PluginBase, public UnitHost
{
public:
    static constexpr int kStateVersion = 1;
    static constexpr float kMinScale = 0.8f, kMaxScale = 2.f;      // of the window
    static constexpr bool hasKey = HasKeyInput<typename M::Engine>::value;

    explicit UnitProcessor (UnitArt a)
        : PluginBase (buses()), apvts (*this, nullptr, juce::Identifier (M::id), createLayout()), unitArt (a)
    {
        for (int i = 0; i < M::kNumParams; ++i)
            raw[(size_t) i] = apvts.getRawParameterValue (fullId (i));
        bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (bypassId()));
        jassert (bypassParam != nullptr);
    }

    static BusesProperties buses()
    {
        auto b = BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                  .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
        return hasKey ? b.withInput ("Key", juce::AudioChannelSet::stereo(), true) : b;
    }

    static juce::String fullId (int i) { return paramId (M::id, M::param (i).key); }
    static juce::String bypassId()     { return paramId (M::id, "bypass"); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        for (int i = 0; i < M::kNumParams; ++i)
            layout.add (makeParameter (fullId (i), M::param (i).name, M::param (i)));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { bypassId(), 1 }, "Bypass", false));
        return layout;
    }

    //========================================================================== audio
    void prepareToPlay (double sampleRate, int samplesPerBlock) override
    {
        float plain[M::kNumParams]; readPlain (plain);
        runner.prepare (sampleRate, samplesPerBlock, plain, bypassParam->get());
        setLatencySamples (runner.latencySamples());
    }
    void reset() override { runner.reset(); }                      // the host stops and wants no old sound at the next start

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override
    {
        // key: off, mono or stereo. The main sound is never wider than stereo: a host that sends the key on channels 3/4 could
        // otherwise open the plugin as quad, without a key (known from other plugins in Reaper).
        for (int i = 1; i < layouts.inputBuses.size(); ++i)
        {
            const auto& key = layouts.inputBuses.getReference (i);
            if (! hasKey || ! (key.isDisabled() || key == juce::AudioChannelSet::mono() || key == juce::AudioChannelSet::stereo())) return false;
        }
        return monoOrStereo (layouts);
    }

    using PluginBase::processBlock;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int numOut = getMainBusNumOutputChannels();
        float plain[M::kNumParams]; readPlain (plain);
        const float* keyL = nullptr; const float* keyR = nullptr;
        if constexpr (hasKey)
        {
            const int numKey = getChannelCountOfBus (true, 1);        // 0 while the host has the bus switched off
            if (numKey > 0)
            {
                const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0);
                keyL = buffer.getReadPointer (first);
                if (numKey > 1) keyR = buffer.getReadPointer (first + 1);
            }
        }
        if constexpr (UnitRunner<M>::usesTempo) runner.setTempo (hostTempo());
        // main bus only: the total number of inputs would count the key as well
        runner.process (buffer.getWritePointer (0), numOut > 1 ? buffer.getWritePointer (1) : nullptr,
                        getMainBusNumInputChannels(), buffer.getNumSamples(), plain, bypassParam->get(), keyL, keyR);
    }

    juce::AudioProcessorEditor* createEditor() override { return createUnitEditor (*this, *this); }
    const juce::String getName() const override { return M::fullName; }
    double getTailLengthSeconds() const override { return runner.tailSeconds(); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    //========================================================================== project state
    void getStateInformation (juce::MemoryBlock& destData) override
    {
        auto state = apvts.copyState();
        state.setProperty ("stateVersion", kStateVersion, nullptr);
        state.setProperty ("scale", windowScale(), nullptr);
        if (auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
    }

    void setStateInformation (const void* data, int sizeInBytes) override
    {
        const auto xml = getXmlFromBinary (data, sizeInBytes);
        if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
        loadParameters (*this, *xml);
        setWindowScale ((float) xml->getDoubleAttribute ("scale", 1.0));
    }

    //========================================================================== UnitHost (message thread)
    const UnitArt& art() const override { return unitArt; }
    Keypad makeKeypad() const override { return Keypad::forUnit<M>(); }
    int numParams() const override { return M::kNumParams; }
    const ParamInfo& info (int i) const override { return M::param (i); }
    float getPlain (int i) const override { return raw[(size_t) i]->load(); }
    juce::RangedAudioParameter* param (int i) const override { return apvts.getParameter (fullId (i)); }
    void setPlain (int i, float plain) override { changeTo (*param (i), clampParam (M::param (i), plain)); }
    bool isBypassed() const override { return bypassParam->get(); }
    void setBypassed (bool b) override { changeTo (*bypassParam, b ? 1.f : 0.f); }
    bool signalOpen() const override { return runner.signalOpen(); }
    double tempo() const override { return runner.tempo(); }
    float windowScale() const override { return scale.load(); }
    void setWindowScale (float s) override { scale = std::isfinite (s) ? juce::jlimit (kMinScale, kMaxScale, s) : 1.f; }

    juce::AudioProcessorValueTreeState apvts;
    UnitRunner<M>& getRunner() { return runner; }

private:
    void readPlain (float* plain) const { for (int i = 0; i < M::kNumParams; ++i) plain[i] = raw[(size_t) i]->load(); }

    UnitArt unitArt;
    UnitRunner<M> runner;
    std::array<std::atomic<float>*, (size_t) M::kNumParams> raw {};
    juce::AudioParameterBool* bypassParam = nullptr;
    std::atomic<float> scale { 1.f };                              // a host may load a state on any thread

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnitProcessor)
};
} // namespace rack
