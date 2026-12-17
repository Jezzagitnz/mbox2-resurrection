# Mbox 2 hardware-readiness candidate

This is a consolidated hardware-readiness diagnostic for the current no-dext investigation. It is deliberately a **diagnostic gate**, not a working audio driver. It now also includes an offline model of the original sample-rate endpoint request; that model never sends USB traffic.

## What it builds

The build script compiles four standalone macOS diagnostics, host-independent test executables, offline sample-rate request tests and one compile-only API smoke test:

1. **Read-only USB ownership inventory**
   - Reads current UsbExclusiveOwner properties for Mbox interfaces 2, 4, 5 and 6.
   - Does not open the device or any interface, send a USB request, change configuration/alternate settings, reset/re-enumerate, seize/capture, or stop a system service.
2. **Separate device-level open/close probe**
   - Built but not run by default.
   - Only runs when the user explicitly supplies `--device-open-probe`.
   - Makes exactly one ordinary device-level USBDeviceOpen(), immediately followed by USBDeviceClose().
   - Does not open any interface or send a USB request. A successful device-level open does not grant access to interfaces 2, 4 or 5.

3. **Core Audio inventory**
   - Reads Core Audio device, stream, channel, sample-rate and format properties.
   - Does not create/start an IOProc, start/stop a device, change settings, or access USB directly.

4. **Core Audio backend gate**
   - Identifies the standard Mbox 2 published by Apple's USB Audio class driver using USB transport, exact display name and Apple's documented AppleUSBAudioEngine:Digidesign:Mbox 2: device UID prefix.
   - Reports device alive state, nominal sample rate, current/ranged buffer size, active/inactive stream counts, input/output stream objects, channel counts and available physical formats.
   - Requires the actual Mbox 2 topology (exactly four input channels and two output channels), physical Linear PCM formats, and at least one common supported rate (44.1 or 48 kHz) across every input and output stream before returning CANDIDATE_FOR_IOPROC_TEST.
   - A candidate verdict is still not proof that an IOProc can start or that data flows.
   - Does not create/start an IOProc, start/stop a device, change settings, or access USB.

5. **Offline capability and identity tests**
   - Tests device identity, duplex availability, exact Mbox 2 channel topology, common sample-rate support across every stream and format availability.
   - Rejects misleading device-name/UID matches such as Mbox 2 Mini, non-USB devices and unrelated manufacturer identities.
   - Runs without connected hardware.

6. **Offline sample-rate request tests**\n   - Checks the original three-byte little-endian sample-rate payloads: 44.1 kHz = `44 AC 00`; 48 kHz = `80 BB 00`.\n   - Checks request fields `0x22/0x01`, `wValue=0x0100`, `wLength=3`, and the standard default data endpoint targets `0x03`, `0x85`, and `0x86`.\n   - Explicitly rejects feedback endpoint `0x83` and unsupported rates.\n   - Pure offline tests only: constructs request metadata and byte arrays; it does not call IOUSBLib, IOUSBHost, or any USB API.\n\n7. **IOUSBHost isochronous API smoke**
   - Compile-checks both the per-frame-list asynchronous enqueue API (macOS 10.15+) and the transaction-list API (macOS 12+).
   - Neither compile-check function is called; the test creates no USB objects or pipes and performs no hardware I/O.
   - This verifies the SDK API surface only, not interface ownership, transfer scheduling or actual audio streaming.

## Build and run on the M1 Pro

From the repository root:

```sh
bash tools/build-mbox2-hardware-candidate.sh
```

The script saves a timestamped evidence directory under:

```
~/Documents/Mbox2/hardware-evidence/
```

It retains compiled binaries, compiler logs, host/source metadata, raw diagnostic output, exit codes and SHA-256 checksums. It refuses to overwrite an existing evidence directory. No output is left only in /tmp.

To compile and run only the offline tests without querying connected hardware:

```sh
bash tools/build-mbox2-hardware-candidate.sh --build-only
```

The script requires macOS and Apple's Command Line Tools. It does not require administrator privileges.

## Stop conditions and interpretation

- If interfaces 2, 4 or 5 report usbaudiod as owner, do not try to open those interfaces. The ordinary device-level open result does not grant isochronous access.
- The default run does not perform a device-level open. If the separately enabled device-level open probe fails, record the exact result and stop. Do not retry with seize or elevated privileges.
- If Core Audio exposes no usable streams, fewer than four input or two output channels, no physical PCM formats, or no common 44.1/48 kHz rate, this candidate has not established an audio path. Do not attempt to create an IOProc or start audio.
- Active stream count, nominal rate, buffer size and buffer-size range are recorded as additional evidence, not treated as proof of successful I/O.
- Missing owner properties are not proof that an interface is available.
- If the strict Apple USB Audio UID identity does not match, inspect the full Core Audio inventory and record the actual UID; do not weaken the matcher to a generic name substring.
- A successful run validates only the observations printed by these tools. It does not initialise the Mbox, turn on LEDs, establish audio I/O, or validate LUNA.

## Explicitly excluded

No vendor request, handshake poll, Linux boot sequence, endpoint request, interface open, alternate-setting change, sample-rate change, USB reset/re-enumeration, firmware update, EEPROM write, bootloader operation, seize, device capture, usbaudiod eviction, DriverKit/dext, or security-setting change. The device-level open/close probe is excluded from the default run and requires the explicit --device-open-probe option.

A separate review and explicit approval are required before any live IOProc test or state-changing hardware test. The previous failed vendor poll remains a hard stop and is not repeated by this candidate.

## Build validation

GitHub Actions builds all three diagnostics and both IOUSBHost API compile checks on macOS 26, and runs the host-independent capability/identity tests plus the offline sample-rate request tests in build-only mode. That is a compile/API/test check, not a hardware test. The host-independent protocol suite remains separately tested by its own workflow.
