#!/bin/sh
# Prepares a release on GitHub as a draft, which only the repository's owners see. It never publishes.
# Usage: installer/draft.sh <version> <folder with the files> <commit>. Needs gh, signed in.
#
# If the draft exists already, its files are replaced. Its text is replaced too, but only while it is still the previous
# version of the notes: when someone has edited it on GitHub, it stays.
set -eu
tag="v$1"

# The plugin's button opens this page, in this version and in every later one. No release without it.
manual=https://aester-orbitalsystem.github.io/nebula-granular-fx/manual/
if ! curl -fsSL --retry 5 --retry-delay 20 --retry-all-errors "$manual" | grep -q '<title>The Nebula FX manual</title>'; then
    echo "$manual does not show the manual. In the repository's settings, under Pages, choose the branch main and the folder /docs, wait for the page, then run this job again." >&2
    exit 1
fi

notes="$(dirname "$0")/../docs/release-notes-$1.md"

if draft="$(gh release view "$tag" --json isDraft --jq .isDraft 2> /dev/null)"; then
    if [ "$draft" != true ]; then
        echo "$tag is published already. Nothing was changed." >&2
        exit 1
    fi
    gh release upload "$tag" "$2"/* --clobber
    before="$(git show "$3^:docs/release-notes-$1.md" 2> /dev/null | tr -d '\r')" || before=
    now="$(gh release view "$tag" --json body --jq .body | tr -d '\r')"
    if [ -n "$before" ] && [ "$now" = "$before" ]; then
        gh release edit "$tag" --draft --target "$3" --notes-file "$notes"
    else
        echo "The draft's text was edited on GitHub, or its previous version is unknown. It stays as it is."
        gh release edit "$tag" --draft --target "$3"
    fi
else
    case "$1" in *-*) kind=--prerelease ;; *) kind= ;; esac
    gh release create "$tag" "$2"/* --draft $kind --target "$3" --title "Nebula $1" --notes-file "$notes"
fi
