# Mbox 2 ownership investigation — pass 7

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: assess SagerNet/sing-usbip as a concrete IOUSBHost app-framework reference for the Mbox USB daemon, including isochronous transfer support.

## Executive finding

The SagerNet/sing-usbip macOS backend is a second useful implementation reference, and a better USB-transport template than libusb for this project.

Its Objective-C backend demonstrates:
- ordinary parent `IOUSBHostDevice` creation with `IOUSBHostObjectInitOptionsNone` when capture is not requested;
- direct IORegistry child enumeration with `IORegistryEntryGetChildIterator`;
- child `IOUSBHostInterface` creation with `IOUSBHostObjectInitOptionsNone`;
- endpoint-pipe lookup with `copyPipeWithAddress`;
- per-frame isochronous transfers through `IOUSBHostPipe` and `IOUSBHostIsochronousTransaction` records.

Source: https://github.com/SagerNet/sing-usbip/blob/main/usbhost_darwin.m

This supplies a concrete code reference for the non-seizing IOUSBHost daemon layer and for translating the Mbox protocol's packet/frame metadata into Apple's public isochronous API.

## Parent and interface ownership model in sing-usbip

The device-open routine selects options as follows on macOS:
- capture requested → `IOUSBHostObjectInitOptionsDeviceCapture`;
- capture not requested → `IOUSBHostObjectInitOptionsNone`.

It then initialises the parent IOUSBHostDevice from the matched device service. The ordinary path therefore does not require capture.

The interface loader obtains the parent's `ioService`, calls `IORegistryEntryGetChildIterator` in the IOService plane, filters children using `IOObjectConformsTo(child, "IOUSBHostInterface")`, and initialises each child with `IOUSBHostObjectInitOptionsNone`.

This is the same public object path identified in passes 4–5.

### Important configuration difference

The source's `box_handle_set_configuration` uses `matchInterfaces=YES` on macOS (the iOS branch uses NO). It is therefore not directly implementing our no-match handoff. If adapted for Mbox, that argument must remain explicitly false for the controlled configuration transition under investigation. Do not copy the macOS YES value into the Mbox path.

The code also supports capture as an optional mode. That mode is excluded. The Mbox implementation must use the ordinary options-NONE path only and stop if it is rejected; there must be no fallback to DeviceCapture or DeviceSeize.

## Isochronous API implementation detail

The sing-usbip backend builds an array of `IOUSBHostIsochronousTransaction` records, each containing a requested byte count and offset, then passes the transaction list to `sendIORequestWithData:transactionList:transactionListCount:firstFrameNumber:options:error:`. It copies each transaction's completed byte count and status back to its packet result.

That code is synchronous. Apple's IOUSBHost app framework also exposes the asynchronous counterpart:
`enqueueIORequestWithData:transactionList:transactionListCount:firstFrameNumber:options:error:completionHandler:`.

Separately, Apple documents the frame-list isochronous API:
- synchronous `sendIORequest(with:frameList:frameListCount:firstFrameNumber:)`;
- asynchronous `enqueueIORequest(with:frameList:frameListCount:firstFrameNumber:completionHandler:)`.

The asynchronous frame-list API is the closer fit for the original Mbox low-latency isochronous request lifecycle, while the transaction-list API is useful for modelling USB/IP packet transactions and per-packet status.

Apple references:
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe/enqueueiorequest(with:framelist:framelistcount:firstframenumber:completionhandler:)
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe/enqueueiorequest(with:transactionlist:transactionlistcount:firstframenumber:options:completionhandler:)

## Proposed Mbox transport mapping

Use the public IOUSBHost app framework in a dedicated unsandboxed, non-root user process:

1. Locate VID 0x0DBA / PID 0x3000.
2. Initialise IOUSBHostDevice with options NONE.
3. If the parent client is available, call configureWithValue(1, matchInterfaces:false) only in a separately approved hardware phase.
4. Enumerate direct IOService-plane child interfaces and construct IOUSBHostInterface clients with options NONE.
5. Obtain endpoint pipes from descriptors.
6. Configure the standard internal-clock default alt-3 topology:
   - interface 2 playback endpoint 0x03 OUT;
   - interface 2 feedback endpoint 0x83 IN;
   - interface 4 capture endpoint 0x85 IN;
   - interface 5 capture endpoint 0x86 IN.
7. Use asynchronous isochronous frame-list requests and the existing protocol-core scheduling/ring models.
8. Convert signed packed 24-bit big-endian wire samples to/from the shared-memory HAL representation at the daemon boundary.

The endpoint and format mapping is already documented and modelled in PR #43; the remaining challenge is opening the interfaces under ordinary no-seize ownership after the no-match configuration transition.

## Critical unknowns that remain

This code reference does not prove the exact Mbox transition:
- Can the parent IOUSBHostDevice client with options NONE be created while Apple's audio service owns child interfaces 2, 4 and 5?
- Will configureWithValue(1, matchInterfaces:false) succeed without capture/seize and terminate the old child interface clients?
- Will direct child enumeration find the replacement IOUSBHostInterface services?
- Will IOUSBHostInterface initialisation with options NONE succeed for the replacement children?

The first question can be answered by the existing read-only probe. The next two require a separately approved configuration-changing test. The final question requires a separately approved single-interface open test. No automatic fallback to capture/seize is permitted.

## Pass-7 viability verdict

**Still viable, with a more complete public IOUSBHost implementation reference; not yet proven against Mbox ownership.**

- sing-usbip demonstrates parent options NONE, direct child enumeration, child options NONE and per-packet isochronous transfer handling.
- Apple exposes asynchronous isochronous frame-list and transaction-list APIs in the IOUSBHost app framework; no DriverKit extension is needed for this user-space transport.
- Its macOS configuration path uses matchInterfaces=YES, so the Mbox adaptation must intentionally use matchInterfaces=NO.
- The project has an optional capture path; that path is excluded and must not be used as a fallback.
- The no-seize ownership handoff remains the only critical blocker.
- No Mbox hardware operation was performed during this pass.


## Planned normal hand-back to macOS

Apple's app-framework API also exposes the normal matching path: `configureWithValue(1, matchInterfaces:true)` selects configuration 1 and registers its interfaces for matching. This provides a documented candidate for handing the device back after our daemon has stopped.

The safe teardown order would be:
1. stop and drain all isochronous requests;
2. release/destroy all IOUSBHostPipe and IOUSBHostInterface objects;
3. call the explicit, separately approved restoration operation with configuration 1 and matching enabled;
4. destroy the parent IOUSBHostDevice object;
5. verify the new IORegistry/CoreAudio state.

Do not automatically execute this during the initial ownership test. The restoration operation changes USB configuration state and may cause Apple's driver to attach; it is a separate operation to approve and verify. It also does not guarantee that Apple's class audio driver will publish streams, because the Mbox's vendor-specific initialisation may still be required.
