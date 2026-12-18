#!/bin/bash
# Build-only validation of the pinned upstream MboxDIY AudioServerPlugIn.
# This script NEVER installs, loads, unloads, or runs the plug-in.
# It does not compile or run the upstream root helper or USB probe.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
UPSTREAM="$ROOT/third_party/mbox2-macos-driver"
EXPECTED_COMMIT="0d34c7b883e0ecb6caa07e8a72902b5866c594e4"

if [[ ! -f "$UPSTREAM/MboxDIY.c" || ! -f "$UPSTREAM/Info.plist" ]]; then
  echo "ERROR: MboxDIY submodule is not initialised."
  echo "Run: git submodule update --init --recursive"
  exit 2
fi

ACTUAL_COMMIT="$(git -C "$UPSTREAM" rev-parse HEAD)"
if [[ "$ACTUAL_COMMIT" != "$EXPECTED_COMMIT" ]]; then
  echo "ERROR: unexpected MboxDIY revision: $ACTUAL_COMMIT"
  echo "Expected pinned revision: $EXPECTED_COMMIT"
  exit 2
fi

for tool in xcrun clang codesign plutil lipo; do
  command -v "$tool" >/dev/null 2>&1 || {
    echo "ERROR: required Apple build tool not found: $tool"
    exit 2
  }
done

SDK="$(xcrun --sdk macosx --show-sdk-path)"
OUT="${1:-${TMPDIR:-/tmp}/mboxdiy-validation-$(date +%Y%m%d-%H%M%S)}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
BUNDLE="$OUT/MboxDIY.driver"
CONTENTS="$BUNDLE/Contents"
MACOS="$CONTENTS/MacOS"
mkdir -p "$MACOS"
cp "$UPSTREAM/Info.plist" "$CONTENTS/Info.plist"

echo "== Pinned source"
echo "Commit: $ACTUAL_COMMIT"
echo "SDK: $SDK"
echo "Output: $OUT"
echo
echo "== Validate bundle metadata"
plutil -lint "$CONTENTS/Info.plist"
/usr/libexec/PlistBuddy -c "Print CFBundleIdentifier" "$CONTENTS/Info.plist"
/usr/libexec/PlistBuddy -c "Print CFBundleExecutable" "$CONTENTS/Info.plist"
/usr/libexec/PlistBuddy -c "Print CFPlugInFactories" "$CONTENTS/Info.plist"

echo
echo "== Compile original MboxDIY.c for Apple Silicon"
xcrun --sdk macosx clang -isysroot "$SDK" -O2 -Wall -Wextra \
  -bundle -arch arm64 -mmacosx-version-min=11.0 \
  -o "$MACOS/MboxDIY" "$UPSTREAM/MboxDIY.c" \
  -framework CoreAudio -framework CoreFoundation -framework IOKit

echo
echo "== Sign locally for structural validation only"
codesign --force --deep --sign - "$BUNDLE"
codesign --verify --deep --strict --verbose=2 "$BUNDLE"

echo
echo
echo "== Build upstream HAL capture recorder (not run)"
xcrun --sdk macosx clang -isysroot "$SDK" -O2 -Wall \
  -arch arm64 -mmacosx-version-min=11.0 \
  -o "$OUT/mboxdiy-halrec" "$UPSTREAM/tools/halrec.c" \
  -framework CoreAudio -framework CoreFoundation -lm

echo
echo "== Build read-only Core Audio inspector"
xcrun --sdk macosx clang -isysroot "$SDK" -O2 -Wall \
  -arch arm64 -mmacosx-version-min=11.0 \
  -o "$OUT/mboxdiy-hal-inspect" "$ROOT/tools/mboxdiy-validation/hal-inspect.c" \
  -framework CoreAudio -framework CoreFoundation

echo
echo "== Build explicit low-level playback test (not run)"
xcrun --sdk macosx clang -isysroot "$SDK" -O2 -Wall \
  -arch arm64 -mmacosx-version-min=11.0 \
  -o "$OUT/mboxdiy-hal-play-tone" "$ROOT/tools/mboxdiy-validation/hal-play-tone.c" \
  -framework CoreAudio -framework CoreFoundation -lm

echo "== Inspect built product (not loaded or installed)"
file "$MACOS/MboxDIY"
lipo -info "$MACOS/MboxDIY"
shasum -a 256 "$MACOS/MboxDIY"
ditto -c -k --sequesterRsrc --keepParent "$BUNDLE" "$OUT/MboxDIY.driver.zip"
file "$OUT/mboxdiy-halrec" "$OUT/mboxdiy-hal-inspect" "$OUT/mboxdiy-hal-play-tone"

echo
echo "PASS: upstream plug-in source compiled and bundle metadata/signature validated."
echo "IMPORTANT: this does not prove USB startup, LED illumination, or audio streaming."
echo "No helper, USB probe, installer, launch daemon, or hardware operation was run."
echo "Artifacts: $OUT/MboxDIY.driver.zip and the three HAL test utilities"
