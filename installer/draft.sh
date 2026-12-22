#!/bin/sh
# Prepares a release on GitHub as a draft, which only the repository's owners see. It never publishes.
# Usage: installer/draft.sh <version> <folder with the files> <commit>. Needs gh, signed in.
#
# If the draft exists already, its files are replaced and its text stays, since someone may have edited it there.
set -eu
tag="v$1"
notes="$(dirname "$0")/../docs/release-notes-$1.md"

if draft="$(gh release view "$tag" --json isDraft --jq .isDraft 2> /dev/null)"; then
    if [ "$draft" != true ]; then
        echo "$tag is published already. Nothing was changed." >&2
        exit 1
    fi
    gh release upload "$tag" "$2"/* --clobber
    gh release edit "$tag" --draft --target "$3"
else
    case "$1" in *-*) kind=--prerelease ;; *) kind= ;; esac
    gh release create "$tag" "$2"/* --draft $kind --target "$3" --title "Nebula $1" --notes-file "$notes"
fi
