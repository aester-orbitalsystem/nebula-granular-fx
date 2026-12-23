The second alpha of Nebula, a granular audio effect for Windows (64-bit VST®3). It sounds cleaner, plays better in time, and its LFOs now go where you drop them.

### New

- **LFOs by drag and drop.** In ADV, drag LFO 1 or LFO 2 onto a control. Each LFO can move as many controls as you like, each by its own amount, and TARGETS lists them all. They also reach the RATE of the algorithms, BLOOM, LINGER, RETURN and MONO LOW.
- **FREEZE in rhythm.** START makes it wait for the next line of the song, from 1/16 to 1 BAR. LENGTH chooses how much LOOP BAR repeats, from 1/4 to 4 BARS.
- **The nebula shows the algorithm in use.** DRIFT, ORBIT, HALO, TIDE and AFTERIMAGE each have their own sign in the gas.
- **A version panel.** Click the logo to see your version and setup, copy them, or open the new feedback page to report a problem or share an idea, without an account. Nebula itself sends nothing.

### Better sound

- PITCH has sharper attacks, highs that stay in tune, and 25 ms less delay.
- MIX keeps its loudness halfway. It used to dip by about 3 dB.
- STRETCH, ROAM and FREEZE no longer lose level.
- HALO keeps held notes even, and TINT stays in tune. HALO and TIDE are smoother.
- AFTERIMAGE has less hiss.
- The limiters no longer distort loud low notes.
- Up to 512 grains can sound at once, instead of 128.

### Fixed

- The sound no longer depends on the buffer size of your DAW with PITCH, TIDE and FREEZE.
- Peaks could pass above full scale just after IN or OUT came back to 0 dB.
- A short piece of old sound could play when the DAW switched Nebula back on.
- STRETCH, FREEZE and AFTERIMAGE use less CPU. HALO and TIDE use more, for their better sound.

### If you used alpha 1

- Your projects and presets open with their settings and LFOs. **Some will sound a little different**, mostly with PITCH, STRETCH, ROAM, FREEZE, HALO, or MIX near the middle. Render what you want to keep as it is before you update.
- Nebula now reports 3 ms of latency. Your DAW makes up for it by itself.

### Install

Close your DAW, run `Nebula-0.1.0-alpha.2-Windows-Setup.exe`, then rescan your plugins. It replaces alpha 1 and keeps your presets. The installer is **not signed yet**, so Windows shows "Windows protected your PC": check that the file comes from this page, choose **More info**, then **Run anyway**. Where Windows 11's Smart App Control is on, it can block the installer completely.

The `.zip` holds the same plugin for a manual install. `SHA256SUMS.txt` holds the checksums.

### Good to know

- This is an alpha. Sound and settings can still change, so keep a copy of the projects that matter to you.
- Tested in FL Studio on Windows only. [Tell us](https://aester-orbitalsystem.github.io/nebula-feedback/) how it behaves in your DAW. You need no account.
- While in use, PITCH delays the processed sound by at least 125 ms.
- The nebula needs OpenGL 3.2. If it runs slowly, choose Light or Off in the gear menu. The sound does not depend on it.
- There is no macOS or Linux version yet.

VST is a registered trademark of Steinberg Media Technologies GmbH.
