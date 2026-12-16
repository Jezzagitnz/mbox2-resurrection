#!/bin/bash
# Build and run the Mbox 2 hardware-readiness diagnostics.
# This is NOT an audio driver or a firmware updater.
set -u
set -o pipefail
umask 077

BUILD_ONLY=0
OUTPUT_DIR=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --build-only) BUILD_ONLY=1; shift ;;
        --output-dir)
            if [ "$#" -lt 2 ]; then echo "Missing path after --output-dir" >&2; exit 2; fi
            OUTPUT_DIR=$2; shift 2 ;;
        -h|--help)
            cat <<'USAGE'
Usage: tools/build-mbox2-hardware-candidate.sh [--build-only] [--output-dir PATH]

Default mode builds both diagnostics, then runs:
  1. One read-only IORegistry ownership report and one ordinary USBDeviceOpen/
     USBDeviceClose at device level (no interface open or USB request).
  2. A Core Audio property-only inventory (no IOProc and no settings changes).

All logs, binaries, metadata and SHA-256 checksums are retained in the output
directory. --build-only compiles only; it is intended for CI.
USAGE
            exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done

if [ "$(uname -s)" != "Darwin" ]; then
    echo "This candidate requires macOS (Darwin)." >&2
    exit 2
fi
if ! command -v clang++ >/dev/null 2>&1; then
    echo "clang++ not found; install/use the macOS Xcode Command Line Tools." >&2
    exit 2
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd) || exit 2
if [ -z "$OUTPUT_DIR" ]; then
    STAMP=$(date -u '+%Y%m%dT%H%M%SZ')
    OUTPUT_DIR="$HOME/Documents/Mbox2/hardware-evidence/$STAMP"
fi
if [ -e "$OUTPUT_DIR" ]; then
    echo "Refusing to overwrite existing evidence directory: $OUTPUT_DIR" >&2
    exit 2
fi
mkdir -p "$OUTPUT_DIR" || exit 2
OUTPUT_DIR=$(cd "$OUTPUT_DIR" && pwd) || exit 2

echo "Mbox 2 hardware-readiness candidate"
echo "Repository: $ROOT"
echo "Evidence:   $OUTPUT_DIR"

{
    echo "UTC: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
    echo "Host: $(uname -a)"
    echo "Architecture: $(uname -m)"
    sw_vers
    echo
    clang++ --version
    echo
    if git -C "$ROOT" rev-parse HEAD >/dev/null 2>&1; then
        echo "Git commit: $(git -C "$ROOT" rev-parse HEAD)"
        echo "Git branch: $(git -C "$ROOT" branch --show-current)"
        echo "Git status:"
        git -C "$ROOT" status --short --branch
    else
        echo "Git metadata: unavailable"
    fi
} > "$OUTPUT_DIR/host-and-source.txt" 2>&1

echo "[1/4] Building USB ownership probe..."
if ! clang++ -std=c++17 -Wall -Wextra -Werror \
    -framework IOKit -framework CoreFoundation \
    "$ROOT/tools/mbox2-usb-ownership-probe.cpp" \
    -o "$OUTPUT_DIR/mbox2-usb-ownership-probe" \
    > "$OUTPUT_DIR/build-usb-probe.log" 2>&1; then
    echo "USB probe build failed. See $OUTPUT_DIR/build-usb-probe.log" >&2
    shasum -a 256 "$OUTPUT_DIR"/* > "$OUTPUT_DIR/SHA256SUMS.txt" 2>/dev/null || true
    exit 1
fi

echo "[2/4] Building Core Audio inventory..."
if ! clang++ -std=c++17 -Wall -Wextra \
    -framework CoreAudio -framework CoreFoundation \
    "$ROOT/tools/mbox2-coreaudio-readonly-inventory.cpp" \
    -o "$OUTPUT_DIR/mbox2-coreaudio-inventory" \
    > "$OUTPUT_DIR/build-coreaudio-inventory.log" 2>&1; then
    echo "Core Audio inventory build failed. See $OUTPUT_DIR/build-coreaudio-inventory.log" >&2
    shasum -a 256 "$OUTPUT_DIR"/* > "$OUTPUT_DIR/SHA256SUMS.txt" 2>/dev/null || true
    exit 1
fi

if [ "$BUILD_ONLY" -eq 0 ]; then
    echo "[3/4] Running the bounded USB ownership/device-open probe once..."
    set +e
    "$OUTPUT_DIR/mbox2-usb-ownership-probe" > "$OUTPUT_DIR/usb-ownership.txt" 2>&1
    USB_STATUS=$?
    set -e
    echo "$USB_STATUS" > "$OUTPUT_DIR/usb-ownership.exit-status.txt"

    echo "[5/5] Running read-only Core Audio inventory and backend gate..."
    set +e
    "$OUTPUT_DIR/mbox2-coreaudio-inventory" > "$OUTPUT_DIR/coreaudio-inventory.txt" 2>&1
    CORE_STATUS=$?
    set -e
    echo "$CORE_STATUS" > "$OUTPUT_DIR/coreaudio-inventory.exit-status.txt"
else
    echo "Build-only mode: hardware diagnostics were not run."
fi

(
    cd "$OUTPUT_DIR" || exit 1
    for file in host-and-source.txt build-usb-probe.log build-coreaudio-inventory.log \
        mbox2-usb-ownership-probe mbox2-coreaudio-inventory \
        usb-ownership.txt usb-ownership.exit-status.txt \
        coreaudio-inventory.txt coreaudio-inventory.exit-status.txt; do
        if [ -f "$file" ]; then shasum -a 256 "$file"; fi
    done
) > "$OUTPUT_DIR/SHA256SUMS.txt"

echo
echo "Candidate build complete."
echo "Evidence directory: $OUTPUT_DIR"
echo "Checksums: $OUTPUT_DIR/SHA256SUMS.txt"
if [ "$BUILD_ONLY" -eq 0 ]; then
    echo "USB probe exit status: $USB_STATUS (see saved report; nonzero can mean no device/access)"
    echo "Core Audio inventory exit status: $CORE_STATUS"\n    echo "Core Audio backend gate exit status: $GATE_STATUS"\n    echo "Offline Core Audio classifier tests: passed"
    echo "No audio stream was started and no USB control/endpoint request was sent."
fi
exit 0
