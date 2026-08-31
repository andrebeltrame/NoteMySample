#!/usr/bin/env bash
#
# Merges per-platform VST3 bundles into a single bundle that loads everywhere.
#
# A .vst3 is a directory, not a file, and the format gives each platform its own
# subfolder of Contents/:
#
#   Contents/MacOS/<name>            macOS (universal x86_64 + arm64)
#   Contents/x86_64-win/<name>.vst3  Windows
#   Contents/x86_64-linux/<name>.so  Linux
#   Contents/Info.plist, PkgInfo     macOS bundle metadata, ignored elsewhere
#   Contents/Resources/              moduleinfo.json and friends
#
# Nothing stops one bundle from carrying all of them: a host only ever looks in
# the folder for the platform it is running on.  So this produces one
# NoteMySample.vst3 that can be copied to any machine.
#
# Sources are merged first-wins, so pass the macOS bundle first and its
# Info.plist and moduleinfo.json survive the ties.
#
# Usage: merge_vst3_bundle.sh <output.vst3> <input.vst3> [input.vst3 ...]

set -euo pipefail

if [ "$#" -lt 2 ]; then
    echo "usage: $(basename "$0") <output.vst3> <input.vst3> [input.vst3 ...]" >&2
    exit 2
fi

output=$1
shift

mkdir -p "$(dirname "$output")"
output="$(cd "$(dirname "$output")" && pwd)/$(basename "$output")"

rm -rf "$output"
mkdir -p "$output/Contents"

for source in "$@"; do
    contents="$source/Contents"

    if [ ! -d "$contents" ]; then
        echo "error: $source is not a VST3 bundle (no Contents directory)" >&2
        exit 1
    fi

    echo "merging $source"

    # Copied entry by entry rather than with `cp -Rn`, whose skip-existing
    # behaviour GNU coreutils warns is non-portable and may change.
    while IFS= read -r relative; do
        relative=${relative#./}
        from="$contents/$relative"
        to="$output/Contents/$relative"

        if [ -d "$from" ] && [ ! -L "$from" ]; then
            mkdir -p "$to"
        elif [ ! -e "$to" ] && [ ! -L "$to" ]; then
            cp -Pp "$from" "$to"
        fi
    done < <(cd "$contents" && find . -mindepth 1)
done

# The binaries have to stay executable; a round trip through a zip loses the
# mode bits.
find "$output/Contents" -type f \
    \( -name '*.so' -o -name '*.vst3' -o -path '*/MacOS/*' \) \
    -exec chmod +x {} +

platforms=0

for platform in MacOS x86_64-win x86-win arm64-win arm64ec-win x86_64-linux aarch64-linux; do
    if [ -d "$output/Contents/$platform" ]; then
        echo "  contains: $platform"
        platforms=$((platforms + 1))
    fi
done

if [ "$platforms" -eq 0 ]; then
    echo "error: merged bundle contains no platform binaries" >&2
    exit 1
fi

echo "wrote $output ($platforms platform(s))"
