#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
dist="$root/dist"
platform="${1:?Usage: package-posix.sh <platform>}"
mkdir -p "$dist"

case "$platform" in
    linux-x86_64)
        stage="$(mktemp -d)"
        cp "$root/mc-launcher" "$stage/"
        tar -C "$stage" -czf "$dist/mc-launcher-$platform.tar.gz" mc-launcher
        ;;
    macos-arm64|macos-x86_64)
        stage="$(mktemp -d)"
        cp "$root/mc-launcher" "$stage/"
        cp "$root/packaging/macos-install.command" "$stage/Install.command"
        chmod +x "$stage/Install.command"
        cat > "$stage/README.txt" <<EOF
MC Launcher for macOS ($platform)

Requirements:
  Homebrew with curl, cjson, and libzip installed:
  brew install curl cjson libzip

Run Install.command to install the launcher to ~/.local/bin.
The installer is unsigned and requires Homebrew dependencies.
EOF
        hdiutil create -volname "MC Launcher" -srcfolder "$stage" \
            -ov -format UDZO "$dist/mc-launcher-$platform.dmg"
        ;;
    *)
        printf 'Unsupported package platform: %s\n' "$platform" >&2
        exit 1
        ;;
esac
