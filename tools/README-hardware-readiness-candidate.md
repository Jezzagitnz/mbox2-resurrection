# Mbox 2 hardware-readiness candidate

This is the first consolidated, hardware-testable candidate for the current no-dext investigation. It is deliberately a **diagnostic gate**, not a working audio driver.

## What it does

The build script compiles two standalone macOS tools:

1. **USB ownership probe**
   - Reads current `UsbExclusiveOwner` properties for Mbox interfaces 2, 4, 5 and 6.
   - Makes exactly one ordinary device-level `USBDeviceOpen()`, immediately followed by `USBDeviceClose()`.
   - Does not open any interface, send a USB control/endpoint request, change configuration/alternate settings, reset/re-enumerate, seize/capture, or stop a system service.

2. **Core Audio inventory**
   - Reads Core Audio device, stream, channel, sample-rate and format properties.
   - Does not create/start an IOProc, start/stop a device, change settings, or access USB directly.

## Build and run on the M1 Pro

From the repository root:

```sh
bash tools/build-mbox2-hardware-candidate.sh
```

The script saves a timestamped evidence directory under:

```
~/Documents/Mbox2/hardware-evidence/
```

It retains both compiled binaries, compiler logs, host/source metadata, raw diagnostic output, exit codes and SHA-256 checksums. It refuses to overwrite an existing evidence directory. No output is left only in `/tmp`.

To compile without touching connected hardware:

```sh
bash tools/build-mbox2-hardware-candidate.sh --build-only
```

The script requires macOS and Apple's Command Line Tools. It does not require administrator privileges.

## Stop conditions and interpretation

- If interfaces 2, 4 or 5 report `usbaudiod` as owner, do not try to open those interfaces. The ordinary device-level open result does not grant isochronous access.
- If device-level open fails, record the exact result and stop. Do not retry with seize or elevated privileges.
- If Core Audio still exposes no valid streams/formats/channels, this candidate has not established an audio path. Do not attempt to create an IOProc or start audio.
- Missing owner properties are not proof that an interface is available.
- A successful run validates only the observations printed by these tools. It does not initialise the Mbox, turn on LEDs, establish audio I/O, or validate LUNA.

## Explicitly excluded

No vendor request, handshake poll, Linux boot sequence, endpoint request, interface open, alternate-setting change, sample-rate change, USB reset/re-enumeration, firmware update, EEPROM write, bootloader operation, seize, `usbaudiod` eviction, DriverKit/dext, or security-setting change.

A separate review and explicit approval are required before any state-changing hardware test. The previous failed vendor poll remains a hard stop and is not repeated by this candidate.

## Build validation

GitHub Actions compiles both tools on macOS 26 and runs this script in build-only mode. That is a compile check, not a hardware test. The host-independent protocol suite remains separately tested by its own workflow.
