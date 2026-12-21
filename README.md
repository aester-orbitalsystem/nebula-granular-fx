# Nebula

Granular audio FX by ORBITAL SYSTEM. It transforms the live input of a DAW track. It is not a synthesizer or a sample player.

This is stage 1: the grain engine, without the plugin or the interface. It has no dependency on JUCE.

## Build and test

Needs CMake 3.22 and a C++20 compiler.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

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
| PITCH | -24 to +24 semitones, by changing the reading speed |
| TEXTURE | Irregular timing, up to 300 ms of extra delay, and stereo spread |
| MIX | Dry to wet |

Pitching up needs a minimum delay of (rate - 1) x grain length. The engine raises POSITION when needed, and `effectivePositionMs()` reports the value in use.

Grain settings are fixed when a grain starts. The output does not depend on the host's buffer size.

## Layout

- `dsp/core` recording buffer, grains, window
- `dsp/scheduler` grain timing and seeded random values
- `dsp/output` mix ramp and safety limiter
- `tools/render` command-line renderer
- `tests` engine tests, plus a renderer test on a real recording

## Third-party code

`doctest` (MIT) is used by the tests and `dr_wav` (public domain or MIT-0) by the renderer. Neither is part of the engine.

The licence for Nebula's own code has not been chosen yet.
