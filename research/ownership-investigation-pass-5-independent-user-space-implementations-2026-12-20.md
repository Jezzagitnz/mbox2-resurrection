# Mbox 2 ownership investigation — pass 5

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: independent implementation cross-check of IORegistry child discovery and no-seize IOUSBHost access.

## Executive finding

Two independent macOS USB projects now confirm the exact ordinary user-space object pattern we need:

- enumerate a device's direct children in the IOService plane;
- identify IOUSBHostInterface children;
- initialise IOUSBHostInterface directly from each child's io_service_t;
- obtain pipes from the resulting interface objects.

The stronger comparison is SagerNet/sing-usbip. Its macOS code creates the parent IOUSBHostDevice with IOUSBHostObjectInitOptionsNone when capture is not requested, and creates child IOUSBHostInterface clients with IOUSBHostObjectInitOptionsNone. It uses IORegistryEntryGetChildIterator to enumerate direct children. This demonstrates that the parent/child object model does not inherently require DeviceCapture or DeviceSeize.

Source: https://github.com/SagerNet/sing-usbip/blob/main/usbhost_darwin.m

However, its macOS configuration handler sets matchInterfaces=YES. It does not establish that an active class driver can be displaced by a no-match configuration change and then have its child interfaces reopened without capture. The ordinary path is used where the interfaces are available.

Lighter independently uses the same direct-child enumeration and IOUSBHostInterface construction pattern, but it opens its parent device with DeviceSeize. It is therefore useful corroboration for the interface path, not evidence for our no-seize condition.

Source: https://github.com/fieldwork-ai/lighter/blob/main/crates/lighter-vmm/src/usb/iousb.m

## Why the no-match handoff remains plausible

Apple's app-framework IOUSBHostDevice exposes `configureWithValue:matchInterfaces:error:`. Apple documents that setting matchInterfaces to false skips registering the new interfaces for matching.

Apple's DriverKit IOUSBHostDevice SetConfiguration reference states that configuration selection terminates all previously configured child interfaces, sends the USB SET_CONFIGURATION request, and optionally skips matching.

Apple's IOKit user-space API documentation explicitly distinguishes registered-service matching from registry iteration:
- IOServiceGetMatchingServices finds services whose registerService() methods have been invoked.
- IORegistryEntryCreateIterator can find services that are not yet registered.
- IORegistryEntryGetChildIterator traverses direct children in a specified registry plane.

This supports the following inference: after a no-match configuration change, the new IOUSBHostInterface child objects should exist in the registry tree but should not have drivers matched to them. An ordinary app may then initialise those objects using IOUSBHostInterface with options NONE.

This is a strong, coherent interpretation of the public APIs, and is consistent with the original Mavericks driver's pattern of creating interface objects without matching, then selectively registering only the interfaces it wants. It is not yet runtime proof on the Mbox.

## Important distinction: no-match configuration is a handoff, not sharing

The configuration transition terminates existing child interface services. It is not a mechanism for two clients to share interfaces simultaneously.

The target is a cooperative, system-managed transition:
1. create an ordinary parent IOUSBHostDevice client with options NONE;
2. call configureWithValue(1, matchInterfaces:false);
3. allow the USB stack to terminate the old interface children and instantiate new unmatched interface children;
4. enumerate direct children and initialise selected IOUSBHostInterface clients with options NONE;
5. retain those clients and their IOUSBHostPipe objects for the audio transport.

No DeviceSeize, DeviceCapture, root helper, kernel extension, DriverKit extension, or SIP change is part of this plan.

The unresolved risk is whether the parent client can make the configuration change while the audio service has the child interfaces open, without needing capture/seize semantics. The API documentation does not explicitly guarantee that exact case. This must be tested with a bounded hardware experiment and the returned IOReturn recorded.

## Parent and child exclusivity

Apple's IOUSBHostObject initializer documentation says it establishes exclusive ownership of the specific io_service_t and fails if that IOUSBHostDevice or IOUSBHostInterface service is already open for exclusive access.

This is per service object. A parent IOUSBHostDevice session is not the same object as a child IOUSBHostInterface session. The DriverKit IOUSBHostDevice documentation also says child interface sessions may coexist with the parent device session, while only one device session may be open at a time.

The configuration change is the operation that terminates the old child interfaces. Once those old child services are terminated and replacement unmatched child services are created, their interface service handles may be available to our app. This is the critical runtime hypothesis.

## Probe and CI state

The standalone probe now uses IORegistryEntryGetChildIterator (direct children), rather than a recursive descendant iterator. It remains read-only:
- finds the standard Mbox 2 parent service;
- prints direct child class names and available interface-number/alternate-setting properties;
- attempts an ordinary parent IOUSBHostDevice client with options NONE;
- immediately destroys the client.

It does not send USB requests, configure or reset the device, open interfaces, seize, capture, or stream audio.

The direct-child probe source compiled successfully in GitHub Actions run 50582823818. The standalone arm64 artifact was uploaded:
https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50582823818/artifacts/17347748465

This is a build check, not a hardware result.

## Next experiment, when the user is back at the Mac

The next action is still the read-only direct-child probe. It provides a baseline for:
- whether the parent service is discoverable;
- whether the ordinary parent IOUSBHostDevice client with options NONE can be created while Apple's audio service is attached;
- what direct interface child services are currently visible.

If that succeeds, the later no-match configuration test must be a separate, explicitly approved operation. It will send SET_CONFIGURATION and terminate existing child interface services. The first configuration test should only enumerate the replacement child services; it must not open any interfaces or start transfers. Opening a single interface is a further separate test.

If the parent options-NONE open fails, do not fall back to DeviceSeize or DeviceCapture. Record the exact NSError domain/code and investigate the failure without taking ownership.

## Pass-5 viability verdict

**Still viable, and more strongly supported at the API/implementation level; not yet proven for active Mbox audio ownership.**

- Direct child enumeration plus IOUSBHostInterface construction is demonstrated by two independent macOS implementations.
- Parent and child clients using options NONE are demonstrated by sing-usbip's non-capture macOS path.
- Apple's public APIs provide the no-match configuration switch and registry iteration over unregistered services.
- Neither independent implementation proves that usbaudiod-owned Mbox interfaces can be transitioned and reopened without a seize/capture operation.
- The proposed no-match configuration route is a controlled teardown/handoff, not simultaneous sharing.
- The interface-6 endpoint-zero handshake remains the least disruptive first route and should be retained as a separate line of investigation.
- No hardware operation was performed during this pass.
