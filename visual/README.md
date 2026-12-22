# Nebula visual engine

Standalone C++20 and OpenGL 3.2 Core, no JUCE, no other dependency.

Compile `Nebula.cpp`, `NebulaRenderer.cpp` and `Listener.cpp`, include `Nebula.h`. Everything is called on the thread that owns the OpenGL context:

1. `create (getFunction)`: false with `error()` if this computer cannot draw it. `getFunction` returns OpenGL function addresses. On Windows it must fall back from `wglGetProcAddress` to `GetProcAddress` on `opengl32.dll`, because the former does not know OpenGL 1.1 functions such as `glBindTexture`.
2. `render (input, framebuffer, width, height)`: once per displayed picture. Any number of samples and grains, including none. Sizes are in physical pixels.
3. `release()`: before the context goes away. `create()` can be called again.

What to know:

- Any sample rate. The analysis averages high rates down to about 44 to 48 kHz by itself.
- Set `expectedSeconds` to the picture interval you ask for (1/60, or 1/30 when throttled). Quality drops when pictures take about 1.5 times longer than that.
- Give silence as samples of zero. Without new samples, the last sound is heard again.
- After `render()`, bound program and vertex array are 0. Blending, depth, stencil, scissor and culling are off. The framebuffer stays bound.
- SIZE sets the scale of the formations and never zooms. POSITION has no field in `Controls`: it is read from `GrainStart::delaySeconds`, so give the real delay of each grain. Across the picture, 4 s ago and older is on the left and now is on the right (`follow()`).
- Give the raw knob values in `Controls`, unsmoothed: the renderer glides to them in about half a second. The sound is never slowed. POSITION follows the grains.
- `NebulaShaders.h` comes from the web prototype (`../prototype/matter.js`). Change the look there first, then here.

## Offscreen test (Linux)

`tests/gl` holds Khronos headers used only by the test.

    g++ -std=c++20 -O2 -Itests/gl *.cpp tests/render.cpp -o render -lGL -lX11
    ffmpeg -i sound.wav -ac 2 -ar 44100 -f f32le sound.f32
    xvfb-run ./render sound.f32 5 picture.ppm

Optional values after the picture: size in ms, density, texture, second at which FREEZE starts, 1 to release and recreate the renderer halfway (else 0), and the grain delay in seconds. It fails on an OpenGL error or an empty picture.

Checked with Mesa software rendering only. Speed on a real graphics card has not been measured.
