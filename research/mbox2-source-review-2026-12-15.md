# Mbox 2 Source Review — 15 December 2026

**Status:** Static source review only; no Mac build or hardware validation.
**Scope:** Current remote `userspace-foundation` Mbox code, Matt Housley's current `main` and open PR #3.
**Purpose:** Record actionable integration findings before changing implementation.

## 1. Mbox source findings

Reviewed:
- `Mbox2Control/Services/Mbox2USBService.swift`
- `Mbox2Control/Models/Mbox2AudioStreamTopology.swift`
- The corresponding source on the remote `userspace-foundation` branch.

### 1.1 Audio interface list and topology disagree

The USB service currently declares `audioInterfaceNumbers = [2, 4, 5]`. The topology model assigns:
- interface 2 to playback;
- interface 3 to playback;
- interface 4 to capture;
- interface 5 to capture.

These are inconsistent internally. Independent Linux Mbox 2 quirk evidence instead identifies interface 2 / endpoint `0x03` for playback and interface 4 / endpoint `0x85` for capture, both at alternate setting 2. The Linux quirk's stream topology is stereo in each direction.

**Action:** do not silently change the source based on this review alone. Before implementation, compare the complete captured descriptors and original Mavericks driver path. Once reconciled, remove the stale interface assignments and tests together.

### 1.2 Interface 6 is MIDI, not the audio transport

The service's interface-6 bulk helpers operate on interface 6's bulk pipes. This is consistent with MIDI transport, not the isochronous audio endpoints described by the Linux quirk. Keep interface 6 discovery and MIDI diagnostics separate from the Mbox audio engine.

The device-level firmware handshake probe/polling uses the separate device interface 182 path. Do not confuse those device-level control requests with interface-6 bulk transfers.

### 1.3 Ordinary opens are used; no seize path was found in reviewed service

The reviewed interface open helper calls the ordinary USB interface open bridge and reports an error if the open fails. The device-level helper is documented as ordinary `USBDeviceOpen`. No seize call appears in the reviewed service path.

The audio-interface initialiser currently attempts every number in its configured list and records per-interface failures. Because macOS has previously shown Apple `usbaudiod` ownership on interfaces 1–5, ordinary access to interfaces 2 and 4 remains unproven. Do not add a seize fallback or try to take ownership away from Apple's service.

### 1.4 Firmware polling semantics need to stay explicit

The manual polling routine repeats the one-byte `C0/85` transaction while the response is exactly one byte with value `1`. It returns when the request fails, the transfer length differs, the response differs from `1`, or the maximum attempt count is reached. The final valid `1` response is marked as retry-limit reached.

This is a diagnostic implementation of the currently documented Mavericks behaviour, not a verified complete initialisation state machine. Keep it manual. The Linux kernel implementation has a different response length/status interpretation and may represent another stage. Do not merge the two sequences or make either automatic until the call sites and stages are reconciled.

## 2. Matt Housley PR #3 review

PR: [Recover from USB isoc errors instead of restart-looping](https://github.com/Matt-Housley/eleven-rack-driver/pull/3)

Useful patterns to study/adapt:
- Track outstanding isochronous requests and drain them before teardown.
- Handle per-frame status separately from whole-request completion status.
- Recover from a late scheduling request by re-synchronising to the current bus frame.
- Count transient failures and distinguish isolated errors from sustained loss of capture progress.
- Keep recovery counters and diagnostics outside real-time audio callbacks.
- Throttle ring attachment attempts on the HAL I/O path and avoid logging there.
- Use bounded retry/backoff rather than tight restart loops.

Do **not** import these PR #3 behaviours into the Mbox implementation:
- `USBDeviceOpenSeize` fallback;
- `USBDeviceReEnumerate` or any port/device reset;
- the Eleven Rack clock/rate/alternate-setting recovery sequence;
- its high-speed microframe scheduling arithmetic;
- app behaviour that turns a restart action into a USB reset.

Matt's PR description explicitly says it has not yet been built on macOS or tested on hardware. Treat it as a useful code-review reference, not a proven recovery implementation.

## 3. Channel-count correction

The Mbox hardware has four capture channels: two analogue inputs (each accepting Mic XLR, TS instrument or TRS line) plus two S/PDIF channels carried over one coaxial RCA connector. S/PDIF is a secondary input feature; the main capture path is the two analogue inputs.

The Linux quirk exposes a two-channel capture stream. This does not contradict the four-channel hardware capability; it leaves open whether the stereo USB capture stream selects the analogue pair or S/PDIF pair, or whether a separate mode exists. Keep physical channel capability distinct from the active USB transport mode.

## 4. Next engineering sequence

1. Reconcile the descriptor capture for interfaces 2, 4 and 6, including every alternate setting and endpoint type/direction/packet size/interval.
2. Compare those descriptors with the original Mavericks driver's stream creation and alternate-setting selection.
3. Resolve whether the two capture channels are analogue-only, S/PDIF-selectable, or otherwise routed.
4. Confirm the exact firmware handshake stages and sample-rate transactions without sending new hardware requests.
5. When the Mac is available, test ordinary open feasibility for interfaces 2 and 4 only under the approved safe plan. If macOS denies access, stop; do not seize.
6. Only after those gates, design the full-speed transfer request geometry and engine lifecycle.

## 5. Validation boundary

This review used repository source text only. It does not establish:
- that the remote code compiles;
- that ordinary opens of interfaces 2 and 4 succeed on the user's current macOS;
- that the firmware handshake is complete;
- that the Mbox streams audio;
- that the proposed transfer recovery works on Mbox hardware.

No source code was changed by this review. The only accompanying specification edit corrects the premature four-capture-channel assumption.
