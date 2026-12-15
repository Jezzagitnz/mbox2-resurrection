# Modern USB-interface ownership feasibility gate — 15 December 2026

## Executive finding

The original driver's `IOUSBInterface::open(client, 0, NULL)` is a normal, non-seizing open. It is nevertheless an exclusive interface session.

The open-source IOUSBFamily implementation confirms that the user-client's ordinary `open(false)` still calls the provider with `kUSBOptionBitOpenExclusivelyMask`. Passing `seize=true` adds `kIOServiceSeize`; it is the separate force-close path. Therefore:

- normal open = exclusive session, but does not seize/evict another client;
- seize open = exclusive session plus request to force another client to close;
- this project permits only the first path.

Source:
https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp

The current modern IORegistry observation that interfaces 1–5 are matched/owned by `usbaudiod` does not by itself prove that the service currently holds an open session. A real ordinary-open result is still needed to establish whether the Mbox audio interfaces are available.

## Consequence for interfaces 2, 4 and 5

The standard default Mbox 2 engine requires ordinary access to:
- interface 2 (AsyncWrite playback plus feedback);
- interface 4 (AdaptiveRead capture);
- interface 5 (AdaptiveRead capture).

Interface 3 is disabled in the standard default Internal-clock mode.

If `usbaudiod` has an exclusive open session on any required interface, a normal user-space open should fail with `kIOReturnExclusiveAccess`. The implementation must then stop and report the ownership conflict. It must not:
- retry with `kIOServiceSeize`;
- use `USBDeviceOpenSeize` or equivalent;
- stop/kill `usbaudiod`;
- change SIP, Startup Security or system extensions;
- reset or re-enumerate the device as an ownership workaround.

## API distinction

Apple's USBDriverKit `IOUSBHostInterface::Open` documentation states that only one service at a time may open a session to the interface. This is consistent with the single-session model, but it is a DriverKit API reference, not permission to switch this project back to DriverKit.

Reference:
https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open

The current project remains user-space and normal macOS security only.

## What is known versus unknown

**Known**
- The original driver uses a normal open, not seize.
- Legacy IOUSBFamily user-client code implements ordinary interface opens as exclusive.
- Modern IORegistry shows `usbaudiod` attached to interfaces 1–5.
- Interface 6 was previously opened normally for a read-only descriptor request.
- No live open attempt has been made on interfaces 2, 4 or 5 in the current work.

**Unknown**
- Whether `usbaudiod` currently has an exclusive open session on each of interfaces 2, 4 and 5.
- Whether the modern user-space `IOUSBHostInterface` open path has identical exclusivity semantics in the exact macOS release.
- Whether any interface can be opened normally without disturbing `usbaudiod`.

## Future bounded feasibility test

When the Mac is available and the user separately approves it, test only ordinary open/close on one required interface at a time, with no USB control requests and no alternate-setting changes:

1. Record current IORegistry owner and USB session identity.
2. Attempt ordinary open on interface 2 with options zero.
3. If successful, close immediately; do not issue any request.
4. If it returns `kIOReturnExclusiveAccess`, stop. Do not retry or seize.
5. Repeat for interfaces 4 and 5 only if separately approved and the first test did not reveal an ownership conflict.
6. Re-read IORegistry and verify no session/owner change.

This is a feasibility gate, not part of boot. It is not authorised to run yet.

## Safety

Research only. No interface was opened, no USB request was sent, and no system driver or security setting was changed for this note.


## Existing diagnostic code review

The current `Mbox2Control/Services/Mbox2USBService.swift` contains an ordinary interface-open path: `createAndOpenInterface()` calls `Mbox2OpenUSBInterface()`. The C bridge `Mbox2Control/Mbox2USBPluginBridge.m` implements that wrapper as `(*interface)->USBInterfaceOpen(interface)`, not `USBInterfaceOpenSeize`. The existing `initialiseAudioInterfaces()` routine iterates interfaces 2, 4 and 5 and records individual results; it has not been run as part of this GitHub-only review. Because it can leave successful interfaces open while reporting other failures, do not invoke it as a one-shot feasibility test without first reviewing its open/close lifecycle. A deliberately bounded one-interface open/close probe is preferable when the Mac is available and the user approves it.


The same bridge also implements `Mbox2OpenUSBDevice182()` as `(*device)->USBDeviceOpen(device)`. A symbol/text scan of `Mbox2USBPluginBridge.m` found `USBDeviceOpen` and `USBInterfaceOpen`, and zero occurrences of `USBDeviceOpenSeize` or `USBInterfaceOpenSeize`. Thus both current diagnostic open wrappers are ordinary opens; this source check does not establish whether the modern system driver currently holds the interfaces.
