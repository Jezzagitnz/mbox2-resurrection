# Device reset helpers versus underrun sample-rate recovery — 15 December 2026

## Important correction

The original driver log string `Too many USB underruns, must reset` does **not** mean that the driver calls `IOUSBDevice::ResetDevice()` at that point.

The actual method `MaudioShDrRayUsbInterfaceAdaptiveRead::UsbResetIfTooManyUnderruns()` at `0xf970` calls `MaudioShDrRayUsbInterfaceService::SetSampleRateFromUsbFrameListHandler()` at `0x43d8`. That service method schedules a workloop action/thread to process an `ExternalSampleRate` update. The corresponding engine method compares the observed external sample rate against the current value and, when required, performs a sample-rate reconfiguration through the engine's configuration path.

The error text calls this a “reset”, but the inspected implementation is an external sample-rate resynchronisation/reconfiguration path, not a USB device reset or re-enumeration. The earlier brief description of the string as a device-reset recovery path would be misleading; this note supersedes it.

## Actual underrun path

1. The AdaptiveRead isochronous frame-list callback detects the relevant underrun/error condition and calls `UsbResetIfTooManyUnderruns()`.
2. The helper counts underrun events/frames and applies its threshold.
3. When the threshold is reached, it logs the current rate and calls the service's `SetSampleRateFromUsbFrameListHandler(ExternalSampleRate const&)`.
4. The service records the external-rate data and starts a worker thread.
5. The worker schedules `MaudioShDrRayUsbEngine::SetSampleRateFromUsbFrameListHandlerAction()` on the engine workloop.
6. The engine compares the reported external rate with its current rate and, if different, invokes the rate/configuration path.
7. If the service request fails, the code logs “Too many USB underruns, reset failed.”

This is a streaming-time recovery mechanism, not a boot prerequisite.

## Separate device-level reset helpers

The binary also contains two device wrapper methods:

- `UsbResetDevice()` at `0x526e` forwards to the provider's vtable slot `+0x8b8`, matching the IOUSBDevice reset operation.
- `UsbReEnumerateDevice()` at `0x5290` forwards to the provider's vtable slot `+0x990`, matching the IOUSBDevice re-enumeration operation.

A full static disassembly scan found no direct call sites to either local helper in this binary. They are not present in the confirmed `initHardware()` startup call path. This is not proof that external code could never invoke them, but it is evidence that neither is a normal direct startup step in this driver build.

## Firmware request distinction

The Mavericks `FirmwareHandshake()` uses the device provider vtable slot `+0x938` with the request `bmRequestType=0xc0`, `bRequest=0x85`, `wValue=boolean+1`, `wIndex=1`, `wLength=1`. This is a device-level control request.

The endpoint sample-rate GET/SET requests use the interface provider's `DeviceRequest`-shaped call at vtable slot `+0x8e8`. These are separate provider classes and must not be conflated merely because the request method has a similar signature.

## Boot-sequence consequence

Do not add `UsbResetDevice()`, `UsbReEnumerateDevice()`, or the underrun sample-rate recovery helper to the normal boot sequence model.

The normal startup path remains configuration → interface rematch → firmware polling return → engine creation → alternate-setting/sample-rate/buffer configuration → engine registration. Actual isochronous streaming starts later. Underrun sample-rate recovery is a separate streaming-time path.

## Safety boundary

This was static analysis only. No USB request, reset, re-enumeration, alternate-setting change, interface seizure, `usbaudiod` change, or hardware test was performed or authorised.
