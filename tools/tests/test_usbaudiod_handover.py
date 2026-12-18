#!/usr/bin/env python3
from pathlib import Path
import re

source = Path("tools/mbox2-usbaudiod-handover.sh").read_text()

required = [
    'MODE="${1:---inspect}"',
    '[[ "$MODE" != "--inspect" && "$MODE" != "--restart" ]]',
    '[[ "$COUNT" -eq 1 ]]',
    '/usr/bin/grep -q "$DEVICE_NAME" "$OUT/before.txt"',
    'CURRENT_BEFORE_SIGNAL="$(process_pids)"',
    'OWNERS_NOW="$(printf \'%s\\n\' "$IOREG_NOW" | /usr/bin/grep -F \'UsbExclusiveOwner\' || true)"',
    'read -r -p',
    'RESTART USB AUDIO',
    '/usr/bin/sudo /bin/kill -TERM "$PID"',
    'for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40;',
    'snapshot after',
]
for item in required:
    assert item in source, f"missing safety/behaviour contract: {item}"

for forbidden in [
    "USBInterfaceOpenSeize",
    "USBDeviceOpenSeize",
    "launchctl unload",
    "MBOXDIY_ENABLE_USB",
    "SetConfiguration",
    "SetAlternateInterface",
    "killall",
]:
    assert forbidden not in source, f"forbidden operation present: {forbidden}"

assert source.count('/bin/kill -TERM "$PID"') == 1, "expected exactly one signal site"
assert re.search(r'if \[\[ "\$MODE" == "--inspect" \]\]; then[\s\S]*?exit 0\s*fi', source)
print("PASS: one-shot usbaudiod handover safety contract")
