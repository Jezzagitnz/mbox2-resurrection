# Original Mbox 2 Driver — Static Collection Packet

**Date:** 15 December 2026  
**Purpose:** Make the next Mavericks/MacBook session produce the exact evidence needed to finish the original-driver interface and transfer map.  
**Mode:** Read-only static file analysis. No hardware access.

## Collection script

Run the repository script from the Mbox development checkout:

```bash
chmod +x tools/collect_original_driver_static.sh
tools/collect_original_driver_static.sh
```

If the binary is not at the default installed-kext path, pass its path explicitly:

```bash
tools/collect_original_driver_static.sh "/path/to/DigidesignMbox2" "$HOME/Desktop/mbox2-driver-analysis"
```

The script writes a timestamped private directory under Desktop by default. It captures binary identity, Mach-O segment/section layout, demangled symbols, strings, full x86_64 disassembly and constant-section dumps. It creates a targeted index to make navigation quicker.

**Privacy:** the disassembly and constant-section dumps may expose proprietary implementation details. Keep the output local/private. Do not upload raw disassembly, raw constant dumps or the executable to the public repository. Bring back only short reviewed excerpts or the interpreted table values and call-site evidence.

## Exact targets to resolve

| Priority | Recorded address | Target | Evidence required |
|---:|---:|---|---|
| 1 | `0x1dab0`, count at `0x1dae0` | Four 12-byte stream-interface records | Confirm all 12 raw bytes per row and every field consumer |
| 2 | `0x1db30` | Twelve alternate-setting records | Decode each 28-byte row; correlate endpoint/format/channel fields |
| 3 | `0x7dc4` | `GetAlternateSettingInfo()` | Confirm lookup key, copy size, return behaviour and callers |
| 4 | `0x45b2` | `CreateAudioInterface()` | Confirm selector argument and class construction |
| 5 | `0x7b08` | `CreateAudioInterfaceServices()` | Confirm which stream records/services are created and registration order |
| 6 | symbol/call-site search | `ReacquireInterfaces` | Find callers, interface-number source, acquisition order, failure paths |
| 7 | transfer vtables | Adaptive/async read/write | Resolve concrete submit, completion, feedback and frame-list calls |

The addresses are recorded from the previously inspected binary. Re-check the SHA-256 before relying on them. If the hash differs from `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`, treat it as a different build and re-establish the address map.

## Address interpretation warning

The table addresses are virtual addresses from the Mach-O analysis, not automatically file offsets. Do not pass them directly to `dd` or treat them as offsets into the executable.

Use the captured load-command/section map to identify the section containing each address. The `otool -s __TEXT __const` dump prints section virtual addresses and bytes, which can be correlated with the table addresses. Preserve the original byte order and record the exact address range. If the relevant data is in another section, use the segment map to identify it before extracting.

## Focused commands for interactive inspection

These commands are optional; the collection script already captures their full outputs.

```bash
BIN="/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2"

# Verify the exact binary before interpreting addresses.
file "$BIN"
shasum -a 256 "$BIN"

# Locate named symbols and demangle C++ names.
nm -arch x86_64 -nm "$BIN" | c++filt | grep -Ei 'ReacquireInterfaces|GetAlternateSettingInfo|CreateAudioInterface|CreateAudioInterfaceServices|FirmwareHandshake|CreateAudioEngines|AdaptiveRead|AdaptiveWrite|AsyncRead|AsyncWrite'

# Full disassembly, then inspect the saved output around target function labels.
otool -arch x86_64 -tvV "$BIN" > "$HOME/Desktop/mbox2-original-disassembly.txt"

# Constant section dump, with virtual addresses printed by otool.
otool -arch x86_64 -s __TEXT __const "$BIN" > "$HOME/Desktop/mbox2-original-text-const.txt"

# Search strings for state names and diagnostics.
strings -a -t x "$BIN" | grep -Ei 'LatencyProfiler|AdaptiveRead|AdaptiveWrite|AsyncRead|AsyncWrite|Reacquire|Alternate|SampleRate|Clock|Feedback'
```

## Evidence worksheet

For each conclusion, record the function address, caller address, table address/byte range and the exact observed field or call. Avoid naming a field from intuition alone.

### A. Stream-interface records

Previously recorded raw rows:

| Interface | Recorded 12 bytes |
|---:|---|
| 2 | `02 00 00 00 00 00 00 00 00 00 00 00` |
| 3 | `03 00 00 00 00 00 00 00 01 00 00 00` |
| 4 | `04 00 00 00 01 00 00 00 03 00 00 00` |
| 5 | `05 00 00 00 01 00 00 00 02 00 00 00` |

Do not yet interpret the other ten bytes. Trace reads of offsets +4, +8 and any other offsets to the consumer that uses each value.

### B. Alternate-setting records

For each of the 12 entries, capture:
- table virtual address;
- interface number and alternate-setting number;
- all 28 bytes;
- every field's read site and consumer;
- resulting endpoint/format/channel interpretation, with confidence.

### C. Service selector map

Confirm the recorded selector mapping (3 AdaptiveRead, 4 AdaptiveWrite, 5 AsyncRead, 6 AsyncWrite) against the factory's actual switch/branch and all selector call sites. Do not infer direction from class names alone.

### D. Reacquisition and transfer map

Trace the path from service creation through reacquisition/preparation to the concrete USB interface object. Record:
- interface number;
- selected alternate setting;
- direction;
- transfer class;
- endpoint address;
- transfer API/vtable slot;
- request/frame-list layout;
- completion callback and resubmission rule;
- feedback endpoint/control, if any;
- error and teardown behaviour.

## Current cross-check constraints

- Linux quirk evidence points to interface 2 / endpoint `0x03` OUT playback and interface 4 / endpoint `0x85` IN capture; interfaces 0, 1, 3 and 5 are ignored by Linux. This is not proof of original-driver behaviour.
- Linux describes asynchronous playback and synchronous capture, 48 kHz only, packed 24-bit big-endian. Original Mavericks static analysis records 44.1 and 48 kHz support. Keep the discrepancy open.
- Interface 6 is MIDI and must not be confused with audio services.
- Existing Mbox source's attempted audio-open list `[2, 4, 5]` conflicts with the Linux quirk. Do not edit it until the original-driver evidence is resolved.
- No seize calls, no forced interface capture, no DriverKit, no SIP changes.
- No USB requests, configuration changes, alternate-setting changes, resets or stream starts during this static-analysis step.

## Deliverable back to the project

Return a compact evidence report containing:
1. verified binary SHA-256 and architecture;
2. four stream records, decoded only where consumers prove meaning;
3. all 12 alternate-setting rows;
4. selector call-site table;
5. service registration and reacquisition call graph;
6. transfer API/vtable and endpoint map;
7. unresolved discrepancies and confidence labels.

Do not send the whole output directory. The raw artifacts stay private; only the evidence report and minimal necessary excerpts are brought back.


## 16 December addendum — device lifecycle methods

The collector now includes the device lifecycle symbols and address windows in its targeted index. It writes a private `07-device-lifecycle-targets.txt` file with instruction windows around:

- `start` (`0x4d18`) and `initHardware` (`0x4da4`);
- `FirmwareHandshake` (`0x4fc6`);
- `performPowerStateChange` (`0x505c`) and `performStop` (`0x506e`);
- `UsbSetConfiguration` (`0x5118`) and `UsbRematchInterface` (`0x51b2`);
- `UsbResetDevice` (`0x526e`) and `UsbReEnumerateDevice` (`0x5290`).

The purpose is to make the remaining lifecycle audit quick and repeatable when the original Mavericks binary is next available. The output is intentionally private because it contains raw disassembly. The current archived evidence confirms the method addresses but does not include their instruction bodies, so no claim is made yet about whether power-management or stop paths call reset/re-enumeration. No Mac access is required to prepare this collection, and the script itself does not execute the binary or communicate with USB hardware.
