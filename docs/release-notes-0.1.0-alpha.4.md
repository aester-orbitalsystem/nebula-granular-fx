The fourth alpha of Nebula, a granular audio effect for Windows (64-bit VST®3). The LFOs get a bank of shapes and a life of their own, ADV is redrawn from the sound itself, and much of the rest comes from what you asked for.

<!-- TRAILER: replace this line with nebula-trailer-alpha4-v5.mp4 -->

### New: the LFOs

- **A bank of 21 shapes**. Click the drawing or the name to open it, and try them while you listen.
- **LEAN, SMOOTH and START** bend any shape: lean it earlier or later, round its corners, choose where it begins.
- **Three living LFOs** that do not repeat every cycle: FLOAT wanders softly, CHAOS jumps between two centres without warning, LEAPS holds a value, then jumps to another. FLARE sets how far and how often. The same place in the song always gives the same movement, so an export sounds like what you heard.
- **A new display** shows the movement itself, and the value being sent.

### New: ADV in light

- SPATIAL shows the grains in the room around you, where you hear them.
- GRAIN ENGINE, POSITION and the five algorithms have new pictures, lit by your sound. They glide when you move a control.

### You asked for it

- **PANIC** silences everything Nebula is still playing, and releases FREEZE. Your settings and the dry sound stay.
- **BYPASS** lets the sound through as it came in. It is also the bypass your DAW sees.
- **Init**, at the top of the presets, brings every preset setting back to its start. A new Nebula opens on it.
- **Tags on presets**: DRUMS, GUITAR, KEYS, VOCALS, PADS and TEXTURES show only what suits your sound, and a line says what each preset does. You can add both to your own.
- **Your presets have their own category**, USER. The ones you saved in alpha 3 are there too.
- **TEXTURE is gold**, and so is what it adds to SPREAD, JITTER and RANGE in ADV.

### Also new

- **RANDOM** is a die beside PANIC and FREEZE. Throw it for a new sound; IN, OUT, MIX and PITCH stay where they are. Click the name of a setting to lock it, and the die leaves it alone. The left preset arrow brings back the sound you had before.
- **RECAST can follow a scale**. SCALE moves each note to the nearest one of a scale that begins on KEY, and RETUNE sets how long it takes to glide there, from a jump to half a second. NO SCALE, the first choice, sounds as before.
- **SQUARE** joins SINE, ORGAN and SAW in RECAST: hollow and woody, like a clarinet. Older projects keep their matter.
- **CLEAN LOW**, in SPATIAL, leaves the lows of your sound untouched below the frequency you choose. It is off at first, and changing presets never changes it.
- **MONO LOW** starts at 40 Hz, in new instances and in the Factory presets that had it off. All the way down, it is off.
- **New menus** everywhere, in Nebula's own look.
- **MAIN, ADV and FX** now share one grid, so their panels, knobs and names line up.
- **55 Factory presets**, 15 of them new: Black Hole, Data Rain, Falling Satellite, Ghost Signal, Hollow Choir, Iron Horse, Iron Sun, Living Water, Loose Wires, Melted Tape, Northern Lights, Pacemaker, Quasar, Saw Engine and Zero Gravity. 32 presets use the effects of FX, and 26 the new LFO shapes.

### Better sound

- **PITCH** is rebuilt. It stays in tune down to the lowest notes, and a sound keeps its own tone when you transpose it. In exchange, away from 0 it adds about 270 ms of latency, which your DAW makes up for, and it asks more of your processor.
- **COMB, SINK and SMEAR** are cleaner. With a high FREQ, COMB no longer builds up a rumble you cannot hear, which pulled the rest down. SINK keeps the level of the lowest notes when TAIL is long. SMEAR no longer lets the held notes of a chord fade away.
- **Small buffers** are steadier when everything is pushed and PITCH is at 0: in our own tests, the worst peaks of load are about 40 % lower.

### Fixed

- SINK could crash your DAW after a change to a lower sample rate, for example from 96 to 44.1 kHz.
- An LFO that closed and reopened MEMORY made a click each time.

### If you used alpha 3

- Your projects and your own presets keep their settings.
- Sounds that use PITCH change: their tone now stays in place, and low notes are in tune.
- COMB with a high FREQ and a long RING is louder and clearer, SINK has a little more below 70 Hz, and a held chord in SMEAR changes slightly in tone.
- DEPTH in SINK now shows how far the pitch really sinks, so its number is higher in your projects. The sound is the same.
- About twenty Factory presets were reworked and sound different under the same name. A saved project keeps the sound it has.
- A project saved while your DAW's own bypass was on opens with Nebula on.

### Install

Close your DAW, run `Nebula-0.1.0-alpha.4-Windows-Setup.exe`, then rescan your plugins. It replaces the version you have and keeps your presets. The installer is **not signed yet**, so Windows shows "Windows protected your PC": check that the file comes from this page, choose **More info**, then **Run anyway**. Where Windows 11's Smart App Control is on, it can block the installer completely.

The `.zip` holds the same plugin for a manual install. `SHA256SUMS.txt` holds the checksums.

### Good to know

- This is an alpha. Sound and settings can still change, so keep a copy of the projects that matter to you.
- Tested in FL Studio on Windows only. [Tell us](https://aester-orbitalsystem.github.io/nebula-feedback/) how it behaves in your DAW. You need no account.
- In FL Studio, does Space stop working after a click in Nebula? [Three steps in pictures](https://github.com/aester-orbitalsystem/nebula-granular-fx/blob/main/docs/manual.md#keyboard-shortcuts-in-fl-studio) solve it.
- RECAST, SIFT, SMEAR and AURORA need a little time to work. With a very short POSITION, the processed sound can arrive up to about 0.2 s late when all four are on, or 0.3 s with FFT at 4096.
- With PITCH away from 0, Nebula's latency is about 270 ms, too long to play live through it. Back at 0, it returns to 3 ms once the song has stopped.
- RECAST does not play the lowest notes, under about 60 Hz. On a kick or an 808, switch on CLEAN LOW to keep them.
- The nebula needs OpenGL 3.2. If it runs slowly, choose Light or Off in the gear menu. The sound does not depend on it.
- There is no macOS or Linux version yet.

VST is a registered trademark of Steinberg Media Technologies GmbH.
