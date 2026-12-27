# Juice Packs

Five guitar effects, each a plugin of its own. VST®3 for Windows and macOS, Audio Unit for macOS.

![The five plugins and their cards](docs/pictures/singles.png)

| On the panel | In the DAW | What it is | Name in the code |
|---|---|---|---|
| Lime Out | JF Lime Out Gate | noise gate, with a key input for the clean guitar | gate |
| Lemon Twist | JF Lemon Twist Detune | stereo detune: two voices, one sharp and one flat | detune |
| Cherry Echo | JF Cherry Echo Delay | delay, from dirty tape to clean digital | delay |
| Blueberry Hall | JF Blueberry Hall Reverb | natural reverb, from a small room to a cathedral | space |
| Grape Escape | JF Grape Escape Ambient | ambient reverb: long pads, with a shimmer | ambient |

The rack with four of these effects in one window is a separate plugin: [Juice Factory](https://github.com/rutgerockhorst/JuiceFactory).

## Download and install

Get the zip for your system from the [Releases page](https://github.com/rutgerockhorst/JuicePacks/releases).

- **Windows (Windows 10 or later, 64-bit):** copy the five `.vst3` folders to `C:\Program Files\Common Files\VST3`.
- **macOS (10.15 or later, Apple silicon and Intel):** copy the five `.vst3` folders to `~/Library/Audio/Plug-Ins/VST3`. For Logic and GarageBand, copy the five `.component` files to `~/Library/Audio/Plug-Ins/Components`.

Then rescan plugins in your host and look under Nucleon FX. The plugins are not signed or notarised, so macOS blocks them until you run this once in Terminal, for each file you copied:

```
xattr -dr com.apple.quarantine "<path to the .vst3 or .component>"
```

## Using it

The manual ([PDF](docs/JuiceFactory_Manual.pdf), [HTML](docs/JuiceFactory_Manual.html)) explains everything; it covers these plugins and the rack. In short:

- **The big knob** is how much of the effect you hear. Click its centre to switch the effect on or off; hold the centre for the settings.
- **Settings:** choose a line in the display, type a value and press ENT.
- **Lime Out** can listen to your clean guitar while it silences the amp. The manual shows how to set that up in Reaper.

## Good to know

- **Tested on Windows only**, in Reaper. The macOS version builds and passes its tests, but nobody has tried it on a Mac yet.
- Stereo or mono. The plugins add no latency.
- There is no standalone program.

## Build it yourself

You need CMake 3.22 or later, Ninja, Git, and Visual Studio 2022 (Windows, with "Desktop development with C++") or Xcode (macOS). On Windows, use the "x64 Native Tools Command Prompt". JUCE 8.0.18 is downloaded automatically.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target LimeOut_VST3 LemonTwist_VST3 CherryEcho_VST3 BlueberryHall_VST3 GrapeEscape_VST3
```

For Audio Units, use the same targets ending in `_AU`. The plugins appear in `build/<name>_artefacts/Release`. GitHub Actions builds both systems after every push; a tag such as `v1.0` also makes a draft release.

## Never change
Projects depend on these:
- the host IDs (`gate.threshold`, `detune.mix`, `delay.time`, `space.decay`, `ambient.mod`, ...) and the first tag of a saved project (`gate`, `detune`, `delay`, `space`, `ambient`);
- the plugin codes, the maker code and the bundle IDs in CMakeLists.txt.

## Where is what
| | |
|---|---|
| `Source/gate`, `detune`, `delay`, `space`, `ambient` | per effect: `...Module.h` = parameters, ranges, start values, settings rows |
| `Source/dsp/` | the engines, header-only and free of JUCE: gate, detune, delay, reverb |
| `Source/rack/` | shared: the contract every effect follows (`UnitContract.h`), audio wrapper with bypass (`UnitRunner.h`), plugin (`UnitProcessor.h`, `UnitPlugin.cpp`), panel, keypad, knob gestures, readout |
| `Resources/` | art and layout, made by `tools/unit_art.py` from `tools/units/*.json` |
| `tests/`, `tests/ref/` | see below; ref holds frozen copies of the engines |

The version number stands in one place, `project (...)` in CMakeLists.txt. After a change of it: make the art again (it is on the cards); `unit_test` notices when that was forgotten.

## Test
    for t in unit detune delay reverb_engine reverb gate; do g++ -std=c++17 -O2 -ISource -ISource/dsp -Itests -DRACK_ROOT='"."' tests/${t}_test.cpp -o ${t}_test && ./${t}_test; done
    sh tests/run_ref.sh                                            # engines bit for bit against tests/ref, with planted faults
With `-DRACK_BUILD_TOOLS=ON`: `<gate|detune|delay|space|ambient>_plugin_test` (state, window, typed values, damaged projects), `vst3_host_test` with the paths of the finished .vst3 files, `<name>_render` (pictures of the window).
On Linux run them with `xvfb-run -a -s "-screen 0 1920x1080x24"`; JUCE needs libfreetype-dev libfontconfig1-dev libgl1-mesa-dev, and `CXXFLAGS="-DJUCE_USE_XRANDR=0 -DJUCE_USE_XINERAMA=0 -DJUCE_USE_XCURSOR=0 -DJUCE_ALSA=0 -DJUCE_JACK=0"` avoids more packages.

## Art
    python3 tools/unit_art.py        # Resources, Source/rack/LcdFont.h, ReadoutFont.h (needs cairocffi, numpy; fonts TeX Gyre Adventor, Montserrat)

## Support

This is a hobby project, shared so that others can use it. I can't promise support or updates. You are welcome to fork it.

## Use of AI

AI tools wrote part of the code and documentation, under my direction.

## Licence

Copyright (C) 2026 Rutger Ockhorst (Nucleon FX). Free software under the [GNU Affero General Public License, version 3 only](LICENSE) (`AGPL-3.0-only`), without any warranty. You may use, change and share it. If you share it, changed or not, you must also offer the source code under the same licence.

[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists the parts by others.

## Credits

Designed by Rutger @ Nucleon FX. Made with [JUCE](https://juce.com).

VST is a registered trademark of Steinberg Media Technologies GmbH.
