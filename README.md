# Nebula

Granular audio FX by ORBITAL SYSTEM. It transforms the live input of a DAW track. It is not a synthesizer or a sample player.

This is stage 5: the grain engine, SYNC, two LFOs, and a VST3 plugin with the MAIN view, the live nebula, and an ADV view that holds the LFOs. The ORBITAL algorithms come later.

## Build and test

Needs CMake 3.22 and a C++20 compiler. CMake downloads JUCE 9.0.7 for the plugin. Add `-DNEBULA_BUILD_PLUGIN=OFF` to build only the engine and its tests, which do not use JUCE.

On Linux, JUCE also needs these packages: `libasound2-dev libegl-dev libfreetype-dev libfontconfig1-dev libgl-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev`.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The plugin is written to `build/Nebula_artefacts/Release/VST3/Nebula.vst3`.

### Windows

With Visual Studio installed, the commands above should work on Windows. This has not been tried yet.

The Windows plugin is currently built on Linux with clang. JUCE does not support MinGW, so this uses Microsoft's own libraries, which [xwin](https://github.com/Jake-Shadle/xwin) downloads once you accept Microsoft's licence terms. `cmake/windows-from-linux.cmake` explains the setup.

```
cmake -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/windows-from-linux.cmake -DNEBULA_WINSDK=/path/to/winsdk
cmake --build build-win
```

The tests and `nebula-render` run under Wine. The plugin's window hangs under Wine 9, because JUCE waits for `IDXGIOutput::WaitForVBlank`, which Wine does not implement. Use `pluginval --skip-gui-tests` there. To see the window in Wine, build against a copy of JUCE where `juce_VBlank_windows.cpp` sleeps for 16 ms instead of that call, and run `nebula-preview sound.wav software`.

## Listen to it

`nebula-render` processes a WAV file the way a DAW would. Run it without arguments to list the options.

```
build/nebula-render guitar.wav out.wav --size 180 --density 10 --position 150 --texture 0.7 --mix 0.8
```

## Look at it

`nebula-preview` opens the plugin's window and plays a WAV file through it silently, in real time. It takes parameter values too.

```
build/nebula-preview guitar.wav size=500 freeze=On
```

In the window, dragging up or down turns a ring, Shift makes it finer, and double-click resets. Right-click opens the host's own menu for that parameter, if it has one. The gear sets the window size and the nebula's quality, both saved with the project, and its menu shows how many pictures a second the nebula draws. The nebula draws in its own OpenGL 3.2 area. If the computer cannot offer that, the area stays plain and everything else works.

The audio thread sends the nebula three things through `dsp/telemetry/VisualFeed.h`: the finished sound, every grain that starts, and the current values after modulation. It never waits, and it sends nothing while the nebula is hidden.

## Controls

| Control | What it does now |
| --- | --- |
| SIZE | Grain length, 5 to 4000 ms |
| DENSITY | Average number of overlapping grains, 0.1 to 256, with at most 128 sounding |
| POSITION | How far back in time grains start |
| PITCH | Transposes the whole processed sound. Grains have no pitch of their own, and the dry signal is never transposed |
| FREEZE | Holds the recent past and granulates only that. Recording continues, so release returns to the live input |
| TEXTURE | Irregular timing, up to 300 ms of extra delay, and stereo spread |
| MIX | Dry to wet |
| SYNC | Starts grains on the song's grid. See below |

Two controls set a minimum delay, and `effectivePositionMs()` reports the value in use:

- PITCH needs about 150 ms, unless it is at 0. The transposer switches off two seconds after returning to 0.
- FREEZE needs one grain length, because a frozen grain must end before the freeze point.

### SYNC

SIZE, DENSITY and POSITION each have a second value in notes, from 1/64 to 4 BARS, with dotted (D) and triplet (T) notes from 1/32 to 1/2. SYNC chooses which set is in use, so switching it never loses a setting. PITCH, TEXTURE and MIX stay continuous.

- DENSITY becomes the time from one grain to the next. When SIZE is shorter than DENSITY, there is silence between grains and a clear rhythm.
- Grains follow the song position, so they stay on the grid through loops, jumps and tempo changes. Bars follow the time signature.
- When the song is stopped, the grid continues at the last tempo. Without a tempo from the host, it uses 120 BPM in 4/4.
- TEXTURE changes where grains read and their stereo place, but not when they start.
- With PITCH in use, grains start early to make up for the transposer's delay. The first grain after pressing play can be late by up to 150 ms.
- With FREEZE, grains 60 ms or more apart repeat the same frozen moment exactly.
- A SIZE or POSITION too long for the buffer is halved until it fits. If more than 64 grains would overlap, grains start on every second line, or every fourth, and so on.

### Modulation

Two LFOs each move one target: SIZE, DENSITY, POSITION, TEXTURE or MIX. Both can move the same one, and then they add up. A negative DEPTH turns the movement upside down.

| Target | At 100% depth, in FREE | In SYNC |
| --- | --- | --- |
| SIZE, DENSITY | From a quarter of the value to four times it | The same, in halves and doubles of the note. Below 25% depth nothing moves |
| POSITION | From 0 to twice the value | The same, in steps of a quarter of the value |
| TEXTURE, MIX | Up to 100 points up and down | The same |

RATE is in Hz in FREE. In SYNC it is the length of one cycle in notes, and the LFO follows the song position. The LFOs do not move the host's parameters, so they do not conflict with automation. PITCH is not a target yet.

## Timing

Grain settings are fixed when a grain starts. The output is identical at every host buffer size. With PITCH in use, rounding can differ by less than 0.000001.

## Layout

- `dsp/core` recording buffer, FREEZE, grains, window
- `dsp/scheduler` grain timing, the song grid and seeded random values
- `dsp/modulation` LFOs
- `dsp/output` global transpose, mix ramp and safety limiter
- `dsp/telemetry` what the engine reports to the nebula
- `plugin` VST3 plugin, built with JUCE. `plugin/ui` holds the views and controls, with every colour and font in `Theme`
- `visual` the nebula, in C++ and OpenGL without JUCE. See its own README
- `assets/fonts` Inter and Gilda Display, built into the plugin
- `tools/render` command-line renderer
- `tools/preview` the plugin's window without a DAW
- `tests` engine and plugin tests, plus a renderer test on a real recording

## Third-party code

- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) and Linear (MIT) do the transposing. Their licences are in `third_party/licenses`.
- [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 or commercial) is used by the plugin.
- [Inter](https://github.com/rsms/inter) and Gilda Display (SIL Open Font License 1.1). Their licences are in `assets/fonts`.
- `doctest` (MIT) is used by the tests and `dr_wav` (public domain or MIT-0) by the renderer.

The licence for Nebula's own code has not been chosen yet.
