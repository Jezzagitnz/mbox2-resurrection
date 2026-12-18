#!/bin/bash
# Read-only static collection for the original Digidesign Mbox 2 kext.
# Does NOT load, execute, patch, or communicate with USB hardware.
# Output may contain proprietary disassembly: keep OUTDIR private.

set -u

BIN="${1:-/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2}"
OUTDIR="${2:-$HOME/Desktop/mbox2-original-driver-static-$(date +%Y%m%d-%H%M%S)}"

if [ ! -f "$BIN" ]; then
    echo "ERROR: binary not found: $BIN" >&2
    exit 2
fi

mkdir -p "$OUTDIR" || exit 2
OUTDIR="$(cd "$OUTDIR" && pwd)" || exit 2

echo "Binary: $BIN"
echo "Output: $OUTDIR"
echo "This is static file inspection only; no USB operations will be performed."

{
    echo "===== COLLECTION METADATA ====="
    date
    sw_vers
    echo
    echo "===== BINARY IDENTITY ====="
    ls -l "$BIN"
    file "$BIN"
    shasum -a 256 "$BIN"
    echo
    echo "===== MACH-O HEADER ====="
    otool -arch x86_64 -hv "$BIN"
    echo
    echo "===== LOAD COMMANDS / SEGMENT MAP ====="
    otool -arch x86_64 -l "$BIN"
} > "$OUTDIR/00-identity-and-layout.txt" 2>&1

nm -arch x86_64 -nm "$BIN" 2>&1 | c++filt > "$OUTDIR/01-symbols-demangled.txt"
strings -a -t x "$BIN" > "$OUTDIR/02-strings-offsets.txt"
otool -arch x86_64 -tvV "$BIN" > "$OUTDIR/03-full-disassembly.txt" 2>&1
otool -arch x86_64 -s __TEXT __const "$BIN" > "$OUTDIR/04-text-const-section.txt" 2>&1

# Some toolchains place constants in other sections. Capture section maps first;
# these additional dumps are best-effort and may legitimately be absent.
otool -arch x86_64 -s __DATA __const "$BIN" > "$OUTDIR/05-data-const-section.txt" 2>&1

{
    echo "===== SYMBOL / FUNCTION HITS ====="
    grep -niE 'ReacquireInterfaces|GetAlternateSettingInfo|CreateAudioInterface|CreateAudioInterfaceServices|FirmwareHandshake|CreateAudioEngines|UsbRematchInterface|UsbSetConfiguration|UsbResetDevice|UsbReEnumerateDevice|performPowerStateChange|performStop|AdaptiveRead|AdaptiveWrite|AsyncRead|AsyncWrite|RayEngine|RayDevice' "$OUTDIR/01-symbols-demangled.txt" || true
    echo
    echo "===== DISASSEMBLY ADDRESS / FUNCTION HITS ====="
    grep -niE '1dab0|1dae0|1db30|7dc4|45b2|7b08|4d18|4da4|4fc6|505c|506e|5118|51b2|526e|5290|ReacquireInterfaces|GetAlternateSettingInfo|CreateAudioInterface|CreateAudioInterfaceServices|FirmwareHandshake|CreateAudioEngines|UsbRematchInterface|UsbSetConfiguration|UsbResetDevice|UsbReEnumerateDevice|performPowerStateChange|performStop|AdaptiveRead|AdaptiveWrite|AsyncRead|AsyncWrite' "$OUTDIR/03-full-disassembly.txt" || true
    echo
    echo "===== RELEVANT STRINGS ====="
    grep -niE 'LatencyProfiler|AdaptiveRead|AdaptiveWrite|AsyncRead|AsyncWrite|Reacquire|Alternate|SampleRate|Clock|Feedback|Ray' "$OUTDIR/02-strings-offsets.txt" || true
} > "$OUTDIR/06-targeted-index.txt" 2>&1

# Keep focused lifecycle windows in the private packet. The windows deliberately
# include surrounding instructions so callers/branches can be checked later.
{
    echo "===== DEVICE LIFECYCLE TARGET WINDOWS ====="
    for address in 0000000000004d18 0000000000004da4 0000000000004fc6 \
                   000000000000505c 000000000000506e 0000000000005118 \
                   00000000000051b2 000000000000526e 0000000000005290; do
        echo
        echo "----- $address (up to 200 instruction lines; verify function boundary) -----"
        grep -n -A200 "^$address" "$OUTDIR/03-full-disassembly.txt" || true
    done
} > "$OUTDIR/07-device-lifecycle-targets.txt" 2>&1

# The companion boot extension is inventoried separately. Its name does not
# establish its role; this only collects metadata and static-analysis artifacts.
BOOT_BUNDLE="${3:-/System/Library/Extensions/DigidesignMbox2Boot.kext}"
BOOT_BIN="$BOOT_BUNDLE/Contents/MacOS/DigidesignMbox2Boot"
BOOT_PLIST="$BOOT_BUNDLE/Contents/Info.plist"
BOOT_OUT="$OUTDIR/companion-boot-kext"

if [ -f "$BOOT_BIN" ]; then
    mkdir -p "$BOOT_OUT"
    {
        echo "===== COMPANION BOOT KEXT IDENTITY ====="
        echo "Bundle: $BOOT_BUNDLE"
        ls -l "$BOOT_BIN"
        file "$BOOT_BIN"
        shasum -a 256 "$BOOT_BIN"
        echo
        echo "===== MACH-O ARCHITECTURES ====="
        lipo -info "$BOOT_BIN" 2>&1 || true
        echo
        echo "===== LOAD COMMANDS / SEGMENT MAP ====="
        otool -l "$BOOT_BIN" 2>&1 || true
        echo
        echo "===== INFO.PLIST ====="
        if [ -f "$BOOT_PLIST" ]; then
            /usr/libexec/PlistBuddy -c "Print" "$BOOT_PLIST" 2>&1 || true
        else
            echo "Info.plist not found: $BOOT_PLIST"
        fi
    } > "$BOOT_OUT/00-identity-and-personalities.txt" 2>&1

    nm -nm "$BOOT_BIN" 2>&1 | c++filt > "$BOOT_OUT/01-symbols-demangled.txt"
    strings -a -t x "$BOOT_BIN" > "$BOOT_OUT/02-strings-offsets.txt"
    otool -tvV "$BOOT_BIN" > "$BOOT_OUT/03-full-disassembly.txt" 2>&1

    {
        echo "===== BOOT-KEXT TARGETED INDEX ====="
        grep -niE 'USB|Mbox|Digidesign|firmware|boot|DFU|EEPROM|IOUSB|IOService|start|stop|probe|match|request|control|device' "$BOOT_OUT/01-symbols-demangled.txt" || true
        echo
        echo "===== STRINGS ====="
        grep -niE 'USB|Mbox|Digidesign|firmware|boot|DFU|EEPROM|IOUSB|request|control|device|vendor|product' "$BOOT_OUT/02-strings-offsets.txt" || true
        echo
        echo "===== DISASSEMBLY TARGETED INDEX ====="
        grep -niE 'IOUSB|USBDevice|USBInterface|Firmware|Boot|DFU|EEPROM|Control|DeviceRequest|start|stop|probe|match' "$BOOT_OUT/03-full-disassembly.txt" || true
    } > "$BOOT_OUT/04-targeted-index.txt" 2>&1

    cat > "$BOOT_OUT/README-PRIVATE.txt" <<EOF_BOOT
Companion DigidesignMbox2Boot.kext static-analysis collection
Bundle: $BOOT_BUNDLE
Binary: $BOOT_BIN
Generated: $(date)
This is read-only file inspection. The binary was not loaded, executed, modified,
or used to communicate with USB hardware. Keep all outputs private: strings and
disassembly may contain proprietary material. Do not upload the binary or raw
disassembly to a public repository.
EOF_BOOT
    echo "Companion boot-kext static collection: $BOOT_OUT"
else
    echo "Companion boot kext not found; skipped: $BOOT_BIN"
fi

cat > "$OUTDIR/README-PRIVATE.txt" <<EOF
Original Mbox 2 driver static-analysis collection
Binary: $BIN
Generated: $(date)
All disassembly and section dumps are potentially proprietary. Keep private.
Do not upload the original binary or raw disassembly to a public repository.
Share only short, reviewed findings or carefully selected excerpts.
No binary was executed, loaded, patched, or sent USB commands.
EOF

echo
echo "Collection complete."
echo "Private output directory: $OUTDIR"
echo "Start with 00-identity-and-layout.txt, 06-targeted-index.txt and 07-device-lifecycle-targets.txt. If present, inspect companion-boot-kext/ separately."
echo "Do not upload the raw disassembly or constant-section dumps publicly."
