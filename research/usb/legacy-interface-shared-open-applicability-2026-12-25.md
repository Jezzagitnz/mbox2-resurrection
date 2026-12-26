# Legacy USB interface shared-open exception — applicability review

**Date:** 25 December 2026

## Why this was checked

Apple's open-source legacy IOUSBFamily implementation contains a special case in `IOUSBInterface::handleOpen`: an `IOUSBInterfaceUserClientV2` client opening without the exclusive-open option can be added to an internal open-client set rather than going through the normal exclusive `IOService::handleOpen` path.

That initially looks like a possible ordinary shared-open mechanism. It needs to be assessed carefully rather than treated as a general USB interface sharing API.

## What the source actually shows

The legacy `IOUSBInterface::handleOpen` special case is narrow:
- the client must meta-cast as `IOUSBInterfaceUserClientV2`;
- the open must not request the exclusive-open option;
- the interface then records the client in `_OPEN_CLIENTS`.

However, the same legacy source's `IOUSBInterfaceUserClientV2::open(bool seize)` implementation opens its provider with `kUSBOptionBitOpenExclusivelyMask` set. The public IOUSBLib `USBInterfaceOpen` contract also explicitly describes an exclusive link and returns `kIOReturnExclusiveAccess` if another task has the interface open.

References:
- https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBFamily/Classes/IOUSBInterface.cpp
- https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp
- https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- https://developer.apple.com/documentation/iokit/usb_h_user-space/iousbfamilyiooptionbit

## Why this is not a current Mbox 2 solution

This is the older `IOUSBInterface` / IOUSBFamily stack. Our current MacBook observations identify instantiated `IOUSBHostInterface` objects and the Apple USB audio service. Apple's modern `IOUSBHostInterface` session contract is a separate API and documents one open service/session at a time:

- https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open

The old `IOUSBInterfaceUserClientV2` internal exception cannot be assumed to apply to `IOUSBHostInterface`, nor does the public IOUSBLib open call expose a general non-exclusive switch for bypassing the existing owner.

## Decision

Do not add a speculative legacy shared-open implementation to the Mbox 2 driver. It is not evidence of a supported way to share the modern `usbaudiod` interface sessions.

The ownership plan remains:
1. identify whether the physical Core Audio stream objects/channel configuration can be brought up through the original device-readiness lifecycle without opening Apple's streaming interfaces;
2. look for a documented, cooperative release/re-match lifecycle only if it occurs through ordinary system operation;
3. retain the current app-process USB engine only for interfaces it can legitimately open;
4. do not use `USBInterfaceOpenSeize`, forced service termination, SIP changes, privileged helpers or a kernel/DriverKit replacement.

## Useful distinction

The modern interface-session exclusivity finding is not a claim that every historical IOUSBFamily code path had no multi-client exception. The historical exception exists, but it is tightly scoped to a legacy client class and does not establish a supported shared session for today's Mbox 2 USB audio stack.
