#!/bin/bash
# Mbox 2: one-shot, opt-in usbaudiod ownership-handover diagnostic.
# Default mode is read-only. --restart sends one SIGTERM to one verified PID.
set -euo pipefail

MODE="${1:---inspect}"
if [[ "$MODE" != "--inspect" && "$MODE" != "--restart" ]]; then
  echo "Usage: $0 [--inspect|--restart]" >&2
  exit 64
fi

DEVICE_NAME="Mbox 2"
LOG_ROOT="$HOME/Library/Logs/Mbox2-usbaudiod-handover"
STAMP="$(date '+%Y%m%d-%H%M%S')"
OUT="$LOG_ROOT/$STAMP"
mkdir -p "$OUT"

fail() { echo "STOP: $*" >&2; exit 1; }

process_pids() {
  /usr/bin/pgrep -x usbaudiod 2>/dev/null || true
}

pid_count() {
  local value="$1"
  if [[ -z "$value" ]]; then
    echo 0
  else
    printf '%s\n' "$value" | /usr/bin/awk 'NF { n++ } END { print n+0 }'
  fi
}

snapshot() {
  local label="$1"
  {
    echo "===== DATE ====="
    /bin/date
    echo
    echo "===== USB AUDIO SERVICE ====="
    /bin/ps -axo pid,ppid,state,comm,args | /usr/bin/grep -E '(^ *PID|[u]sbaudiod)' || true
    echo
    echo "===== MBOX USB ENUMERATION ====="
    /usr/sbin/system_profiler SPUSBDataType 2>&1 | /usr/bin/grep -A 18 -B 3 -i "$DEVICE_NAME" || true
    echo
    echo "===== USB HOST INTERFACE OWNERSHIP (FULL SNAPSHOT) ====="
    /usr/sbin/ioreg -p IOService -r -c IOUSBHostInterface -l -w0 2>&1
  } > "$OUT/$label.txt"
}

echo "Log directory: $OUT"
echo "Mode: $MODE"
snapshot before
BEFORE="$(process_pids)"
COUNT="$(pid_count "$BEFORE")"
echo "usbaudiod PID count before: $COUNT"
echo "Mbox/interface snapshot: $OUT/before.txt"

if [[ "$MODE" == "--inspect" ]]; then
  echo "Read-only inspection complete. No process or USB state was changed."
  exit 0
fi

[[ "$COUNT" -eq 1 ]] || fail "expected exactly one usbaudiod process; found $COUNT. No signal sent."
/usr/bin/grep -q "$DEVICE_NAME" "$OUT/before.txt" || fail "Mbox 2 was not positively identified in the USB inventory. No signal sent."
PID="$BEFORE"
[[ "$PID" =~ ^[0-9]+$ ]] || fail "could not identify one numeric usbaudiod PID."

echo
echo "WARNING: This will interrupt macOS USB audio, potentially affecting other USB audio devices and audio applications."
echo "It sends exactly one SIGTERM to usbaudiod PID $PID. It does not seize USB interfaces,"
echo "change SIP, install software, reset the Mbox, or send Mbox protocol requests."
echo
read -r -p 'To continue, type RESTART USB AUDIO: ' CONFIRM
[[ "$CONFIRM" == "RESTART USB AUDIO" ]] || fail "confirmation did not match; no signal sent."

CURRENT_BEFORE_SIGNAL="$(process_pids)"
[[ "$CURRENT_BEFORE_SIGNAL" == "$PID" ]] || fail "usbaudiod PID changed during preflight. No signal sent."

echo "Sending one SIGTERM to PID $PID ..."
/usr/bin/sudo /bin/kill -TERM "$PID"

echo "Monitoring service and IORegistry ownership changes for up to 20 seconds ..."
NEW_PID=""
LAST_OWNERS=""
for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40; do
  /bin/sleep 0.5
  CURRENT="$(process_pids)"
  CURRENT_COUNT="$(pid_count "$CURRENT")"
  IOREG_NOW="$(/usr/sbin/ioreg -p IOService -r -c IOUSBHostInterface -l -w0 2>&1)"
  OWNERS_NOW="$(printf '%s\\n' "$IOREG_NOW" | /usr/bin/grep -F 'UsbExclusiveOwner' || true)"
  if [[ "$OWNERS_NOW" != "$LAST_OWNERS" ]]; then
    printf '%s\\n' "$IOREG_NOW" > "$OUT/ownership-change-$_.txt"
    printf '%s\\n' "===== poll $_ (0.5 second intervals) =====" "$OWNERS_NOW" >> "$OUT/ownership-changes.txt"
    LAST_OWNERS="$OWNERS_NOW"
  fi
  if [[ "$CURRENT_COUNT" -eq 1 && "$CURRENT" != "$PID" ]]; then
    NEW_PID="$CURRENT"
    break
  fi
done

snapshot after
echo "usbaudiod PID after: ${NEW_PID:-not-restarted-within-20s}"
echo "Before/after ownership snapshots: $OUT/before.txt and $OUT/after.txt"

if [[ -z "$NEW_PID" ]]; then
  echo "RESULT: service restart was not confirmed. Stop here; do not attempt interface opens."
  exit 2
fi

echo "RESULT: usbaudiod restarted with PID $NEW_PID."
echo "Review the before/after IORegistry snapshots to see whether it reclaimed the Mbox interfaces."
echo "This diagnostic did not open interfaces or send any Mbox USB requests."
