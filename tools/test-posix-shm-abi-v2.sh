#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
clang -std=c11 -Wall -Wextra -Werror -I "$ROOT/protocol/include" \
    "$ROOT/tools/posix-shm-abi-v2-test.c" -o "$TMP/posix-shm-abi-v2-test"
"$TMP/posix-shm-abi-v2-test"
