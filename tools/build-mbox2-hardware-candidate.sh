#!/bin/bash
# Mbox 2 hardware-readiness diagnostics. Not a driver or firmware updater.
set -u
set -o pipefail
umask 077
BUILD_ONLY=0
OUTPUT_DIR=""
while [ "$#" -gt 0 ]; do
  case "$1" in
    --build-only) BUILD_ONLY=1; shift ;;
    --output-dir) [ "$#" -ge 2 ] || { echo "Missing --output-dir path" >&2; exit 2; }; OUTPUT_DIR=$2; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--build-only] [--output-dir PATH]"
      echo "Builds diagnostics; hardware mode reads USB ownership, performs one ordinary device open/close, and queries Core Audio properties only."
      exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 2 ;;
  esac
done
[ "$(uname -s)" = Darwin ] || { echo "Requires macOS." >&2; exit 2; }
command -v clang++ >/dev/null 2>&1 || { echo "clang++ not found." >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd) || exit 2
if [ -z "$OUTPUT_DIR" ]; then
  OUTPUT_DIR="$HOME/Documents/Mbox2/hardware-evidence/$(date -u '+%Y%m%dT%H%M%SZ')"
fi
[ ! -e "$OUTPUT_DIR" ] || { echo "Refusing to overwrite: $OUTPUT_DIR" >&2; exit 2; }
mkdir -p "$OUTPUT_DIR" || exit 2
OUTPUT_DIR=$(cd "$OUTPUT_DIR" && pwd) || exit 2
{
  date -u '+UTC: %Y-%m-%dT%H:%M:%SZ'
  uname -a
  uname -m
  sw_vers
  clang++ --version
  git -C "$ROOT" status --short --branch 2>&1 || true
} > "$OUTPUT_DIR/host-and-source.txt" 2>&1

echo "[1/6] Build USB ownership probe"
if ! clang++ -std=c++17 -Wall -Wextra -Werror -framework IOKit -framework CoreFoundation "$ROOT/tools/mbox2-usb-ownership-probe.cpp" -o "$OUTPUT_DIR/mbox2-usb-ownership-probe" > "$OUTPUT_DIR/build-usb.log" 2>&1; then
  echo "USB build failed; see build-usb.log" >&2; exit 1
fi

echo "[2/6] Build Core Audio inventory"
if ! clang++ -std=c++17 -Wall -Wextra -framework CoreAudio -framework CoreFoundation "$ROOT/tools/mbox2-coreaudio-readonly-inventory.cpp" -o "$OUTPUT_DIR/mbox2-coreaudio-inventory" > "$OUTPUT_DIR/build-coreaudio-inventory.log" 2>&1; then
  echo "Core Audio inventory build failed; see build-coreaudio-inventory.log" >&2; exit 1
fi

echo "[3/6] Build backend gate and run offline classifier tests"
if ! clang++ -std=c++17 -Wall -Wextra -Werror -I"$ROOT/tools" "$ROOT/tools/mbox2-coreaudio-backend-gate.cpp" -framework CoreAudio -framework CoreFoundation -framework AudioToolbox -o "$OUTPUT_DIR/mbox2-coreaudio-backend-gate" > "$OUTPUT_DIR/build-coreaudio-gate.log" 2>&1; then
  echo "Core Audio gate build failed; see build-coreaudio-gate.log" >&2; exit 1
fi
if ! clang++ -std=c++17 -Wall -Wextra -Werror -I"$ROOT/tools" "$ROOT/tests/mbox2_coreaudio_capability_tests.cpp" -o "$OUTPUT_DIR/mbox2-coreaudio-capability-tests" > "$OUTPUT_DIR/build-coreaudio-tests.log" 2>&1; then
  echo "Core Audio tests build failed; see build-coreaudio-tests.log" >&2; exit 1
fi
"$OUTPUT_DIR/mbox2-coreaudio-capability-tests" > "$OUTPUT_DIR/coreaudio-capability-tests.txt" || exit 1

echo "[4/6] Run offline sample-rate request encoding tests (no USB access)"
if ! command -v python3 >/dev/null 2>&1; then
  echo "python3 not found; cannot run offline sample-rate request tests." >&2; exit 1
fi
if ! PYTHONPATH="$ROOT/tools" python3 -m unittest discover -s "$ROOT/tools/tests" -p "test_mbox2_sample_rate_request.py" -v > "$OUTPUT_DIR/sample-rate-request-tests.txt" 2>&1; then
  echo "Offline sample-rate request tests failed; see sample-rate-request-tests.txt" >&2; exit 1
fi

echo "[5/6] Compile-check app-process IOUSBHost isochronous API (no USB access)"
if ! clang++ -std=c++17 -Wall -Wextra -Werror -fobjc-arc -fblocks -x objective-c++ "$ROOT/tools/mbox2-iousbhost-isoch-api-smoke.mm" -framework Foundation -framework IOKit -framework IOUSBHost -o "$OUTPUT_DIR/mbox2-iousbhost-isoch-api-smoke" > "$OUTPUT_DIR/build-iousbhost-isoch-smoke.log" 2>&1; then
  echo "IOUSBHost isoch API compile check failed; see build-iousbhost-isoch-smoke.log" >&2; exit 1
fi

if [ "$BUILD_ONLY" -eq 0 ]; then
  echo "[6/6] Run bounded ownership probe and read-only Core Audio checks"
  set +e
  "$OUTPUT_DIR/mbox2-usb-ownership-probe" > "$OUTPUT_DIR/usb-ownership.txt" 2>&1
  USB_STATUS=$?
  "$OUTPUT_DIR/mbox2-coreaudio-inventory" > "$OUTPUT_DIR/coreaudio-inventory.txt" 2>&1
  CORE_STATUS=$?
  "$OUTPUT_DIR/mbox2-coreaudio-backend-gate" > "$OUTPUT_DIR/coreaudio-backend-gate.txt" 2>&1
  GATE_STATUS=$?
  set -e
  echo "$USB_STATUS" > "$OUTPUT_DIR/usb-ownership.exit-status.txt"
  echo "$CORE_STATUS" > "$OUTPUT_DIR/coreaudio-inventory.exit-status.txt"
  echo "$GATE_STATUS" > "$OUTPUT_DIR/coreaudio-backend-gate.exit-status.txt"
else
  echo "Build-only: no hardware diagnostics run."
fi

(
  cd "$OUTPUT_DIR" || exit 1
  shasum -a 256 * > SHA256SUMS.txt
)
echo "Candidate complete: $OUTPUT_DIR"
echo "Offline capability/identity and sample-rate request tests: passed"
echo "IOUSBHost asynchronous isochronous API surface: compile-checked"
if [ "$BUILD_ONLY" -eq 0 ]; then
  echo "USB probe status: $USB_STATUS; Core Audio inventory: $CORE_STATUS; backend gate: $GATE_STATUS"
  echo "No USB interface was opened; no control request, IOProc, stream start, or device setting change occurred."
fi
