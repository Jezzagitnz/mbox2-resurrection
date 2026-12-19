# Modern IOUSBLib discovery through IOUSBHostInterface

**Date:** 19 December 2026  
**Scope:** Source and API research only. No Mbox hardware was opened and no USB request was sent.

## Finding

The current Mbox2Control discovery path starts by matching the legacy service class `IOUSBDevice`, obtains an `IOUSBDeviceInterface100`, and calls `CreateInterfaceIterator` to enumerate child interfaces. It then obtains `IOUSBInterfaceInterface500` from the selected interface service.

That path may be unnecessarily dependent on legacy registry services on current macOS. Modern USB services are published as `IOUSBHostDevice` and `IOUSBHostInterface`. Apple’s public USB API documentation identifies `IOUSBHostInterface` as the modern interface service class. Real macOS IORegistry captures show that `IOUSBHostInterface` services can publish:

```
"IOCFPlugInTypes" = {
  "2d9786c6-9ef3-11d4-ad51-000a27052861" =
    "IOUSBHostFamily.kext/Contents/PlugIns/IOUSBLib.bundle"
}
```

The UUID is `kIOUSBInterfaceUserClientTypeID`, already used by the Mbox2Control bridge. The published plug-in mapping indicates that the legacy IOUSBLib compatibility plug-in is available directly from the modern interface service. The same service also exposes `idVendor`, `idProduct`, `bInterfaceNumber`, and `bConfigurationValue`, allowing interface 6 to be identified without a device-interface iterator.

## Candidate discovery path

Instead of requiring `IOUSBDevice` and `CreateInterfaceIterator`, add a discovery path that:

1. Calls `IOServiceMatching("IOUSBHostInterface")`.
2. Iterates the resulting interface services.
3. Filters for VID `0x0DBA`, PID `0x3000`, configuration `1`, and interface number `6`.
4. Calls the existing `Mbox2CreateUSBInterface()` bridge on that exact service using:
   - user-client UUID `2D9786C6-9EF3-11D4-AD51-000A27052861`;
   - interface UUID `6C0D38C3-B093-4EA7-809B-09FB5DDDAC16`;
   - plug-in UUID `C244E858-109C-11D4-91D4-0050E4C6426F` (`kIOCFPlugInInterfaceID`).
5. Opens only interface 6 with ordinary `USBInterfaceOpen`, preserving the existing no-seize rule.

The bridge already implements step 4. The change is primarily in service discovery: it removes the dependency on `IOUSBDeviceInterface100` and `CreateInterfaceIterator` for the interface-6 path. The existing device/iterator route can remain as a compatibility fallback if it is independently shown to work on the target OS.

## Why this is preferable to IOUSBHostInterface objects

This route does not instantiate `IOUSBHostInterface` through the IOUSBHost framework API. It asks IOKit for the published interface service and uses its advertised IOUSBLib plug-in mapping.

That distinction matters because the current app is sandboxed with `com.apple.security.device.usb`, and Apple documents that entitlement as permission to interact with USB devices through USB device access APIs. A recent developer report describes sandbox denial for the separate `AppleUSBHostFrameworkInterfaceClient` used by IOUSBHost framework objects. The existing IOUSBLib route requests the legacy interface user-client UUID instead. The entitlement documentation does not enumerate every allowed user-client class, so the actual sandboxed plug-in creation and ordinary open still need to be tested on the target Mac.

## What this does and does not solve

**Potentially solves:** A discovery failure caused by the app matching only the legacy `IOUSBDevice` service, when the modern `IOUSBHostInterface` service and its IOUSBLib plug-in are available.

**Does not solve:** Exclusive ownership of interfaces 2, 4, and 5, the ordering of a vendor handshake relative to Apple's USB audio driver, or the missing CoreAudio streams by itself.

Interface 6 is still the only target for this discovery/open test. Do not use the new path to open interfaces 2, 4, or 5, and do not add seize/capture, reset, configuration, alternate-setting, or endpoint-transfer behavior.

## Validation plan

A hardware-independent CI test can validate the matching-property predicate and compile the Objective-C bridge. The decisive runtime test must be performed in the sandboxed Mbox2Control app on the target Mac and should report each stage separately:

- matching service count;
- matching interface-6 service registry ID and configuration;
- whether the service's `IOCFPlugInTypes` contains the IOUSBLib interface UUID;
- `IOCreatePlugInInterfaceForService` result;
- `QueryInterface` result for `IOUSBInterfaceInterface500`;
- ordinary `USBInterfaceOpen` result;
- ordinary close/release result.

This validation should stop after interface 6 has been ordinarily opened and closed. It must not send the `0xC0/0x85` request. That remains a separate, explicitly approved hardware operation.

## Evidence and references

- Apple documents `IOUSBHostInterface` as the modern USB interface service and describes it as the provider object for interface-level USB communication: [IOUSBHostInterface](https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface).
- Apple documents `com.apple.security.device.usb` for sandboxed USB device access: [USB entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.device.usb).
- Apple's open-source `IOUSBLib.h` defines the user-client and interface UUIDs used by this project: [IOUSBFamily/IOUSBLib.h](https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h).
- A macOS IORegistry capture in the pyserial project shows an `IOUSBHostInterface` with the exact `IOCFPlugInTypes` mapping to `IOUSBLib.bundle`: [pyserial PR #784](https://github.com/pyserial/pyserial/pull/784).
- The same direct service/plugin pattern is visible in public macOS USB investigation code: [USB plug-in probe](https://github.com/nfzerox/VirtualIntelMacOnAppleSilicon/blob/main/Source/probes/usb-plugin-start.m).

## Status

This is a candidate discovery-path improvement, not a claim that Mbox 2 interface 6 has already been opened by the sandboxed app through this route. No hardware operation was performed while preparing this note.
