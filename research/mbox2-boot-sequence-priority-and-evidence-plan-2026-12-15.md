# Mbox 2 boot sequence — priority and evidence plan

**Date:** 15 December 2026  
**Priority:** Highest — hardware initialisation before audio-engine development  
**Status:** Research plan; no USB I/O and no hardware changes

## Objective

Reach a repeatable, evidence-backed Mbox 2 hardware initialisation sequence that explains how the standard Mbox 2 transitions from ordinary USB attachment to its operational state (including the expected LED change). Do not treat Audio MIDI Setup visibility, interface discovery, a successful control-transfer return, or reaching the original driver's audio-engine creation call as proof that the hardware is initialised.

## Known starting point

Already achieved and not to be reopened as basic milestones:

- Standard Mbox 2 enumerates as VID/PID 0x0dba:0x3000, revision 0x0138.
- Configuration 1 and the USB interface descriptors have been observed.
- Interface 6 is discoverable and has been opened through ordinary user-space access in prior tests.
- A one-byte vendor control transfer using the Mavericks request shape completed successfully on one attempt and returned 0x01.
- A bounded repeat test later stopped with kIOReturnNoDevice on attempt 3. The device remained visible in macOS, but its USB sessionID/service identity changed. No reset, re-enumeration, alternate-setting change, seize, or usbaudiod stop was issued by that test.

These results establish limited USB communication, not firmware readiness or successful hardware startup.

## Evidence-backed original Mavericks path

The original driver's initHardware path is currently reconstructed as:

1. Identify the model and obtain the USB provider.
2. Call UsbSetConfiguration(1, false).
3. Find the AudioControl interface and read bcdDevice.
4. Call UsbRematchInterface(0).
5. Call UsbRematchInterface(6).
6. Call FirmwareHandshake(false).
7. On the successful control-flow path, call RayDevice::CreateAudioEngines().

Important details:

- UsbRematchInterface(0/6) is interface service matching/registration in the original kernel-driver environment. It is not SetAlternateInterface and is not equivalent to opening a user-space interface.
- FirmwareHandshake(false) sends bmRequestType 0xC0, bRequest 0x85, wValue 1, wIndex 1, wLength 1.
- The original routine retries after 300 ms only when the transfer succeeds and the one-byte response equals 0x01. It makes one initial attempt and allows up to 30 retries.
- A transfer error or any other response ends that polling loop.
- The original function returns void. Its return does not prove firmware acceptance, and it does not determine initHardware's Boolean result.
- The Linux 18-byte boot-status exchange (wIndex 0, wLength 18, 0x01 loading / 0x02 ready) is a distinct implementation and must not be substituted for the Mavericks transaction without evidence.

## The key unresolved boot work

The original binary also contains a separate multi-stage DigiHandshake path:

- HandleDigiHandshakeProperty at 0x9f00
- DigiHandshake::Do at 0x9f66
- stage helpers at 0xa174, 0xa1a8, 0xa1da and 0xa1e6
- five apparent stage values, 0 through 4
- a property named LatencyProfiler

The operations and call relationships of these stages have not yet been mapped. This is a high-priority gap: the multi-stage handshake may be relevant to the device's actual readiness, LED behaviour, clock/latency setup, or later stream initialisation. Do not assume which of these is true until the helper bodies and call sites are decoded.

## Required read-only reverse-engineering sequence

Work through the original binary in this order, keeping the binary private:

1. Decode HandleDigiHandshakeProperty and DigiHandshake::Do completely, including branches, state transitions, arguments and return values.
2. Decode all four stage helper bodies and identify which stage values they implement. If a fifth stage is inline or elsewhere, locate it rather than guessing.
3. Find every call site that constructs, invokes, schedules or resumes DigiHandshake::Do. Determine whether it runs during initHardware, after engine creation, on a property change, or during stream start.
4. Resolve every USB/control/interface virtual call made by those helpers against the matching Mavericks IOUSBFamily vtables. Record exact request fields, lengths, timeouts, retry/delay policy and success/error branches.
5. Identify writes to device state, properties, LED-related controls (if any), sample-rate/clock state and stream configuration. Do not label a field by meaning until supported by data flow or symbols.
6. Build a single ordered call graph from device start through firmware/handshake stages to the point at which the original driver considers the device ready.
7. Compare that call graph with the Linux quirk only after each transaction is independently documented. Preserve differences rather than merging protocols.
8. Produce a pure, testable state-machine model of the verified sequence. Keep USB operations behind an adapter and do not add hardware actions until a separately reviewed and approved test step exists.

## Specific questions to answer

- Is DigiHandshake::Do part of the initial boot path or a later property/stream-start path?
- What exactly do stages 0–4 do, and what advances the stage?
- Does any stage issue additional C0/85 requests, other vendor requests, class-specific requests, interface operations or endpoint operations?
- Is LatencyProfiler a trigger, a mode, a result property, or merely a related property name?
- What is the actual success condition for the full handshake, distinct from FirmwareHandshake's void return?
- Which operation, if any, causes the Mbox LEDs to change?
- Does the original driver call CreateAudioEngines before or after all device-readiness stages?
- Which steps can be safely performed with ordinary user-space USB ownership on current macOS, given that usbaudiod owns interfaces 1–5?

## Runtime safety gate

No further live control-transfer polling is authorised by this research note. The previous bounded poll ended with kIOReturnNoDevice and a changed USB session identity. Before any new hardware test:

- Explain the session change from read-only logs/IORegistry evidence if possible.
- Establish exactly which interface/device object owns the relevant control request.
- Confirm whether macOS audio services are interacting with the device.
- Specify a strict request count, timeout, stop condition and expected non-destructive outcome.
- Use ordinary USB opens only. If access is denied or ownership is ambiguous, stop. No seize, reset, re-enumeration, configuration change, alternate-setting change, or stopping system audio services.
- Obtain explicit user approval for the specific test before sending any request.

## Completion criteria for the boot milestone

The boot milestone is not complete until:

1. The original driver's startup and all relevant handshake stages are reconstructed with instruction-level evidence.
2. The modern implementation's safe subset is clearly separated from kernel-only service-matching behaviour.
3. Every required request and transition has a documented response, timeout and error policy.
4. A host-side state-machine test suite covers expected progression, retry limits, malformed responses, timeouts, disconnects and terminal failures.
5. A separately approved, bounded hardware test demonstrates the expected initialisation outcome, including LED behaviour, without weakening macOS security or taking ownership from system services.

Only after this milestone should the project resume the main audio transport and HAL implementation work.
