#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
RUN_TAG="${GITHUB_RUN_ID:-$$}"
SHM_NAME="/mbox2_host_probe_${RUN_TAG}"
BUILD_DIR="$(mktemp -d)"
BUNDLE="$BUILD_DIR/Mbox2HostProbe.driver"
INSTALL_DIR="/Library/Audio/Plug-Ins/HAL"
INSTALLED="$INSTALL_DIR/Mbox2HostProbe.driver"
HELPER_PID=""
cleanup() {
    if [[ -n "$HELPER_PID" ]]; then
        wait "$HELPER_PID" 2>/dev/null || true
    fi
    sudo rm -rf "$INSTALLED" 2>/dev/null || true
    sudo killall coreaudiod 2>/dev/null || true
    rm -rf "$BUILD_DIR"
}
trap cleanup EXIT

clang -std=c11 -Wall -Wextra -Werror \
  "-DMBOX2_HOST_PROBE_SHM_NAME=\"$SHM_NAME\"" \
  "$ROOT/tools/coreaudio-host-probe/engine-shm-probe.c" \
  -o "$BUILD_DIR/engine-shm-probe"

mkdir -p "$BUNDLE/Contents/MacOS"
cp "$ROOT/tools/coreaudio-host-probe/Info.plist" "$BUNDLE/Contents/Info.plist"
clang -std=c11 -O1 -fPIC -bundle -Wl,-undefined,dynamic_lookup \
  "-DMBOX2_HOST_PROBE_SHM_NAME=\"$SHM_NAME\"" \
  "$ROOT/tools/coreaudio-host-probe/NullAudio.c" \
  -framework CoreAudio -framework CoreFoundation \
  -o "$BUNDLE/Contents/MacOS/Mbox2HostProbe"
codesign --force --sign - --timestamp=none "$BUNDLE"
codesign --verify --deep --strict "$BUNDLE"

"$BUILD_DIR/engine-shm-probe" > "$BUILD_DIR/engine.log" 2>&1 &
HELPER_PID=$!
sleep 2
sudo mkdir -p "$INSTALL_DIR"
sudo rm -rf "$INSTALLED"
sudo cp -R "$BUNDLE" "$INSTALLED"
sudo killall coreaudiod 2>/dev/null || true
sleep 3
system_profiler SPAudioDataType > "$BUILD_DIR/audio-inventory.txt" 2>&1 || true
cat "$BUILD_DIR/audio-inventory.txt"
set +e
wait "$HELPER_PID"
RESULT=$?
set -e
HELPER_PID=""
cat "$BUILD_DIR/engine.log"
if [[ "$RESULT" -ne 0 ]]; then
    echo "FAIL: real CoreAudio host did not attach to the engine-created POSIX shm region."
    log show --last 3m --style compact --predicate 'process == "coreaudiod" OR process == "com.apple.audio.Core-Audio-Driver-Service"' 2>/dev/null | tail -n 120 || true
    exit "$RESULT"
fi
echo "PASS: the real CoreAudio host opened, mapped and wrote the engine-created POSIX shm region."
