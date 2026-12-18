#!/bin/bash
set -euo pipefail
PLIST="/System/Library/LaunchDaemons/com.apple.usbaudiod.plist"
LABEL="system/com.apple.usbaudiod"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SOURCE="$ROOT/tools/mbox2-usbaudiod-interface-claim.cpp"
MODE="${1:---help}"
log() { printf '[%s] %s\n' "$(/bin/date '+%H:%M:%S')" "$*"; }
service_pid() { /usr/bin/pgrep -x usbaudiod 2>/dev/null | /usr/bin/head -1 || true; }
service_loaded() { /bin/launchctl print "$LABEL" >/dev/null 2>&1; }

# Independent root watchdog: recovery does not depend on this shell's traps.
if [[ "$MODE" == "--watchdog" ]]; then
  OUT="$2"; PARENT="$3"
  for tick in $(/usr/bin/seq 1 100); do
    [[ -f "$OUT/RESTORED" ]] && exit 0
    if ! /bin/kill -0 "$PARENT" 2>/dev/null || [[ "$tick" -eq 100 ]]; then
      if ! service_loaded; then
        /bin/launchctl bootstrap system "$PLIST" >>"$OUT/watchdog-recovery.log" 2>&1 || true
      else
        /bin/launchctl kickstart system/com.apple.usbaudiod >>"$OUT/watchdog-recovery.log" 2>&1 || true
      fi
      for _ in $(/usr/bin/seq 1 10); do
        [[ -n "$(service_pid)" ]] && { echo WATCHDOG_RESTORED >"$OUT/RESTORED"; exit 0; }
        /bin/sleep 1
      done
      exit 1
    fi
    /bin/sleep 0.1
  done
  exit 1
fi

if [[ "$MODE" != "--run" ]]; then
  echo "Usage: $0 --run"
  echo "Builds the claimant and performs one bounded handover after typed confirmation."
  exit 0
fi
[[ "$(/usr/bin/uname -s)" == Darwin ]] || { echo "Requires macOS." >&2; exit 2; }
[[ -f "$PLIST" && -f "$SOURCE" ]] || { echo "Required launchd plist or claimant source missing." >&2; exit 2; }
[[ "$(/usr/bin/id -u)" -ne 0 ]] || { echo "Run as the normal logged-in user, not with sudo." >&2; exit 2; }
[[ -n "$(service_pid)" ]] || { echo "usbaudiod is not running; refusing launchd changes." >&2; exit 2; }
[[ "$(/usr/bin/pgrep -x usbaudiod | /usr/bin/wc -l | /usr/bin/tr -d ' ')" == 1 ]] || { echo "Expected exactly one usbaudiod process." >&2; exit 2; }
service_loaded || { echo "Expected launchd job $LABEL is not loaded." >&2; exit 2; }

OUT="$HOME/Library/Logs/Mbox2-usbaudiod-handover/bounded-$(/bin/date '+%Y%m%d-%H%M%S')"
mkdir -p "$OUT"
CLAIMANT="$OUT/mbox2-usbaudiod-interface-claim"
clang++ -std=c++17 -Wall -Wextra -Werror -framework IOKit -framework CoreFoundation "$SOURCE" -o "$CLAIMANT" >"$OUT/build.log" 2>&1 || { cat "$OUT/build.log" >&2; echo "Build failed; no service action taken." >&2; exit 2; }
# Match all three identity fields inside the same IOUSBHostDevice registry
# entry. system_profiler is not reliable for this device on this macOS build.
if ! /usr/sbin/ioreg -p IOUSB -l -w0 2>/dev/null | /usr/bin/awk '
  /<class IOUSBHostDevice,/ {
    if (block != "" &&
        index(block, "\"idVendor\" = 3514") &&
        index(block, "\"idProduct\" = 12288") &&
        index(block, "\"USB Product Name\" = \"Mbox 2\"")) found = 1
    block = $0
    next
  }
  { block = block "\\n" $0 }
  END {
    if (block != "" &&
        index(block, "\"idVendor\" = 3514") &&
        index(block, "\"idProduct\" = 12288") &&
        index(block, "\"USB Product Name\" = \"Mbox 2\"")) found = 1
    exit(found ? 0 : 1)
  }
'; then
  echo "Standard Mbox 2 USB identity (0x0DBA:0x3000) not positively identified; no service action taken." >&2; exit 2
fi
/usr/sbin/ioreg -p IOService -r -c IOUSBHostInterface -l -w0 >"$OUT/ownership-before.txt" 2>&1
/bin/ps -axo pid,ppid,state,comm,args >"$OUT/processes-before.txt"
/bin/launchctl print "$LABEL" >"$OUT/launchd-before.txt" 2>&1

cat <<'WARNING'
WARNING — LIVE USB AUDIO SERVICE HANDOVER
Temporarily stops Apple's usbaudiod service; other USB audio devices/apps may be
interrupted. Opens only Mbox interfaces 2 and 4 using ordinary USBInterfaceOpen.
No Mbox control requests, alternate-setting changes, endpoint I/O, seize API,
or Apple plist modifications. A root watchdog starts first and attempts recovery.
WARNING
read -r -p 'Type HAND OVER MBOX USB AUDIO to run this one-shot test: ' ANSWER
[[ "$ANSWER" == "HAND OVER MBOX USB AUDIO" ]] || { echo "Cancelled; no service action taken."; exit 0; }
sudo -v
nohup sudo -n /bin/bash "$0" --watchdog "$OUT" "$$" </dev/null >"$OUT/watchdog.log" 2>&1 &
echo "$!" >"$OUT/watchdog.pid"

RESTORED=0
restore_service() {
  [[ "$RESTORED" -eq 0 ]] || return
  log "Restoring launchd service..."
  if ! service_loaded; then
    sudo -n /bin/launchctl bootstrap system "$PLIST" >>"$OUT/bootstrap.log" 2>&1 || true
  else
    sudo -n /bin/launchctl kickstart system/com.apple.usbaudiod >>"$OUT/bootstrap.log" 2>&1 || true
  fi
  for _ in $(/usr/bin/seq 1 12); do
    if [[ -n "$(service_pid)" ]]; then
      RESTORED=1; : >"$OUT/RESTORED"
      log "usbaudiod running again (PID $(service_pid))."; return
    fi
    /bin/sleep 1
  done
  log "Service process not confirmed; watchdog remains responsible for recovery."
}
trap 'restore_service' EXIT INT TERM HUP

log "Booting out launchd job $LABEL (Apple plist unchanged)."
sudo -n /bin/launchctl bootout system/com.apple.usbaudiod >"$OUT/bootout.log" 2>&1
for _ in $(/usr/bin/seq 1 20); do [[ -z "$(service_pid)" ]] && break; /bin/sleep 0.1; done
[[ -z "$(service_pid)" ]] || { echo "usbaudiod did not stop; aborting." >&2; exit 3; }

START=$(/bin/date '+%s')
log "Service stopped; immediately opening interfaces 2 and 4."
"$CLAIMANT" --status-file "$OUT/claim-status.txt" >"$OUT/claimant.log" 2>&1 &
CLAIM_PID=$!
ACQUIRED=0
for _ in $(/usr/bin/seq 1 50); do
  if [[ -s "$OUT/claim-status.txt" ]]; then ACQUIRED=1; break; fi
  if ! /bin/kill -0 "$CLAIM_PID" 2>/dev/null; then break; fi
  /bin/sleep 0.1
done
ELAPSED=$(( $(/bin/date '+%s') - START ))
if [[ "$ACQUIRED" -eq 0 || "$ELAPSED" -gt 5 ]]; then
  log "No claimant result within five seconds; stopping claimant."
  /bin/kill "$CLAIM_PID" 2>/dev/null || true
  wait "$CLAIM_PID" 2>/dev/null || true
  echo DEADLINE_OR_CLAIMANT_FAILURE >"$OUT/claim-status.txt"
else
  log "Claim result: $(cat "$OUT/claim-status.txt") (deadline ${ELAPSED}s)."
fi
restore_service
if [[ "$RESTORED" -ne 1 ]]; then echo "RECOVERY_FAILURE: stop testing." | tee "$OUT/RESULT.txt"; exit 4; fi
service_pid >"$OUT/usbaudiod-pid-after.txt"
sudo -n /bin/launchctl print "$LABEL" >"$OUT/launchd-after.txt" 2>&1 || {
  echo "RECOVERY_FAILURE: launchd job is not inspectable after restoration." | tee "$OUT/RESULT.txt"
  exit 4
}
grep -q 'state = running' "$OUT/launchd-after.txt" || {
  echo "RECOVERY_FAILURE: launchd does not report usbaudiod running." | tee "$OUT/RESULT.txt"
  exit 4
}
wait "$CLAIM_PID" || true
/usr/sbin/ioreg -p IOService -r -c IOUSBHostInterface -l -w0 >"$OUT/ownership-after.txt" 2>&1
/bin/ps -axo pid,ppid,state,comm,args >"$OUT/processes-after.txt"
echo "Claim status: $(cat "$OUT/claim-status.txt")" >"$OUT/RESULT.txt"
echo "usbaudiod PID after: $(cat "$OUT/usbaudiod-pid-after.txt")" >>"$OUT/RESULT.txt"
echo "Ownership snapshots: ownership-before.txt and ownership-after.txt" >>"$OUT/RESULT.txt"
log "Evidence saved: $OUT"
