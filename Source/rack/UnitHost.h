// UnitHost.h - what the generic panel needs from a unit's processor (message thread only). Implemented by the single plugins
// and, once per unit, by the rack Juice Factory.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Keypad.h"

namespace rack
{
// The unit's static art and layout, compiled in by the plugin target.
struct UnitArt
{
    const char* layoutJson = nullptr; int layoutJsonSize = 0;
    const char* panel = nullptr;      int panelSize = 0;       // panel@2x.png
    const char* dimple = nullptr;     int dimpleSize = 0;      // dimple@2x.png
    const char* settings = nullptr;   int settingsSize = 0;    // settings@2x.png
    const char* credits = nullptr;    int creditsSize = 0;     // credits@2x.png
};

class UnitHost
{
public:
    virtual ~UnitHost() = default;
    virtual const UnitArt& art() const = 0;
    virtual Keypad makeKeypad() const = 0;
    virtual int numParams() const = 0;
    virtual const ParamInfo& info (int i) const = 0;
    virtual float getPlain (int i) const = 0;
    virtual void setPlain (int i, float plain) = 0;              // one change gesture
    virtual juce::RangedAudioParameter* param (int i) const = 0;  // for gestures spanning a drag
    virtual bool isBypassed() const = 0;
    virtual void setBypassed (bool) = 0;                          // one change gesture
    virtual bool signalOpen() const = 0;                          // false while a gate is shut: the halo dims
    virtual float working() const { return 0.f; }                 // how much a compressor turns down, 0 to 1: the lamp
    virtual double tempo() const = 0;                             // BPM last received from the DAW, 0 = never (rows that show a note value)
    // size of a single plugin's window, 1 = as designed; saved with the project. In the rack the window is not the unit's.
    virtual float windowScale() const { return 1.f; }
    virtual void setWindowScale (float) {}
};
} // namespace rack
