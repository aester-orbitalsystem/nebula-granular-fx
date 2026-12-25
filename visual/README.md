# Nebula visual engine

Standalone C++20 and OpenGL 3.2 Core, no JUCE, no other dependency.

Compile `Nebula.cpp`, `NebulaRenderer.cpp`, `NebulaSignatures.cpp`, `NebulaSurprises.cpp` and `Listener.cpp`, include `Nebula.h`. Everything is called on the thread that owns the OpenGL context:

1. `create (getFunction)`: false with `error()` if this computer cannot draw it. `getFunction` returns OpenGL function addresses. On Windows it must fall back from `wglGetProcAddress` to `GetProcAddress` on `opengl32.dll`, because the former does not know OpenGL 1.1 functions such as `glBindTexture`.
2. `render (input, framebuffer, width, height)`: once per displayed picture. Any number of samples and grains, including none. Sizes are in physical pixels.
3. `release()`: before the context goes away. `create()` can be called again.

What to know:

- Any sample rate. The analysis averages high rates down to about 44 to 48 kHz by itself.
- Set `expectedSeconds` to the picture interval you ask for (1/60, or 1/30 when throttled). Quality drops when pictures take about 1.5 times longer than that.
- Give silence as samples of zero. Without new samples, the last sound is heard again.
- After `render()`, bound program and vertex array are 0. Blending, depth, stencil, scissor and culling are off. The framebuffer stays bound.
- SIZE sets the scale of the formations and never zooms. POSITION has no field in `Controls`: it is read from `GrainStart::delaySeconds`, so give the real delay of each grain. Across the picture, 4 s ago and older is on the left and now is on the right (`follow()`).
- Every grain start sends a small wave through the gas (`agitate()`, `makeWaves()`). It needs `GrainStart::seconds` and `level`, and `Controls::stretch` from 0 to 0.9 with its modulation. How much of it shows is the constant `dose` in `NebulaRenderer.cpp`, 0.3 as chosen by the person; 0 gives the nebula from before. The cost is bounded: at most 420 waves start per second, 48 at once, however many grains there are.
- Give the raw knob values in `Controls`, unsmoothed: the renderer glides to them in about half a second. The sound is never slowed. POSITION follows the grains.
- Without sound the nebula rests (`settle()`, `restingGas()`): after one second of silence a little gas keeps coming by itself, where the last sound left it. When sound comes back it reacts at once and the resting gas simply fades. How present it is at rest is the constant `restingLight` in `NebulaRenderer.cpp`. At rest on a 60 Hz screen every other picture shows the last one again, which about halves the cost.
- `open (form, orbit)` after `create()` sets how the nebula begins. With `orbit`, a point of light runs along the ellipse of the logo in 1.75 s and leaves the gas in its wake (`runOrbit()`); sound ends it at once. Without, the nebula is already there in the first picture.
- **The orbit plays once per loading of the plugin.** The window can be closed, minimised or recreated by the host at any time, so the processor keeps two values, not the editor: `form`, a random number drawn when the processor is made, and `seen`, false at first. After each `create()`: `nebula.open (form, ! seen)`. Once `orbitSeen()` returns true, set `seen`. Neither is saved in the project.
- **The algorithm in use shows in the gas** (`Signature.h`, `NebulaSignatures.cpp`). Fill `Input::signature` for every picture: the algorithm, then only its own part. Without an algorithm the nebula is the one from before.
  - Give the values after modulation, in the units of `Signature.h`; with SYNC, the lengths of the notes at the current tempo.
  - DRIFT: for each of the four currents, how far back it reads now in seconds, and its speed in seconds per second, above zero towards the past.
  - ORBIT: the cycle that places all three satellites, only its fraction, and the peak of the input at the moment each one reads. With SYNC the cycle follows the song.
  - TIDE: the fraction of its cycle. HALO: only its four values.
  - AFTERIMAGE: the eight images (place, level, blur) and the peak where the grains read. Grains that play an image must have `GrainStart::isImage`, otherwise they fill the picture with new gas.
  - How much shows is `signDose` in `NebulaSignatures.cpp`, 1 as validated by the person. At rest nothing of it shows.
- **The hidden moments** (`Surprises.h`, `NebulaSurprises.cpp`). `Surprises::visitors` holds what the calendar brings; the plugin works it out in `plugin/ui/SkyDates.cpp`. `heart` is a glow deep in the gas, `ring` a ring of light that opens in 75 s, every 3 minutes, `comet` a comet that crosses in 95 s, every 260 s, `lean` moves the light a little to one side. They light the gas that is there, wait for the opening, leave during a supernova, and change no pixel when they are all 0. They exist only here, not in the web prototype.
- `NebulaShaders.h` comes from the web prototype (`../prototype/matter.js` and `burst.js`). Change the look there first, then here.

## Offscreen test (Linux, macOS)

`tests/gl` holds Khronos headers used only by the test.

    g++ -std=c++20 -O2 -Itests/gl *.cpp tests/render.cpp -o render -lGL -lX11   # or -l:libGL.so.1 without the development package
    clang++ -std=c++20 -O2 -Itests/gl *.cpp tests/render.cpp -o render -framework OpenGL   # macOS, then without xvfb-run
    ffmpeg -i sound.wav -ac 2 -ar 44100 -f f32le sound.f32
    xvfb-run ./render sound.f32 5 picture.ppm

To see an algorithm, record what the real engine sends and play that. `record.js` is in `../prototype`:

    node ../prototype/record.js sound.f32 5 orbit.rec '{"algorithm":2}'      # 1 DRIFT, 2 ORBIT, 3 HALO, 4 TIDE, 5 AFTERIMAGE
    RECORD=orbit.rec xvfb-run ./render sound.f32 5 picture.ppm

Optional values after the picture: size in ms, density, texture, second at which FREEZE starts, 1 to release and recreate the renderer halfway (else 0), and the grain delay in seconds. It fails on an OpenGL error or an empty picture.

The environment sets SPREAD, JITTER, RANGE, STRETCH, MIX, WIDTH, HEIGHT, RATE, and for the opening and the rest FORM, ORBIT, SOUND, SERIES and RECORD, see the top of `tests/render.cpp`.

The grain waves add about 20 % to a picture in software. Checked with Mesa software rendering only. Speed on a real graphics card has not been measured.
