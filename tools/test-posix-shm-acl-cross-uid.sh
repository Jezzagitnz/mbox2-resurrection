#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [[ "$(id -u)" -ne 0 ]]; then
    if command -v sudo >/dev/null 2>&1 && sudo -n true 2>/dev/null; then
        exec sudo -n env SUDO_UID="$(id -u)" SUDO_GID="$(id -g)" bash "$0" "$@"
    fi
    echo "SKIP: non-interactive sudo is unavailable; no permission probe was run."
    exit 0
fi
BIN="$(mktemp)"
trap 'rm -f "$BIN"' EXIT
clang -std=c11 -Wall -Wextra -Werror "$ROOT/tools/posix-shm-acl-cross-uid-probe.c" -o "$BIN"
SUDO_UID="${SUDO_UID:-}" SUDO_GID="${SUDO_GID:-}" "$BIN"
