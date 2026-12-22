# Nebula Granular FX

**A free, open-source granular effect plugin (VST®3) for Windows, by ORBITAL SYSTEM.** Nebula takes the live sound of a track, breaks it into grains and rebuilds it as clouds, echoes, tides and halos. It is an effect: it does not play notes or samples of its own.

[![Nebula in motion: the nebula grows from the sound, then the ADV view](docs/images/preview.webp)](../../releases)

*A silent excerpt. The [release page](../../releases) has the full video, with sound.*

> **Alpha.** Nebula works, but its sound and settings can still change between versions. Keep a copy of the projects that matter to you, and render the tracks you want to keep as they are.

## What it does

- **MAIN**: SIZE, DENSITY, POSITION, TEXTURE, PITCH, FREEZE and MIX.
- **ADV**: grain shape, reversed grains, memory, stretch, stereo image, levels and two LFOs.
- **Five ORBITAL algorithms**: DRIFT, ORBIT, HALO, TIDE and AFTERIMAGE.
- **SYNC**: grains, movements and LFOs lock to the tempo and the bar.
- **FREEZE**: holds an instant, or loops the last bar.
- **A nebula drawn live** from the sound and the grains themselves.
- **30 presets**, and a folder for your own.

![Nebula's MAIN view](docs/images/main.png)

![Nebula's ADV view](docs/images/adv.png)

The [manual](docs/manual.md) explains every control.

## Install on Windows

You need 64-bit Windows 10 or later, a graphics card with OpenGL 3.2 for the nebula, and a DAW that loads 64-bit VST3 plugins. Nebula has been tested in FL Studio only, so reports from other DAWs are welcome.

1. Download `Nebula-…-Windows-Setup.exe` from the [releases](../../releases).
2. Close your DAW and run it.
3. Windows shows **"Windows protected your PC"**, because the installer is not signed yet. Check that the file comes from this page, then choose **More info**, then **Run anyway**.
4. Open your DAW and rescan your plugins.

On some Windows 11 computers, Smart App Control blocks unsigned software with no way to continue. Nebula cannot be installed there until it is signed. Please don't turn off Windows' protection just for this.

**Without the installer:** download the `.zip` and copy the `Nebula.vst3` folder into `C:\Program Files\Common Files\VST3`.

**To remove it:** Windows Settings, Apps, Nebula. Your presets stay in `Documents\ORBITAL SYSTEM\Nebula\Presets`.

`SHA256SUMS.txt` in each release lets you check a download: `Get-FileHash <file>` in PowerShell must print the same value.

## Report a problem

Open an [issue](../../issues) with your DAW and its version, your Windows version, what you did and what happened. A preset file that shows the problem helps a lot.

## Build

CMake 3.22 or later and a C++20 compiler. CMake downloads JUCE.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The Windows releases are built on Linux with clang. The [manual](docs/manual.md#build-and-test) has the details.

## Licence

Nebula is free software under the [GNU Affero General Public License v3](LICENSE). Copyright © 2026 ORBITAL SYSTEM.

It uses [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3), [Signalsmith Stretch and Linear](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT), and the fonts [Inter](https://github.com/rsms/inter) and [Gilda Display](https://github.com/etunni/gilda-display) (SIL Open Font License 1.1). The tests use [doctest](https://github.com/doctest/doctest) and [dr_wav](https://github.com/mackron/dr_libs), and a [trumpet recording](tests/audio/CREDITS.md) under CC BY 4.0. Each release includes every licence in `THIRD-PARTY-NOTICES.txt`.

<img src="docs/images/vst-compatible.png" alt="VST compatible" width="110">

VST is a registered trademark of Steinberg Media Technologies GmbH.
