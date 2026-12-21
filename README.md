# Nebula

Granular audio FX by ORBITAL SYSTEM. It transforms the live input of a DAW track. It is not a synthesizer or a sample player.

This is stage 2: the grain engine and a VST3 plugin with plain controls. The MAIN and ADV views come later.

## Build and test

Needs CMake 3.22 and a C++20 compiler. CMake downloads JUCE 9.0.7 for the plugin. Add `-DNEBULA_BUILD_PLUGIN=OFF` to build only the engine and its tests, which do not use JUCE.

On Linux, JUCE also needs these packages: `libasound2-dev libfreetype-dev libfontconfig1-dev libgl-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev`.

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

The tests and `nebula-render` run under Wine. The plugin's window cannot be tested under Wine 9: closing it hangs, because JUCE waits for `IDXGIOutput::WaitForVBlank`, which Wine does not implement. Use `pluginval --skip-gui-tests` there, and check the window on Windows.

## Listen to it

`nebula-render` processes a WAV file the way a DAW would. Run it without arguments to list the options.

```
build/nebula-render guitar.wav out.wav --size 180 --density 10 --position 150 --texture 0.7 --mix 0.8
```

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

Two controls set a minimum delay, and `effectivePositionMs()` reports the value in use:

- PITCH needs about 150 ms, unless it is at 0. The transposer switches off two seconds after returning to 0.
- FREEZE needs one grain length, because a frozen grain must end before the freeze point.

Grain settings are fixed when a grain starts. The output is identical at every host buffer size. With PITCH in use, rounding can differ by less than 0.000001.

## Layout

- `dsp/core` recording buffer, FREEZE, grains, window
- `dsp/scheduler` grain timing and seeded random values
- `dsp/output` global transpose, mix ramp and safety limiter
- `plugin` VST3 plugin, built with JUCE
- `tools/render` command-line renderer
- `tests` engine tests, plus a renderer test on a real recording

## Third-party code

- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) and Linear (MIT) do the transposing. Their licences are in `third_party/licenses`.
- [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 or commercial) is used by the plugin.
- `doctest` (MIT) is used by the tests and `dr_wav` (public domain or MIT-0) by the renderer.

The licence for Nebula's own code has not been chosen yet.
