#!/bin/sh
# Packs a built plugin for Linux, with its manual, licences and checksum.
# Usage: installer/build-linux.sh 0.1.0-alpha.5 /path/to/Nebula.vst3 /path/to/JUCE /path/to/output
set -eu
version="$1"
plugin="$(realpath "$2")"
juce="$(realpath "$3")"
mkdir -p "$4"
output="$(realpath "$4")"
here="$(cd "$(dirname "$0")" && pwd)"

name="Nebula-$version-Linux"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/$name"
cp -r "$plugin" "$work/$name/Nebula.vst3"
strip --strip-unneeded "$work/$name/Nebula.vst3/Contents/x86_64-linux/Nebula.so"
cp -r "$here/../docs/manual" "$work/$name/Manual"
cp "$here/../LICENSE" "$work/$name/LICENSE.txt"
"$here/notices.sh" "$juce" > "$work/$name/THIRD-PARTY-NOTICES.txt"
cat > "$work/$name/INSTALL.txt" <<'TEXT'
Nebula for Linux, 64-bit (x86_64), VST3

Install, from this folder:
    mkdir -p ~/.vst3
    rm -rf ~/.vst3/Nebula.vst3
    cp -r Nebula.vst3 ~/.vst3/
Then rescan your plugins in your DAW.

Remove:
    rm -rf ~/.vst3/Nebula.vst3

Your presets and settings are kept when you update or remove Nebula.
TEXT
chmod -R u=rwX,go=rX "$work/$name"
tar -C "$work" --owner=0 --group=0 --numeric-owner -czf "$output/$name.tar.gz" "$name"
(cd "$output" && sha256sum "$name.tar.gz" > SHA256SUMS-Linux.txt)
