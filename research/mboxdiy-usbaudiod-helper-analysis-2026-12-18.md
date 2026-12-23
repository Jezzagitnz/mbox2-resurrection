# MboxDIY usbaudiod helper and ownership handover analysis

**Date:** 18 December 2026  
**Upstream examined:** `simonwjc/mbox2-macos-driver`, pinned commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4` (v1.1 source)  
**Mbox 2 Resurrection status:** source analysis only; no Mbox connected and no live service or USB operation performed.

## Executive finding

MboxDIY does **not** unload Apple's `com.apple.usbaudiod` launchd job. Its root LaunchDaemon helper checks whether a matching Mbox 2 has a `usbaudiod` service attached in the IORegistry and, if so, sends `SIGTERM` to the running process named `usbaudiod`. It relies on launchd to restart the service. Separately, the MboxDIY CoreAudio plug-in continuously tries to acquire the Mbox interfaces and waits for the `usbaudiod` registry owner to disappear.

This is materially different from the failed Mbox 2 Resurrection `launchctl bootout` test. That test was rejected by SIP with error 150 before any interface claimant ran. It does not test or disprove the MboxDIY SIGTERM mechanism.

MboxDIY's README documents the manual equivalent as `sudo killall usbaudiod`, and describes a brief interruption to other class-compliant USB audio devices. It does not instruct users to disable SIP. This is an upstream implementation claim, not yet independent proof that the same signal succeeds on this particular Mac/macOS build.

## 1. Helper source: exact behaviour

Source: [helper/mboxdiy-helper.c](https://github.com/simonwjc/mbox2-macos-driver/blob/0d34c7b883e0ecb6caa07e8a72902b5866c594e4/helper/mboxdiy-helper.c)

### Device/ownership detection

- Uses `IOServiceMatching("IOUSBHostDevice")` with VID `0x0dba` and PID `0x3000`.
- Gets the matching device and recursively walks its children in the `kIOServicePlane`.
- Treats the device as held if any descendant service name begins with `usbaudiod`.
- Returns three states: held (1), present but not held (0), or no matching Mbox (-1).

This is an IORegistry ownership check; it does not attempt an interface open.

### Process action

- Enumerates process IDs using `proc_listallpids`.
- Uses `proc_name` to find processes named exactly `usbaudiod`.
- Calls `kill(pid, SIGTERM)` for each matching process.
- Does not use `launchctl bootout`, `launchctl disable`, a force/seize USB API, or an Apple plist modification.
- Does not check the return value from `kill`, wait for process exit, verify a replacement PID, or verify that the interface became free.

The helper only calls this process action after its Mbox-specific IORegistry check reports a `usbaudiod` descendant. However, once triggered, it signals every process whose process name is exactly `usbaudiod`; it does not correlate a PID to a particular interface or device.

### Timing and event behaviour

- Registers an XPC event-stream handler for `com.apple.iokit.matching`.
- The launchd plist supplies a matching rule for `IOUSBHostDevice`, vendor 3514, product 12288, with `IOMatchLaunchStream=true`.
- Also starts a check sequence at process load/boot.
- A check sequence waits 3 seconds before its first check.
- It performs six checks, spaced 2 seconds apart (about 12 seconds of checking).
- On a held result, it sends SIGTERM up to three times over that check sequence.
- It exits 20 seconds after the checks finish, unless a newer event has started another sequence.

The XPC event payload is ignored; the helper re-checks the actual IORegistry state instead.

## 2. LaunchDaemon configuration

Source: [helper/uk.co.hlsaudio.MboxDIY.helper.plist](https://github.com/simonwjc/mbox2-macos-driver/blob/0d34c7b883e0ecb6caa07e8a72902b5866c594e4/helper/uk.co.hlsaudio.MboxDIY.helper.plist)

- Label: `uk.co.hlsaudio.MboxDIY.helper`
- Program: `/Library/Application Support/MboxDIY/mboxdiy-helper`
- `RunAtLoad=true`
- Subscribes to the IOKit matching event stream with the exact Mbox VID/PID.
- It is installed under `/Library/LaunchDaemons`, so it is a system LaunchDaemon and runs with root privileges unless otherwise configured by launchd. The plist does not specify a reduced-privilege UserName.

The helper is not the CoreAudio driver and does not claim interfaces.

## 3. The driver is the other half of the mechanism

Source: [MboxDIY.c](https://github.com/simonwjc/mbox2-macos-driver/blob/0d34c7b883e0ecb6caa07e8a72902b5866c594e4/MboxDIY.c)

MboxDIY's CoreAudio plug-in has a background USB thread that retries device initialisation indefinitely, sleeping two seconds between failed attempts. The relevant sequence in `usb_start()` is:

1. Find the Mbox by VID/PID and call ordinary `USBDeviceOpen`.
2. Send vendor device request `0xC0 / 0x85`, value 1, index 0, length 18, up to 12 times with 500 ms spacing. It considers the box READY if response byte 0 is `0x02`; otherwise it logs that no READY reply arrived and continues.
3. Call `SetConfiguration(1)`.
4. Try ordinary `USBInterfaceOpen` on capture interface 4 and playback interface 2, polling for up to 200 iterations at 2.5 ms intervals.
5. If interface 4 returned `kIOReturnExclusiveAccess`, inspect the interface registry ownership and wait for the `usbaudiod` child to disappear. It then retries ordinary opens every 1 ms.
6. Once capture opens, it gives playback up to about two seconds to open; it does not require playback to succeed before starting capture.
7. It selects capture alternate setting 2 and begins asynchronous isochronous capture from endpoint `0x85`. Playback uses interface 2, alternate setting 2 and endpoint `0x03`.

The ownership wait loop has no general timeout while the device remains present and capture has not opened. The outer USB thread also retries after teardown. This persistent retry behaviour is important: the helper creates a possible release window, while the driver is already waiting to exploit it.

### Important difference from our proposed isolated test

The upstream driver calls `SetConfiguration(1)` after its boot request and before its main interface-acquisition path. It is therefore not just doing a short standalone `USBInterfaceOpen` in the exact same state as our current claimant. A first isolated SIGTERM experiment should deliberately avoid copying that state-changing USB step, so that we can separately determine whether process restart alone releases the interface. If that fails, it does not yet prove the complete MboxDIY sequence cannot work.

## 4. Limitations and risks in the upstream helper

The helper is small and useful as a reference, but it is not a robust transaction coordinator:

- It ignores the return value of `kill()`.
- It does not verify that the target process exited or launchd restarted it.
- It does not verify interface release or successful interface acquisition.
- It can signal all `usbaudiod` processes after detecting one Mbox ownership relationship.
- Repeated SIGTERM attempts may restart the system USB audio service several times.
- Its timing is coarse (3-second initial delay, then 2-second checks), not a precisely measured short acquisition window.
- The helper's own log statement describes a restart, but the code does not prove that the restart or interface handover succeeded.

Therefore we should reproduce the *mechanism*, not blindly copy the helper implementation.

## 5. Mbox 2 Resurrection plan

The existing `launchctl bootout` experiment is conclusively blocked on this Mac by SIP:

```
Boot-out failed: 150: Operation not permitted while System Integrity Protection is engaged
```

Do not retry it and do not weaken SIP.

A one-shot SIGTERM-only experiment has already been run on this Mac: SIGTERM was sent once, launchd restarted `usbaudiod`, and the 500 ms ownership polling did not observe a release window. Repeating that same test would add little. The next useful experiment is therefore to reproduce the *driver-side acquisition sequence* while the helper-style SIGTERM is issued: the claimant must already be actively waiting, rather than relying on a coarse after-the-fact ownership snapshot. MboxDIY also sends its boot request and calls `SetConfiguration(1)` before its main interface-acquisition loop; those operations may be material to interface re-publication and need to be isolated carefully.

The next experiment should be a separately named, opt-in, bounded diagnostic, prepared and reviewed offline before the Mbox is reconnected. It should:

1. Require the normal logged-in user, exact standard Mbox 2 identity, exactly one `usbaudiod` PID, and a positive pre-test ownership observation.
2. Capture pre-test PID, launchd state, Mach endpoint state and per-interface IORegistry ownership.
3. Compile an ordinary IOUSBLib claimant before touching the service.
4. Start an independent recovery monitor before sending any signal.
5. Have the ordinary interface claimant already running and retrying opens against interfaces 2 and 4 with a short monotonic deadline; then send one `SIGTERM` to the verified PID (not `killall`), recording the signal result and timestamp.
6. Observe whether the original PID exits and whether launchd starts a replacement PID. Do not use `bootout`, `disable`, `kill -9`, or a seize API.
7. Attempt ordinary opens of interfaces 2 and 4 immediately and for a short, monotonic-clock deadline; record exact IOReturn values and elapsed time.
8. Close all successful handles promptly. Do not retain handles across restart in the first test.
9. Verify the service process and Mach endpoint are healthy again, then capture post-test interface ownership.
10. Stop and report if service recovery cannot be verified. Do not loop SIGTERM automatically.

A first pass can test active ordinary-open retries concurrent with one SIGTERM without sending Mbox requests or changing configuration. If that still cannot acquire the interfaces, a second, separately warned experiment can isolate the upstream driver's `0xC0/0x85` boot request and `SetConfiguration(1)` sequence. Do not combine those state-changing operations into the first pass. Alternate-setting changes, endpoint access and streaming are later stages. The test may briefly interrupt other USB audio devices and apps because it restarts the shared Apple service.

Only after the process-restart/ordinary-open result is understood should we decide whether to test the upstream driver's additional boot request and `SetConfiguration(1)` sequence. Those are state-changing USB operations and require their own explicit hardware warning and test boundary.

## 6. Scope mismatch with the project target

MboxDIY v1.1 is not a complete implementation for this project's target:

- It exposes stereo input and stereo output at 24-bit / 48 kHz.
- It captures interface 4 / endpoint `0x85` and plays through interface 2 / endpoint `0x03`.
- Its README explicitly says S/PDIF and MIDI are not supported.
- It does not implement the target's four capture channels (two analogue plus two S/PDIF).

Its helper is valuable evidence for a modern macOS ownership workaround, but its audio implementation cannot simply be adopted as the finished Mbox 2 Resurrection driver.

## 7. Hardware connection status

No hardware was connected or operated during this analysis. Keep the Mbox unplugged until the bounded SIGTERM diagnostic and its recovery checks have been reviewed and built. The user should be told explicitly when connection is required.
