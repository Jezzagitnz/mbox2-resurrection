# Original Mbox 2 engine-start to isochronous-transfer chain — 15 December 2026

## Executive finding

The original driver separates engine initialisation from actual USB audio streaming.

- `RayEngine::initHardware()` configures interfaces, alternate settings, sample rate, formats and buffers, creates controls, completes the IOAudioEngine configuration transaction, and returns.
- `RayDevice::CreateAudioEngines()` registers the engine only after that initialisation succeeds.
- Actual USB isochronous transfers begin later, when the audio engine is started: `RayEngine::performAudioEngineStart()` obtains a current USB frame number, computes a safe start frame, and calls `MaudioShDrRayUsbEngine::StartStreams()`.
- `StartStreams()` visits active stream objects; each stream starts its active interface services; each service delegates to its interface subclass's Start method, which submits low-latency isochronous frame lists.

Therefore, completing the original `initHardware()` sequence is not the same as starting audio transfers. The Mbox USB LED may respond to one of these stages, but no LED-specific control request or LED transition has been proven by static analysis.

## Exact vtable resolution

The `RayEngine` vtable address point is `0x264c0`. Slot `+0xce8` is at `0x271a8` and contains the function pointer `0x7a14`, exactly:

`MaudioShDrRayUsbEngine::StartStreams(unsigned long long)`.

`RayEngine::performAudioEngineStart()` at `0xbdee` calls this slot after successfully obtaining a USB frame number and calculating the start frame. The exact original binary SHA-256 remains `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`.

## Start chain

1. `performAudioEngineStart()` checks the engine/stream state and requires the device object.
2. It calls `MaudioShDrRayUsbDevice::UsbGetFrameNumber()`. That reads the current bus frame through the IOUSB provider's frame-number API; it is not the firmware handshake and is not a USB control request.
3. It adds a small scheduling lead and, for asynchronous mode, aligns the start frame to the driver's frame cadence.
4. It calls `StartStreams(startFrame)`.
5. `StartStreams()` iterates the engine's stream collection and filters to active `MaudioShDrRayUsbStream` objects.
6. It calls each active stream's `Start(startFrame, frameOffset)`.
7. `MaudioShDrRayUsbStream::Start()` iterates its interface-service collection, filters to active services, and calls `MaudioShDrRayUsbInterfaceService::Start(startFrame)`.
8. The service delegates to the interface wrapper's virtual Start method (`+0x868`).
9. The interface-specific Start method submits low-latency isochronous frame lists and transitions the interface wrapper to its running state.

For the default standard Mbox 2 configuration already decoded:
- interface 2 is the `AsyncWrite` output path; its Start routine starts its feedback helper and submits playback frame lists;
- interfaces 4 and 5 are `AdaptiveRead` input paths; their Start routines submit capture frame lists;
- interface 3 is disabled and is not started in this default configuration.

The async write Start path contains a separate feedback stream and a bounded initial frame-list submission loop. The capture paths have their own frame-list cadence. These are later streaming operations, not boot-time firmware commands.

## Front-panel LED distinction

The Digidesign Mbox 2 Getting Started Guide describes the USB LED as indicating that the unit has received power from its USB connection; it does not describe it as an audio-stream-activity indicator. The same guide says the Mono LED lights when the physical Mono switch is engaged. See `research/mbox2-front-panel-leds-and-boot-milestones-2026-12-15.md`.

Accordingly, the earlier possibility that the USB LED might only light when `StartStreams()` begins is withdrawn. The stream-start trace proves when isochronous audio transfers begin, but it does not prove or explain the USB LED state. The original audio-driver paths inspected contain no explicit LED-control command.

If the USB LED remains dark while the device enumerates, treat that as a separate power/firmware/hardware diagnostic, not as evidence that an additional driver vendor request or audio stream must be sent. The Mono LED being lit is consistent with the Mono switch being engaged and is not a driver boot-status indicator.

## Safety boundary

No executable was run or loaded and no USB device was accessed for this analysis. No USB requests, alternate-setting changes, resets, re-enumeration, interface seizure, or `usbaudiod` changes were made or authorised.

The modern implementation still needs ordinary, supported access to the relevant interfaces. The old kext's ability to open them does not justify a seize/force-open workaround on current macOS.
