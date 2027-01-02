# Juice Factory

An effects rack for guitar: detune, delay, reverb and ambient in one window, in series or parallel, with presets. VST®3 for Windows and macOS, Audio Unit for macOS.

![Juice Factory, 2U](docs/pictures/2u.png)

| On the panel | What it is | Name in the code |
|---|---|---|
| Lemon Twist | stereo detune: two voices, one sharp and one flat | detune |
| Cherry Echo | delay, from dirty tape to clean digital | delay |
| Blueberry Hall | natural reverb, from a small room to a cathedral | space |
| Grape Escape | ambient reverb: long pads, with a shimmer | ambient |

The four effects as single plugins, and a noise gate, a compressor, a chorus and a phaser with flanger, are in a separate repo: [Juice Packs](https://github.com/nucleonfx/JuicePacks).

## Download and install

Get the zip for your system from the [Releases page](https://github.com/nucleonfx/JuiceFactory/releases).

- **Windows (Windows 10 or later, 64-bit):** copy the `Juice Factory.vst3` folder to `C:\Program Files\Common Files\VST3`.
- **macOS (10.15 or later, Apple silicon and Intel):** copy the `Juice Factory.vst3` folder to `~/Library/Audio/Plug-Ins/VST3`. For Logic and GarageBand, copy `Juice Factory.component` to `~/Library/Audio/Plug-Ins/Components`.

Then rescan plugins in your host and look under Nucleon FX. The plugin is not signed or notarised, so macOS blocks it until you run this once in Terminal, for each file you copied:

```
xattr -dr com.apple.quarantine "<path to the .vst3 or .component>"
```

## Using it

The manual ([PDF](docs/JuiceFactory_Manual.pdf), [HTML](docs/JuiceFactory_Manual.html)) explains everything; it covers the rack and the single plugins. In short:

- **Each big knob** is how much of that effect you hear. Click its centre to switch the effect on or off; hold the centre for the settings.
- **SER / PAR** puts the effects one after the other or side by side.
- **Eight factory presets**, and SAVE for your own. Those are stored in `%APPDATA%\Nucleon FX\Juice Factory\Presets` (macOS: `~/Library/Application Support/Nucleon FX/Juice Factory/Presets`).
- **Two shapes:** 2U and 3U. Drag the edge of the window for any size.

## Good to know

- V1.1 tested on Windows, in Reaper. The macOS version builds and passes its tests, previous versions ran on macOS without problems.
- Stereo or mono. The plugin adds no latency.
- There is no standalone program.

## Build it yourself

You need CMake 3.22 or later, Ninja, Git, and Visual Studio 2022 (Windows, with "Desktop development with C++") or Xcode (macOS). On Windows, use the "x64 Native Tools Command Prompt". JUCE 8.0.18 is downloaded automatically.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target JuiceFactory_VST3
```

For Audio Units, use the same targets ending in `_AU`. The plugins appear in `build/<name>_artefacts/Release`. GitHub Actions builds both systems after every push; a tag such as `v1.1` also makes a draft release.

## Never change
Projects and presets depend on these:
- the host IDs (`detune.mix`, `delay.time`, `space.decay`, `ambient.mod`, `juice.parallel`, ...);
- the names in a saved project: the first tag `juice` and the part `LOADED` (`detune_on`, ...);
- the preset files: ending `.juice`, first tag `JuiceFactoryPreset`, the host IDs in them, and the folder `Nucleon FX/Juice Factory`;
- the plugin code, the maker code and the bundle ID in CMakeLists.txt.

## Where is what
| | |
|---|---|
| `Source/juice/` | the rack: `JuiceRow.h` (audio, series and parallel, free of JUCE), `JuicePresets.h` (factory presets), `JuiceProcessor.*` (host parameters, presets on disk, project state), `JuiceEditor.*` (window, 2U and 3U) |
| `Source/detune`, `delay`, `space`, `ambient` | per effect: `...Module.h` = parameters, ranges, start values, settings rows |
| `Source/dsp/` | the engines, header-only and free of JUCE: detune, delay, reverb |
| `Source/rack/` | shared by the effects: the contract each of them follows (`UnitContract.h`), audio wrapper with bypass (`UnitRunner.h`), panel, keypad, knob gestures, readout |
| `Resources/juice/` | art and layout, made by `tools/juice_art.py` from `tools/units/*.json` |
| `tests/`, `tests/ref/` | see below; ref holds frozen copies of the engines |

The version number stands in one place, `project (...)` in CMakeLists.txt. After a change of it: make the art again (it is on the card); `unit_test` notices when that was forgotten.

## Test
    for t in rack unit detune delay reverb_engine reverb; do g++ -std=c++17 -O2 -ISource -ISource/dsp -Itests -DRACK_ROOT='"."' tests/${t}_test.cpp -o ${t}_test && ./${t}_test; done
    sh tests/run_ref.sh                                            # engines bit for bit against tests/ref, with planted faults
With `-DRACK_BUILD_TOOLS=ON`: `juice_plugin_test` (state, presets, window, typed values, damaged projects), `vst3_host_test` with the path of the finished .vst3 file, `juice_render` (pictures of the window).
On Linux run them with `xvfb-run -a -s "-screen 0 1920x1080x24"`; JUCE needs libfreetype-dev libfontconfig1-dev libgl1-mesa-dev, and `CXXFLAGS="-DJUCE_USE_XRANDR=0 -DJUCE_USE_XINERAMA=0 -DJUCE_USE_XCURSOR=0 -DJUCE_ALSA=0 -DJUCE_JACK=0"` avoids more packages.

## Art
    python3 tools/juice_art.py       # Resources/juice, Source/rack/LcdFont.h, ReadoutFont.h (needs cairocffi, numpy, Pillow; fonts TeX Gyre Adventor, Montserrat)
After a change of a preset, range or start value: run rack_test (it checks the levels).

## Support

This is a hobby project, shared so that others can use it. I can't promise support or updates. You are welcome to fork it.

## Use of AI

AI tools wrote part of the code and documentation, under my direction.

## Licence

Copyright (C) 2026-2027 Nucleon FX. Free software under the [GNU Affero General Public License, version 3 only](LICENSE) (`AGPL-3.0-only`), without any warranty. You may use, change and share it. If you share it, changed or not, you must also offer the source code under the same licence.

[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists the parts by others.

## Credits

Designed by Rutger @ Nucleon FX. Made with [JUCE](https://juce.com).

VST is a registered trademark of Steinberg Media Technologies GmbH.
