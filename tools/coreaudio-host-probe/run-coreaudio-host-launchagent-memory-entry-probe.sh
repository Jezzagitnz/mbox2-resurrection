#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
UID_VALUE="$(id -u)"
DOMAIN="gui/$UID_VALUE"
LABEL="org.mbox2resurrection.CoreAudioMemoryEntryProbe"
SERVICE="$TMP/launchagent-memory-entry-service"
UNTRUSTED_CLIENT="$TMP/launchagent-memory-entry-untrusted-client"
SERVICE_PLIST="$TMP/$LABEL.plist"
SERVICE_LOG="$TMP/service.log"
BUNDLE="$TMP/Mbox2HostProbe.driver"
INSTALL_DIR="/Library/Audio/Plug-Ins/HAL"
INSTALLED="$INSTALL_DIR/Mbox2HostProbe.driver"
BOOTSTRAPPED=0

cleanup() {
    if [[ "$BOOTSTRAPPED" -eq 1 ]]; then
        launchctl bootout "$DOMAIN" "$SERVICE_PLIST" >/dev/null 2>&1 || true
    fi
    sudo rm -rf "$INSTALLED" 2>/dev/null || true
    sudo killall coreaudiod 2>/dev/null || true
    rm -rf "$TMP"
}
trap cleanup EXIT

launchctl print "$DOMAIN" >/dev/null
clang -std=c11 -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/coreaudio-host-probe/launchagent-memory-entry-service.c" \
    -o "$SERVICE"
clang -std=c11 -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/coreaudio-host-probe/launchagent-memory-entry-untrusted-client.c" \
    -o "$UNTRUSTED_CLIENT"

cat > "$SERVICE_PLIST" <<PLIST_EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key><string>$LABEL</string>
  <key>ProgramArguments</key><array><string>$SERVICE</string></array>
  <key>MachServices</key><dict><key>$LABEL</key><true/></dict>
  <key>StandardOutPath</key><string>$SERVICE_LOG</string>
  <key>StandardErrorPath</key><string>$SERVICE_LOG</string>
</dict>
</plist>
PLIST_EOF

plutil -lint "$SERVICE_PLIST"
launchctl bootstrap "$DOMAIN" "$SERVICE_PLIST"
BOOTSTRAPPED=1
launchctl kickstart "$DOMAIN/$LABEL"
echo "----- LaunchAgent bootstrap-domain record ($DOMAIN/$LABEL) -----"
launchctl print "$DOMAIN/$LABEL" 2>&1 || true
echo "----- System CoreAudio launchd records (read-only) -----"
launchctl print system/com.apple.audio.coreaudiod 2>&1 | head -n 100 || true
"$UNTRUSTED_CLIENT"

mkdir -p "$BUNDLE/Contents/MacOS"
cp "$ROOT/tools/coreaudio-host-probe/Info.plist" "$BUNDLE/Contents/Info.plist"
clang -std=c11 -O1 -fPIC -fblocks -bundle -Wl,-undefined,dynamic_lookup \
  "$ROOT/tools/coreaudio-host-probe/NullAudio.c" \
  -framework CoreAudio -framework CoreFoundation -framework IOKit \
  -o "$BUNDLE/Contents/MacOS/Mbox2HostProbe"
codesign --force --sign - --timestamp=none "$BUNDLE"
codesign --verify --deep --strict "$BUNDLE"

sudo mkdir -p "$INSTALL_DIR"
sudo rm -rf "$INSTALLED"
sudo cp -R "$BUNDLE" "$INSTALLED"
sudo killall coreaudiod 2>/dev/null || true
sleep 3
system_profiler SPAudioDataType > "$TMP/audio-inventory.txt" 2>&1 || true

for attempt in $(seq 1 40); do
    if [[ -f "$SERVICE_LOG" ]] && grep -q "result=PASS" "$SERVICE_LOG"; then
        break
    fi
    sleep 0.5
done

echo "----- Audio inventory -----"
cat "$TMP/audio-inventory.txt"
echo "----- LaunchAgent / host log -----"
if [[ -f "$SERVICE_LOG" ]]; then cat "$SERVICE_LOG"; else echo "service log missing"; fi

if [[ ! -f "$SERVICE_LOG" ]] || ! grep -q "result=PASS" "$SERVICE_LOG"; then
    echo "FAIL: CoreAudio host did not connect to the per-user LaunchAgent and map its memory entry."
    echo "----- Broad CoreAudio/XPC unified log -----"
    log show --last 5m --style compact --predicate '(process == "coreaudiod") OR (process CONTAINS[c] "Core-Audio") OR (eventMessage CONTAINS[c] "Mbox2HostProbe") OR (eventMessage CONTAINS[c] "CoreAudioMemoryEntryProbe")' 2>/dev/null | tail -n 240 || true
    echo "----- Driver service processes -----"
    ps -axo pid,ppid,uid,gid,comm | grep -E 'coreaudiod|Core-Audio-Driver-Service' | grep -v grep || true
    exit 1
fi

echo "PASS: CoreAudio host connected to the per-user LaunchAgent and mapped the engine-created Mach memory entry."
