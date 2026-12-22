The third alpha of Nebula, a granular audio effect for Windows (64-bit VST®3). It opens a third tab, FX, with six effects that take the sound further once the grains are done with it.

### New: the FX tab

The processed sound goes through these effects in this order. The dry sound stays as it is. All are off until you switch them on.

- **RECAST** plays the notes of the sound again in another matter: a sine, an organ or a saw.
- **SIFT** cuts every frequency below a threshold, and leaves the others untouched.
- **SMEAR** melts the attacks, so that the notes flow into a pad.
- **AURORA** gives each frequency its own place from left to right.
- **COMB** rings like a tuned string.
- **SINK** lets the pitch sink slowly, then climb back, in time with the song.

LENGTH, RING and TAIL follow the tempo with SYNC, and the LFOs reach nearly every knob of the tab. The threads of light beside the first effects show your sound, lows at the bottom.

### Also new

- **Ten more presets**, two for each algorithm: Held Breath, Stairwell, Binary Star, Call and Orbit, Frozen Lake, Ember Room, Prism, Riptide, Slow Shutter and Strobe Light. That makes 40.
- **Nebula tells you when a new version is out**, with a small star beside its name. Click the name to find the download page. Nebula downloads and installs nothing by itself.

To know, Nebula asks GitHub for its list of releases when its window first opens, at most once a day. This is its only connection. It says nothing about you or your computer, but GitHub sees your IP address, as with any visit to a page. To switch it off, click the logo, then LOOK FOR NEW VERSIONS.

### Fixed

- A light frame stayed around the logo after the version panel closed.

### If you used alpha 2

- Your projects and presets open as before, with the effects of FX off.

### Install

Close your DAW, run `Nebula-0.1.0-alpha.3-Windows-Setup.exe`, then rescan your plugins. It replaces the version you have and keeps your presets. The installer is **not signed yet**, so Windows shows "Windows protected your PC": check that the file comes from this page, choose **More info**, then **Run anyway**. Where Windows 11's Smart App Control is on, it can block the installer completely.

The `.zip` holds the same plugin for a manual install. `SHA256SUMS.txt` holds the checksums.

### Good to know

- This is an alpha. Sound and settings can still change, so keep a copy of the projects that matter to you.
- Tested in FL Studio on Windows only. [Tell us](https://orbitalsystembyoka.github.io/nebula-feedback/) how it behaves in your DAW. You need no account.
- RECAST, SIFT, SMEAR and AURORA need a little time to work. With a very short POSITION, the processed sound can arrive up to about 0.2 s late when all four are on, or 0.3 s with FFT at 4096.
- While in use, PITCH delays the processed sound by at least 125 ms.
- The nebula needs OpenGL 3.2. If it runs slowly, choose Light or Off in the gear menu. The sound does not depend on it.
- There is no macOS or Linux version yet.

VST is a registered trademark of Steinberg Media Technologies GmbH.
