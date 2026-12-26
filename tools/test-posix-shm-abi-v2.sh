#!/bin/bash
set -euo pipefail
if [[ "$(id -u)" -ne 0 ]] && command -v sudo >/dev/null 2>&1 && sudo -n true 2>/dev/null; then
    exec sudo -n bash "$0" "$@"
fi
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
clang -std=c11 -Wall -Wextra -Werror -I "$ROOT/protocol/include" \
    "$ROOT/tools/posix-shm-abi-v2-test.c" -o "$TMP/posix-shm-abi-v2-test"
"$TMP/posix-shm-abi-v2-test"
