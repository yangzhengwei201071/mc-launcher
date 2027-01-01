#!/bin/sh
set -eu

if ! command -v brew >/dev/null 2>&1; then
    echo "Install Homebrew first: https://brew.sh/" >&2
    exit 1
fi

if ! brew list --versions curl cjson libzip >/dev/null 2>&1; then
    echo "Install the launcher dependencies first: brew install curl cjson libzip" >&2
    exit 1
fi

source_dir="$(cd "$(dirname "$0")" && pwd)"
install_dir="$HOME/.local/bin"
mkdir -p "$install_dir"
install -m 755 "$source_dir/mc-launcher" "$install_dir/mc-launcher"
printf 'Installed to %s/mc-launcher\n' "$install_dir"
printf 'If needed, add it to PATH: export PATH="$HOME/.local/bin:$PATH"\n'
