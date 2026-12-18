#!/bin/bash
# Read-only discovery of the launchd job responsible for usbaudiod.
# This script does not stop/restart services and does not touch USB interfaces.
set -euo pipefail

OUT_ROOT="${HOME}/Library/Logs/Mbox2-usbaudiod-handover"
STAMP="$(date '+%Y%m%d-%H%M%S')"
OUT="${OUT_ROOT}/launchd-inspect-${STAMP}"
mkdir -p "$OUT"

capture() {
  local name="$1"
  shift
  "$@" >"${OUT}/${name}.txt" 2>&1 || true
}

echo "Mbox 2 launchd discovery (READ ONLY)"
echo "Log directory: $OUT"
echo

capture process-list /bin/ps -axo pid,ppid,state,comm,args
capture launchctl-system-list /bin/launchctl list
capture launchctl-system-domain /bin/launchctl print system
capture launchctl-user-domain /bin/launchctl print "gui/$(/usr/bin/id -u)"
capture usbaudiod-processes /usr/bin/pgrep -alf usbaudiod

BUNDLE="/System/Library/Audio/Plug-Ins/usbaudio.bundle"
if [[ -d "$BUNDLE" ]]; then
  /usr/bin/plutil -p "$BUNDLE/Contents/Info.plist" >"$OUT/usbaudio-bundle-info.txt" 2>&1 || true
fi

echo "===== usbaudiod processes ====="
cat "$OUT/usbaudiod-processes.txt"
echo
echo "===== matching launchctl list entries ====="
/usr/bin/grep -iE 'usb.?audio|audio.*usb|usbaudiod' "$OUT/launchctl-system-list.txt" || true
echo
echo "===== matching system-domain context ====="
/usr/bin/grep -in -B 8 -A 14 -E 'usbaudiod|usbaudio\.bundle|USB audio' "$OUT/launchctl-system-domain.txt" || true
echo
echo "===== matching user-domain context ====="
/usr/bin/grep -in -B 8 -A 14 -E 'usbaudiod|usbaudio\.bundle|USB audio' "$OUT/launchctl-user-domain.txt" || true
echo
echo "===== audio bundle identity ====="
cat "$OUT/usbaudio-bundle-info.txt" 2>/dev/null || true
echo
echo "Full launchctl captures are saved in:"
echo "$OUT"
echo
echo "READ-ONLY COMPLETE: no launchctl job was changed; no process was signalled;"
echo "no USB interface was opened and no USB request was sent."
