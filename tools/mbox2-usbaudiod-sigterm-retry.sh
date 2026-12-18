#!/bin/bash
set -euo pipefail
LABEL="system/com.apple.usbaudiod"
PLIST="/System/Library/LaunchDaemons/com.apple.usbaudiod.plist"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SOURCE="$ROOT/tools/mbox2-usbaudiod-upstream-claim.cpp"
MODE="${1:---help}"
log() { printf '[%s] %s\n' "$(/bin/date '+%H:%M:%S')" "$*"; }
pid_list() { /usr/bin/pgrep -x usbaudiod 2>/dev/null || true; }
service_pid() { pid_list | /usr/bin/head -1; }
job_loaded() { /bin/launchctl print "$LABEL" >/dev/null 2>&1; }

# Root watchdog is independent of the coordinating shell. It never signals
# usbaudiod and never bootstraps/unloads the Apple job; it only kickstarts the
# already-loaded job if the coordinator disappears and the daemon is absent.
if [[ "$MODE" == "--watchdog" ]]; then
  OUT="$2"; PARENT="$3"
  : >"$OUT/WATCHDOG_READY"
  for tick in $(/usr/bin/seq 1 120); do
    [[ -f "$OUT/WATCHDOG_DONE" ]] && exit 0
    # Never intervene while the coordinator is alive. Recovery is permitted
    # only after an unexpected coordinator exit.
    if ! /bin/kill -0 "$PARENT" 2>/dev/null; then
      if [[ -z "$(service_pid)" ]] && job_loaded; then
        /bin/launchctl kickstart "$LABEL" >>"$OUT/watchdog-recovery.log" 2>&1 || true
      fi
      for _ in $(/usr/bin/seq 1 12); do
        if [[ -n "$(service_pid)" ]] && job_loaded; then
          echo "WATCHDOG_OBSERVED_RUNNING pid=$(service_pid)" >>"$OUT/watchdog-recovery.log"
          exit 0
        fi
        /bin/sleep 1
      done
      echo "WATCHDOG_RECOVERY_UNCONFIRMED" >>"$OUT/watchdog-recovery.log"
      exit 1
    fi
    /bin/sleep 1
  done
  # The coordinator is still alive; stop without touching launchd.
  echo "WATCHDOG_WINDOW_EXPIRED_COORDINATOR_STILL_ALIVE" >>"$OUT/watchdog-recovery.log"
  exit 0
fi

if [[ "$MODE" != "--run" && "$MODE" != "--preflight-only" ]]; then
  echo "Usage: $0 --preflight-only | --run"
  echo "--preflight-only performs read-only device/ownership checks; --run performs one explicitly confirmed live SIGTERM test."
  exit 0
fi
[[ "$(/usr/bin/uname -s)" == Darwin ]] || { echo "Requires macOS." >&2; exit 2; }
[[ -f "$PLIST" && -f "$SOURCE" ]] || { echo "Apple launchd plist or claimant source missing." >&2; exit 2; }
[[ "$(/usr/bin/id -u)" -ne 0 ]] || { echo "Run as the normal logged-in user, not with sudo." >&2; exit 2; }
[[ -n "$(service_pid)" ]] || { echo "usbaudiod is not running; refusing." >&2; exit 2; }
[[ "$(pid_list | /usr/bin/wc -l | /usr/bin/tr -d ' ')" == 1 ]] || { echo "Expected exactly one usbaudiod process; refusing." >&2; exit 2; }
job_loaded || { echo "Expected launchd job $LABEL is not loaded; refusing." >&2; exit 2; }

OUT="$HOME/Library/Logs/Mbox2-usbaudiod-handover/sigterm-$(/bin/date '+%Y%m%d-%H%M%S')"
mkdir -p "$OUT"
CLAIMANT="$OUT/mbox2-usbaudiod-upstream-claim"
clang++ -std=c++17 -Wall -Wextra -Werror -framework IOKit -framework CoreFoundation "$SOURCE" -o "$CLAIMANT" >"$OUT/build.log" 2>&1 || {
  cat "$OUT/build.log" >&2; echo "Build failed; no service action taken." >&2; exit 2;
}

# -r selects registry roots; the awk check requires all identity fields in
# the same IOUSBHostDevice entry (standard Mbox 2, not Academic/Mini/Micro).
/usr/sbin/ioreg -r -c IOUSBHostDevice -l -w0 >"$OUT/usb-devices-before.txt" 2>&1
/usr/bin/awk '
  /^\+-o / { if (record != "" && identity(record)) found=1; record=$0; next }
  { record = record "\n" $0 }
  function identity(s) {
    return index(s, "idVendor") && index(s, "3514") &&
           index(s, "idProduct") && index(s, "12288") &&
           index(s, "USB Product Name") && index(s, "Mbox 2")
  }
  END { if (record != "" && identity(record)) found=1; exit(found ? 0 : 1) }
' "$OUT/usb-devices-before.txt" || {
  echo "Standard Mbox 2 (0x0DBA:0x3000, product Mbox 2) not positively identified; no signal sent." >&2; exit 2;
}
# Each IOUSBHostInterface record repeats the Mbox VID/PID/product identity.
# Verify the required capture interface 4 and playback interface 2 directly;
# do not depend on fragile indentation-based parent/child reconstruction.
/usr/sbin/ioreg -p IOService -l -w0 >"$OUT/io-service-before.txt" 2>&1
/usr/bin/awk '
  # Every IOUSBHostInterface record carries the Mbox USB identity itself.
  # Do not infer ancestry from ioreg tree indentation: its "|" branches make
  # whitespace-anchored node parsing unreliable.
  function check_record() {
    if (record == "" ||
        index(record, "<class IOUSBHostInterface,") == 0 ||
        index(record, "\"idVendor\" = 3514") == 0 ||
        index(record, "\"idProduct\" = 12288") == 0 ||
        index(record, "\"USB Product Name\" = \"Mbox 2\"") == 0 ||
        index(record, "\"UsbExclusiveOwner\" = \"pid ") == 0 ||
        index(record, "usbaudiod") == 0) return

    if (match(record, /\"bInterfaceNumber\" = [0-9]+/)) {
      number = substr(record, RSTART, RLENGTH)
      sub(/^.* = /, "", number)
      if (number == 2) owned2 = 1
      if (number == 4) owned4 = 1
    }
  }
  /[+]-o / {
    check_record()
    record = $0
    next
  }
  { record = record "\n" $0 }
  END {
    check_record()
    exit(owned2 && owned4 ? 0 : 1)
  }
' "$OUT/io-service-before.txt" || {
  echo "Mbox 2 interfaces 2 and 4 are not both positively shown as usbaudiod-owned; no signal sent." >&2; exit 2;
}
/bin/ps -axo pid,ppid,state,comm,args >"$OUT/processes-before.txt"
/bin/launchctl print "$LABEL" >"$OUT/launchd-before.txt" 2>&1
/usr/bin/grep -q 'state = running' "$OUT/launchd-before.txt" || {
  echo "launchd does not report usbaudiod running; refusing." >&2; exit 2;
}
OLD_PID="$(service_pid)"
printf '%s\n' "$OLD_PID" >"$OUT/usbaudiod-pid-before.txt"

if [[ "$MODE" == "--preflight-only" ]]; then
  echo "PREFLIGHT_OK — standard Mbox 2 identified; interfaces 2 and 4 both report usbaudiod ownership; launchd job and single daemon PID verified."
  echo "Evidence saved: $OUT"
  echo "No signal, claimant, sudo, USB request, interface open, or device change was performed."
  exit 0
fi

cat <<'WARNING'
WARNING — LIVE APPLE USB AUDIO DAEMON RESTART
This sends ONE SIGTERM to the verified usbaudiod PID. launchd should restart it.
Other USB audio devices and apps may briefly be interrupted.
The claimant will check registry ownership and reacquire fresh interface objects\nfor ordinary opens of Mbox interfaces 2 and 4, retrying for up to 12 seconds.
No vendor control request, SetConfiguration, alternate-setting change, endpoint
I/O, seize API, launchctl bootout/disable, or SIP change is used.
A root watchdog is started first and can kickstart the already-loaded job if
the coordinator exits unexpectedly. The test has a short, fixed deadline.
WARNING
read -r -p 'Type SIGNAL VERIFIED USBAUDIOD ONCE to proceed: ' ANSWER
[[ "$ANSWER" == "SIGNAL VERIFIED USBAUDIOD ONCE" ]] || { echo "Cancelled; no signal sent."; exit 0; }
sudo -v

nohup sudo -n /bin/bash "$0" --watchdog "$OUT" "$$" </dev/null >"$OUT/watchdog.log" 2>&1 &
WATCHDOG_PID=$!
echo "$WATCHDOG_PID" >"$OUT/watchdog.pid"
for _ in $(/usr/bin/seq 1 50); do
  [[ -f "$OUT/WATCHDOG_READY" ]] && break
  /bin/kill -0 "$WATCHDOG_PID" 2>/dev/null || break
  /bin/sleep 0.1
done
if [[ ! -f "$OUT/WATCHDOG_READY" ]]; then
  echo "Root recovery watchdog did not become ready; no claimant or daemon signal started." >&2
  exit 3
fi

# Claimant performs a three-second upstream-style warm-up, then waits for marker.
"$CLAIMANT" --out "$OUT" --seconds 12 >"$OUT/claimant.stdout" 2>&1 &
CLAIM_PID=$!
for _ in $(/usr/bin/seq 1 100); do
  [[ -f "$OUT/CLAIMANT_READY" ]] && break
  /bin/kill -0 "$CLAIM_PID" 2>/dev/null || { echo "Claimant exited before ready; no signal sent." >&2; exit 3; }
  /bin/sleep 0.1
done
if [[ ! -f "$OUT/CLAIMANT_READY" ]]; then
  echo "Claimant did not become ready; stopping it before any daemon signal." >&2
  /bin/kill "$CLAIM_PID" 2>/dev/null || true
  wait "$CLAIM_PID" 2>/dev/null || true
  exit 3
fi

# Revalidate the exact single PID immediately before the only signal.
NOW_PID_LIST="$(pid_list)"
[[ "$NOW_PID_LIST" == "$OLD_PID" ]] || {
  echo "usbaudiod PID changed before signal; aborting without signal." >&2
  /bin/kill "$CLAIM_PID" 2>/dev/null || true; wait "$CLAIM_PID" 2>/dev/null || true; exit 3;
}
SIGNAL_TIME="$(/bin/date '+%Y-%m-%dT%H:%M:%S%z')"
printf 'pid=%s time=%s signal=SIGTERM\n' "$OLD_PID" "$SIGNAL_TIME" >"$OUT/signal-attempt.txt"
set +e
sudo -n /bin/kill -TERM "$OLD_PID" >>"$OUT/signal-attempt.txt" 2>&1
SIGNAL_RC=$?
set -e
printf 'return_code=%s\n' "$SIGNAL_RC" >>"$OUT/signal-attempt.txt"
if [[ "$SIGNAL_RC" -ne 0 ]]; then
  echo "SIGTERM failed; claimant will be stopped and service left untouched." | tee "$OUT/RESULT.txt"
  /bin/kill "$CLAIM_PID" 2>/dev/null || true; wait "$CLAIM_PID" 2>/dev/null || true
  : >"$OUT/WATCHDOG_DONE"
  exit 4
fi
: >"$OUT/SIGNAL_SENT"

# Observe daemon replacement and launchd state; no repeated signal is sent.
NEW_PID=""
for _ in $(/usr/bin/seq 1 100); do
  CANDIDATE="$(service_pid)"
  if [[ -n "$CANDIDATE" && "$CANDIDATE" != "$OLD_PID" ]]; then NEW_PID="$CANDIDATE"; break; fi
  /bin/sleep 0.1
done
printf '%s\n' "${NEW_PID:-NOT_REPLACED_WITHIN_10S}" >"$OUT/usbaudiod-pid-after-restart.txt"
wait "$CLAIM_PID" || true
CLAIM_RESULT="$(cat "$OUT/CLAIM_RESULT" 2>/dev/null || echo NO_RESULT)"
/bin/launchctl print "$LABEL" >"$OUT/launchd-after.txt" 2>&1 || true
/usr/sbin/ioreg -p IOService -l -w0 >"$OUT/io-service-after.txt" 2>&1
/bin/ps -axo pid,ppid,state,comm,args >"$OUT/processes-after.txt"

# Confirm the launchd job and daemon are back. The launchd snapshot is retained
# as the Mach-service registration evidence; no undocumented endpoint API used.
RESTORED_PID="$(service_pid)"
if [[ -z "$NEW_PID" || -z "$RESTORED_PID" || "$RESTORED_PID" == "$OLD_PID" ]] || ! /usr/bin/grep -q 'state = running' "$OUT/launchd-after.txt"; then
  echo "RECOVERY_UNCONFIRMED — do not repeat the test; watchdog remains active." | tee "$OUT/RESULT.txt"
  exit 5
fi
printf 'claim=%s\nold_pid=%s\nnew_pid=%s\nrestored_pid=%s\nsignal_rc=%s\n' \
  "$CLAIM_RESULT" "$OLD_PID" "${NEW_PID:-NOT_OBSERVED}" "$RESTORED_PID" "$SIGNAL_RC" >"$OUT/RESULT.txt"
: >"$OUT/WATCHDOG_DONE"
log "Result: $CLAIM_RESULT"
log "usbaudiod restored; PID $RESTORED_PID (previous $OLD_PID)."
log "Evidence saved: $OUT"
