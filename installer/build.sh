#!/bin/sh
# Packs a built plugin into the Windows installer and a zip, with their checksums. Needs makensis (NSIS 3) and zip.
# Usage: installer/build.sh 0.1.0-alpha.1 /path/to/Nebula.vst3 /path/to/JUCE /path/to/output [/path/to/recordings]
# The last folder holds aside.bin and LICENCE-MUSIC.txt: recordings that Nebula can play. They are not in this repository
# and not under its licence, and the plugin works without them.
set -eu
version="$1"
plugin="$(realpath "$2")"
juce="$(realpath "$3")"
mkdir -p "$4"
output="$(realpath "$4")"
here="$(cd "$(dirname "$0")" && pwd)"

# Windows wants four numbers: 0.1.0-alpha.2 becomes 0.1.0.2.
number="$(echo "$version" | sed -E 's/-[a-z]+\.?/./')"
case "$number" in *.*.*.*) ;; *) number="$number.0" ;; esac

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
"$here/notices.sh" "$juce" | sed 's/$/\r/' > "$work/THIRD-PARTY-NOTICES.txt"
sed 's/$/\r/' "$here/../LICENSE" > "$work/LICENSE.txt"

cp -r "$plugin" "$work/Nebula.vst3"
if [ -n "${5:-}" ]; then
    mkdir -p "$work/Nebula.vst3/Contents/Resources"
    cp "$5/aside.bin" "$5/LICENCE-MUSIC.txt" "$work/Nebula.vst3/Contents/Resources/"
fi

makensis -V2 -WX -INPUTCHARSET UTF8 -DVERSION="$version" -DVERSION_NUMBER="$number" -DPLUGIN="$work/Nebula.vst3" -DLICENCES="$work" -DMANUAL="$here/../docs/manual" \
    -DOUTPUT="$output/Nebula-$version-Windows-Setup.exe" ${5:+-DRECORDINGS} "$here/nebula.nsi"

cp -r "$here/../docs/manual" "$work/Manual"
zip="$output/Nebula-$version-Windows-VST3.zip"
rm -f "$zip"
(cd "$work" && zip -qrX "$zip" Nebula.vst3 Manual LICENSE.txt THIRD-PARTY-NOTICES.txt)
(cd "$output" && sha256sum "Nebula-$version-Windows-Setup.exe" "Nebula-$version-Windows-VST3.zip" > SHA256SUMS.txt)
