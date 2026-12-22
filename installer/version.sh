#!/bin/sh
# Chooses the version of a build, and says whether it is a new release. .github/workflows/windows.yml uses it.
# Usage: installer/version.sh <build number>, inside the repository, with the last two commits and the tags.
#
# A new release is decided by hand: the last commit on main adds or changes docs/release-notes-<version>.md, and
# no tag v<version> exists yet. Every other build is a test build.
set -eu
cd "$(dirname "$0")/.."
number="$(sed -nE 's/^project\(Nebula VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
version="$number-dev.$1"
release=false

if [ "${GITHUB_REF:-}" = refs/heads/main ] && [ "${GITHUB_EVENT_NAME:-}" = push ]; then
    for notes in $(git diff --name-only --diff-filter=AMR HEAD^ HEAD -- 'docs/release-notes-*.md'); do
        new="$(basename "$notes" .md)"
        new="${new#release-notes-}"
        if git rev-parse -q --verify "refs/tags/v$new" > /dev/null; then continue; fi
        if [ "$release" = true ]; then
            echo "This commit changes the notes of two new versions: $version and $new." >&2
            exit 1
        fi
        if [ "${new%%-*}" != "$number" ]; then
            echo "The notes are for $new, but CMakeLists.txt says $number." >&2
            exit 1
        fi
        version="$new"
        release=true
    done
fi
echo "version=$version"
echo "release=$release"
