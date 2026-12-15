# Side-effect-free engine boot sequence model — 15 December 2026

## Purpose

Extend the earlier device-level startup model through the original `RayEngine::initHardware()` path, without implementing USB access. This makes the newly decoded ordering and default Mbox 2 configuration testable before any modern hardware adapter is written.

## Confirmed success-path order

The original `RayEngine::initHardware()` sequence, after the device-level `FirmwareHandshake()` routine has returned, is:

1. Create/register interface-service wrappers for stream interfaces 2–5 (`CreateAudioInterfaceServices`, vtable slot `+0xcf0`).
2. Create two `RayStream` objects and associate the relevant interface services (`CreateStreams`).
3. Pause the audio engine.
4. Begin the IOAudioEngine configuration-change transaction.
5. Obtain initial input/output formats and the initial sample rate (48 kHz).
6. Compute the selected alternate setting from preferences.
7. Set all four stream interfaces to alternate zero.
8. Apply the selected alternate to enabled interfaces; disabled interfaces remain at alternate zero.
9. Select the primary interface used for external sample-rate changes.
10. Set the sample rate using endpoint `SET_CUR` requests.
11. Apply stream formats.
12. Finalise buffers.
13. Enable/disable stream state.
14. Create clock-source controls.
15. Complete the IOAudioEngine configuration-change transaction.
16. Resume the audio engine.
17. Return from engine initialisation; the device then registers the engine if initialisation succeeded.
18. Actual streaming start is a separate later event.

The model deliberately separates engine registration from streaming start. It does not equate successful service construction, alternate selection, sample-rate configuration, buffer finalisation or engine registration with running isochronous transfers.

## Default standard Mbox 2 configuration encoded in the model

- Default preference byte 0 is clock source 0 = Internal.
- Default preference byte 1 is AC3 output disabled.
- Initial sample rate is 48,000 Hz.
- Default alternate selection is alt 3.
- S/PDIF clock-source preference value 1 selects alt 2.
- The default interface mask `0x34` enables interfaces 2, 4 and 5 and disables interface 3.
- The standard device type 0 therefore yields two output channels and four input channels in `GetInitialFormat()`.

The AC3 branch selects alt 6 and enables only interface 3, but the currently decoded `kAltInfo` table has entries only for alternates 0, 2 and 3. The model marks alt 6 as unresolved rather than treating it as supported.

## Files

- `protocol/include/mbox2/engine_boot_sequence.hpp` — constexpr preference, interface and alternate-selection helpers, plus the success-path engine sequence state machine.
- `protocol/tests/engine_boot_sequence_tests.cpp` — host-independent tests for preference selection, enabled interfaces, channel counts, strict stage order, terminal failure, and the separate streaming-start event.
- `protocol/CMakeLists.txt` — registers the new test executable with CTest.

## Scope and safety

The header has no IOKit dependency and performs no USB operation. It does not open an interface, change an alternate setting, issue a control request, stop `usbaudiod`, seize an interface, reset/re-enumerate the device, or infer LED state.

The engine sequence models the successful initialisation path. Error paths in the original driver may still execute cleanup calls such as completing a configuration-change transaction or resuming the engine; those cleanup details are not represented as success transitions. The model's `operationFailed` event terminates the sequence and does not schedule recovery.

The model is protocol-core scaffolding only. Passing its tests does not validate modern macOS interface ownership, the Mbox firmware state, endpoint descriptors, LED response, or audio streaming.


## Addendum — actual streaming starts after engine registration

The later start path is now traced in `research/engine-start-to-isochronous-transfer-chain-2026-12-15.md`. `RayEngine::performAudioEngineStart()` obtains the current USB frame number and calls the proven `StartStreams()` target through vtable slot `+0xce8`. Active `MaudioShDrRayUsbStream` objects start their interface services, which submit low-latency isochronous frame lists. This is a separate event after engine registration, not part of `initHardware()` configuration. The model's separate `streamingStarted` event is therefore intentional. No LED transition is proven by this static trace.


## Addendum — parsed default alt-3 endpoint profile

The earlier complete 646-byte descriptor capture was located in `research/usb-control-transfer-session-2026-11-19.md`. The default active alt-3 endpoint set is now encoded in `protocol/include/mbox2/engine_boot_sequence.hpp` and tested:
- interface 2: `0x03` OUT isochronous playback data, 296-byte max packet;
- interface 2: `0x83` IN isochronous feedback, 3-byte max packet;
- interface 4: `0x85` IN isochronous capture, 296-byte max packet;
- interface 5: `0x86` IN isochronous capture, 296-byte max packet.

The three data endpoint addresses are `0x03`, `0x85`, and `0x86`; `0x83` is a separate feedback endpoint. The engine's exact sample-rate `SET_CUR` target set remains under call-graph review; do not assume the feedback endpoint is a sample-rate target.


## Addendum — AC3 alt-6 table guard

`hasAlternateSettingInDriverTable(interface, alternate)` now models the original 12-record table (interfaces 2–5, alternates 0/2/3). The AC3 selector still returns alt 6, but the helper/test explicitly reports that interface 3 / alt 6 is absent from the driver table. Static tracing confirms the normal service lookup returns an error and `CommonConfigureSteps()` propagates it. The standard default mode is unaffected. See `research/ac3-alt6-driver-table-inconsistency-2026-12-15.md`.


## Addendum — ordinary interface-open policy

The pure model now includes `decideInterfaceOpen()`. A successful ordinary open permits progress; `kIOReturnExclusiveAccess` maps to a hard ownership-conflict stop; any other failure maps to a hard error stop. There is deliberately no seize, forced-capture, retry-with-seize, or system-driver-termination outcome. This is policy scaffolding only; no interface open has been attempted on interfaces 2, 4 or 5.
