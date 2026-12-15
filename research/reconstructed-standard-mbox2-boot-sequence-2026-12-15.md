# Reconstructed standard Mbox 2 boot sequence — phase boundaries and unresolved handshake (15 December 2026)

## Executive result

The original Mavericks driver's normal standard-Mbox-2 path can now be described as a series of distinct phases. This is more precise than treating the one-byte firmware poll as the whole boot sequence.

The evidence supports the following host-side order:

1. Device startup and model/revision identification.
2. Configuration 1 setup and AudioControl-interface/revision lookup.
3. Synchronous service rematch for interfaces 0 and 6.
4. The legacy one-byte firmware polling routine.
5. Creation and initialisation of the Ray audio engine.
6. Creation of four interface-service objects for interfaces 2, 3, 4 and 5.
7. Engine hardware configuration: alternate 0 on all stream interfaces, then selected alternate 3 on enabled interfaces 2, 4 and 5 for default Internal clock / AC3-off preferences.
8. Endpoint sample-rate SET_CUR requests at the three active data endpoints (0x03, 0x85, 0x86), then stream formats and buffer finalisation.
9. Controls and engine configuration complete; engine is registered.
10. Actual asynchronous isochronous transfers begin only later when Core Audio starts the engine.

This sequence is the original driver's host-side order reconstructed from static disassembly and saved descriptor evidence. It is not a claim that every stage completed successfully on every hardware revision, and it is not permission to replay the operations on current macOS.

## Phase 1 — device startup

The base device initHardware path on the known Mavericks driver:

1. Calls UsbSetConfiguration(1, false).
2. Finds the AudioControl interface (class 1, subclass 1, protocol 0) and reads bcdDevice.
3. Calls UsbRematchInterface(0).
4. On the relevant success path, calls UsbRematchInterface(6).
5. Calls FirmwareHandshake(false).
6. Calls the concrete RayDevice::CreateAudioEngines() on the successful rematch path.

The rematch operation uses service registration/matching, not alternate-setting changes. Modern macOS already had configuration 1 and interface 6 matched in the saved test, so this project must not repeat configuration setup or rematch operations blindly.

### Firmware poll is not a complete boot confirmation

FirmwareHandshake(false) sends a one-byte vendor device-to-host request:

- request type 0xC0, request 0x85;
- value 1, index 1, length 1;
- successful response byte 0x01 causes a 300 ms delay and retry;
- up to 30 retries after the initial request;
- transfer error or a response other than 0x01 exits the loop.

The function returns void; the response is not exposed as a success/failure result to the caller. Consequently, the saved successful modern transfer returning byte 0x01 demonstrates only that the transfer succeeded and met the legacy retry condition. It does not demonstrate that firmware initialisation completed.

The earlier bounded modern poll ended with kIOReturnNoDevice and a changed USB session identity. This remains unresolved. No more firmware requests are authorised without a separately reviewed plan and explicit user approval.

## Phase 2 — engine construction and interface-service creation

RayDevice::CreateAudioEngines() allocates a RayEngine, initialises it using the device's stored dictionary and preference data, and registers it only if engine initialisation succeeds.

CreateAudioInterfaceServices() obtains interface objects from its provider, matches their interface numbers against the four-entry stream-interface table (2, 3, 4, 5), creates a MaudioShDrRayUsbInterfaceService for each, and registers those service objects with the engine-owned collection.

This object construction does not itself start isochronous transfers. It prepares the interface-service layer used by later configuration and streaming.

## Phase 3 — default hardware configuration inside engine initHardware

For the standard Mbox 2 with the initial default preferences:

- clock source = Internal (0);
- AC3 output = disabled (0);
- enabled interface mask = 0x34;
- interfaces 2, 4 and 5 enabled; interface 3 disabled;
- output = 2 channels; input = 4 channels;
- selected alternate = 3.

CommonConfigureSteps() performs this ordered configuration:

1. Determine the selected alternate from the current formats and preferences.
2. Apply alternate 0 to all four stream interfaces (2, 3, 4, 5).
3. Apply alternate 3 to enabled interfaces 2, 4 and 5; keep interface 3 at alternate 0.
4. Obtain the active endpoint pipes through the interface-specific service implementations.
5. Send endpoint sample-rate SET_CUR for 48 kHz to data endpoints 0x03, 0x85 and 0x86 (payload 80 BB 00).
6. Apply input/output stream formats and external sample-rate mode.
7. Finalise buffers.

The feedback endpoint 0x83 is not one of the three ordinary data-endpoint SET_CUR targets. It has a separate feedback role.

This is the first confirmed hardware-changing audio-engine configuration stage after the firmware poll. It requires ordinary access to interfaces 2, 4 and 5. On current macOS the historical owner was usbaudiod; do not attempt these operations while that ownership conflict persists.

## Phase 4 — engine registration versus stream start

After hardware configuration, the engine completes its IOAudioEngine configuration transaction, creates controls and registers the engine.

Actual USB audio transfer scheduling is a later event:
- performAudioEngineStart() obtains the current USB frame number;
- computes a safe lead frame;
- calls MaudioShDrRayUsbEngine::StartStreams();
- active stream objects start their active interface services;
- interface implementations submit asynchronous isochronous frame lists.

For default Internal-clock operation, interface 2 is the AsyncWrite playback path and interfaces 4/5 are AdaptiveRead capture paths. Interface 3 is disabled.

Do not conflate engine registration with actual audio streaming.

## Separate five-stage DigiHandshake path

The binary also contains DigiHandshake::Do() and helpers for stages 0–4, associated with a LatencyProfiler property handler. The saved call-graph evidence does not place this path in the normal initHardware() → CreateAudioEngines() → CommonConfigureSteps() sequence.

Its exact stage operations and trigger semantics remain unmapped. It must therefore remain a separate investigation item rather than being inserted into the normal boot sequence by assumption. No stage should be invoked or reproduced on hardware based only on its name or property string.

## LED interpretation

The Mbox 2 manual describes the USB LED as a USB-power indicator and the Mono LED as the physical Mono switch indicator. The original audio-driver call paths inspected so far contain no explicit LED-control request. Neither LED is a reliable marker for completion of one of the software phases above.

## Current implementation gate

The reconstructed original sequence is now sufficiently detailed to plan the host-side engine state machine. The immediate blocker is not a missing guessed boot command: it is supported ordinary access to interfaces 2, 4 and 5 while macOS may own them through usbaudiod.

The project's constraints remain:
- no seize/forced takeover;
- no stopping or killing usbaudiod;
- no DriverKit or codeless dext route;
- no SIP or Startup Security reduction;
- no reset, re-enumeration, speculative configuration or further USB requests without explicit approval.

The next modern-side step is a read-only Core Audio object inventory. If Apple's existing audio device exposes usable streams, we can assess that client path separately. If it exposes no streams/channels, that fallback is closed and the direct USB architecture remains conditionally blocked by class-driver ownership.

## Evidence references

- research/milestone-1-usb-startup-2026-12-07.md
- research/first-hardware-configuration-altsetting-and-samplerate-2026-12-15.md
- research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md
- research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md
- research/engine-start-to-isochronous-transfer-chain-2026-12-15.md
- research/mbox2-front-panel-leds-and-boot-milestones-2026-12-15.md
- research/firmware-handshake.md

No hardware, USB interface, Core Audio IOProc, sample rate, or system service was changed or started during this research.


## 16 December correction — exact rematch gates

The detailed branch instructions around `0x4f62–0x4fc3` have now been decoded more precisely; see [USB wrapper identities and exact initHardware gates](usb-configuration-wrapper-and-init-hardware-gates-2026-12-16.md).

- `UsbRematchInterface(0)` is attempted first.
- If interface 0 rematching fails, the driver still calls `FirmwareHandshake(false)`, then returns false. It does not attempt interface 6 or create the audio engine.
- If interface 0 succeeds, interface 6 is attempted, followed by `FirmwareHandshake(false)`.
- If interface 6 fails, the driver returns false without engine creation.
- Only after both rematches succeed does it call `CreateAudioEngines()`. A zero/success IOReturn from that method produces a true `initHardware()` result; a non-zero result produces false.

This supersedes any reading that the firmware poll itself is conditional on successful interface-0 rematching or that the poll's response controls the Boolean return. The poll is called on both branches, returns void, and is not the success gate. The actual gates are the interface-rematch IOReturns and the subsequent engine-creation IOReturn.

The provider calls surrounding `UsbSetConfiguration(1, false)` are also now mapped to `IOUSBDevice::handleOpen`, `SetConfiguration`, `handleIsOpen`, and conditional `handleClose`, based on the disassembly argument shapes and Apple IOUSBDevice virtual-method declaration order. The separate addendum records confidence and evidence.
