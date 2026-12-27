// HostParameters.h - one line of a unit's parameter table as a host parameter, so that a value reads the same everywhere: "20 %", "1.8 s", "Off",
// a list of words, a switch. And what every plugin needs around them: reading typed text, one change gesture, loading them from a project.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include "UnitContract.h"

namespace rack
{
// ---- text typed in the host
inline float typedNumber (const juce::String& s)            // "+9 ct", "-12", "2,5 s"; anything that is no number: 0
{
    const float v = s.trim().replaceCharacter (',', '.').getFloatValue();
    return std::isfinite (v) ? v : 0.f;
}
inline int typedWord (const juce::String& s, const juce::StringArray& words)      // capitals, spaces and hyphens do not matter; the start of a word is enough
{
    const auto plain = [] (const juce::String& t) { return t.removeCharacters (" -").toLowerCase(); };
    const auto typed = plain (s);
    for (int i = 0; i < words.size(); ++i) if (plain (words[i]) == typed) return i;
    for (int i = 0; i < words.size(); ++i) if (typed.isNotEmpty() && plain (words[i]).startsWith (typed)) return i;
    return 0;                                               // unknown: the first word
}

// ---- one parameter
inline std::unique_ptr<juce::RangedAudioParameter> makeSwitch (const juce::ParameterID& id, const juce::String& name, bool start, const juce::String& off, const juce::String& on)
{
    return std::make_unique<juce::AudioParameterBool> (id, name, start, juce::AudioParameterBoolAttributes()
        .withStringFromValueFunction ([off, on] (bool v, int) { return v ? on : off; })
        .withValueFromStringFunction ([off, on] (const juce::String& s) { return typedWord (s, { off, on }) == 1 || s.getIntValue() == 1; }));
}

inline std::unique_ptr<juce::RangedAudioParameter> makeParameter (const juce::String& id, const juce::String& name, const ParamInfo& t)
{
    const juce::ParameterID pid { id, 1 };
    const juce::String unit = t.unit;
    if (t.words != nullptr && t.max < 1.5f) return makeSwitch (pid, name, t.def > 0.5f, t.words[0], t.words[1]);
    if (t.words != nullptr)                                 // a list of words
    {
        juce::StringArray list; for (int w = 0; w <= (int) t.max; ++w) list.add (t.words[w]);
        return std::make_unique<juce::AudioParameterChoice> (pid, name, list, (int) t.def, juce::AudioParameterChoiceAttributes()
            .withValueFromStringFunction ([list] (const juce::String& s) { return typedWord (s, list); }));
    }
    if (t.integer)
    {
        const bool plus = t.min < 0.f;
        return std::make_unique<juce::AudioParameterInt> (pid, name, (int) t.min, (int) t.max, (int) t.def, juce::AudioParameterIntAttributes()
            .withStringFromValueFunction ([plus, unit] (int v, int) { return (plus && v > 0 ? "+" : "") + juce::String (v) + " " + unit; })
            .withValueFromStringFunction ([t] (const juce::String& s) { return (int) clampParam (t, typedNumber (s)); }));
    }
    if (t.decimals == 1)                                    // steps of 0.1, e.g. "1.8 s", "-60.0 dB", "Off"
        return std::make_unique<juce::AudioParameterFloat> (pid, name, juce::NormalisableRange<float> (t.min, t.max, 0.1f), t.def, juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([t] (float v, int) { return juce::String (hostText (t, v)); })
            .withValueFromStringFunction ([t] (const juce::String& s) { return isMinText (t, s.toStdString()) ? t.min : clampParam (t, typedNumber (s)); }));
    // continuous 0-1 shown in %
    return std::make_unique<juce::AudioParameterFloat> (pid, name, juce::NormalisableRange<float> (t.min, t.max, 0.001f), t.def, juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.f)) + " %"; })
        .withValueFromStringFunction ([t] (const juce::String& s) { return clampParam (t, typedNumber (s) * 0.01f); }));
}

// ---- a change by the panel or a project: one gesture for the host
inline void changeTo (juce::RangedAudioParameter& p, float plain)
{
    p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 (plain)); p.endChangeGesture();
}

// All parameters from a saved project. Missing or damaged: the start value; unknown IDs are ignored.
inline void loadParameters (juce::AudioProcessor& plugin, const juce::XmlElement& state)
{
    for (auto* q : plugin.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (q))
        {
            double v = std::nan ("");
            for (auto* e : state.getChildWithTagNameIterator ("PARAM"))
                if (e->getStringAttribute ("id") == p->getParameterID()) v = e->getDoubleAttribute ("value", v);
            const bool good = std::isfinite (v) && std::abs (v) < 1e6;
            changeTo (*p, good ? (float) v : p->convertFrom0to1 (p->getDefaultValue()));
        }
}
} // namespace rack
