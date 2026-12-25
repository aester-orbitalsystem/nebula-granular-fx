# Nebula: developer notes

How the engine behaves, control by control, and how to build and test it. People who play with Nebula have the [manual](manual.md), and the [README](../README.md) is the short introduction.

## Build and test

Needs CMake 3.22 and a C++20 compiler. CMake downloads JUCE 9.0.7 for the plugin. Add `-DNEBULA_BUILD_PLUGIN=OFF` to build only the engine and its tests, which do not use JUCE.

On Linux, JUCE also needs these packages: `libasound2-dev libcurl4-openssl-dev libegl-dev libfreetype-dev libfontconfig1-dev libgl-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev`.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The plugin is written to `build/Nebula_artefacts/Release/VST3/Nebula.vst3`.

### Windows

GitHub builds, tests and packs the Windows plugin at every push: `.github/workflows/windows.yml` has the exact commands, which use Visual Studio's own clang-cl. The files are on the run's page in the Actions tab, for people signed in to GitHub. A last commit on main that adds `docs/release-notes-<version>.md` also prepares that release as a draft. A person tries it, then publishes it.

The plugin can also be built on Linux with clang, as 0.1.0-alpha.1 and 0.1.0-alpha.4 were. JUCE does not support MinGW, so this uses Microsoft's own libraries, which [xwin](https://github.com/Jake-Shadle/xwin) downloads once you accept Microsoft's licence terms. `cmake/windows-from-linux.cmake` explains the setup.

```
cmake -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/windows-from-linux.cmake -DNEBULA_WINSDK=/path/to/winsdk
cmake --build build-win
```

The tests and `nebula-render` run under Wine. The plugin's window hangs under Wine 9, because JUCE waits for `IDXGIOutput::WaitForVBlank`, which Wine does not implement. Use `pluginval --skip-gui-tests` there. Set `LANG=C.UTF-8`, or Wine cannot create file names with accents and a preset test fails. To see the window in Wine, build against a copy of JUCE where `juce_VBlank_windows.cpp` sleeps for 16 ms instead of that call, and run `nebula-preview sound.wav software`.

### Linux

`.github/workflows/linux.yml` builds and tests the plugin on Ubuntu 22.04, so it needs glibc 2.35 or later, then loads it on Arch Linux. `installer/build-linux.sh` packs it. Tests that open a window need a screen: `xvfb-run -a -s "-screen 0 1920x1080x24" ctest --test-dir build`.

JUCE draws through X11 only, so a Wayland desktop needs XWayland. `plugin/EglDisplay.cpp` corrects two faults of JUCE 9.0.7: check whether they are still there when JUCE changes. curl is not linked, but loaded when Nebula looks for a new version.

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

In the window, dragging up or down turns a ring, 600 design pixels for its whole range, Shift makes it 4.5 times finer, a notch of the wheel moves it by 1.5 % or by one note, and double-click resets. A click on the number itself opens a field to type a value: Enter sets it, Escape or a click elsewhere keeps the old one. The field reads `350`, `350 ms` or `0,35 s`, `-6 dB`, `L 30`, and in SYNC `1/8T`, `1/8.` or `2 bars`. A number alone is in the unit shown, a value beyond the limits becomes the limit, and text that makes no sense changes nothing. After Tab, Enter opens the field too. Right-click shows what the host offers for that parameter, if anything, in Nebula's own menu. Every menu is `plugin/ui/Menu`, drawn in the window: arrows and Enter choose, Escape or a click beside it closes it. Do not use JUCE's pop-up menus or alert windows. The gear sets the window size and the nebula's quality, both saved with the project, and its menu shows how many pictures a second the nebula draws. The nebula draws in its own OpenGL 3.2 area. If the computer cannot offer that, the area stays plain and everything else works.

When the plugin's window first opens, a light draws the logo's orbit and the nebula unrolls behind it. This happens once each time the plugin is loaded: `NebulaProcessor::nebulaOpening` remembers it, because hosts make the window again at any time. A window that opens later shows the nebula at once, in the same form. Without sound the nebula stays, calmer, at 40 % of its presence. `nebula-preview` shows both with `silent` and `reopen=11`.

Everything in the window stands on the lines of `plugin/ui/Grid.h`: a margin, twelve columns, two rows, and one padding inside the panels. Place new panels and controls from there. `tests/layout_tests.cpp` measures what is drawn and fails when something leaves the grid. With `NEBULA_SNAPSHOTS=folder` it also saves each view, with and without the lines drawn over it: `nebula_plugin_tests -tc="the lines of the grid*"`.

In ADV and FX, the header says in one line what the control under the mouse does, or the item under it in a menu. The lines are in `plugin/ui/Hints.cpp`. A new parameter or menu choice needs one, and a test checks that each is there and fits.

In ADV and FX the same nebula goes on behind the panels. `plugin/ui/Glass` takes its finished picture, leaves it where it is, and blurs and limits it where a panel lies, so text keeps a contrast of at least 4.5 to 1. It does not depend on how the nebula is drawn. The controls of every view are children of `NebulaView`, and JUCE paints them over the picture. `plugin/ui/ViewFade` times the change from one view to another.

The audio thread sends the nebula three things through `dsp/telemetry/VisualFeed.h`: the finished sound, every grain that starts, and the current values after modulation. It never waits, and while the nebula is hidden it sends only the values, so that they are right when it opens.

The logo and the name in the header open the version panel (`plugin/ui/AboutPanel`): the full version, the DAW, the system, the graphics card and the audio settings, a button that copies them, and links to the feedback forms, this manual and the licences. None of these facts are sent, and the browser opens only on a click. `plugin/About` collects them. The version is the installer's: pass `-DNEBULA_VERSION=0.1.0-alpha.2` to CMake.

Nebula also looks for a newer version, and only says so: a star that twinkles beside its name, and a line in that panel that opens the download page. It downloads and installs nothing. When its window first shows after the plugin was loaded, it asks GitHub for the list of releases, at most once a day for all copies and hosts together. That is its only connection. The request says nothing about you, your computer or your version, but GitHub sees your IP address, as with any visit to a page. Without internet nothing happens. LOOK FOR NEW VERSIONS in the panel switches it off, for every project. That choice is in `ORBITAL SYSTEM/Nebula/settings.xml`, in the user's application data folder (`%APPDATA%` on Windows). The code is in `plugin/UpdateCheck`. The preview and the tests never ask.

## Presets

The name in the header opens the presets, in place of MAIN's controls. The name again, Escape or a click beside the panel closes them; while a preset is being saved, a click beside the panel does nothing. FACTORY and ARTIST are built into the plugin: ARTIST holds the presets of invited artists, by artist. USER lists every preset saved from the plugin or put in the presets folder, whoever made it.

- Init, at the top, is where a new Nebula starts: every setting at its default. It is a way back from anything.
- DRUMS, GUITAR, KEYS, VOCALS, PADS and TEXTURES are tags. A click on one shows only the presets that suit that source, in FACTORY, USER and ARTIST, and the arrows in the header stay among them. A second click shows them all again. With the mouse on a preset, a line below the list says what it does.
- RANDOM, the die in MAIN, draws a new sound at each throw, within ranges chosen to stay musical (`plugin/RandomSound.cpp`). IN, OUT, MIX, PITCH, SYNC, MONO LOW, FREEZE, BYPASS and CLEAN LOW never move. The left arrow in the header takes back one throw per click, until another preset is loaded.
- A click on the name of a control locks it against RANDOM, and the title of a panel locks all of it (`plugin/Locks`). A locked setting of an algorithm or an effect keeps that one in use, and an LFO on a locked control goes on as it was. A right-click on the die unlocks everything. Locks are saved with the project and belong to no preset.
- SAVE asks for a name and who made it, and if you like for tags and a line of up to 58 characters, and writes `Documents/ORBITAL SYSTEM/Nebula/Presets/User/<artist>/<name>.nebula`. When that preset exists, the button reads REPLACE. Until 0.1.0-alpha.3 the folder was `Presets/Artist/<artist>/`: presets that are there stay there, and are in USER too.
- SHOW IN FOLDER shows the current preset's file, or the presets folder. To share a preset, send its file. A file received can go anywhere in the presets folder; the list is read again each time it opens.
- A preset holds every setting of MAIN, ADV and FX except whether FREEZE is pressed, BYPASS and CLEAN LOW. The window's size and the nebula's quality are not part of it.
- The file is JSON: numbers as the plugin shows them, choices by name. A setting that it does not name takes its default value, so older presets keep their sound when Nebula gains settings. A choice's name in the plugin must therefore never change. Two defaults have changed since: a preset or project that does not name TEXTURE or MONO LOW still gets the old ones, 25 % and off.
- The project stores the current preset too. A dot beside the name means that a setting has moved since.

To build presets into the plugin, put their files in `assets/presets/Factory/<group>/` or `assets/presets/Artist/<artist>/` and build again. Only that makes an artist appear in ARTIST. A person's own file with the same artist and name stays in USER, beside it. Then check them:

```
build/nebula-presets all guitar.wav ambient.wav
```

It prints how much louder each preset is than the dry sound. The Factory presets are set to about -2.5 dB with their own OUT level, on the sources in their tags. MIX is at 100 % in all but Thin Air, Echo of a Bar and Yesterday, which need the dry sound. About half of them use the effects of FX, and the others leave them off on purpose.

## Controls

PANIC and BYPASS are in the lower corners of every view.

- PANIC silences what Nebula is playing in 8 ms, empties the recording, the algorithms and the effects, and releases FREEZE. No setting moves, and the dry sound goes on.
- BYPASS lets the sound through as it came in, as late as with Nebula on, with a 20 ms crossfade. The window dims. It is the plugin's own bypass for the DAW, can be automated and is saved in the project. Nebula keeps listening meanwhile, so it comes back in the middle of its sound.

| Control | What it does now |
| --- | --- |
| SIZE | Grain length, 5 to 4000 ms |
| DENSITY | Average number of overlapping grains, 0.1 to 256, with at most 512 sounding |
| POSITION | How far back in time grains start |
| PITCH | Transposes the whole processed sound, and keeps its timbre and level in place. Grains have no pitch of their own, and the dry signal is never transposed. See below |
| FREEZE | Holds the moment heard when it is pressed, or repeats what has just played. Three menus in ADV choose which, when it starts and how much it repeats. Recording continues, so release returns to the live input |
| TEXTURE | Irregular timing, up to 1.5 s of extra delay, varied grain lengths and levels, and stereo spread. Its colour is gold: the gold arcs on SPREAD, JITTER and RANGE in ADV are what it adds to them. It starts at 0 |
| SPREAD, JITTER, RANGE | Parts of TEXTURE on their own: stereo place; uneven lengths, levels and starts; and how much further back than POSITION grains read. TEXTURE adds to all three |
| ROAM | The place where grains read moves slowly by itself, by up to 2 s in FREE and 1 bar in SYNC. It is not random. FREEZE on HOLD stops it |
| WIDTH, PAN, MONO LOW | The stereo image of the processed sound. PAN folds one side into the other, so nothing is lost. MONO LOW centres everything below it. It starts at 40 Hz, and all the way down it is off |
| CLEAN LOW | An option of SPATIAL, off at first. Below its frequency, 20 to 500 Hz, the input passes as it came in, at any MIX: no grains, PITCH, effects, WIDTH, PAN or MONO LOW. Everything else works above it. The two parts meet at 24 dB per octave and add up to the same level, so there is no hole and no bump where they join. With MONO LOW higher than CLEAN LOW, the sound is clean at the bottom, then mono, then wide. As in any crossover, the phase turns around the frequency, which matters only if you add the same dry track beside Nebula. Presets never store it nor change it: it is saved with the project |
| IN, OUT | Level before the recording and the dry signal, and after MIX. The lowest place is silence. While either is above 0 dB, or MIX is between its ends, a limiter keeps the output below full scale. It sees peaks 1.5 ms ahead, as does the one on the processed sound. The plugin reports the 3 ms this takes to the host, which makes up for them |
| SHAPE | The window of each grain, from a swell (-100 %) through even (0) to a sharp attack (100 %) |
| REVERSE | Share of the grains that read their excerpt from its end to its start |
| MEMORY | How much of the grains is recorded again. Each pass is softer, darker and more diffuse. The return pauses while frozen |
| STRETCH | How much slower the reading point moves than the input. RETURN sets when it comes back to the present: a time, or a note length in SYNC. FREEZE holds the moment it had reached |
| MIX | Dry to wet, at the same loudness halfway |
| SYNC | Starts grains on the song's grid. See below |

FREEZE sets a minimum delay of one grain length, because a frozen grain must end before the freeze point. `effectivePositionMs()` reports the value in use.

PITCH makes the whole plugin about 270 ms late, unless it is at 0. The host is told, and makes up for it on recorded tracks: the dry sound, MIX, OUT and BYPASS wait for the transposed sound, so everything stays together. What is played live through Nebula is heard that much later. Two seconds after PITCH is back at 0 the transposer rests, and once the song has stopped, the delay is 3 ms again. It does not change while the song plays, because hosts stumble when it does. The one exception is the moment PITCH first leaves 0.

`dsp/output/TimbreTranspose` does the work. It stretches the sound and then reads it faster or slower. Low sounds are measured over 170 ms and high ones over 25 ms, with one chain of phases through all of them, spread from the loudest sounds to the quietest as in "Phase Vocoder Done Right" (Průša and Holighaus, 2017). The outline of the spectrum stays where it was, so a voice or a guitar keeps its body. The work is spread over time, and the output is the same at every buffer size.

Frozen grains all read the same short moment. Each one is moved by up to 20 ms so that it continues the wave of those already playing. STRETCH and ROAM move theirs by up to 25 ms for the same reason, and the level follows how well the grains then fit. Otherwise they cancel each other, and a held chord turns rough. With SYNC, grains 60 ms or more apart move only where they would clearly cancel, so their rhythm stays exact.

START sets when FREEZE takes effect: at once with FREE, or on the next line of the song, from 1/16 to 1 BAR. The release waits in the same way. It works with SYNC on or off, and also while the song is stopped. A press up to 30 ms after a line counts as on the line. A press and a release between two lines do nothing.

With LOOP BAR, FREEZE repeats what came just before it, with a 20 ms crossfade. LENGTH sets how much, from 1/4 to 4 BARS, and does nothing on HOLD. A second recording writes that part again and again, and grains read it as they read the live input. So the sound is the same as if the part were played again, with every setting and algorithm. The length comes from the song's tempo and time signature when FREEZE is pressed, or 120 BPM in 4/4 without a host tempo. MEMORY's return pauses. The menu can change while frozen: from HOLD it repeats what came before the held moment, and from LOOP BAR it holds the moment reached. A shorter LENGTH is taken at once, and a longer one at the next press. A length of more than half the 32 s recording is halved, for example 4 BARS below 60 BPM. So is one of more than a bar while less than that has been recorded.

### SYNC

SIZE, DENSITY, POSITION and RANGE each have a second value in notes, from 1/64 to 4 BARS, with dotted (D) and triplet (T) notes from 1/32 to 1/2. SYNC chooses which set is in use, so switching it never loses a setting. PITCH, TEXTURE and MIX stay continuous.

- DENSITY becomes the time from one grain to the next. When SIZE is shorter than DENSITY, there is silence between grains and a clear rhythm.
- Grains follow the song position, so they stay on the grid through loops, jumps and tempo changes. Bars follow the time signature.
- When the song is stopped, the grid continues at the last tempo. Without a tempo from the host, it uses 120 BPM in 4/4.
- TEXTURE goes back by up to four whole steps of DENSITY and changes level and stereo place, but not when grains start or how long they are.
- RANGE goes back by whole steps too. JITTER itself makes lengths uneven, but not starts.
- ROAM moves by whole steps and repeats every 8 bars.
- With PITCH in use, the grid stays exact, because the host makes up for the delay.
- With FREEZE on HOLD, grains 60 ms or more apart repeat the same frozen moment.
- A SIZE or POSITION too long for the buffer is halved until it fits. If more than 64 grains would overlap, grains start on every second line, or every fourth, and so on.

### DRIFT

No algorithm is active in a new project. Choose DRIFT in ADV. Grains then take turns on four "currents". Each current is a delay that glides between POSITION and POSITION + REACH, so the past is stretched when a current moves away and tightened when it returns. Every grain still plays at normal speed, so the pitch does not move. The paths are sums of three slow waves with nothing random.

| Control | FREE | SYNC |
| --- | --- | --- |
| REACH, how far past POSITION the currents go | 0 to 4 s | 0, then 1/64 to 4 BARS |
| RATE, the speed of one cycle | 0.02 to 2 Hz | 1/4 to 4 BARS |
| WANDER, how far the currents move apart | 0 to 100 % | The same |

- At REACH 0 the sound is exactly the engine's own.
- A current moves into the past at up to 90 % of real time. Above that, the engine shortens REACH, and the control still shows the value asked for.
- In SYNC the delays move by steps of DENSITY and depend only on the place in the song. If REACH is shorter than DENSITY, the step is halved until it fits.
- REVERSE is an experiment. Grains of a current that is moving into the past read backwards, and the limit rises to twice real time. A grain reads backwards only if its delay is at least its own length.

### ORBIT

Choose ORBIT in ADV. Grains are shared between three satellites that circle in front of the listener, from left to right and from close to far. A far satellite is up to 9 dB quieter, and darker. Each reads its own moment: the inner one at POSITION, the middle one GAP further back, the outer one two GAPs back. A grain moves with its satellite while it plays.

| Control | FREE | SYNC |
| --- | --- | --- |
| RADIUS, the size of the orbits | 0 to 100 % | The same |
| RATE, one turn of the outer satellite | 0.02 to 2 Hz | 1/4 to 4 BARS |
| GAP, the time between two satellites | 0 to 2 s | 0, then 1/64 to 4 BARS |
| RESONANCE, how fast they turn for each other | 1:1:1, 1:2:4 or 2:3:4 | The same |
| PLAY, which satellites get a grain | Always in turn | In turn from the start of each bar (3-3-2 for eighth notes in 4/4), or all three on every line |

- At RADIUS 0 and GAP 0 the sound is exactly the engine's own.
- Two satellites playing the same held note could cancel each other. Where the sound repeats clearly, the engine moves what a satellite reads by up to 12 ms to bring them into phase, and lowers their level as for one sound.
- MEMORY records the grains before they are placed, so what returns does not lean to one side.
- In mono the turning from left to right is lost, and close and far remain.

### HALO

Choose HALO in ADV. The engine measures the spectrum of the summed grains and plays it again as long grains without an attack. The notes keep their pitch, and nothing is added above or below them.

| Control | FREE | SYNC |
| --- | --- | --- |
| GLOW, from the grains alone to the halo alone | 0 to 100 % | The same |
| DIFFUSE, how far each note spreads | 0 to 100 %, about two semitones to each side | The same |
| BLOOM, how long the halo takes to die away | 0.2 to 20 s | 1/8 to 4 BARS |
| TINT, a darker or brighter halo | -100 to +100 % | The same |

- At GLOW 0 the sound is exactly the engine's own.
- The halo opens about a third of a second after a grain. It adds no latency for the host.
- MEMORY records the grains before the halo, so the halo is never fed back.
- One spectrum takes a few buffers to compute. `HaloMixer` spreads that work evenly, so no buffer has to carry it all.

### TIDE

Choose TIDE in ADV. The engine keeps up to eight seconds of the spectrum of the summed grains, and each region of the spectrum reads its own moment of it. A wave travels from the lows to the highs and moves those moments.

| Control | FREE | SYNC |
| --- | --- | --- |
| FLOW, how far back the crest of the wave reads | 0 to 2000 ms | 0, or a note length |
| RATE, the speed of the wave | 0.02 to 2 Hz | One cycle, in notes |
| SWELL, how much the crest rises and the trough falls | 0 to 100 %, up to 9 dB each way | The same |
| WAVES, how many waves fit between the lows and the highs | 0.5 to 4 | The same |

- With FLOW and SWELL both at 0, the sound is exactly the engine's own.
- The spectrum takes 96 ms at 48 kHz. Grains start that much earlier to make up for it, so TIDE adds no latency for the host. When POSITION is below 96 ms the sound comes late by the difference. FREEZE and the change of algorithm are heard about 0.1 s later.
- SWELL moves energy between regions and keeps the total.
- The bins of one partial move together, and an attack keeps its own phases.
- MEMORY records the grains before the wave, so the wave is never fed back.
- `dsp/spectrum` holds the Fourier transform and the work splitting that HALO and TIDE share.

### AFTERIMAGE

Choose AFTERIMAGE in ADV. At a steady pace the engine takes an image of the sound: the loudest 200 ms since the last one, which small grains then keep playing. Up to eight images pile up, each at its own place in the stereo field and fading at its own pace. They step back while there is playing and come forward in the gaps.

| Control | FREE | SYNC |
| --- | --- | --- |
| EXPOSE, the strength of the images | 0 to 100 % | The same |
| RATE, how often an image is taken | 0.1 to 4 Hz | A note length, from 1/8 |
| LINGER, how long an image is clearly heard | 0.5 to 30 s | 1/4 to 8 BARS |
| BLUR, how much an image darkens and dissolves with age | 0 to 100 % | The same |

- With EXPOSE at 0, the sound is exactly the engine's own.
- After LINGER an image is 30 dB down, times a pace between half and double. When a ninth image comes, the faintest one leaves.
- An image is a copy, so it outlives the recording. Near silence leaves no image.
- Its grains last as long as SIZE, between 100 and 250 ms. Each is moved by up to 20 ms to continue the wave of the last one, until the image is half dissolved.
- The place and the pace come from the image's number. In SYNC that number follows the song, so a loop in the DAW repeats them.
- FREEZE on HOLD takes no image and lets none fade. On LOOP BAR they go on.
- MEMORY does not record the images.

A new algorithm changes what `GrainEngine::nextShift()` returns when a grain starts. `OrbitMixer`, `HaloMixer`, `TideMixer` and `AfterimageMixer` are examples that also change the sound afterwards.

### FX

The FX tab holds effects that the processed sound goes through after the grains, the algorithms and PITCH, in this order. The dry signal does not go through them. Each has a switch, and all are off in a new project and in older projects and presets. An effect that is off does not change a single sample. A violet dot beside FX shows in the other views that one is on.

| Effect | What it does | Settings |
| --- | --- | --- |
| RECAST | Plays the notes of the sound again, in another matter | MATTER is a sine, an organ, a saw or a square, which hosts store at 0, 0.5, 1 and 0.75. AMOUNT goes from the original sound to the new one, NOTES sets how many play at the same time, up to 8, and BRIGHT how bright they are. SCALE, off at first, moves each note to the nearest one of a scale that begins on KEY, and RETUNE is how long it takes to glide there |
| SIFT | Cuts every frequency below a threshold, and leaves the others untouched | AMOUNT raises the threshold. TILT lets the lows or the highs through first. FFT, from 512 to 4096, goes from quick and blurred to clear and slow |
| SMEAR | Melts the attacks, so that the notes flow into a pad | AMOUNT, and LENGTH from 0.1 to 4 s, or a note length in SYNC |
| AURORA | Gives each frequency its own place from left to right | WIDTH, and RATE for how fast they travel |
| COMB | Rings like a tuned string | FREQ from 20 Hz to 2 kHz, RING from 20 ms to 8 s, or a note length in SYNC, and AMOUNT |
| SINK | The pitch sinks slowly, then climbs back, always in time with the song | CYCLE from 1 to 32 BARS, DEPTH up to 17.4 semitones, and TAIL from 0.2 to 20 s, or 1/4 to 8 BARS in SYNC |

SPECTRAL, with SIFT, SMEAR and AURORA, is always open. One of the other effects is open beside it, and the others wait as narrow panels. A click opens one, or an LFO held over it. Its switch works without opening it. The project remembers which one is open.

The threads of light in SPECTRAL are the last 3.5 seconds of 30 bands of frequencies, lows at the bottom, measured after SIFT, SMEAR and AURORA (`dsp/fx/BandMeter`, `plugin/ui/Filaments`). They are grey while all three are off.

A new effect needs its settings in `dsp/fx/FxParams.h`, its place in `dsp/fx/FxChain` and its panel in `plugin/ui/FxView`.

### Modulation

Two LFOs each move as many controls as you like. In ADV, drag LFO 1 or LFO 2 from its tab onto a control. Hold it over MAIN, ADV or FX to reach the controls of that view. In FX, a click on the tab opens and closes the LFO's settings. PITCH, IN, OUT, CYCLE, the menus and the settings of the LFOs cannot be moved.

- A numbered dot appears on the control. Drag it up or down to set how far the LFO moves it, from -100 to 100 %. With Shift it is finer. The end of the coloured arc can be pulled too. A double-click removes the link.
- The arc shows how far the control goes: LFO 1 in pink outside the ring, LFO 2 in blue inside it. A small light on the arc shows where that LFO is now. The control keeps showing its own value.
- The number of knobs, at the top right of the panel, opens the list of what the LFO moves. Drag a bar sideways to change an amount, or click the cross to remove it. Controls of an algorithm or effect that is not in use are dimmed and kept.
- A right-click on a control links and unlinks the LFOs, above the menu of the DAW.
- DEPTH scales everything that the LFO moves, and can be automated. Below zero, it all goes the other way. Two LFOs on one control add up.

| Target | At 100 %, with DEPTH at 100 %, in FREE | In SYNC |
| --- | --- | --- |
| SIZE, DENSITY, BLOOM, LINGER, RETURN | From a quarter of the value to four times it | The same, in halves and doubles of the note. Below 25 % nothing moves |
| RATE of an algorithm | From a quarter of the value to four times it | The same. The rate changes where a cycle of the old and of the new length begin together, so it stays in time with the song |
| LENGTH, RING, TAIL in FX | From a quarter of the value to four times it | The same, in halves and doubles of the note. Below 25 % nothing moves |
| FREQ in FX | From a quarter of the value to four times it | The same |
| NOTES in FX | Up to 7 notes up and down | The same |
| DEPTH in FX | Up to 17.4 semitones up and down, between 0 and 17.4 | The same |
| MONO LOW | From a quarter of the value to four times it, up to 500 Hz. Off counts as 20 Hz | The same |
| POSITION, RANGE, REACH, GAP, FLOW, WAVES | From 0 to twice the value, within the control's range | The same. POSITION, RANGE, GAP and FLOW move in steps of a quarter of their value |
| TEXTURE, MIX, WANDER, SHAPE, REVERSE, MEMORY, STRETCH, RADIUS, GLOW, DIFFUSE, TINT, SWELL, EXPOSE, BLUR, SPREAD, JITTER, ROAM, WIDTH, PAN, and AMOUNT, TILT, BRIGHT, WIDTH and RATE of AURORA in FX | Up to 100 points up and down | The same |

#### Shapes

The arrows go from one shape to the next. A click on the name or on the drawing opens the bank in place of the settings, and it stays open while you try shapes. Click the chosen shape, the drawing or the name again, click outside the panel, or press Escape to close it. A double-click on a shape chooses it and closes the bank.

- LEAN moves the middle of the cycle earlier or later. At 0 the shape is as drawn.
- SMOOTH rounds the corners. At 100 % the fastest shapes, such as RIPPLE, are almost flat.
- START is where in the cycle the shape begins, from 0 to 360°. For a living LFO it chooses another passage of the same movement.
- The bright point in the drawing is the value sent to the controls, DEPTH included.

Three LFOs are living: they do not repeat every cycle. FLOAT wanders softly, CHAOS turns around two centres and jumps between them without warning, and LEAPS holds a value and jumps to another. FLARE takes the place of LEAN and sets how far and how often they move. They are not random at playback: the same place in the song always gives the same movement, on every computer, so an export sounds like what you heard. LFO 1 and LFO 2 never follow the same path.

The bank is the parameter `lfo1Bank` or `lfo2Bank`. At its first choice, Basic, the LFO follows the older parameter `lfo1Shape` or `lfo2Shape`, so projects, presets and automation made before the bank do not change. Automate the bank parameter to change shapes from the DAW. `dsp/modulation/LfoShapes` computes the shapes, and `plugin/ui/LfoDisplay` draws them.

RATE is in Hz in FREE. In SYNC it is the length of one cycle in notes, and the LFO follows the song position. The LFOs do not move the host's parameters, so they do not conflict with automation.

The links are saved in the project and in presets (`connections`, in percent), and are not parameters. In 0.1.0-alpha.1 each LFO had one target, in the parameters `lfo1Target` and `lfo2Target`. They still work, and count as a link at 100 %. Changing its amount in the window moves the link to the list and turns the parameter off.

## The manual

`docs/manual/` is the manual that the plugin opens: a booklet in one page, with nothing loaded from elsewhere. It works from a folder too, and the installer and the zip hold a copy. Its pages are written and drawn by a script, which takes the ranges and the shapes of the LFOs from the plugin:

```
NEBULA_SETTINGS=/tmp/settings.json build/nebula_plugin_tests -tc="the manual has every setting"
tools/manual/book.py /tmp/settings.json 0.1.0-alpha.4
```

The last argument is the version on the cover. The English text and the order of the pages are in `tools/manual/book.py`, the drawings in `tools/manual/drawings.py`, the look in `docs/manual/manual.css`. A test fails when a setting is missing from the page.

The page holds both languages and shows one: the reader's choice on the cover, or else the browser's language, with English for everyone but French readers. The French is in `tools/manual/fr.txt`, one sentence on each line after its English. The script stops when a sentence has no French, and lists what is no longer used.

GitHub Pages serves `docs/` of the main branch at `https://aester-orbitalsystem.github.io/nebula-granular-fx/`. The plugin's button opens `manual/` there, so that folder must keep its name. `installer/draft.sh` refuses to prepare a release while that address does not answer with the manual. `docs/index.html` leads there from the root of the site.

## Timing

Grain settings are fixed when a grain starts. The output is identical at every host buffer size.

## Layout

- `dsp/core` recording buffer, FREEZE, grains, window
- `dsp/algorithms` the ORBITAL algorithms
- `dsp/fx` the effects of the FX tab
- `dsp/spectrum` Fourier transform and work splitting for HALO and TIDE
- `dsp/scheduler` grain timing, the song grid and seeded random values
- `dsp/modulation` LFOs
- `dsp/output` global transpose, stereo image, level ramps and safety limiter
- `dsp/telemetry` what the engine reports to the nebula, to ADV and to FX
- `plugin` VST3 plugin, built with JUCE. `plugin/ui` holds the views and controls, with every colour and font in `Theme`
- `visual` the nebula, in C++ and OpenGL without JUCE. See its own README
- `assets/presets` the presets built into the plugin
- `assets/fonts` Inter and Gilda Display, built into the plugin
- `tools/render` command-line renderer
- `tools/presets` measures how loud each preset is
- `tools/preview` the plugin's window without a DAW
- `tests` engine and plugin tests, plus a renderer test on a real recording
- `installer` packs the Windows plugin. `installer/build.sh` lists what it needs
