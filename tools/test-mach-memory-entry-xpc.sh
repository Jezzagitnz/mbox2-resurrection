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
SERVICE_LOG="$TMP/service.log"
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
    <key>StandardOutPath</key>
    <string>$SERVICE_LOG</string>
    <key>StandardErrorPath</key>
    <string>$SERVICE_LOG</string>
</dict>
</plist>
PLIST_EOF

plutil -lint "$PLIST"
launchctl bootstrap "$DOMAIN" "$PLIST"
BOOTSTRAPPED=1

# Do not kickstart the job: the first Mach-service connection must be the
# demand that starts the listener. The explicit listener is registered by
# launchd and receives the client's connection through the MachServices key.
set +e
"$CLIENT"
CLIENT_STATUS=$?
set -e

# Let launchd flush the service's diagnostic output before collecting it.
sleep 1
if [[ -f "$SERVICE_LOG" ]]; then
    echo "----- XPC service log -----"
    cat "$SERVICE_LOG"
else
    echo "XPC service log was not created."
fi

exit "$CLIENT_STATUS"
