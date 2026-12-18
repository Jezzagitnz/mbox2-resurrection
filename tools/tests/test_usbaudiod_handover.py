#!/usr/bin/env python3
from pathlib import Path
import re

source = Path("tools/mbox2-usbaudiod-handover.sh").read_text()

required = [
    'MODE="${1:---inspect}"',
    '[[ "$MODE" != "--inspect" && "$MODE" != "--restart" ]]',
    '[[ "$COUNT" -eq 1 ]]',
    'read -r -p',
    'RESTART USB AUDIO',
    '/usr/bin/sudo /bin/kill -TERM "$PID"',
    'for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20;',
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
