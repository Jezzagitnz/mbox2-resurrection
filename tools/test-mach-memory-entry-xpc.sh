#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
LABEL="org.mbox2resurrection.MachMemoryEntryPrototype"
UID_VALUE="$(id -u)"
if launchctl print "gui/$UID_VALUE" >/dev/null 2>&1; then
    DOMAIN="gui/$UID_VALUE"
else
    DOMAIN="user/$UID_VALUE"
fi
PLIST="$TMP/$LABEL.plist"
SERVICE="$TMP/mach-memory-entry-xpc-service"
CLIENT="$TMP/mach-memory-entry-xpc-client"
BOOTSTRAPPED=0

cleanup() {
    if [[ "$BOOTSTRAPPED" -eq 1 ]]; then
        launchctl bootout "$DOMAIN" "$PLIST" >/dev/null 2>&1 || true
    fi
    rm -rf "$TMP"
}
trap cleanup EXIT

clang -std=c11 -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/mach-memory-entry-xpc-service.c" -o "$SERVICE"
clang -std=c11 -fblocks -Wall -Wextra -Werror \
    "$ROOT/tools/mach-memory-entry-xpc-client.c" -o "$CLIENT"

cat > "$PLIST" <<PLIST_EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>$LABEL</string>
    <key>ProgramArguments</key>
    <array>
        <string>$SERVICE</string>
    </array>
    <key>MachServices</key>
    <dict>
        <key>$LABEL</key>
        <true/>
    </dict>
</dict>
</plist>
PLIST_EOF

plutil -lint "$PLIST"
launchctl bootstrap "$DOMAIN" "$PLIST"
BOOTSTRAPPED=1
# Force the on-demand MachServices job to start before the client connects.
launchctl kickstart -k "$DOMAIN/$LABEL"
launchctl print "$DOMAIN/$LABEL"
"$CLIENT"
