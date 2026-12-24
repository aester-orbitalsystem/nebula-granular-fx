#!/bin/sh
# Writes the licences of everything built into the Windows plugin.
# Usage: installer/notices.sh /path/to/JUCE > THIRD-PARTY-NOTICES.txt
set -eu
cd "$(dirname "$0")/.."
m="$1/modules"

part() # title, file
{
    printf '\n\n================================================================\n%s\n================================================================\n\n' "$1"
    tr -d '\r' < "$2"
}

cat <<'INTRO'
Nebula is free software under the GNU Affero General Public License v3 (see
LICENSE.txt). As its section 7(e) allows, the licence gives no trademark rights
on the names ORBITAL SYSTEM and Nebula or on their logo. Music by AESTER,
OKA and WAVSESSION is not under this licence: all rights reserved.

Nebula contains the software and fonts below. Their licences follow.

JUCE 9.0.7, Copyright (c) Raw Material Software Limited, is used under the
GNU Affero General Public License v3 (see LICENSE.txt).
Source: https://github.com/juce-framework/JUCE/tree/9.0.7

This software is based in part on the work of the Independent JPEG Group.

VST is a registered trademark of Steinberg Media Technologies GmbH.
INTRO

part "Signalsmith Stretch" third_party/licenses/signalsmith-stretch.txt
part "Signalsmith Linear" third_party/licenses/signalsmith-linear.txt
part "Inter (font)" assets/fonts/Inter-OFL.txt
part "Gilda Display (font)" assets/fonts/GildaDisplay-OFL.txt
part "VST 3 SDK" "$m/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt"
part "zlib" "$m/juce_core/zip/zlib/LICENSE"
part "HarfBuzz" "$m/juce_graphics/fonts/harfbuzz/COPYING"
part "SheenBidi" "$m/juce_graphics/unicode/sheenbidi/LICENSE"
part "LunaSVG" "$m/juce_graphics/drawables/lunasvg/LICENSE"
part "PlutoVG" "$m/juce_graphics/drawables/lunasvg/plutovg/LICENSE"
part "libpng" "$m/juce_graphics/image_formats/pnglib/LICENSE"
part "Independent JPEG Group's JPEG software" "$m/juce_graphics/image_formats/jpglib/README"
part "libwebp" "$m/juce_graphics/image_formats/libwebp/COPYING"
part "FLAC" "$m/juce_audio_formats/codecs/flac/Flac Licence.txt"
part "libogg" "$m/juce_audio_formats/codecs/ogg/COPYING"
part "libvorbis" "$m/juce_audio_formats/codecs/vorbis/COPYING"
part "Opus" "$m/juce_audio_formats/codecs/opus/opus/COPYING"
part "opusfile" "$m/juce_audio_formats/codecs/opus/opusfile/COPYING"
part "libopusenc" "$m/juce_audio_formats/codecs/opus/libopusenc/COPYING"
