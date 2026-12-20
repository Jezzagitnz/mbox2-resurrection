# Line 6 CoreAudio source review — detailed transfer and HAL findings

Date: 2026-12-20
Branch: `design/mbox2-integrated-replacement`
Scope: inspect the actual `pbannykh/line6-coreaudio` daemon, shared-memory ABI, AudioServerPlugIn implementation, tests and installer. Identify what transfers to Mbox 2 and what must be redesigned.

## Executive finding

The Line 6 project is a strong precedent for the *process architecture*:

`USB daemon → shared memory → AudioServerPlugIn → CoreAudio`

Its published README reports working, stable input capture on Apple Silicon without a kernel extension, DriverKit extension or paid Developer ID account.

It is **not** a USB ownership workaround and its USB code cannot be copied into the Mbox implementation under the project's no-seize rule. Direct source inspection shows that the daemon uses libusb, whose macOS backend opens the parent USB device with `USBDeviceOpenSeize`; the later interface claim uses ordinary `USBInterfaceOpen`. Replacing only the interface-claim call would therefore leave the prohibited parent-device seize in place. The whole libusb transport/open path must be replaced by the selected ordinary IOUSBHost/IOUSBLib route.

## 1. What the working daemon actually does

Source: `daemon/src/usb.rs`, `daemon/src/devices.rs`, `daemon/src/main.rs`.

- Uses libusb asynchronous isochronous transfers, with eight transfers in flight per direction and eight USB packets batched in each transfer.
- Submits capture IN and playback OUT requests. For the POD X3 specifically, OUT packets contain silence: the device requires OUT traffic to clock its capture stream (`IN_NEEDS_OUT`).
- Processes each completed IN packet independently. It keeps whole audio frames and discards a partial packet tail instead of carrying partial samples into the next USB packet.
- Raises the capture/event thread to `USER_INTERACTIVE` QoS.
- Uses a watchdog: if the shared-memory frame counter stops advancing, it tears down the transfer engine and retries device discovery.
- Runs as a per-user LaunchAgent, separately from the sandboxed HAL plug-in.

These are useful lifecycle and scheduling patterns. The exact transfer sizes, batching, endpoints, packet timing and device-clock assumptions are POD X3-specific and must not be transplanted.

## 2. Why its USB path does not solve Mbox ownership

The Line 6 Rust daemon calls `libusb_open_device_with_vid_pid`, then `libusb_claim_interface`. Inspection of libusb's Darwin backend shows:

- `darwin_open` calls `USBDeviceOpenSeize` on the parent device.
- `darwin_claim_interface` calls ordinary `USBInterfaceOpen` on the interface.

Therefore the project is not a no-seize example. It runs on a device/interface that is available to its daemon; it does not demonstrate a way to open interfaces already exclusively owned by macOS's audio service.

For Mbox, use the ordinary IOUSBHost options-NONE parent/interface path under investigation. Do not wrap the Mbox path in libusb and do not use DeviceCapture, DeviceSeize or a seize-based fallback.

References:
- https://github.com/pbannykh/line6-coreaudio/blob/main/daemon/src/usb.rs
- https://github.com/libusb/libusb/blob/master/libusb/os/darwin_usb.c

## 3. What transfers to the Mbox 2 transport — and what does not

| Line 6 implementation | Mbox 2 requirement |
|---|---|
| POD X3 high-speed isochronous packet engine | Full-speed Mbox packet scheduling; derive packet geometry from the Mbox descriptors and original driver |
| One capture IN endpoint | Two capture IN endpoints, 0x85 and 0x86 |
| One OUT endpoint carrying silence | Real playback on 0x03, with output pacing governed by feedback endpoint 0x83 |
| POD X3 requires OUT traffic to clock capture | Do not assume this rule applies to Mbox; implement the Mbox capture/playback protocol and feedback independently |
| S24_3LE (packed 24-bit little-endian) | S24_3BE (packed signed 24-bit big-endian) |
| Eight capture channels, two playback channels | Four capture channels, two playback channels |
| One active audio interface/alternate setting | Mbox playback and capture interfaces/alternate settings as defined by its descriptors and original driver |
| Host-clock timeline not locked to device clock | Mbox must account for its feedback/clock-control path; do not accept periodic drift/clicks as a design target |

The Line 6 packet callback's per-packet framing rule is a useful warning, not a substitute for examining Mbox packet boundaries and frame counts. Mbox's feedback endpoint must be decoded and used to schedule playback correctly; the Line 6 project has no equivalent playback implementation to borrow.

## 4. Shared-memory design: useful skeleton, insufficient ABI

The Line 6 shared-memory ABI is a single-producer/single-consumer ring of interleaved Float32 samples, with a monotonic atomic frame counter. It is simple and effective for its one-way capture path.

Mbox is full duplex. The Mbox shared-memory contract should have two independent directional rings:

1. **Capture ring:** USB daemon writes captured frames; HAL plug-in reads them.
2. **Playback ring:** HAL plug-in writes frames supplied by CoreAudio clients; USB daemon reads and packetises them for endpoint 0x03.

Each direction needs its own monotonic producer/consumer positions and explicit overrun/underrun behaviour. Do not reuse a single `write_frames` counter for both directions. The USB daemon should perform all byte-order conversion at the boundary: S24_3BE to Float32 for capture, and Float32 to S24_3BE for playback.

The existing Line 6 ring is 65,536 frames (about 1.37 seconds at 48 kHz). That is a capacity choice, not a latency target; Mbox's usable latency and feedback scheduling should be designed from the actual USB cadence and the required safety margin.

Source: `shared/line6_shm.h`, `daemon/src/shm.rs`.

## 5. AudioServerPlugIn findings

Source: `plugin/Line6HAL.c`.

The plug-in demonstrates the important division of responsibility:
- the daemon owns USB sessions and transfer scheduling;
- the plug-in publishes CoreAudio objects and moves audio between CoreAudio buffers and shared memory;
- the plug-in watches daemon progress and changes the published device list when the hardware/daemon disappears or recovers.

But the Line 6 plug-in is explicitly input-only:
- its device stream configuration reports zero output buffers;
- `WillDoIOOperation` advertises only `ReadInput`;
- `DoIOOperation` copies capture frames from the shared ring into CoreAudio's buffer.

For Mbox, the HAL object model must expose both input and output stream scopes, with four capture channels and two playback channels, and implement both input-read and output-write operations. The output callback must write to the playback ring; the daemon must consume that ring and form endpoint 0x03 isochronous packets.

### Clocking caveat

Line 6's `GetZeroTimeStamp` returns a stable 48 kHz timeline anchored to the Mac host clock. Its own architecture notes admit this is not sample-locked to the hardware clock; the README reports that a small clock difference can cause an occasional click in long sessions.

That is not an acceptable clock strategy to copy blindly for Mbox. The Mbox feedback endpoint 0x83 and the original driver's sample-rate/clock-control work must remain part of the transport design. The HAL timeline and USB packet scheduler must be reconciled so the shared rings neither steadily fill nor drain.

### Real-time callback caution

The Line 6 `DoIOOperation` takes a pthread mutex to update its read cursor. It is a useful working reference, but Mbox should aim to keep its real-time callbacks free of blocking locks and USB calls. A lock-free or bounded atomic cursor protocol is preferable, particularly once both directions and multiple CoreAudio clients are active.

## 6. Tests and packaging worth adopting

The Line 6 `haltest` harness loads the plug-in in its own process rather than into `coreaudiod`. It checks property enumeration/size consistency and simulates the IO callback against a known test signal. This is a valuable safety gate before installing a HAL plug-in: a malformed property response can destabilise the CoreAudio host.

Its packaging also confirms a practical local-use route:
- build the HAL bundle with the Command Line Tools;
- ad-hoc sign it;
- install it under `/Library/Audio/Plug-Ins/HAL` with administrator approval;
- run the USB daemon as a per-user LaunchAgent.

The separate LaunchAgent matters: do not launch an unsandboxed USB daemon as a child of a sandboxed control app and assume it escapes the parent's sandbox. Also, do not copy the Line 6 installer wholesale: its installer intentionally stops existing Line 6 daemons before installation, which is not an appropriate pattern for an Mbox hardware experiment.

## 7. Licensing boundary

The Line 6 repository declares `GPL-2.0-only`; the Mbox project declares `GPL-3.0-only`. Treat Line 6 as a technical design reference unless licence compatibility and the intended distribution are reviewed. This report records architecture and behavioural observations; it does not import Line 6 source code.

## 8. Concrete Mbox design consequences

The Line 6 review strengthens the existing direction but narrows exactly what should be borrowed:

1. Keep the separate per-user USB daemon, shared-memory boundary and minimal HAL plug-in.
2. Replace libusb entirely with the ordinary no-seize IOUSBHost route. Parent-device open and child-interface open must both use options NONE; no seize/capture fallback.
3. Keep USB request scheduling, endpoint state, packet buffers and recovery out of the HAL plug-in.
4. Implement separate capture and playback rings.
5. Preserve the Mbox-specific dual capture endpoints, playback endpoint, feedback endpoint, packed S24_3BE format, original packet batching and clock-control rules.
6. Implement full-duplex HAL properties and IO callbacks, and extend the test harness to verify both directions, underrun/overrun handling, channel counts, and stable clock behaviour.
7. Use an independent per-user LaunchAgent for the USB daemon and an ad-hoc-signed HAL bundle for local installation, subject to the project's security review.

## Pass-8 viability verdict

**Still viable.** The Line 6 source confirms that the daemon/shared-memory/HAL split is practical on Apple Silicon and supplies useful lifecycle, watchdog, HAL-property and self-test patterns. It does not solve Mbox interface ownership: its macOS libusb parent open uses the excluded seize API. Mbox still needs the ordinary IOUSBHost no-match handoff to work before the USB engine can claim interfaces 2, 4 and 5. Full duplex and feedback-clock handling require a substantially more capable transport and HAL layer than Line 6's input-only implementation.

No Mbox hardware operation was performed in this pass.
