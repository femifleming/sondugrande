#!/usr/bin/env bash
# Runs clap-validator (free-audio, 0.4.1) on a built CLAP; fails on any failed test.
# usage: ci/validate-clap.sh <path to .clap> [regex of tests to leave out]
# (on GitHub Actions: needs GH_TOKEN for the download)
set -euo pipefail
clap="$1"; skip="${2:-}"
case "${RUNNER_OS:-$(uname -s)}" in
    macOS|Darwin)  asset=macos-universal ;;
    Windows*|MINGW*|MSYS*) asset=windows ;;
    *)             asset=ubuntu-22.04 ;;
esac
dir="$(mktemp -d)"
gh release download 0.4.1 -R free-audio/clap-validator -p "*-$asset.zip" -D "$dir"
unzip -q -o "$dir"/*.zip -d "$dir"
for t in "$dir"/*.tar.gz; do if [ -e "$t" ]; then tar -xzf "$t" -C "$dir"; fi; done   # (the Linux zip holds a tarball)
exe="$(find "$dir" -type f \( -name clap-validator -o -name clap-validator.exe \) | head -n 1)"
chmod +x "$exe"
if [ -n "$skip" ]; then
    "$exe" validate "$clap" --only-failed -x "$skip"
else
    "$exe" validate "$clap" --only-failed
fi
