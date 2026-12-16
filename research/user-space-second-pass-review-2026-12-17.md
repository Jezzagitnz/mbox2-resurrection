# User-space architecture second-pass review — 17 December 2026

**Scope:** Re-review the current Mbox 2 user-space route before the M1 Pro becomes available. No firmware, DriverKit, kext, SIP, seize, service eviction, reset, or live USB work is proposed.

## Executive conclusion

The review found no supported way to force ordinary user-space access to Mbox audio interfaces 2, 4 and 5 while Apple's USB Audio service holds them. The important opportunity is to separate two architectures that had become too easy to conflate:

1. **Native Apple USB Audio backend (preferred first test):** retain Apple's class driver and use the real Mbox Core Audio device through normal Core Audio client APIs, if it exposes usable streams and formats.
2. **Custom user-space USB audio engine:** requires ordinary exclusive opens of the Mbox audio interfaces and therefore remains blocked if usbaudiod owns interfaces 2/4/5. A plain AudioServerPlugIn does not provide a cooperative release or interface-ownership bypass.

A separate helper + virtual AudioServerPlugIn is a possible bridge only after (1) works. It is not the first thing to build. If the native Mbox Core Audio device has usable input/output streams, first test the physical device directly; LUNA may be able to select it without a virtual device.

A second important correction: Apple's modern IOUSBHost framework itself documents app-process asynchronous isochronous transfers. Matt's use of IOUSBLib is a valid implementation reference, but IOUSBLib should not be assumed to be the only user-space API. This changes the preferred API candidate if ordinary interface ownership is ever available; it does not change the ownership gate.

## 1. Ownership boundary — unchanged, no overlooked escape hatch

- The device-level USBDeviceOpen() session, endpoint-zero control requests, and interface-level USBInterfaceOpen() sessions are distinct.
- A successful device-level open does not confer ownership of interfaces 2/4/5 or access to their isochronous pipes.
- The existing read-only hardware candidate tests only the ordinary device open/close, not vendor requests.
- The old C0/85 polling result 0x01 is a retry state, not firmware acceptance. A later attempt ended with kIOReturnNoDevice and a changed session identity. Do not repeat it.
- Legacy SetConfiguration and interface-rematch steps are not safe to replay against the already-running modern host service. Configuration 1 is already active.
- IOUSBHostObject initialization establishes exclusive ownership of the selected service. If an IOUSBHostInterface is already open for exclusive access, initialization returns nil.
- USBInterfaceOpenSeize, IOUSBHost device capture/seize, killing/evicting usbaudiod, reset/re-enumeration, and security-policy changes remain excluded.
- No documented cooperative API was identified that asks Apple's USB Audio service to release selected interfaces while keeping the device and service state intact.

**Decision:** If a fresh read-only owner check still shows usbaudiod on interfaces 2/4/5, the direct Mbox isochronous user-space transport remains blocked under the current rules. Do not try another wrapper around the same exclusive open.

## 2. The native Apple USB Audio route deserves first priority

Apple's TN3190 recommends the built-in USB Audio class driver where possible. It documents the AppleUSBAudioEngine:<manufacturer>:<product>:<serial-or-location>:<stream-interface-list> Core Audio device UID format for devices published by that driver.

The current read-only gate originally used only a name substring. It has now been hardened to require:
- USB transport;
- the exact standard Mbox 2 model name; and
- the Apple USB Audio UID prefix AppleUSBAudioEngine:Digidesign:Mbox 2:.

The UID is also printed in the evidence report. This is stronger than a generic Mbox/Avid name match and helps distinguish the physical Apple-managed USB device from virtual or unrelated devices. If the actual device reports a different UID, preserve the raw inventory and investigate the mismatch; do not silently broaden the match.

The native route is viable only if the device publishes the full standard Mbox 2 topology (exactly four input channels and two output channels), input and output streams, physical Linear PCM formats, and at least one common supported Linear PCM rate (44.1 or 48 kHz) across every input and output stream. The gate also records device-alive state, active stream counts, nominal rate and buffer-size properties. A device entry in Audio MIDI Setup or a USB service match is not enough. These stricter conditions were added after identifying that the previous classifier could incorrectly accept a one-input/one-output device.

### Important simplification

If the physical Mbox Core Audio device works, test it directly first:
1. enumerate the exact physical device;
2. register a C-based Core Audio IOProc in a separate ordinary client process;
3. after explicit approval, start a bounded, silent IO test and verify callbacks/input/output buffer metadata;
4. only then assess LUNA.

Do not build a virtual AudioServerPlugIn merely to duplicate a physical Core Audio device that already works.

## 3. Modern app-process USB isochronous API — newly identified

Apple's IOUSBHost framework is a user-space host-driver API. IOUSBHostPipe exposes two asynchronous isochronous API shapes: the per-frame-list method is documented from macOS 10.15, while the transaction-list method is documented from macOS 12. The frame-list method reports per-frame requested/completed byte counts, status and timestamp; the transaction-list method reports status, request/completed counts, buffer offset and timestamp. Both accept a first USB frame number and completion handler. The Mbox is full-speed USB 1.1, so the per-frame API may map more naturally to its 1 ms frame cadence; do not assume the newer transaction-list API is better without comparing semantics. Both methods are now included in a compile-only SDK smoke test.

This is relevant because the existing Mbox project already uses IOUSBHostInterface for the previously proven interface-6 read-only work. If a required audio interface is ever available for ordinary access, IOUSBHostPipe is a modern API candidate for the Mbox engine. It should be compared with Matt's IOUSBLib implementation on callback scheduling, frame-number semantics, queue depth, buffer lifetime, error reporting and timing stability.

**Crucial limitation:** IOUSBHostObject initialization also establishes exclusive ownership. It does not bypass Apple's usbaudiod owner. Do not initialize interfaces 2/4/5 if the read-only owner check identifies usbaudiod. If ownership is clear, a future API prototype should use IOUSBHostObjectInitOptionsNone and stop after a non-streaming pipe/API validation; no alternate setting or transfer is part of the initial probe.

The IOUSBHost device-capture and device-seize options are explicitly excluded. Device capture terminates associated clients and drivers and resets the device on destroy.

Research record: research/iousbhost-isochronous-user-space-api-review-2026-12-17.md.

## 4. Correct interpretation of the AudioServerPlugIn / TN3190 requirement

TN3190's codeless-dext requirement applies when an AudioServerPlugIn is being used as the custom driver that must inhibit Apple's USB Audio class driver for the same USB device. That direct-replacement architecture is incompatible with the project's no-dext decision.

It does not establish that a separate virtual AudioServerPlugIn can never coexist with an independently Apple-managed physical USB audio device. The bridge idea is materially different:
- helper process is a normal Core Audio client of Apple's physical Mbox device;
- AudioServerPlugIn publishes a separate virtual device;
- helper and plug-in exchange PCM through an established shared-memory mapping;
- declared Mach-service IPC is control-plane only;
- plug-in callbacks never call client HAL APIs or perform synchronous IPC.

Apple QA1811 explicitly says the plug-in must not call client HAL APIs and must declare Mach service names in AudioServerPlugIn_MachServices.

This bridge remains conditional and unimplemented. It also introduces clock-domain drift, lifecycle, mapping permissions, engine crash/restart, and real-time callback constraints. It should not be built until a real physical IOProc is proven.

## 5. Additional bridge and HAL risks — still open

- The shared-memory ABI/rings are host-independent scaffolding, not an integrated helper/HAL transport.
- Capture SPSC is single-producer/single-consumer and must be generation-reset while quiesced.
- Playback is absolute-sample-time-addressed, not FIFO; Matt's multi-client evidence supports this. The current playback writer still requires external serialization. The host's WriteMix concurrency guarantee remains unproven.
- A physical device IOProc and a virtual HAL clock are separate timing domains. The bridge needs a bounded drift/latency policy, not just copying buffers at callback arrival.
- Mach service permission is documented; the exact sandbox-safe shared-memory creation/mapping handoff is not yet proven on the target macOS.
- Device start/stop, helper crash, hot unplug, stale mapping generation and sample-rate changes need an explicit lifecycle contract.
- No DoIOOperation callback may block, wait on IPC, allocate, log, lock, or issue USB calls.

## 6. Existing work reviewed — avoid repeating

- USB discovery, descriptors and interface 6 ordinary read-only access are already established.
- The full 646-byte configuration descriptor is captured.
- The default original-driver mode and stream endpoint topology are reconstructed.
- The original Mavericks handshake semantics are corrected: 0x01 means retry.
- The current branch has a versioned pointer-free transport ABI, capture/playback rings, startup state models, full-speed cadence arithmetic, and synthetic tests.
- There is no functioning Mbox user-space isochronous engine or AudioServerPlugIn target yet.
- Historical modern Core Audio inventory reported no usable formats/channels; that evidence must be refreshed on the M1 Pro before rejecting the native backend.

## 7. First Mac session — ordered, non-destructive test plan

1. Preserve and inspect the local worktree/branch first; fetch/reconcile without reset, clean, force-push or overwriting local changes.
2. Run the updated hardware-readiness candidate and save its complete evidence directory.
3. Read current UsbExclusiveOwner values for interfaces 2, 4, 5 and 6. Do not attempt an interface open if any required audio interface is owned by usbaudiod.
4. Record the ordinary device-level open/close result separately; do not send a control request.
5. Inspect Core Audio inventory and the exact AppleUSBAudioEngine UID, four-input/two-output channel topology, stream objects, physical Linear PCM formats, common 44.1/48 kHz support, nominal rate, alive state and buffer properties.
6. If the native device is a full-duplex candidate, stop and review the report before any IOProc start. The live test is a separate explicit approval because AudioDeviceStart starts actual device I/O.
7. If native streams are absent and interface ownership is clear, prototype the ordinary IOUSBHost API surface separately before implementing any Mbox transfer scheduler. If interfaces remain owned, do not attempt to open them.
8. If the native device exposes no usable streams and the required USB interfaces remain owned, report the direct user-space route as blocked under the current constraints; do not pretend a virtual plug-in can create missing USB transport.

## 8. Current recommendation

Prioritise the native Apple backend test. In parallel, keep the modern IOUSBHost isochronous API as the first direct-transport candidate if and only if ordinary interface ownership is available. Do not invest in the virtual HAL bridge until the native physical backend is proven, and do not invest in direct interface streaming while Apple's exclusive ownership remains unresolved.

This review is research/architecture guidance only. No hardware was accessed and no USB request, IOProc, stream start, format change, reset, firmware action, or system-service change was performed.
