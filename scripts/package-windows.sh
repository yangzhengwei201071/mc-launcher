#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
dist="$root/dist"
platform="${1:?Usage: package-windows.sh <platform>}"
mingw_prefix="${MINGW_PREFIX:-/mingw64}"
mkdir -p "$dist"
stage="$(mktemp -d)"

cp "$root/mc-launcher.exe" "$stage/"
declare -A copied=()
queue=("$root/mc-launcher.exe")

while ((${#queue[@]})); do
    current="${queue[0]}"
    queue=("${queue[@]:1}")
    while IFS= read -r dll; do
        dll="${dll,,}"
        dependency="$mingw_prefix/bin/$dll"
        if [[ -f "$dependency" && -z "${copied[$dll]+present}" ]]; then
            copied["$dll"]=1
            cp "$dependency" "$stage/"
            queue+=("$dependency")
        fi
    done < <(objdump -p "$current" |
        sed -n 's/^[[:space:]]*DLL Name: //p')
done

cat > "$stage/README.txt" <<'EOF'
MC Launcher for Windows (portable)

Keep all DLL files beside mc-launcher.exe, then run mc-launcher.exe HELP
from a terminal. The executable is unsigned; Windows SmartScreen may show
a warning.
EOF

PATH="$mingw_prefix/bin:/usr/bin" "$stage/mc-launcher.exe" HELP >/dev/null
(
    cd "$stage"
    zip -qr "$dist/mc-launcher-$platform.zip" .
)
