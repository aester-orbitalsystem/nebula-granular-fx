# Nebula Granular FX (ALPHA 4 README)

**A free, open-source granular effect plugin (VST®3) for Windows, by ORBITAL SYSTEM.** Nebula takes the live sound of a track, breaks it into grains and rebuilds it as clouds, echoes, tides and halos. It is an effect: it does not play notes or samples of its own.

> **Alpha.** Nebula works, but its sound and settings can still change between versions. Keep a copy of the projects that matter to you, and render the tracks you want to keep as they are.

## What it does

- **MAIN**: SIZE, DENSITY, POSITION, TEXTURE, PITCH, FREEZE and MIX, with PANIC to silence everything and BYPASS to compare.
- **RANDOM**: throw the die for a new sound. Click a setting's name first to keep it as it is.
- **ADV**: grain shape, reversed grains, memory, stretch, levels, and a stereo image that can leave your lows untouched (CLEAN LOW).
- **Two LFOs** that you drag onto the controls they move: 21 shapes to bend, and three living ones that do not repeat every cycle.
- **Five ORBITAL algorithms**: DRIFT, ORBIT, HALO, TIDE and AFTERIMAGE.
- **FX**: six effects after the grains. RECAST, SIFT, SMEAR, AURORA, COMB and SINK.
- **SYNC**: grains, movements and LFOs lock to the tempo and the bar.
- **FREEZE**: holds an instant, or loops from a beat to four bars, starting right away or on the beat.
- **A nebula drawn live** from the sound and the grains themselves.
- **55 presets** with tags that find what suits your sound, and a folder for your own.

![Nebula's MAIN view](docs/images/main.png)

![Nebula's ADV view](docs/images/adv.png)

![Nebula's FX view](docs/images/fx.png)

The **[manual](https://aester-orbitalsystem.github.io/nebula-granular-fx/manual/)** explains every control, page by page, in English and French.

The [devlog](../../discussions/categories/announcements) tells what is coming next.

## Install on Windows

You need 64-bit Windows 10 or later, a graphics card with OpenGL 3.2 for the nebula, and a DAW that loads 64-bit VST3 plugins. Nebula has been tested in FL Studio only, so reports from other DAWs are welcome.

1. Download `Nebula-…-Windows-Setup.exe` from the [releases](../../releases).
2. Close your DAW and run it.
3. Windows shows **"Windows protected your PC"**, because the installer is not signed yet. Check that the file comes from this page, then choose **More info**, then **Run anyway**.
4. Open your DAW and rescan your plugins.

On some Windows 11 computers, Smart App Control blocks unsigned software with no way to continue. Nebula cannot be installed there until it is signed. Please don't turn off Windows' protection just for this.

**Without the installer:** download the `.zip` and copy the `Nebula.vst3` folder into `C:\Program Files\Common Files\VST3`.

**To remove it:** Windows Settings, Apps, Nebula. Your presets stay in `Documents\ORBITAL SYSTEM\Nebula\Presets`.

**Internet:** Nebula asks GitHub at most once a day whether a new version is out, and only tells you. It sends nothing about you, but GitHub sees your IP address. LOOK FOR NEW VERSIONS, behind the logo, switches it off.

`SHA256SUMS.txt` in each release lets you check a download: `Get-FileHash <file>` in PowerShell must print the same value.

## Tell us what you think

**[Report a problem](https://aester-orbitalsystem.github.io/nebula-feedback/#problem)** or **[share an idea](https://aester-orbitalsystem.github.io/nebula-feedback/#idea)**, in English or French. No account needed, and only ORBITAL SYSTEM reads it.

If you have a GitHub account and prefer to discuss in public, [open an issue](../../issues/new/choose).

## Build

CMake 3.22 or later and a C++20 compiler. CMake downloads JUCE.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

GitHub builds and tests the Windows plugin from this source at every push. The published files of 0.1.0-alpha.1 and 0.1.0-alpha.4 were built on Linux from the same source. The [developer notes](docs/development.md) have the details.

## Licence

Nebula is free software under the [GNU Affero General Public License v3](LICENSE). Copyright © 2026 ORBITAL SYSTEM. You may use, change and share its code, even in a product you sell, as long as you keep the copyright notices and share the complete source under the same licence.

**The code is free. The name, the logo and the music are not.** As section 7(e) of the licence allows, it gives no trademark rights on the names ORBITAL SYSTEM and Nebula or on their logo, so a modified version needs a name and a logo of its own. You may still say that it is based on Nebula. Music by AESTER, OKA and WAVSESSION, such as in the trailers, is not under this licence: all rights reserved.

It uses [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3), [Signalsmith Stretch and Linear](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT), and the fonts [Inter](https://github.com/rsms/inter) and [Gilda Display](https://github.com/etunni/gilda-display) (SIL Open Font License 1.1). The tests use [doctest](https://github.com/doctest/doctest) and [dr_wav](https://github.com/mackron/dr_libs). Each release includes every licence in `THIRD-PARTY-NOTICES.txt`.

<img src="docs/images/vst-compatible.png" alt="VST compatible" width="110">

VST is a registered trademark of Steinberg Media Technologies GmbH.
