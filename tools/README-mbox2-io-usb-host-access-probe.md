# Mbox 2 IOUSBHost parent-session and registry-tree probe

This is a deliberately small, non-root diagnostic for the standard Digidesign Mbox 2 (VID `0x0DBA`, PID `0x3000`).

## Current source

The Swift source is [mbox2-io-usb-host-access-probe.swift](https://github.com/Jezzagitnz/mbox2-resurrection/blob/design/mbox2-integrated-replacement/tools/mbox2-io-usb-host-access-probe.swift).

The current build includes a read-only recursive IOService-plane registry-tree listing, followed by an ordinary IOUSBHost parent-device client open/close. GitHub Actions successfully built and ad-hoc signed the Apple Silicon executable on macOS 15.8.3: [download the current probe artifact](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50580419012/artifacts/17347033734). Build run: [50580419012](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50580419012). Artifact retention expires 2027-01-03. CI verifies compilation and signing only; it is not a hardware test.

## What it tests

1. Locates the Mbox 2 `IOUSBHostDevice` registry service.
2. Recursively lists its current IOService-plane descendants, printing each class and any available interface-number / alternate-setting properties.
3. Attempts to create an ordinary `IOUSBHostDevice` client with options value zero and immediately destroys it.

The registry-tree listing is read-only. The parent-client test opens a short-lived user-space device client and closes it immediately.

It does **not**:

- send any USB control, bulk, interrupt, or isochronous request;
- select or change a USB configuration or alternate setting;
- reset or re-enumerate the device;
- request device capture or seize an interface;
- open interfaces 2, 4, 5, or 6.

The immediate goal is to learn whether an ordinary process can see the Mbox's interface service objects in the registry tree while Apple's audio service is attached. This baseline is not the decisive test: the key later question is whether the same registry traversal can find replacement interface objects after a separately approved no-match configuration transition.

A successful parent-client result does not prove that `configureWithValue(..., matchInterfaces: false)` will succeed, nor that interface clients can subsequently be opened. A failed result is also not conclusive: App Sandbox policy and existing USB ownership can produce failures that need to be distinguished.

## Important execution requirements

**PLUG IN THE MBOX 2 BEFORE CONTINUING.**

Run the tool as the normal logged-in user. It deliberately refuses to run as root. This is a hardware-connected diagnostic. It reads the IORegistry tree and opens a short-lived parent-device client, but sends no USB request and does not change device state.

The standalone binary is intentionally built without App Sandbox so that this experiment can distinguish a general IOUSBHost access limitation from the known sandbox concern. It does not use root, a privileged helper, a DriverKit extension, a kernel extension, device capture, or a SIP change.

## Reading the result

- **REGISTRY TREE**: lists the descendant service entries visible from the Mbox parent service. Look for `IOUSBHostInterface` entries and interface numbers.
- **SUCCESS**: the ordinary parent-device IOUSBHost client was created and destroyed. This confirms parent-session access only.
- **FAILED**: inspect the NSError domain and code. Do not infer that `usbaudiod` owns the parent device from this result alone.
- **NOT FOUND**: the Mbox 2 was not currently represented by an `IOUSBHostDevice` service; no open was attempted.

GitHub Actions compilation is not a hardware test. No configuration-changing action is included in this probe.
