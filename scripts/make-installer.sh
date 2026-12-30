#!/bin/bash
# Packages an already built Audio Unit as an unsigned installer.
# Usage: scripts/make-installer.sh [build folder]
set -euo pipefail

build="${1:-build/release}"
component=$(find "$build" -path "*Release/AU/Mix Visualizer.component" -type d | head -1)

if [[ -z "$component" ]]; then
    echo "No release build of Mix Visualizer.component found in $build" >&2
    exit 1
fi

version=$(plutil -extract CFBundleShortVersionString raw "$component/Contents/Info.plist")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir "$work/root"
ditto "$component" "$work/root/Mix Visualizer.component"

# Without this, macOS may update a copy it finds elsewhere instead of installing here.
pkgbuild --analyze --root "$work/root" "$work/components.plist" > /dev/null
plutil -replace 0.BundleIsRelocatable -bool NO "$work/components.plist"

pkgbuild --root "$work/root" \
    --component-plist "$work/components.plist" \
    --identifier com.midproductions.mixcoach.pkg \
    --version "$version" \
    --install-location "/Library/Audio/Plug-Ins/Components" \
    "$build/MixVisualizer-$version.pkg"
