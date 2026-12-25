#!/bin/sh
# Packs a built plugin into a macOS installer and a zip, with their checksums. Runs on macOS, needs nothing but Xcode's tools.
# Usage: installer/build-mac.sh 0.1.0-alpha.5 /path/to/Nebula.vst3 /path/to/JUCE /path/to/output
# The plugin gets an ad-hoc signature, which Apple's processors need to run it. Without a paid Apple developer account it is not
# notarised, so macOS asks before it opens the installer for the first time.
set -eu
version="$1"
plugin="$(cd "$2" && pwd)"
juce="$(cd "$3" && pwd)"
mkdir -p "$4"
output="$(cd "$4" && pwd)"
here="$(cd "$(dirname "$0")" && pwd)"
number="$(echo "$version" | sed -E 's/-.*//')"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
root="$work/root/Library/Audio/Plug-Ins/VST3"
mkdir -p "$root"
ditto "$plugin" "$root/Nebula.vst3"
mkdir -p "$root/Nebula.vst3/Contents/Resources"
cp "$here/../LICENSE" "$root/Nebula.vst3/Contents/Resources/LICENSE.txt"
"$here/notices.sh" "$juce" > "$root/Nebula.vst3/Contents/Resources/THIRD-PARTY-NOTICES.txt"
# Last, because a signature covers every file of the bundle.
xattr -cr "$root/Nebula.vst3"
codesign --force --sign - "$root/Nebula.vst3"
codesign --verify --strict --verbose=2 "$root/Nebula.vst3"

# Always into the plugin folder: otherwise the installer updates any other copy of Nebula it finds on the disk.
pkgbuild --analyze --root "$work/root" "$work/parts.plist"
plutil -replace 0.BundleIsRelocatable -bool NO "$work/parts.plist"
plutil -replace 0.BundleIsVersionChecked -bool NO "$work/parts.plist"
pkgbuild --root "$work/root" --component-plist "$work/parts.plist" --identifier com.orbitalsystem.nebula.vst3 --version "$number" \
    --install-location / --ownership recommended "$work/Nebula.pkg"
cat > "$work/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Nebula $version</title>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <volume-check><allowed-os-versions><os-version min="11.0"/></allowed-os-versions></volume-check>
    <domains enable_localSystem="true"/>
    <license file="LICENSE.txt"/>
    <choices-outline><line choice="nebula"/></choices-outline>
    <choice id="nebula" title="Nebula"><pkg-ref id="com.orbitalsystem.nebula.vst3"/></choice>
    <pkg-ref id="com.orbitalsystem.nebula.vst3" version="$number">Nebula.pkg</pkg-ref>
</installer-gui-script>
XML
mkdir "$work/resources"
cp "$here/../LICENSE" "$work/resources/LICENSE.txt"
name="Nebula-$version-macOS"
productbuild --distribution "$work/distribution.xml" --package-path "$work" --resources "$work/resources" "$output/$name-Installer.pkg"

rm -f "$output/$name-VST3.zip"
ditto -c -k --keepParent "$root/Nebula.vst3" "$output/$name-VST3.zip"
(cd "$output" && shasum -a 256 "$name-Installer.pkg" "$name-VST3.zip" > SHA256SUMS-macOS.txt)
