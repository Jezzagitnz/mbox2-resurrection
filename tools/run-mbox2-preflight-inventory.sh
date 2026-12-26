#!/bin/bash
# Mbox 2 preflight evidence capture.
# Builds/runs only existing read-only IORegistry and CoreAudio inventories.
set -euo pipefail
umask 077

if [ "$(uname -s)" != "Darwin" ]; then
  echo "ERROR: this test must run on macOS." >&2
  exit 2
fi
if [ "$(id -u)" -eq 0 ]; then
  echo "ERROR: run as the normal logged-in user, not root." >&2
  exit 2
fi
command -v clang++ >/dev/null 2>&1 || { echo "ERROR: clang++ not found." >&2; exit 2; }

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAMP="$(date '+%Y%m%d-%H%M%S')"
OUT="${HOME}/Documents/Mbox2/hardware-evidence/preflight-${STAMP}"
mkdir -p "$(dirname "$OUT")"
mkdir "$OUT"

{
  echo "MBOX 2 PREFLIGHT — READ-ONLY INVENTORY"
  echo "Local time: $(date '+%Y-%m-%d %H:%M:%S %Z')"
  echo "UTC time: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
  echo
  echo "===== HOST ====="
  sw_vers
  uname -a
  uname -m
  echo
  echo "===== SOURCE ====="
  git -C "$ROOT" rev-parse --show-toplevel 2>&1 || true
  git -C "$ROOT" rev-parse HEAD 2>&1 || true
  git -C "$ROOT" status --short --branch 2>&1 || true
  echo
  echo "===== COMPILER ====="
  clang++ --version
} > "$OUT/host-and-source.txt" 2>&1

echo "[1/4] Building read-only IORegistry ownership inventory..."
clang++ -std=c++17 -Wall -Wextra -Werror \
  -framework IOKit -framework CoreFoundation \
  "$ROOT/tools/mbox2-usb-ownership-inventory.cpp" \
  -o "$OUT/mbox2-usb-ownership-inventory" \
  > "$OUT/build-usb-inventory.log" 2>&1

echo "[2/4] Building read-only CoreAudio inventory..."
clang++ -std=c++17 -Wall -Wextra \
  -framework CoreAudio -framework CoreFoundation \
  "$ROOT/tools/mbox2-coreaudio-readonly-inventory.cpp" \
  -o "$OUT/mbox2-coreaudio-inventory" \
  > "$OUT/build-coreaudio-inventory.log" 2>&1

echo "[3/4] Running read-only IORegistry ownership inventory..."
"$OUT/mbox2-usb-ownership-inventory" \
  > "$OUT/usb-ownership-read-only.txt" 2>&1

echo "[4/4] Running read-only CoreAudio inventory..."
"$OUT/mbox2-coreaudio-inventory" \
  > "$OUT/coreaudio-inventory.txt" 2>&1

{
  echo "Both inventories completed."
  echo "No USB device/interface open was attempted."
  echo "No USB request, configuration/alternate-setting change, reset, IOProc, or audio start was performed."
  echo "The cooperative ordinary-open test is a separate, explicit action in the Mbox 2 Control app."
} > "$OUT/RESULT.txt"

(
  cd "$OUT"
  shasum -a 256 host-and-source.txt usb-ownership-read-only.txt coreaudio-inventory.txt RESULT.txt > SHA256SUMS.txt
)

echo
echo "PREFLIGHT COMPLETE"
echo "Evidence folder: $OUT"
echo "Review these files:"
echo "  $OUT/usb-ownership-read-only.txt"
echo "  $OUT/coreaudio-inventory.txt"
echo "  $OUT/host-and-source.txt"
echo
echo "This script performed read-only IORegistry/CoreAudio property queries only."
