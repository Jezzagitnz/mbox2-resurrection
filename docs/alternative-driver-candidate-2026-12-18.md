# Mbox 2 integrated driver candidate — architecture and decision gates

**Date:** 18 December 2026  
**Status:** design candidate only; no hardware access, USB requests, installation, or changes to existing branches  
**Design branch:** `work/integrated-driver-candidate-2026-12-18`  
**Design base:** `mbox2-matt-integration` at `e75476169f21a275332aa3650e96173a77aaa7bc`

## 1. Decision in brief

Build the Mbox 2 product around the existing **mBox 2 Control** application, but do not assume that a Matt-style user-space USB audio engine can claim the Mbox audio interfaces on current macOS.

The preferred no-dext route is:

1. Keep Apple's USB Audio class driver attached to the Mbox audio interfaces.
2. Investigate, using static evidence first and separately approved tests later, whether the device can be brought into an operational state in which Apple's driver publishes real CoreAudio streams.
3. Let CoreAudio use those native streams if they expose the required four inputs, two outputs and 24-bit PCM.
4. Keep the control app responsible for device status and user controls, with a separate engine/service boundary for any proven Mbox-specific control protocol.
5. Add a virtual AudioServerPlugIn bridge only if there is a concrete need to present a stable virtual device over a working Apple-managed physical device. It must never pretend to create missing physical audio channels.

A direct USB isochronous engine plus AudioServerPlugIn remains a technically useful *conditional* architecture, drawing on Matt's Eleven Rack design and MboxDIY's HAL implementation. It is not currently a viable production route under the agreed constraints: Apple's `usbaudiod` has historically owned Mbox interfaces 2, 4 and 5, and Apple TN3190 says an AudioServerPlugIn replacing Apple's USB Audio class driver needs a codeless dext to inhibit that class driver. Dext/DriverKit, seizure, service termination and security-policy changes are excluded.

**Hard rule:** if Apple's class driver does not expose usable audio and no supported ownership route is found, the correct result is BLOCKED—not a hidden seize fallback, an unbounded retry, or a virtual device reporting silent channels as real hardware.

## 2. Non-negotiable product requirements

- Standard full-size Digidesign Mbox 2 only: VID `0x0dba`, PID `0x3000`; do not match Mini, Micro or Academic variants.
- Four capture channels: two analogue plus two S/PDIF.
- Two playback channels.
- Packed 24-bit PCM is the hardware format. Do not make 32-bit-float conversion part of the USB engine or first implementation milestone.
- Internal clock at 48 kHz is the first target profile. 44.1 kHz and S/PDIF clock selection follow after the initial profile is proven.
- The control app is the user-facing centre of the product.
- Keep the app, engine, audio backend and protocol model separate.
- No SIP/Startup Security reduction, kernel extension, DriverKit system extension, codeless dext, paid developer membership dependency, USB seize, `usbaudiod` termination, device capture, reset/re-enumeration workaround, firmware write or speculative USB request.
- Fail closed on ownership conflicts and incomplete protocol responses.
- No hardware operation is part of this design branch.

## 3. What each source contributes

### Matt Housley's Eleven Rack driver

Adopt the *architecture patterns*, not the Eleven Rack USB protocol:

- a normal user-space engine process separate from the HAL plug-in;
- shared-memory transport between processes;
- SPSC capture buffering;
- playback addressed by absolute CoreAudio sample time, not callback arrival order;
- hardware clock tracking independent of ring occupancy;
- asynchronous isochronous transfer pools, callback accounting and drain-before-restart;
- a separate app/supervisor for status and process lifecycle.

Do not copy the Eleven Rack's device IDs, interface numbers, endpoints, sample packing, clock protocol or rate-change sequence. Matt confirmed that his audio interfaces are vendor-specific and not claimed by Apple's USB Audio class driver. That is the key difference from the Mbox 2.

Do not copy blindly the upstream playback ring's plain shared-memory payload writes, weak mapping validation, real-time attach work or seize fallback. The Mbox transport needs explicit ABI validation, generation ownership, per-slot publication and a proven WriteMix writer-serialization contract.

Reference: https://github.com/Matt-Housley/eleven-rack-driver

### MboxDIY v1.1

Retain as a reference for:

- AudioServerPlugIn object/property scaffolding;
- separation of USB callbacks from CoreAudio I/O callbacks;
- asynchronous isochronous request scheduling;
- USB-frame-based timing;
- packed 24-bit sample handling and a basic duplex implementation.

Do not adopt as the production foundation unchanged. The pinned source only exposes 2-in/2-out, hard-codes a 48 kHz / alternate-2 path, and continues after missing READY. It does not provide the original driver's four-input topology. Its helper terminates `usbaudiod`; that helper is explicitly excluded. Its installer/probe and seize fallback are also excluded.

Pinned source: https://github.com/simonwjc/mbox2-macos-driver/tree/0d34c7b883e0ecb6caa07e8a72902b5866c594e4

### Existing Mbox 2 project work

Preserve and build on:

- the current mBox 2 Control UI and device model;
- the original-driver reverse-engineering notes;
- the distinct Mavericks and Linux request models in `protocol/`;
- the decoded default stream topology and alternate-setting model;
- the engine boot-sequence state model;
- existing transport/ring prototypes and their tests on the separate transport-foundation branch;
- the diagnostic work and ownership evidence.

The current app's `Mbox2USBService` is a diagnostic USB service, not yet a production audio engine. It should not remain the long-term owner of all hardware operations. The current sample-rate, bit-depth and clock selectors are preview controls and must not be presented as working hardware controls until a real backend implements them.

## 4. Proposed product structure

```text
mBox 2 Control.app
  ├─ Device model and user interface
  ├─ Status / diagnostics client
  └─ Engine client API
          │
          ▼
Mbox 2 Engine service (ordinary user process)
  ├─ Device identity and read-only ownership observer
  ├─ Mbox protocol/state machine (host-independent)
  ├─ Control-plane adapter (only reviewed, supported requests)
  ├─ Audio backend interface
  │    ├─ AppleCoreAudioBackend  [preferred no-dext route]
  │    └─ DirectUSBBackend      [disabled / ownership-gated research]
  └─ Versioned audio transport (only if a bridge is actually needed)
          │
          ▼
CoreAudio
  ├─ Native Mbox device streams from Apple's USB Audio driver
  └─ Optional virtual HAL bridge (only over proven native streams)
```

### Control app

The app retains:
- Mbox identity and connection state;
- hardware status and diagnostics;
- user-facing sample-rate and clock controls, but only when a backend confirms the setting is supported;
- input/output metering and engine lifecycle state;
- clear distinction between USB detected, hardware initialised, audio streams published and audio actually running.

The app must not:
- run the USB isochronous transfer loop;
- open audio interfaces directly from view/model code;
- claim that a device is initialised because it was detected or because a request returned any byte;
- display 16-bit as an acceptable substitute for the required 24-bit path.

Move hardware actions behind an engine client/service API. Preserve the existing app UI and models where practical rather than creating a second control application.

### Engine service

The service is a normal user process, not a kernel component. It owns:
- device identity validation;
- read-only ownership/status observation;
- the protocol state machine;
- any separately reviewed device-level control path;
- lifecycle supervision and diagnostics.

It does not own interfaces 2/4/5 unless a future supported, non-forcing ownership path is independently demonstrated. It must not start a direct USB audio backend just because a device-level open or interface-6 open succeeds.

### Audio backend interface

Define a narrow backend contract with explicit capabilities and status:

- `discover()`
- `readCapabilities()`
- `start()` / `stop()`
- `requestSampleRate(rate)`
- `readStatus()`

The backend reports its actual channel count, PCM bit depth, sample rate, clock source/lock state and running state. A capability is not advertised until the backend confirms it.

**AppleCoreAudioBackend:** enumerates the physical Mbox through public CoreAudio APIs and uses it only if actual streams and formats are published. It never opens USB interfaces.

**DirectUSBBackend:** remains a disabled research adapter. It may be developed only after the ownership/deployment model is resolved. It must use ordinary opens only, and a conflict is terminal. It is not a fallback from the Apple backend.

### Optional AudioServerPlugIn

Do not make a custom HAL plug-in a prerequisite for the first native-audio test. If Apple's driver exposes the full physical device, the DAW can use that device directly.

A virtual HAL bridge is a later option only if it solves a concrete integration requirement. It would:
- expose only channels actually supplied by the native CoreAudio backend;
- use shared memory established before I/O starts;
- use a versioned, pointer-free ABI and generation number;
- use a capture SPSC ring and absolute-sample-time playback slots;
- keep all USB and blocking work out of HAL I/O callbacks;
- use CoreAudio's actual sample-time contract for playback;
- never report a synthetic 4-in/2-out device if the physical backend does not provide those channels.

## 5. Reconstructed Mbox 2 hardware profile

For the standard device, original Digidesign reverse engineering establishes the default Internal-clock / AC3-off profile:

| Function | Interface | Alternate | Endpoint |
|---|---:|---:|---|
| Playback data | 2 | 3 | OUT `0x03` |
| Playback feedback | 2 | 3 | IN `0x83` |
| Analogue capture pair | 4 | 3 | IN `0x85` |
| S/PDIF capture pair | 5 | 3 | IN `0x86` |
| Alternate output path | 3 | 0 (disabled) | Not active in default mode |

The original driver enables interfaces 2, 4 and 5 for default Internal clock, yielding two output channels and four input channels. It sets all stream interfaces 2–5 to alternate 0 before selecting alternate 3 on enabled interfaces 2, 4 and 5.

It then sends endpoint sample-rate SET_CUR to data endpoints `0x03`, `0x85` and `0x86` (48 kHz payload `80 BB 00`). Endpoint `0x83` is a feedback endpoint and is not one of those three sample-rate targets.

The original preference selector maps S/PDIF clock to alternate 2 and Internal clock to alternate 3. Therefore MboxDIY's hard-coded alternate 2 is not a faithful implementation of the original driver's default Internal-clock profile. Do not silently copy that setting.

AC3 output's alternate-6 path is inconsistent with the decoded original `kAltInfo` table and remains unsupported/unresolved. Keep it disabled.

Linux's current quirk is a separate implementation: it selects alternate 2, supports interface 2 playback and interface 4 capture only, ignores interface 5, and maps interface 6's MIDI endpoints `0x02` OUT and `0x81` IN. It does not validate the four-input target. Interface-6 endpoint `0x82` remains unexplained by that Linux mapping; do not call it a control endpoint without evidence.

## 6. Startup and protocol boundaries

Keep these protocol paths distinct:

1. **Original Mavericks one-byte poll:** `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1` for the inspected false argument, `wIndex=1`, `wLength=1`. Response `0x01` causes a 300 ms retry. The function returns void and a non-`0x01` byte merely ends the loop; it is not independently proven READY.
2. **Linux/MboxDIY 18-byte boot-status poll:** same request pair but `wValue=1`, `wIndex=0`, `wLength=18`; Linux interprets byte `0x02` as READY and `0x01` as loading. Linux performs further configuration work. Do not merge this request with the Mavericks request.
3. **Original engine configuration:** after the original device startup gates, create the Ray engine, create interface services, apply alternates, set endpoint rates, set stream formats, finalise buffers and register the engine. Actual isochronous transfers begin later when CoreAudio starts the engine.
4. **Five-stage `DigiHandshake::Do`:** static evidence places this in a LatencyProfiler property path, not the ordinary device `initHardware → CreateAudioEngines` path. Do not insert it into boot or treat it as an interface-6 control protocol.
5. **Mbox2CS boot helper:** the original companion startup service has a separate Boot-driver detection and `MessageId = 3` re-enumeration path. This is not a proven firmware upload. Re-enumeration is excluded from the present design.

The previous modern one-byte polling attempt ended with `kIOReturnNoDevice` and a changed USB session identity. Its cause remains unresolved. No further vendor request or poll is proposed by this design. A future single-attempt test would need a separate safety review and explicit approval.

## 7. Audio data and timing contract

### PCM representation

- Hardware wire samples are packed signed 24-bit big-endian PCM as established by the Mbox/Linux source evidence.
- Keep the engine's audio path at 24-bit integer precision.
- A shared-memory prototype may use a canonical packed 24-bit representation; endian conversion, if required by the chosen ABI, is byte-order conversion only—not float conversion or a reduction in sample precision.
- CoreAudio format negotiation must be explicit. If a client requests another format, conversion belongs at the CoreAudio boundary, not in the USB transport.
- Do not advertise 16-bit capture as satisfying the target.

### Capture pairing

Interfaces 4 and 5 are independent stereo capture endpoints but form one four-channel input timeline.

The engine must not publish a four-channel frame until the matching sample-time data from both endpoints has been accounted for. Use USB bus-frame/sample-time keys and bounded per-endpoint staging. Define deterministic policies for:
- one endpoint completing late;
- a missing packet;
- short/underrun packet;
- device disconnect;
- restart/generation change.

Never let one capture endpoint silently advance the four-channel clock while the other endpoint is stale.

### Playback and feedback

Playback is a time-addressed stream, not an append-only FIFO. The original default path includes endpoint `0x83` feedback handling. Its exact feedback interpretation and timing algorithm must be decoded before implementing the Mbox playback scheduler.

A single-writer playback publication rule is required until CoreAudio WriteMix callback concurrency is proven. Sample-time addressing alone does not prevent overlapping writers or data races.

### Hardware clock

The hardware sample clock is independent of ring occupancy. Use USB bus-frame timing and the Mbox's proven feedback/clock information. Do not derive device clock from a capture ring that can stop advancing when no client is recording.

## 8. Ownership and deployment gate

Apple TN3190 states that a custom AudioServerPlugIn replacing Apple's USB Audio class driver needs a codeless dext to set `InhibitAudioClassDriver`. That deployment route is excluded.

The historical modern-Mac ownership evidence recorded `usbaudiod` as exclusive owner on interfaces 1–5, including 2/4/5. Matt's Eleven Rack design does not solve this: his audio interfaces are vendor-specific and not claimed by Apple's USB Audio driver.

Therefore:
- ordinary device-level access is not equivalent to audio-interface access;
- opening interface 6 does not grant access to interfaces 2/4/5;
- a successful endpoint-zero descriptor read does not prove safe vendor-control arbitration;
- `USBInterfaceOpenSeize`, IOUSBHost device capture, killing/restarting `usbaudiod`, USB reset/re-enumeration, and codeless dext are not fallback paths.

The remaining no-dext investigation is whether a reviewed device-level control/initialisation path can coexist safely with Apple's class driver and cause the native CoreAudio streams to become usable. This is unproven. The earlier failed poll is a stop condition until its session-identity change is understood.

## 9. Implementation sequence

### Phase A — source-level design (current)

- Preserve the current app and protocol branch.
- Record the component boundaries and hard ownership gate.
- Finish static decoding of the original feedback path and remaining stream lifecycle.
- Audit the saved full configuration descriptor's class-specific AudioControl, AudioStreaming and endpoint descriptors. The generic endpoint summary is insufficient to explain Apple's zero-stream result.
- Reconcile Mbox2CS boot/re-enumeration logic with the main driver without replaying it.

### Phase B — offline engine contracts

- Define backend capability/status structures.
- Define a strict engine lifecycle: STOPPED → STARTING → RUNNING → STOPPING → STOPPED, with FAULTED terminal until explicit recovery.
- Define a versioned control/status ABI and generation rules.
- Build packed-24-bit capture/playback ring tests, including wrap, overrun, underrun, stale generation and concurrent playback publication.
- Add a two-endpoint capture synchronisation model and tests.
- Keep all tests independent of IOKit/CoreAudio hardware.

### Phase C — control-app integration

- Replace direct production USB operations from the view model with an engine client.
- Keep read-only diagnostics as a separate service.
- Replace preview controls with backend capability-aware controls; unsupported controls stay disabled and clearly labelled.
- Display separate states for device detected, native CoreAudio streams available, engine ready and audio running.
- Retain the existing app identity and UI; do not create a duplicate app.

### Phase D — native CoreAudio feasibility gate

When the Mac is available, use read-only CoreAudio inventory and USB ownership evidence first. No vendor request is part of this phase.

Pass only if CoreAudio exposes the required four input and two output channels with a real 24-bit format and supported sample rate. If not, remain blocked and investigate descriptor/class-driver compatibility offline.

### Phase E — separately approved device-control experiment

Only after the previous session-identity failure is understood:
- review one exact request and its side effects;
- confirm device-level open and Apple interface ownership assumptions;
- define one bounded request, exact response-length validation and immediate stop on any unexpected result;
- do not set configuration, reset, re-enumerate, change alternates or open audio interfaces;
- require explicit user approval before execution.

### Phase F — sustained audio qualification

Only after a supported backend is demonstrated:
- prove independent analogue and S/PDIF capture;
- prove two-channel playback;
- verify 24-bit sample integrity;
- verify common clock and sample-time alignment;
- qualify 44.1/48 kHz and S/PDIF clock selection;
- test long-duration playback/recording, disconnect, restart and multiple CoreAudio clients;
- validate the DAW workflow only after CoreAudio works independently.

## 10. Acceptance criteria

A candidate is not a driver merely because a device appears in Audio MIDI Setup.

Minimum acceptance:
1. CoreAudio reports actual input/output stream objects and channel counts.
2. The active physical format is 24-bit packed PCM (or an explicitly validated equivalent that preserves 24-bit samples).
3. Four capture channels are simultaneously available and correctly routed.
4. Two output channels play reliably.
5. Capture endpoints 4 and 5 remain sample-aligned.
6. Playback uses a stable hardware-clock/feedback model.
7. The app's controls reflect actual backend state.
8. No prohibited ownership, security or firmware workaround is required.
9. Sustained tests show no unexplained dropouts, channel swaps or drift.
10. All lifecycle failures leave CoreAudio and system audio services intact.

## 11. Open questions that still require evidence

- Why does Apple's built-in USB Audio driver attach but publish no usable CoreAudio streams?
- Do the full class-specific descriptors and terminal links conform to the subset Apple supports?
- Does the Mbox's multi-stream ADC1 clock description prevent Apple's driver from inferring a shared clock?
- What is the exact meaning of interface-6 endpoint `0x82`?
- What is the original playback feedback endpoint `0x83` payload and control algorithm?
- Which exact original-driver path changes the front-panel USB/MIC indication, if any?
- What caused the prior modern handshake request to end with `kIOReturnNoDevice` and a changed session identity?
- Can a safe, documented device-level control request coexist with Apple's USB Audio class driver?

Until these are answered, no claim is made that the replacement can stream audio on the current macOS host.

## References

- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Matt's Eleven Rack source: https://github.com/Matt-Housley/eleven-rack-driver
- Matt's explanation of interface ownership and ordinary opens: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821
- MboxDIY pinned source: https://github.com/simonwjc/mbox2-macos-driver/tree/0d34c7b883e0ecb6caa07e8a72902b5866c594e4
- Linux Mbox 2 quirk: https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/sound/usb/quirks-table.h
- Project source: `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md`, `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`, `research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md`, `research/user-space-audioserverplugin-usb-ownership-architecture-gate-2026-12-16.md`, `research/matt-eleven-rack-shared-ring-source-audit-2026-12-15.md`, `research/mboxdiy-complete-source-audit-2026-12-18.md`.

No hardware was accessed and no USB request, service operation, installation, reset, re-enumeration or security change was performed for this design.


## 12. First source-level candidate added on this branch

The initial offline implementation now includes:

- `protocol/include/mbox2/pcm24.h`: checked packed 24-bit big-endian encode/decode helpers. The encoder rejects out-of-range values rather than clipping or wrapping; no float conversion is performed.
- `protocol/include/mbox2/backend_policy.hpp`: an explicit no-dext backend gate. It permits the Apple CoreAudio route only when the real device exposes input/output streams with exactly 4-in/2-out, packed signed 24-bit samples and an available supported sample rate. There is intentionally no direct-USB, seize, dext or service-eviction fallback.
- `protocol/tests/pcm24_tests.cpp` and `protocol/tests/backend_policy_tests.cpp`: boundary, round-trip, invalid-argument and backend-gate tests.
- Updated `protocol/CMakeLists.txt` and `protocol/README.md`.

GitHub Actions run [50269206315](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50269206315) completed successfully on 18 December 2026. Configure, build and the complete protocol CTest suite all passed. This is an offline software result only; it does not establish that Apple's driver exposes Mbox audio streams or that any hardware operation works.

The next code-level task is a pure, deterministic synchronisation model for the two independent capture endpoints (interfaces 4 and 5). It must pair data by USB-frame/sample-time identity and expose gaps explicitly before any shared ring or CoreAudio stream is connected.


## 13. Further source-level work completed

The descriptor itself has now been recovered from the `driverkit-foundation` branch and audited against Apple's published legacy USB Audio source and current TN3190. The detailed report is `research/mbox2-uac1-descriptor-audit-2026-12-18.md`.

The key new finding is that the original driver's default Internal-clock profile uses alternate 3 on interfaces 2, 4 and 5, while its S/PDIF-clock preference uses alternate 2. The saved descriptor makes the capture endpoints asynchronous on alternate 2 and synchronous on alternate 3. Apple's published legacy source revision 273.4.1 tries 16-bit defaults first and then falls back to the first supported PCM alternate. Since the Mbox advertises 24-bit PCM only, that source revision would choose alternate 2. Apple's current TN3190 independently warns that ADC1 clock relationships are ambiguous and that its driver infers them from rate lists and endpoint synchronization types.

This is now the leading static explanation for a possible Apple/Mbox clock-mode mismatch. It remains a hypothesis about the current macOS binary and does not yet explain conclusively why CoreAudio publishes zero streams. The old source snapshot must not be represented as the exact current driver.

The offline protocol core has also gained:

- `protocol/include/mbox2/capture_pair_sync.hpp`: bounded, allocation-free reference model for pairing interface 4 and interface 5 stereo samples by absolute sample time. It refuses mismatches, duplicate/stale samples and queue overflow; it never silently emits a partial four-channel frame.
- `protocol/include/mbox2/engine_lifecycle.hpp`: fail-closed lifecycle model. Backend readiness is required before RUNNING; transfers must drain before STOPPED; FAULTED requires explicit recovery and cannot auto-restart.
- Tests for both models, registered in `protocol/CMakeLists.txt`.

The latest complete GitHub Actions protocol run, [50269459005](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50269459005), passed on the branch after the new synchroniser and lifecycle tests were added. All protocol CTest targets completed successfully. This remains offline validation only.

The capture synchroniser is deliberately a reference model, not yet the production isochronous packet scheduler. The next implementation work should test the packet cadence and transfer-completion ordering against the original driver's actual input path before turning this into a real-time ring.


## 14. Refined no-dext control-plane possibility

The existing control-app source already contains a manual-only device-level implementation of the original one-byte `FirmwareHandshake(false)` request:

- `prepareDeviceInterface182()` creates the device interface without opening it or sending a request.
- `openDeviceInterface182()` uses ordinary `USBDeviceOpen`.
- `performFirmwareHandshakeProbe()` sends one `C0/85` request with `wValue=1`, `wIndex=1`, `wLength=1`.
- `performFirmwareHandshakePolling()` reproduces the legacy retry condition (up to 31 total attempts, 300 ms delay while a successful one-byte response is exactly `0x01`).
- Both methods are explicitly manual diagnostics and close the device interface afterward.

This provides a possible no-dext **control-plane** boundary: device-level EP0 operations may be distinct from ownership of audio interfaces 2/4/5. However, the earlier modern one-byte attempt ended with `kIOReturnNoDevice` and a changed USB session identity. The reason is unresolved, so this is not a recommendation to repeat it or to enable automatic polling.

The original boot companion's `MessageId = 3` path is now confirmed to dispatch to `IOUSBDevice::ReEnumerateDevice(0)`. It is a re-enumeration request, not an observed firmware upload. This is a separate lifecycle operation and remains excluded from the present implementation.

The leading hypotheses for Apple's zero-stream result are now ranked in the descriptor audit:
1. The Mbox-specific readiness/boot gate has not been completed before the generic Apple audio driver attempts stream setup.
2. Apple's generic driver may choose alternate 2, while the original default Internal-clock profile requires alternate 3.
3. The current Tahoe user-space audio driver may have parser/runtime constraints not represented by the older published AppleUSBAudio source.
4. The S/PDIF capture terminal is generically labelled as Analog Connector in the descriptor.

The first two are concrete and testable hypotheses, not conclusions. This ranking does not change the hard policy: no new vendor request, interface open, reset, re-enumeration or ownership change is proposed without a separate review and explicit approval.


## 15. Boot protocol separation encoded in the offline core

The protocol core now has `protocol/include/mbox2/boot_protocol.hpp` and `protocol/tests/boot_protocol_tests.cpp`.

It records the two observed request shapes separately:

| Request | `wIndex` | `wLength` | Response interpretation |
|---|---:|---:|---|
| Mavericks `FirmwareHandshake(false)` | 1 | 1 | byte `0x01` = retry; any other successful one-byte response only ends the legacy loop |
| Linux/MboxDIY boot-status request | 0 | 18 | byte 0 `0x01` = loading; byte 0 `0x02` = READY |

The parser rejects a failed transfer or an unexpected transferred length. This is intentionally stricter than MboxDIY and the Linux source's limited transfer-result checking. It does not issue requests, schedule retries, or claim that either protocol has been proven safe on current macOS.

This makes a previously easy-to-confuse point executable and testable: the original one-byte poll's non-`0x01` exit is not equivalent to the Linux `0x02` READY result. A future engine must not collapse them into one generic `firmwareReady` Boolean.

The latest protocol test run is pending after this addition; the prior complete run passed. No hardware was accessed.


## 16. Packed-24-bit shared transport v2

The existing protocol branch contained an earlier shared-memory ABI prototype using `float` samples. That remains in the tree for historical comparison and its existing tests, but it is **not** the selected hardware-engine transport. This respects the agreed decision not to add 32-bit-float conversion to the first implementation.

A separate packed-24-bit ABI v2 has now been added:

- `protocol/include/mbox2/transport_abi_v2.h`: pointer-free, versioned header; four capture channels; two playback channels; three bytes per sample; explicit big-endian sample-byte-order field; generation and monotonic frame counters.
- `protocol/include/mbox2/capture_ring_24.h`: SPSC capture ring with 12-byte four-channel frames, acquire/release publication, drop-newest overflow policy and generation checking.
- `protocol/include/mbox2/playback_ring_24.h`: absolute-sample-time playback ring with six-byte stereo frames, a per-slot sequence protocol, stale-sample rejection and explicit generation checking. It requires one serialized writer and one reader; it does not solve concurrent CoreAudio writers by itself.
- `protocol/tests/capture_ring_24_tests.cpp` and `protocol/tests/playback_ring_24_tests.cpp`: exact byte-preservation, wrap, missing-frame, generation and stale-write tests.

The v2 ABI preserves the Mbox's packed 24-bit big-endian sample bytes. It does not convert them to float or widen them to 32-bit PCM. If a future CoreAudio boundary requires another byte order or client format, that conversion belongs at that boundary and must preserve all 24 bits.

This is still a software-only ABI prototype. It is not mapped into shared memory, connected to a HAL plug-in, or connected to USB transfers. Its real-time performance, process-crash recovery, mapping validation and HAL writer-serialization policy still need separate review.
