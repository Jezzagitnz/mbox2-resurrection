#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
UID_VALUE="$(id -u)"
DOMAIN="gui/$UID_VALUE"
LABEL="org.mbox2resurrection.CoreAudioMemoryEntryProbe"
SERVICE="$TMP/launchagent-memory-entry-service"
UNTRUSTED_CLIENT="$TMP/launchagent-memory-entry-untrusted-client"
UNTRUSTED_SOCKET_CLIENT="$TMP/launchagent-memory-entry-untrusted-socket-client"
SERVICE_PLIST="$TMP/$LABEL.plist"
SERVICE_LOG="$TMP/service.log"
TRACE_LOG="/tmp/mbox2-hostprobe-xpc-trace.log"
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
    rm -f "$TRACE_LOG" /tmp/mbox2-hostprobe-unix.sock
    rm -rf "$TMP"
}
trap cleanup EXIT

launchctl print "$DOMAIN" >/dev/null
clang -std=c11 -D_DARWIN_C_SOURCE -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/coreaudio-host-probe/launchagent-memory-entry-service.c" \
    -framework Security -framework CoreFoundation \
    -o "$SERVICE"
clang -std=c11 -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/coreaudio-host-probe/launchagent-memory-entry-untrusted-client.c" \
    -o "$UNTRUSTED_CLIENT"

clang -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
    "$ROOT/tools/coreaudio-host-probe/launchagent-memory-entry-untrusted-socket-client.c" \
    -o "$UNTRUSTED_SOCKET_CLIENT"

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

for attempt in $(seq 1 20); do
    if [[ -f "$SERVICE_LOG" ]] && grep -q "UNIX_SOCKET_READY" "$SERVICE_LOG"; then break; fi
    sleep 0.25
done
if [[ ! -f "$SERVICE_LOG" ]] || ! grep -q "UNIX_SOCKET_READY" "$SERVICE_LOG"; then
    echo "FAIL: LaunchAgent Unix-domain socket listener did not become ready."
    cat "$SERVICE_LOG" 2>/dev/null || true
    exit 1
fi

# Run a same-UID negative client as _coreaudiod. The UID gate must pass so this
# specifically exercises the audit-token code-signing requirement, not just UID.
if ! id _coreaudiod >/dev/null 2>&1; then
    echo "FAIL: expected _coreaudiod account is unavailable for same-UID negative test."
    exit 1
fi
sudo -u _coreaudiod "$UNTRUSTED_SOCKET_CLIENT"

mkdir -p "$BUNDLE/Contents/MacOS"
: > "$TRACE_LOG"
chmod 0666 "$TRACE_LOG"
cp "$ROOT/tools/coreaudio-host-probe/Info.plist" "$BUNDLE/Contents/Info.plist"
clang -std=c11 -D_DARWIN_C_SOURCE -O1 -fPIC -fblocks -bundle -Wl,-undefined,dynamic_lookup \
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
echo "----- Plug-in durable host-side trace -----"
if [[ -f "$TRACE_LOG" ]]; then cat "$TRACE_LOG"; else echo "plug-in trace file missing"; fi
echo "----- LaunchAgent / host log -----"
if [[ -f "$SERVICE_LOG" ]]; then cat "$SERVICE_LOG"; else echo "service log missing"; fi

if [[ ! -f "$SERVICE_LOG" ]] || ! grep -q "result=PASS" "$SERVICE_LOG"; then
    if [[ ! -s "$TRACE_LOG" ]]; then
        echo "FAIL: no durable plug-in trace; initialization and XPC lookup remain unobserved."
    elif ! grep -q "phase=initialize-entered" "$TRACE_LOG"; then
        echo "FAIL: trace exists but AudioServerPlugIn Initialize was not reached."
    elif ! grep -q "phase=xpc-create-begin" "$TRACE_LOG"; then
        echo "FAIL: plug-in initialized but named-service XPC creation was not reached."
    elif ! grep -q "phase=xpc-connection-resumed" "$TRACE_LOG"; then
        echo "FAIL: plug-in reached XPC creation but did not resume the named-service connection."
    else
        echo "FAIL: plug-in reached XPC; inspect durable trace for event, reply, or timeout details."
    fi
    echo "----- Broad CoreAudio/XPC unified log -----"
    log show --last 5m --style compact --predicate '(process == "coreaudiod") OR (process CONTAINS[c] "Core-Audio") OR (eventMessage CONTAINS[c] "Mbox2HostProbe") OR (eventMessage CONTAINS[c] "CoreAudioMemoryEntryProbe")' 2>/dev/null | tail -n 240 || true
    echo "----- Driver service processes -----"
    ps -axo pid,ppid,uid,gid,comm | grep -E 'coreaudiod|Core-Audio-Driver-Service' | grep -v grep || true
    exit 1
fi

echo "PASS: CoreAudio host connected to the per-user LaunchAgent and mapped the engine-created Mach memory entry."
