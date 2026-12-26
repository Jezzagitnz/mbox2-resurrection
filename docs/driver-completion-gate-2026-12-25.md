# Driver completion gate — 25 December 2026

## Decision

The current branch is **not at the point where only a Mac hardware check remains**. The repository contains useful and substantially tested transport foundations, but it does not yet contain a complete installable AudioServerPlugIn or a running USB-engine-to-HAL path. The only Xcode target is the companion application.

This note records the implementation gates that must be closed before the project can honestly describe itself as a test-ready audio driver.

## Verified repository state

- `Mbox2Control.xcodeproj/project.xcproj` declares one target: `Mbox2Control`, product type application.
- There is no AudioServerPlugIn target, plug-in bundle, plug-in Info.plist, or installed driver package in the active implementation tree.
- `protocol/include/mbox2/hal_audio_bridge.h` supplies allocation-free ring-to-HAL buffer helpers, and the protocol tests exercise them. They are not called by a live AudioServerPlugIn lifecycle.
- The shared-memory ABI, layout validation, clock tuple, capture/playback rings, PCM conversion and ring bridge are tested as host-independent primitives. They do not yet provide production mapping discovery, Mach service lifecycle, attach/detach acknowledgements, crash recovery or live engine/HAL integration.
- `Mbox2IOUSBHostIsochronousTransport` enqueues asynchronous isochronous transactions on a pipe supplied by an already-open interface session. It is not yet connected to a complete engine lifecycle or packed-S24 ring orchestration. Its pending-request teardown/cancellation contract also needs completion.
- The current app's Diagnostics tab is a testing/control surface, not an installed audio driver.

## Hard architecture gate under the current project rules

Apple's AudioServerPlugIn deployment guidance says a plug-in without a DriverKit extension must provide a codeless dext to inhibit the built-in USB Audio class driver. The project's current policy excludes a dext/DriverKit extension, forced interface takeover, service termination, SIP changes and privileged helpers.

The Mbox 2 currently advertises its audio interfaces as USB Audio class interfaces, and macOS attaches `usbaudiod`. The physical device appears in Audio MIDI Setup but has no usable published channels/streams. A normal user-space process cannot open the audio interfaces while the class driver owns them. The existing interface-6 ordinary-access path does not provide access to the isochronous audio endpoints.

Therefore the proposed combination of (1) a normal user-space process opening interfaces 2/4/5 and (2) a standalone AudioServerPlugIn cannot be treated as viable under the current rules unless a supported ownership path is demonstrated. This is an architecture gate, not merely a missing Mac test.

## Remaining implementation gates

1. **Ownership / class-driver gate:** establish a supported path for the required audio endpoints without seize, forced service termination, SIP changes or a dext. Continue static analysis and the narrowly scoped, already documented cooperative-access test plan. Do not attempt interface opens while current owner data shows `usbaudiod`.
2. **Built-in class-driver alternative:** determine whether a correctly completed, supported Mbox boot/readiness sequence can make Apple's class driver publish real formats and channels. Keep the initial investigation read-only/static; the original one-byte readiness request remains a separately approved manual hardware test, not an automatic probe.
3. **Firmware feasibility fallback:** statically assess whether a recoverable firmware/descriptor change could prevent USB Audio class matching while preserving the known Mbox 2 S24_3BE protocol and full 4-in/2-out topology. No firmware/EEPROM write, bootloader entry or experimental request is authorised. Require a verified backup and recovery route before recommending any write.
4. **Plug-in target:** create a real AudioServerPlugIn bundle and target that publishes the intended four-channel input and two-channel output objects, implements the required property/IO callbacks and has correct bundle metadata. Keep USB work out of real-time callbacks.
5. **Sandboxed IPC:** finish the Mach memory-entry/XPC prototype against a minimal plug-in hosted by `coreaudiod`. The existing same-user process test is not proof of the AudioServerPlugIn sandbox/namespace/allowlist path.
6. **Live engine integration:** connect the USB engine's asynchronous completions to the packed-S24 capture/playback rings, then to the validated shared transport and HAL bridge. Implement bounded stop, abort, unplug, restart and generation-fencing behavior.
7. **Acceptance:** prove 24-bit capture with valid low bits, four inputs/two outputs, stable sample/host clock, full-duplex playback/capture and sustained operation. A successful compile or visible Audio MIDI Setup device is not acceptance.

## Mac test policy

When the Mac is next available, first capture a read-only baseline of current owner properties, Core Audio device/stream objects, formats and channel counts. Do not open interfaces 2/4/5 if `usbaudiod` still owns them. Follow the staged January 8 test plan only after reviewing each result. No hardware was accessed in preparing this gate.

## Status

The transport and protocol foundations are worth retaining. However, it would be misleading to say that only Mac verification remains. The next development work must close the ownership/deployment gate and build the missing plug-in and live integration layers before the final Mac acceptance pass.
