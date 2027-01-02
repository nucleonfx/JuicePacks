#include "JuiceProcessor.h"
#include "../rack/HostParameters.h"

namespace juice
{
static juce::String valueId (int u, int i) { return rack::paramId (kNames[u].id, info (u, i).key); }
static juce::String onId (int u)           { return rack::paramId (kNames[u].id, "on"); }
static const char* const kBypassId   = "juice.bypass";
static const char* const kParallelId = "juice.parallel";
static const char* const kFileTag    = "JuiceFactoryPreset";

//============================================================================== one unit as the generic panel sees it
class Processor::Host : public rack::UnitHost
{
public:
    Host (Processor& owner, int unit) : p (owner), u (unit) {}
    const rack::UnitArt& art() const override { static const rack::UnitArt none; return none; }     // the rack brings the pictures
    rack::Keypad makeKeypad() const override
    {
        switch (u)
        {
            case uLemon:     return rack::Keypad::forUnit<detune::Module>();
            case uCherry:    return rack::Keypad::forUnit<delay::Module>();
            case uBlueberry: return rack::Keypad::forUnit<space::Module>();
            default:         return rack::Keypad::forUnit<ambient::Module>();
        }
    }
    int numParams() const override { return kCount[u]; }
    const rack::ParamInfo& info (int i) const override { return juice::info (u, i); }
    float getPlain (int i) const override { return p.raw[(size_t) (kOffset[u] + i)]->load(); }
    juce::RangedAudioParameter* param (int i) const override { return p.apvts.getParameter (valueId (u, i)); }
    void setPlain (int i, float plain) override { rack::changeTo (*param (i), rack::clampParam (info (i), plain)); }
    // Dim = off, or the whole rack off. A click on the centre while the rack is off switches the rack on, with this unit on.
    bool isBypassed() const override { return ! p.unitOn (u) || ! p.rackOn(); }
    void setBypassed (bool b) override
    {
        if (! b && ! p.rackOn()) p.setRackOn (true);
        if (p.unitOn (u) == b) p.setUnitOn (u, ! b);
    }
    bool signalOpen() const override { return true; }
    double tempo() const override { return p.row.tempo(); }
private:
    Processor& p; const int u;
};

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int u = 0; u < kUnits; ++u)
    {
        const juce::String fruit (kNames[u].fruit);
        layout.add (rack::makeSwitch ({ onId (u), 1 }, fruit + " On", kNames[u].onAtStart, "Off", "On"));
        for (int i = 0; i < kCount[u]; ++i) layout.add (rack::makeParameter (valueId (u, i), fruit + " " + info (u, i).name, info (u, i)));
    }
    layout.add (rack::makeSwitch ({ kBypassId, 1 }, "Bypass", false, "Off", "On"));
    // new parameters go at the end, with a higher version: automation in old projects stays where it was
    layout.add (rack::makeSwitch ({ kParallelId, 2 }, "Routing", false, "Series", "Parallel"));
    return layout;
}

Processor::Processor()
    : PluginBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "juice", createLayout()), audio (startSettings()), preset (kPresets[0].name), loaded (startSettings())
{
    const auto boolean = [this] (const juce::String& id) { return dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (id)); };
    for (int u = 0; u < kUnits; ++u)
    {
        for (int i = 0; i < kCount[u]; ++i) raw[(size_t) (kOffset[u] + i)] = apvts.getRawParameterValue (valueId (u, i));
        on[(size_t) u] = boolean (onId (u));
        hosts[(size_t) u] = std::make_unique<Host> (*this, u);
    }
    power = boolean (kBypassId); routing = boolean (kParallelId);
    if (const auto f = lastUsed())
    {
        windowFormat = knownFormat (f->getValue ("format"));
        windowScale  = knownScale (f->getDoubleValue ("scale", kStartScale));
    }
}

Settings Processor::current() const
{
    Settings s;
    for (int i = 0; i < kValues; ++i) s.value[i] = raw[(size_t) i]->load();
    for (int u = 0; u < kUnits; ++u) s.on[u] = on[(size_t) u]->get();
    s.parallel = routing->get();
    return s;
}

//============================================================================== audio
void Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    audio = current();
    row.prepare (sampleRate, samplesPerBlock, audio, power->get());
    setLatencySamples (row.latencySamples());
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.inputBuses.size() == 1 && l.outputBuses.size() == 1 && monoOrStereo (l);
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (applying.load (std::memory_order_acquire) == 0) audio = current();      // while a preset is written: not half of it
    row.setTempo (hostTempo());
    row.process (buffer.getWritePointer (0), getMainBusNumOutputChannels() > 1 ? buffer.getWritePointer (1) : nullptr,
                 getMainBusNumInputChannels(), buffer.getNumSamples(), audio, power->get());
}

//============================================================================== switches
void Processor::setRackOn (bool b)        { rack::changeTo (*power, b ? 0.f : 1.f); }
void Processor::setUnitOn (int u, bool b) { rack::changeTo (*on[(size_t) u], b ? 1.f : 0.f); }
void Processor::setParallel (bool b)      { rack::changeTo (*routing, b ? 1.f : 0.f); }

bool Processor::anythingOn() const
{
    for (int u = 0; u < kUnits; ++u) if (unitOn (u)) return rackOn();
    return false;
}

//============================================================================== presets
juce::File Processor::ownFolder()
{
   #ifdef RACK_TEST_HOOKS
    if (testFolder() != juce::File()) return testFolder();
   #endif
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Nucleon FX").getChildFile ("Juice Factory");
}
juce::File Processor::userPresetFolder() { return ownFolder().getChildFile ("Presets"); }

Processor::PresetList Processor::presets() const
{
    PresetList all;
    for (const auto& p : kPresets) all.add ({ p.name, {} });
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*" + juce::String (kFileType));
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    for (const auto& f : files) all.add ({ f.getFileNameWithoutExtension(), f });
    return all;
}

juce::String Processor::presetName() const { const juce::ScopedLock sl (textLock); return preset; }

bool Processor::sameValues (const Settings& a, const Settings& b)
{
    if (a.parallel != b.parallel) return false;
    for (int u = 0; u < kUnits; ++u)
    {
        if (a.on[u] != b.on[u]) return false;
        for (int i = 0; i < kCount[u]; ++i)                              // Mix moves in steps of 0.1 %
            if (std::abs (rack::clampParam (info (u, i), a.at (u, i)) - rack::clampParam (info (u, i), b.at (u, i))) > 6e-4f) return false;
    }
    return true;
}

bool Processor::presetChanged() const
{
    const auto now = current();
    const juce::ScopedLock sl (textLock); return ! sameValues (now, loaded);
}

juce::String Processor::presetLine (int columns, const PresetList& all) const
{
    const auto name = presetName(); int number = 0;
    for (int i = 0; i < all.size() && number == 0; ++i) if (all.getReference (i).name == name) number = i + 1;
    const juce::String end (presetChanged() ? "*" : ""), front (number > 0 ? juce::String (number).paddedLeft ('0', 2) : juce::String());
    const auto text = name.toUpperCase();
    for (int gap = 2; gap > 0; --gap)
    {
        const auto line = (front.isEmpty() ? juce::String() : front + juce::String::repeatedString (" ", gap)) + text + end;
        if (line.length() <= columns) return line;
    }
    const auto start = front.isEmpty() ? juce::String() : front + " ";
    return start + text.substring (0, juce::jmax (0, columns - start.length() - end.length() - 2)) + ".." + end;
}

void Processor::apply (const Settings& s, const juce::String& name)
{
    applying.fetch_add (1, std::memory_order_acq_rel);
    for (int u = 0; u < kUnits; ++u)
    {
        auto& h = *hosts[(size_t) u];
        for (int i = 0; i < kCount[u]; ++i)
            if (std::abs (rack::clampParam (info (u, i), h.getPlain (i)) - s.at (u, i)) > 1e-6f) h.setPlain (i, s.at (u, i));
        if (unitOn (u) != s.on[u]) setUnitOn (u, s.on[u]);
    }
    if (parallel() != s.parallel) setParallel (s.parallel);
    applying.fetch_sub (1, std::memory_order_acq_rel);
    const juce::ScopedLock sl (textLock); loaded = s; preset = name;
}

bool Processor::readFile (const juce::File& file, Settings& s, juce::String& name)
{
    if (file.getSize() > (1 << 20)) return false;
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (kFileTag)) return false;
    s = startSettings();                                                 // missing in an older file: the start value; unknown IDs are ignored
    for (auto* e : xml->getChildWithTagNameIterator ("P"))
    {
        const auto id = e->getStringAttribute ("id"); const double v = e->getDoubleAttribute ("value", std::nan (""));
        if (! std::isfinite (v)) continue;
        if (id == kParallelId) s.parallel = v > 0.5;
        for (int u = 0; u < kUnits; ++u)
        {
            if (id == onId (u)) s.on[u] = v > 0.5;
            for (int i = 0; i < kCount[u]; ++i)
                if (id == valueId (u, i)) s.at (u, i) = rack::clampParam (info (u, i), (float) juce::jlimit (-1e6, 1e6, v));
        }
    }
    name = file.getFileNameWithoutExtension();
    return true;
}

bool Processor::loadPreset (const PresetRef& r)
{
    if (r.factory())
    {
        const auto* p = findPreset (r.name.toRawUTF8());
        if (p != nullptr) apply (settingsOf (*p), p->name);
        return p != nullptr;
    }
    Settings s; juce::String name;
    if (! readFile (r.file, s, name)) return false;
    apply (s, name); return true;
}

void Processor::stepPreset (int direction)
{
    const auto all = presets(); const auto name = presetName(); int at = -1;
    for (int i = 0; i < all.size() && at < 0; ++i) if (all.getReference (i).name == name) at = i;
    at = at < 0 ? (direction > 0 ? 0 : all.size() - 1) : at + direction;
    for (int tries = 0; tries < all.size(); ++tries, at += direction)    // a damaged file is passed over
        if (loadPreset (all.getReference (juce::negativeAwareModulo (at, all.size())))) return;
}

bool Processor::savePreset (const juce::String& wanted)
{
    auto name = juce::File::createLegalFileName (wanted.trim()).substring (0, 60).trim();
    for (const auto& p : kPresets) if (name.equalsIgnoreCase (p.name)) { name << " (mine)"; break; }
    if (name.isEmpty() || ! userPresetFolder().createDirectory()) return false;
    const auto s = current();
    juce::XmlElement root (kFileTag); root.setAttribute ("version", 1);
    const auto add = [&root] (const juce::String& id, double v)
    {
        auto* e = root.createNewChildElement ("P"); e->setAttribute ("id", id); e->setAttribute ("value", v);
    };
    for (int u = 0; u < kUnits; ++u)
    {
        add (onId (u), s.on[u] ? 1 : 0);
        for (int i = 0; i < kCount[u]; ++i) add (valueId (u, i), std::round (10000.0 * rack::clampParam (info (u, i), s.at (u, i))) / 10000.0);
    }
    add (kParallelId, s.parallel ? 1 : 0);
    if (! root.writeTo (userPresetFolder().getChildFile (name + kFileType))) return false;
    const juce::ScopedLock sl (textLock); loaded = s; preset = name;
    return true;
}

//============================================================================== window
std::unique_ptr<juce::PropertiesFile> Processor::lastUsed()
{
    juce::PropertiesFile::Options o; o.millisecondsBeforeSaving = -1; o.storageFormat = juce::PropertiesFile::storeAsXML;
    return std::make_unique<juce::PropertiesFile> (ownFolder().getChildFile ("Window.settings"), o);
}

void Processor::setWindow (const juce::String& f, float s)
{
    { const juce::ScopedLock sl (textLock); windowFormat = knownFormat (f); }
    windowScale = knownScale (s);
    ownFolder().createDirectory();
    if (auto file = lastUsed())
    {
        file->setValue ("format", format()); file->setValue ("scale", (double) scale()); file->save();
    }
}

//============================================================================== project state
static juce::String loadedKey (int u, const char* what) { return juce::String (kNames[u].id) + "_" + what; }

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", kStateVersion, nullptr); state.setProperty ("preset", presetName(), nullptr);
    state.setProperty ("format", format(), nullptr); state.setProperty ("scale", scale(), nullptr);
    if (auto xml = state.createXml())
    {
        auto* l = xml->createNewChildElement ("LOADED"); const juce::ScopedLock sl (textLock);      // the preset as loaded: is it changed?
        for (int u = 0; u < kUnits; ++u)
        {
            l->setAttribute (loadedKey (u, "on"), loaded.on[u]);
            for (int i = 0; i < kCount[u]; ++i) l->setAttribute (loadedKey (u, info (u, i).key), (double) loaded.at (u, i));
        }
        l->setAttribute ("parallel", loaded.parallel);
        copyXmlToBinary (*xml, dest);
    }
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("juice")) return;
    applying.fetch_add (1, std::memory_order_acq_rel);
    rack::loadParameters (*this, *xml);
    applying.fetch_sub (1, std::memory_order_acq_rel);
    {
        const juce::ScopedLock sl (textLock);
        preset = xml->getStringAttribute ("preset", kPresets[0].name).substring (0, 80); loaded = startSettings();
        if (auto* l = xml->getChildByName ("LOADED"))
        {
            loaded.parallel = l->getBoolAttribute ("parallel", false);
            for (int u = 0; u < kUnits; ++u)
            {
                loaded.on[u] = l->getBoolAttribute (loadedKey (u, "on"), loaded.on[u]);
                for (int i = 0; i < kCount[u]; ++i) loaded.at (u, i) = (float) l->getDoubleAttribute (loadedKey (u, info (u, i).key), loaded.at (u, i));
            }
        }
        if (xml->hasAttribute ("format")) windowFormat = knownFormat (xml->getStringAttribute ("format"));
    }
    if (xml->hasAttribute ("scale")) windowScale = knownScale (xml->getDoubleAttribute ("scale", kStartScale));
    ++stateLoads;
}
} // namespace juice
