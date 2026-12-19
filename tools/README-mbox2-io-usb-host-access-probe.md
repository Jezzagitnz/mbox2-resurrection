# Mbox 2 IOUSBHost parent-session probe

This is a deliberately small, non-root diagnostic for the standard Digidesign Mbox 2 (VID `0x0DBA`, PID `0x3000`).

## Build artifact

The Apple Silicon executable was built and uploaded successfully by GitHub Actions. Download it from the [successful build run](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50534557054/artifacts/17328392352). The artifact is retained for 14 days by GitHub Actions; the Swift source in this directory remains the reproducible record.

## What it tests

The tool locates the Mbox 2 `IOUSBHostDevice` registry service, attempts to create an ordinary `IOUSBHostDevice` client with `IOUSBHostObjectInitOptionsNone` (options value zero), and immediately destroys the client.

It does **not**:

- send any USB control, bulk, interrupt, or isochronous request;
- select or change a USB configuration or alternate setting;
- reset or re-enumerate the device;
- request device capture or seize an interface;
- open interfaces 2, 4, 5, or 6.

The test is intended to answer one narrow question: can an ordinary user-space process create a parent-device IOUSBHost client while macOS has already attached its USB audio driver to the Mbox?

A successful result does not prove that `configureWithValue(..., matchInterfaces: false)` will succeed, nor that the app can subsequently open the audio interfaces. A failed result is also not conclusive: App Sandbox policy and existing USB ownership can produce failures that need to be distinguished.

## Important execution requirements

**PLUG IN THE MBOX 2 BEFORE CONTINUING.**

Run the tool as the normal logged-in user. It deliberately refuses to run as root. It is not a read-only registry query: it opens a short-lived user-space USB device client, then closes it immediately. It does not issue a USB request or change device state.

The standalone binary is intentionally built without App Sandbox so that this experiment can distinguish a general IOUSBHost access limitation from the known sandbox concern. This does not use root, a privileged helper, a DriverKit extension, a kernel extension, device capture, or a SIP change. It is a diagnostic only, not the proposed final app architecture.

## Reading the result

- **SUCCESS**: the ordinary parent-device IOUSBHost client was created and destroyed. This is evidence that a non-root, non-capture parent session is available in this execution context.
- **FAILED**: inspect the NSError domain and code. Do not infer that `usbaudiod` owns the parent device from this result alone.
- **NOT FOUND**: the Mbox 2 was not currently represented by an `IOUSBHostDevice` service; no open was attempted.

The GitHub Actions workflow compiles the source for Apple Silicon and uploads the executable as an artifact. CI compilation is not a hardware test.
