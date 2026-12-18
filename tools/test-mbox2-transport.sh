#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/mbox2-transport-test.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
CXX="${CXX:-clang++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror \
  -I"$ROOT/Mbox2Transport/include" \
  "$ROOT/Mbox2Transport/tests/transport_contract_test.cpp" \
  -o "$TMP/transport_contract_test"
"$TMP/transport_contract_test"
