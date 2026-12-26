# Mbox 2 architecture comparison — Line 6 user-space CoreAudio implementation

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: compare an independently working Apple Silicon USB-audio project with the Mbox 2 replacement architecture, especially USB ownership and distribution constraints.

## Executive finding

The public project `pbannykh/line6-coreaudio` is a very close real-world precedent for the intended Mbox 2 architecture:

`USB device → ordinary user-space USB daemon → POSIX shared-memory ring → AudioServerPlugIn → CoreAudio / DAWs`

The project reports stable input capture on Apple Silicon, no kernel extension, no DriverKit, and no paid Apple Developer account. It ships ad-hoc-signed, non-notarised releases and installs a user LaunchAgent for the daemon. The HAL plugin is installed into `/Library/Audio/Plug-Ins/HAL` with administrator approval.

Sources:
- https://github.com/pbannykh/line6-coreaudio
- https://github.com/pbannykh/line6-coreaudio/blob/main/docs/ARCHITECTURE.md
- https://github.com/pbannykh/line6-coreaudio/blob/main/daemon/src/usb.rs
- https://github.com/pbannykh/line6-coreaudio/blob/main/scripts/install.sh

This strongly validates the overall user-space daemon + shared-memory + HAL plugin architecture selected for Mbox 2. It does **not** solve the Mbox's existing audio-interface ownership conflict.

## What the Line 6 project proves

### 1. USB work can live in a separate ordinary user process

The Line 6 daemon is a Rust executable using libusb. It:
- opens the target USB device;
- claims the audio interface;
- selects the required alternate setting;
- runs asynchronous isochronous IN and OUT transfers;
- writes decoded samples into shared memory;
- watches for device disappearance or stalled transfers and reconnects.

The daemon is not a kernel extension or DriverKit extension. It runs as a per-user LaunchAgent, installed in the user's launchd domain.

### 2. The HAL plugin can be deliberately small

The AudioServerPlugIn is a C bundle loaded by coreaudiod. It:
- publishes a normal CoreAudio input device;
- reads from a shared-memory ring;
- implements the CoreAudio device timeline and IO callbacks;
- monitors whether the daemon is still producing samples;
- adds/removes the virtual device as the hardware appears or disappears.

The plugin does not own the USB transfer engine. This keeps blocking USB work and device recovery outside the real-time HAL callback path.

Apple's AudioServerPlugIn documentation confirms that a minimal plug-in can publish a functioning audio device and is installed as a `.driver` bundle in `/Library/Audio/Plug-Ins/HAL`. Apple also documents that the plug-in host is sandboxed and that cross-process Mach services must be declared in the plug-in's `AudioServerPlugIn_MachServices` Info.plist key.

Relevant Apple references:
- https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- https://developer.apple.com/library/archive/qa/qa1811/_index.html

### 3. Distribution without a paid developer account is practical for local use

The Line 6 project's README states that releases are ad-hoc signed and not notarised. Its installer removes the download quarantine, installs the HAL plugin with administrator approval, and installs the daemon as a user LaunchAgent. Its source build requires Xcode Command Line Tools and Rust, not a paid Developer ID membership.

This gives us a concrete packaging precedent compatible with the project's current constraints:
- no DriverKit;
- no kernel extension;
- no SIP reduction;
- no paid Developer ID membership;
- user-level USB daemon;
- administrator approval only for placing the HAL plugin in the system HAL plug-in directory.

This is a local-use precedent, not a claim that an ad-hoc-signed app can be distributed to arbitrary users with the same friction as a notarised product.

## The important ownership limitation

The Line 6 daemon uses `libusb_claim_interface()`. On macOS, libusb's Darwin backend claims interfaces using ordinary `USBInterfaceOpen`, not an interface-seize call. The backend reports an exclusive-access error if another process already has the interface open.

The Line 6 project does not use automatic kernel-driver detach or capture to force its audio interface free. That is consistent with the fact that its supported interface is available for the daemon to claim.

The libusb project documents the macOS limitation directly:
- `USBInterfaceOpen: another process has device opened for exclusive access` is returned when an interface is already held.
- Its macOS auto-detach path cannot detach a system driver without the relevant capture entitlement.
- The libusb maintainers state that a device claimed by a built-in macOS driver/application cannot simply be claimed again by libusb.

References:
- https://github.com/libusb/libusb/issues/1720
- https://github.com/libusb/libusb/issues/955
- https://github.com/libusb/libusb/blob/master/libusb/os/darwin_usb.c

Therefore the Line 6 project is an architectural precedent, not an ownership workaround. If Mbox interfaces 2, 4 and 5 remain exclusively held by usbaudiod, a libusb daemon will hit the same wall. The Mbox-specific no-match configuration / registry-child handoff investigation remains necessary.

## Direct mapping to the Mbox 2 design

| Line 6 project | Mbox 2 adaptation |
|---|---|
| libusb daemon | Dedicated unsandboxed, non-root Mbox USB process using the chosen IOUSBHost/IOUSBLib path |
| Interface claim | Ordinary no-seize access to Mbox interfaces 2, 4 and 5, only after ownership is available |
| Isochronous IN | Capture from endpoints 0x85 and 0x86 |
| Isochronous OUT | Playback to endpoint 0x03, driven by feedback endpoint 0x83 |
| Device-specific packed 24-bit LE | Mbox packed signed 24-bit BE (S24_3BE) |
| Shared-memory Float32 ring | Existing proposed float32 HAL/shared-memory ABI, with conversion at the USB daemon boundary |
| Input-only AudioServerPlugIn | Full-duplex 4-in / 2-out Mbox AudioServerPlugIn |
| Per-user LaunchAgent | Per-user Mbox USB daemon, independent of the sandboxed control app |
| Device watchdog/reconnect | Mbox USB service/session monitoring and bounded reinitialisation/recovery |

The existing PR #43 protocol groundwork already models packed S24_3BE capture/playback, the 10.14 feedback decoder, fractional playback packet scheduling, the original 4-frame AsyncWrite batch, 100-slot request pool and paired capture rings. The Line 6 project provides a proven process/HAL/shared-memory integration pattern around which those Mbox-specific components can be integrated.

## AudioServerPlugIn sandbox boundary

Apple's QA1811 says the AudioServerPlugIn host is sandboxed and cannot use the client HAL API. It can communicate with other processes, but the Mach service names must be declared in the plug-in's Info.plist under `AudioServerPlugIn_MachServices`.

This supports the intended separation:
- USB daemon: ordinary, unsandboxed user-level process, owns USB sessions and real-time transfer scheduling.
- HAL plugin: sandboxed CoreAudio plug-in, reads shared memory and publishes device streams.
- Control app: UI/diagnostics, communicates with the daemon through a narrow IPC interface.

The USB daemon should not be launched as an ordinary child of the sandboxed control app if it needs to avoid inheriting that app's sandbox. The Line 6 project instead installs the daemon as a launchd-managed per-user agent.

## Limitations and what must be adapted

The Line 6 implementation is input-only. It sends silence on its output endpoint because that particular device requires output traffic to clock capture. It does not implement playback audio. It uses 48 kHz and 24-bit little-endian capture, while the Mbox uses a different packed-24 big-endian wire format and needs full duplex.

The Mbox implementation must not copy its:
- endpoint addresses;
- interface/alternate-setting numbers;
- packet geometry;
- sample byte order;
- playback scheduling;
- device clock assumptions.

Only the architecture and reusable HAL/daemon/shared-memory integration pattern are transferable.

## Pass-6 viability verdict

**Still viable, and the complete user-space CoreAudio architecture is now backed by a closely related working Apple Silicon implementation.**

- A separate USB daemon + shared-memory ring + AudioServerPlugIn is proven practical on Apple Silicon.
- Local ad-hoc signing and installation without a paid Developer ID account are demonstrated.
- The HAL plugin can remain sandboxed and USB-agnostic; a per-user LaunchAgent can own the USB process.
- The Line 6 project's ordinary libusb claim does not bypass exclusive interface ownership. It succeeds only when the interface is available.
- Mbox ownership remains the primary technical gate. The no-match configuration / direct-child IOUSBHost handoff is still the most promising no-seize path to test.
- The interface-6 vendor-control route remains the least disruptive first experiment.
- No Mbox hardware operation was performed in this pass.


## Critical correction: libusb uses device-level USBDeviceOpenSeize on macOS

A direct source inspection of libusb's current Darwin backend found an important detail that the Line 6 project's README does not call out:

- `darwin_open` calls `USBDeviceOpenSeize` on the parent device.
- `darwin_claim_interface` calls ordinary `USBInterfaceOpen` on the interface.

Source: https://github.com/libusb/libusb/blob/master/libusb/os/darwin_usb.c

Apple's IOUSBLib header documents USBDeviceOpenSeize as an exclusive open which attempts to get an existing device client to close before returning. If that client refuses, the call fails with exclusive-access status. It is a cooperative request, not a kill operation, but it is still a seize API and is expressly excluded by this project's policy.

Therefore the Line 6 project is **not reusable verbatim for Mbox USB access** under the no-seize requirement. Its daemon's libusb device-open path violates the project's explicit no-seize constraint even though its interface claim is ordinary USBInterfaceOpen.

The transferable parts remain:
- the daemon / HAL plugin process separation;
- the POSIX shared-memory audio ring;
- the small, nonblocking AudioServerPlugIn design;
- user LaunchAgent lifecycle;
- local ad-hoc signing and no paid Developer ID requirement;
- the plugin test harness and install/uninstall workflow.

For Mbox USB access, replace libusb's Darwin open path with the already-researched ordinary IOUSBLib USBDeviceOpen path or IOUSBHostDevice options NONE. Do not call USBDeviceOpenSeize, USBInterfaceOpenSeize, DeviceSeize or DeviceCapture. The Mbox interface-ownership gate remains unchanged.

## Revised pass-6 verdict

**Still viable as an audio/HAL architecture blueprint; not a compliant USB transport implementation to copy.**

The Line 6 project proves the daemon/shared-memory/HAL architecture and local distribution approach. Its current libusb backend uses parent-device USBDeviceOpenSeize, so it cannot be adopted unchanged. The Mbox transport must continue using a strictly ordinary no-seize parent open and a no-match configuration handoff only if that operation succeeds without seizure/capture. The no-seize handoff remains untested on Mbox hardware.
