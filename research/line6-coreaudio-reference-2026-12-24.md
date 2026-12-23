# Line 6 user-space CoreAudio driver reference

Date: 2026-12-24

## Project identity and status

`pbannykh/line6-coreaudio` is an independent community project, not official Line 6 software and not affiliated with Line 6/Yamaha. It targets the Line 6 POD X3 and POD X3 Live on Apple Silicon Macs.

Its README describes a user-space Rust USB daemon and a C AudioServerPlugIn. It explicitly reports stable capture, with playback not implemented. It uses ad-hoc signing and says it does not require a kernel extension, DriverKit extension or paid Apple Developer account.

Sources:
- Project README: https://github.com/pbannykh/line6-coreaudio
- Architecture: https://github.com/pbannykh/line6-coreaudio/blob/main/docs/ARCHITECTURE.md
- USB protocol: https://github.com/pbannykh/line6-coreaudio/blob/main/docs/PROTOCOL.md
- USB engine: https://github.com/pbannykh/line6-coreaudio/blob/main/daemon/src/usb.rs
- HAL implementation: https://github.com/pbannykh/line6-coreaudio/blob/main/plugin/Line6HAL.c
- Shared-memory ABI: https://github.com/pbannykh/line6-coreaudio/blob/main/shared/line6_shm.h

## Architecture that is relevant to Mbox 2

The project separates the USB engine from CoreAudio:

1. A normal user-space daemon opens the device using libusb and performs isochronous transfers.
2. The daemon writes interleaved Float32 capture frames into a POSIX shared-memory SPSC ring.
3. A C AudioServerPlugIn bundle loaded by `coreaudiod` reads that ring and publishes a CoreAudio input device.
4. A user LaunchAgent starts/stops the daemon based on USB presence.

The libusb macOS backend in `libusb/os/darwin_usb.c` calls `USBInterfaceOpen()` when claiming an interface. It does not call `USBInterfaceOpenSeize()`. This is an ordinary interface-open path, consistent with the project's stated user-space/no-DriverKit approach.

The Line 6 POD X3 protocol identifies the device as vendor-specific class `0xFF`, not USB Audio Class. That is a key difference from the Mbox 2: the Mbox 2's Audio Control interface 1 and Audio Streaming interfaces 2–5 advertise class `0x01`, while interface 6 is already vendor-specific. The Line 6 architecture can avoid competition with Apple's USB audio class driver because the device does not present itself as a USB Audio Class function.

The project installs the HAL bundle in `/Library/Audio/Plug-Ins/HAL` using one administrator-authorized copy step; its daemon is a user-space process and the on-demand launch agent runs in the user's GUI domain. It does not install a persistent privileged helper.

## Useful implementation patterns

- A fixed-layout shared-memory ABI mirrored in C and Rust, with compile-time size validation.
- One producer (USB daemon), one consumer (HAL plug-in), and a single atomic write-frame counter.
- The USB daemon batches multiple isochronous packets per transfer and keeps a bounded number of transfers in flight.
- It copies completed packet metadata before resubmission and processes each isochronous packet independently.
- The HAL plug-in uses a dedicated test harness (`haltest`) to exercise property consistency, object enumeration and IO callbacks in-process before installation.
- A watchdog detects stalled capture and rebuilds the USB engine; a presence monitor adds/removes the CoreAudio device when shared-memory progress stops/resumes.

The project has two limitations that must not be copied:
- It is input-only; Mbox 2 requires both four-channel capture and two-channel playback.
- It sends silence on its OUT endpoint because the POD X3 specifically requires an OUT stream to clock capture (`IN_NEEDS_OUT`). This is device-specific. The Mbox 2 has a distinct AsyncWrite playback endpoint and explicit feedback endpoint; no equivalent capture dependency has been established.

The Line 6 plug-in uses a host-clock timeline that is not sample-locked to the device. Its README reports a faint click every few minutes in long sessions. The Mbox 2 design should retain the stronger ABI v2 hardware sample-time/host-time tuple and USB frame-anchor work rather than copying that free-running timeline.

## Mbox 2 fallback hypothesis: vendor-specific reclassification

The Line 6 example suggests a narrowly scoped custom-firmware alternative to a complete UAC1 rewrite:

- Keep the existing Mbox 2 VID/PID, interface numbers, endpoint addresses, alternate settings, vendor control requests and S24BE transfer format.
- Change the Audio Control and Audio Streaming interface class/subclass/protocol fields from Audio Class (`0x01`) to vendor-specific (`0xFF`) so Apple's USB Audio class driver no longer matches those interfaces.
- Use a user-space daemon with ordinary USB interface opens to implement the known Mbox 2 protocol.
- Publish the resulting four-input/two-output device through a separate AudioServerPlugIn and shared-memory transport.

If matching is based on the interface class as expected, this could avoid both `usbaudiod` ownership and the need for a codeless dext whose sole purpose is to inhibit Apple's USB audio class driver. It would also let the custom engine consume the original S24BE samples directly, avoiding dependence on Apple's historical little-endian generic PCM path.

This remains a **hypothesis**, not a proven solution. Modern macOS could also match by VID/PID or other descriptor details; class-specific descriptors may need a coherent vendor-specific replacement; and the full-size Mbox 2 firmware's descriptor-generation path, EEPROM backup/restore and recovery method are not yet established. The TUSB3200C firmware is believed to be EEPROM-loaded, but the exact board revision and recovery path must be verified before any future write.

This is a small firmware feasibility fallback, not a change to the current primary plan. Continue the ordinary-open ownership investigation first. No firmware, EEPROM, reset or hardware operation is authorised by this note.

## Relevance summary

The strongest transferable finding is architectural: **a vendor-specific USB device can be driven by a normal user-space daemon and exposed through an AudioServerPlugIn without DriverKit**, using shared memory between them. The Line 6 project is evidence that this combination is practical on Apple Silicon, but its device protocol, channel count, input-only state and clocking behaviour are not Mbox 2 implementation instructions.
