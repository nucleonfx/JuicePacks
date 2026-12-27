// PluginBase.h - what all plugins have in common as JUCE plugins: an effect without MIDI and without programs, mono or stereo.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace rack
{
class PluginBase : public juce::AudioProcessor
{
public:
    using juce::AudioProcessor::AudioProcessor;
    using juce::AudioProcessor::processBlock;                // the double version stays JUCE's default

    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

protected:
    // the main sound: mono, mono to stereo or stereo
    static bool monoOrStereo (const BusesLayout& l)
    {
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        return (in == stereo && out == stereo) || (in == mono && out == stereo) || (in == mono && out == mono);
    }
    double hostTempo() const                                 // 0 = not known
    {
        if (auto* head = getPlayHead()) if (const auto at = head->getPosition()) return at->getBpm().orFallback (0.0);
        return 0.0;
    }
};
} // namespace rack
