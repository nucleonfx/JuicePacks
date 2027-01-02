// vst3_host_test.cpp - loads the finished plugins (.vst3) through JUCE's VST3 host code, as a DAW does: name, maker, category,
// parameters, input buses; Lime Out with the key on channels 3/4 (what Reaper sends) and as four-channel main sound (which it
// must refuse); state saved and loaded. Usage: vst3_host_test "Lime Out.vst3" ... (any number of paths)
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <map>

static int passed = 0, failed = 0;
static void check (bool ok, const juce::String& name, const juce::String& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : "  -- ", detail.toRawUTF8());
}
using Set = juce::AudioChannelSet;

// peak of the main output over the last quarter second; main and key: 1 kHz sines at these levels
static float play (juce::AudioPluginInstance& p, float mainLevel, float keyLevel, double seconds)
{
    const int chans = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), blocks = (int) (seconds * 48000 / 256); float peak = 0; juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        juce::AudioBuffer<float> x (chans, 256);
        for (int c = 0; c < chans; ++c) for (int i = 0; i < 256; ++i) x.setSample (c, i, (c < 2 ? mainLevel : keyLevel) * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000 * (b * 256 + i) / 48000 + 0.3));
        p.processBlock (x, midi);
        if (b > blocks - 47) peak = juce::jmax (peak, x.getMagnitude (0, 0, 256), x.getMagnitude (1, 0, 256));
    }
    return peak;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::VST3PluginFormat format;
    struct Want { const char* category; int params, inputs; }; const std::map<juce::String, Want> wants { { "Juice Factory", { "Fx", 28, 1 } }, { "JF Lemon Twist Detune", { "Pitch Shift", 6, 1 } }, { "JF Lime Out Gate", { "Dynamics", 6, 2 } }, { "JF Pear Pressure Compressor", { "Dynamics", 6, 1 } }, { "JF Strawberry Shake Chorus", { "Modulation", 6, 1 } }, { "JF Mango Sway Phaser-Flanger", { "Modulation", 6, 1 } }, { "JF Blueberry Hall Reverb", { "Reverb", 6, 1 } }, { "JF Grape Escape Ambient", { "Reverb", 6, 1 } }, { "JF Cherry Echo Delay", { "Delay", 8, 1 } } };
    for (int a = 1; a < argc; ++a)
    {
        const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[a])).getFullPathName();
        juce::OwnedArray<juce::PluginDescription> found; format.findAllTypesForFile (found, path); if (found.size() != 1) { check (false, path + ": one plugin inside", juce::String (found.size())); continue; }
        const auto& d = *found[0]; const auto who = d.name + ": "; const auto w = wants.find (d.name); if (w == wants.end()) { check (false, who + "known name"); continue; }
        juce::String error; auto p = format.createInstanceFromDescription (d, 48000.0, 256, error); check (p != nullptr, who + "loads", error); if (p == nullptr) continue;
        int own = 0; for (auto* q : p->getParameters()) own += ! q->getName (64).startsWith ("MIDI CC");
        check (d.manufacturerName == "Nucleon FX" && d.category.contains (w->second.category) && own == w->second.params, who + "maker, category, parameters", d.manufacturerName + ", " + d.category + ", " + juce::String (own) + ", version " + d.version);
        juce::StringArray names; for (int i = 0; i < p->getBusCount (true); ++i) names.add (p->getBus (true, i)->getName()); check (p->getBusCount (true) == w->second.inputs, who + "input buses", names.joinIntoString (", "));
        p->prepareToPlay (48000.0, 256);
        juce::MemoryBlock mb; p->getStateInformation (mb); auto* q0 = p->getParameters()[0]; const float was = q0->getValue(); q0->setValue (0.9f); play (*p, 0, 0, .1); p->setStateInformation (mb.getData(), (int) mb.getSize()); check (std::abs (q0->getValue() - was) < 1e-6f, who + "state saved and loaded");
        const float loud = play (*p, 0.1f, 0.f, 1); check (std::isfinite (loud) && loud > 0.05f && loud < 0.5f, who + "plays with nothing on the key", juce::String (loud));
        if (w->second.inputs == 2)
        {
            juce::AudioProcessor::BusesLayout l; l.inputBuses.add (Set::stereo()); l.inputBuses.add (Set::stereo()); l.outputBuses.add (Set::stereo()); p->releaseResources();
            check (p->setBusesLayout (l) && p->getTotalNumInputChannels() == 4, who + "stereo + stereo key accepted"); p->prepareToPlay (48000.0, 256);
            const float open = play (*p, 0.1f, 0.1f, 1), shut = play (*p, 0.1f, 1e-5f, 1), again = play (*p, 0.1f, 0.1f, 1);
            check (std::abs (open - 0.1f) < 1e-3f && std::abs (shut - 3.1623e-4f) < 1e-6f && again > 0.099f, who + "key on channels 3/4: loud key opens, quiet key turns the main sound down by 50 dB", juce::String (open, 5) + " / " + juce::String (shut, 6) + " / " + juce::String (again, 5));
            p->releaseResources(); auto quad = l; quad.inputBuses.set (0, Set::quadraphonic()); quad.outputBuses.set (0, Set::quadraphonic()); const bool took = p->setBusesLayout (quad);
            check (! took && p->getMainBusNumInputChannels() == 2 && p->getMainBusNumOutputChannels() == 2, who + "four-channel main sound refused, stays stereo");
            for (int k = 0; k < 2; ++k) { auto m = l; m.inputBuses.set (1, k ? Set::mono() : Set::disabled()); const bool ok = p->setBusesLayout (m); p->prepareToPlay (48000.0, 256); const float y = play (*p, 0.1f, 0.1f, .5); check (ok && std::abs (y - 0.1f) < 1e-3f, who + (k ? "mono key" : "key bus switched off") + " works"); p->releaseResources(); }
        }
        if (d.name == "JF Cherry Echo Delay")
        {
            // the DAW's tempo goes in, the repeat comes out on the exact sample: 1/4 at 150 BPM = 400 ms = 19200 samples
            struct Head : juce::AudioPlayHead { double bpm = 150; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setIsPlaying (true); return i; } } head;
            p->releaseResources(); p->setPlayHead (&head); p->getParameters()[0]->setValue (1.f); p->getParameters()[4]->setValue (1.f); /* TONE 100: no waver */ p->prepareToPlay (48000.0, 256); juce::MidiBuffer midi; long at = -1;
            for (int b = 0; b < 200 && at < 0; ++b)
            {
                juce::AudioBuffer<float> x (2, 256); x.clear(); if (b == 20) { x.setSample (0, 0, .5f); x.setSample (1, 0, .5f); }
                p->processBlock (x, midi); if (b > 20) for (int i = 0; i < 256 && at < 0; ++i) if (std::abs (x.getSample (0, i)) > 1e-7f) at = (b - 20) * 256 + i;
            }
            check (at == 19200, who + "follows the host's tempo, to the sample", juce::String (at)); juce::StringArray sync; for (auto* q : p->getParameters()) if (q->getName (64) == "Sync") for (int k = 0; k < 9; ++k) sync.add (q->getText ((float) k / 8.f, 16));
            check (sync.joinIntoString (" ") == "Off 1/16 1/8T 1/8 1/4T 1/8. 1/4 1/4. 1/2", who + "the host sees the note values as words", sync.joinIntoString (" ")); p->setPlayHead (nullptr);
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->hasEditor() ? p->createEditorAndMakeActive() : nullptr); check (ed != nullptr, who + "has a panel");
    }
    std::printf ("%d passed, %d failed\n", passed, failed); return failed == 0 ? 0 : 1;
}
