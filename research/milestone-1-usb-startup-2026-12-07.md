# Milestone 1 — USB startup and runtime trace

## Scope and reference binaries

This note covers only USB attachment, interface matching, configuration, and the firmware handshake. It does not cover audio engine or timestamp behavior.

- Driver: `/Users/jeremie/Documents/Mbox2/mavericks-reference/DigidesignMbox2`, SHA-256 `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`.
- Reference OS: Mavericks 10.9.5, build 13F1911, x86_64.
- Reference `IOUSBFamily`: `/System/Library/Extensions/IOUSBFamily.kext/Contents/MacOS/IOUSBFamily`, SHA-256 `32bae3374559a9c1d68aea87442ce129c1e4b0f008afba934e9df801c1c842bf`.

## Original driver's `initHardware` path

1. `UsbSetConfiguration(1, false)` opens the USB provider with option 0, calls `IOUSBDevice::SetConfiguration(1, false)`, then closes it. The false parameter disables automatic interface matching.
2. It finds the AudioControl interface with class 1, subclass 1, protocol 0, and wildcard alternate setting (`0xffff`), then reads `bcdDevice`.
3. It calls `UsbRematchInterface(0)` and `UsbRematchInterface(6)`. The rematcher searches all interfaces, obtains each interface number, and invokes `IOService::registerService(2)` for the requested match. Option 2 is `kIOServiceSynchronous`; this is service matching/notification, not `SetAlternateInterface(2)` and not a direct USB control request.
4. On the successful rematch path it calls `FirmwareHandshake(false)`, then `RayDevice::CreateAudioEngines()`.

The matching Mavericks `IOUSBFamily` vtables resolve the calls used by the rematcher:

| Virtual slot | Resolved method |
|---|---|
| `IOUSBDevice +0x898` | `FindNextInterface(IOUSBInterface *, IOUSBFindInterfaceRequest *)` |
| `IOUSBInterface +0x8b0` | `GetInterfaceNumber()` |
| `IOUSBInterface +0x5b0` | `IOService::registerService(unsigned int)` |

`FirmwareHandshake(false)` sends a synchronous device request with a null completion. Fields are `bmRequestType=0xc0`, `bRequest=0x85`, `wValue=1`, `wIndex=1`, `wLength=1`. It repeats after 300 ms only when the transfer succeeds and returns byte `1`, with one initial attempt and up to 30 retries. Transfer error or any other response ends the loop. The routine returns `void`; its result does not determine `initHardware`'s Boolean return.

## Current macOS attachment before the handshake test

macOS reported Digidesign vendor `0x0dba`, product `0x3000`, revision `0x0138`, 12 Mbps, configuration 1, and seven interfaces. Interface 6 was present as vendor-specific class `0xff`, alternate setting 0, three endpoints, registered and matched. Interfaces 1–5 were owned by `usbaudiod`; interface 6 had no exclusive owner before the test.

Configuration 1 was already active and interface 6 was already registered/matched, so the test did not resend `SET_CONFIGURATION(1)`. Reissuing it would destroy and recreate interface services and could disturb the audio interfaces owned by macOS. The test also did not call the kernel driver's `registerService(2)`; modern macOS had already registered/matched interface 6.

## Runtime results

The corrected userspace app uses ordinary `USBDeviceOpen`, not seize. Its handshake uses `DeviceRequestTO182` with 1,000 ms no-data and completion timeouts. The original driver's synchronous `DeviceRequest` has no explicit timeout, so timeout behavior is not identical.

| Run | Result |
|---|---|
| Build 2, one request | Return `0x00000000`; transferred 1 byte; response `0x01`. This proves a successful USB control transfer. The original driver would wait 300 ms and retry. |
| Build 3, bounded polling | Stopped after attempt 3 with `kIOReturnNoDevice` (`0xe00002c0`); transferred 0 bytes; final response buffer `0x00`. The polling code continues only after successful one-byte `0x01` replies, so attempts 1 and 2 met that condition. |

After the error, macOS still reported the Mbox 2 present and matched, configuration 1 active, and interface 6 registered/matched. However, the IORegistry service ID and USB `sessionID` differed from the pre-test snapshot. This is consistent with the device connection being recreated during the polling run, but the cause is not established. No reset or re-enumeration request was issued by the test. No alternate setting was changed, `usbaudiod` was not stopped, and no seize operation was used. No more USB requests were sent after `kIOReturnNoDevice`.

## Milestone status and next step

USB-level communication is demonstrated by the successful one-request transfer and two successful polling replies. Reliable completion is not established: the bounded poll ended with `kIOReturnNoDevice`, and the connection/session change needs explanation before further requests. The reference driver does not expose a success result from `FirmwareHandshake`, so the response `0x01` alone must not be described as completed hardware initialization.

Next, inspect read-only macOS USB logs and compare registry/session changes with the driver flow. Do not issue more control requests, reset, re-enumerate, change configuration/alternate settings, or stop `usbaudiod` until a separately bounded next step is agreed.

## Build identification

The app's generated footer now displays marketing version and `CFBundleVersion`; `CURRENT_PROJECT_VERSION` is incremented for each distinguishable build. The observed test builds were Build 2 (single request) and Build 3 (bounded polling).
