# Original startup configuration wrapper — static resolution (15 December 2026)

## Finding

The saved x86_64 disassembly of `MaudioShDrRayUsbDevice::UsbSetConfiguration(unsigned char, bool)` at `0x5118` now supports a much more specific interpretation of its provider calls.

The call sequence and register arguments match the public IOKit method signatures:

| Call site | Observed arguments / result use | Best-supported identity | Confidence |
|---|---|---|---|
| `0x5148`, vtable `+0x5d0` | receiver=provider; client=self; options=0; arg=0; Boolean result tested | `IOService::open(client, 0, NULL)` | Strong signature/control-flow match; exact 10.9 vtable slot still to verify |
| `0x516d`, vtable `+0x8c0` | receiver=provider; client=self; config=`r12b`; Boolean=`r15b`; IOReturn saved | `IOUSBDevice::SetConfiguration(client, config, startInterfaceMatching)` | Very strong exact signature and argument match |
| `0x5187`, vtable `+0x5e0` | receiver=provider; argument=NULL; Boolean result compared with 1 | `IOService::isOpen(NULL)` | Strong signature/control-flow match; exact 10.9 vtable slot still to verify |
| `0x51a0`, vtable `+0x5d8` | receiver=provider; client=self; options=0; called only if prior isOpen(NULL) is true | `IOService::close(client, 0)` | Strong signature/control-flow match; exact 10.9 vtable slot still to verify |

The call at `+0x8c0` has the exact argument shape documented for `IOUSBDevice::SetConfiguration(IOService *forClient, UInt8 configValue, bool startInterfaceMatching)`. The `IOService` open/isOpen/close signatures likewise match the argument registers and Boolean tests. Apple documents these contracts in its IOKit API references and headers (links below).

## Reconstructed wrapper behaviour

Subject to final vtable-slot confirmation, the original wrapper behaves as follows:

1. It obtains the provider pointer from the device object's `+0xe0` field.
2. It attempts a normal provider open using the Mbox driver object as client, options zero and a null family argument. It does **not** pass `kIOServiceSeize`.
3. If open succeeds, it calls `IOUSBDevice::SetConfiguration` with the requested configuration and Boolean argument. In the startup call, these are configuration 1 and `false`.
4. It then asks whether the provider is open by any client (`isOpen(NULL)`).
5. If so, it closes the provider for the Mbox driver client.
6. It returns the configuration operation's IOReturn, or the wrapper's not-open error if the initial open failed.

This is materially different from an unconditional direct USB request. It is a coordinated ownership/open/configuration/close operation.

## Why this matters to Mbox 2 startup

Apple's IOUSBDevice documentation states that `SetConfiguration` requires the caller to have the device open. It also states that changing configuration destroys existing IOUSBInterface objects and instantiates new ones for the selected configuration. The `startInterfaceMatching` argument controls whether IOKit starts finding drivers for the new interface objects.

The original Mbox path passes `false` for this matching argument. This is consistent with the original driver taking responsibility for subsequent interface handling/rematching, but that rationale remains an interpretation until the complete matching path is traced.

This finding also reinforces a critical modern-macOS safety boundary: the modern device is already at configuration 1, with interfaces 1–5 observed under `usbaudiod`. Replaying the old `SetConfiguration(1, false)` operation is not a harmless read or a duplicate-safe request. It can invalidate/recreate interface objects and disturb system ownership. **Do not implement or issue it in the modern user-space process merely because the original kext did so.** No hardware operation is authorised by this static finding.

## Evidence and confidence limits

The instruction-level argument evidence comes from the user's prior private terminal capture of the original binary, retained in the private conversation/library record. The public repository must not contain the proprietary binary or a copied full disassembly.

The Apple API signatures provide independent corroboration, but the exact vtable offsets must still be checked against the Mavericks 10.9.5 IOUSBFamily/IOKit binary or headers. Current Apple headers and API documentation are not, by themselves, proof that every vtable slot is identical to the 2014 Mavericks build.

The next static task is therefore to verify the provider's dynamic class and exact vtable entries for `+0x5d0`, `+0x5d8`, `+0x5e0`, and `+0x8c0` against the Mavericks reference. Then apply the same method to `UsbRematchInterface` and the lifecycle helpers.

## References

- Apple IOUSBFamily `IOUSBDevice.h`: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBDevice.h
- Apple XNU `IOService.h`: https://github.com/apple/darwin-xnu/blob/main/iokit/IOKit/IOService.h
- Apple Developer: IOService open: https://developer.apple.com/documentation/kernel/ioservice/1810450-open
- Apple Developer: IOService isOpen: https://developer.apple.com/documentation/kernel/ioservice/1810209-isopen
- Apple Developer: IOService close: https://developer.apple.com/documentation/kernel/ioservice/1809831-close

## Next steps

1. Verify the four vtable slots using the exact Mavericks IOUSBFamily build, class identity and relocation/symbol data.
2. Determine whether the wrapper's provider pointer is demonstrably an `IOUSBDevice` instance at this call site.
3. Trace callers and error paths for `UsbSetConfiguration`, `UsbResetDevice` and `UsbReEnumerateDevice`.
4. Resolve the provider methods inside `UsbRematchInterface`.
5. Establish the first actual device-ready condition in `RayDevice::CreateAudioEngines()`.
6. Only after static reconciliation, propose a separately approved, bounded hardware test. No further USB requests, configuration changes, resets or re-enumeration are authorised in this note.
