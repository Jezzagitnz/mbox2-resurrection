# Mbox 2 interface-2 ordinary open/close probe

This is a single-purpose, opt-in feasibility test for the standard Digidesign Mbox 2 (VID 0x0DBA / PID 0x3000).

It locates interface 2 through the matched Mbox 2 device's IOUSBLib interface iterator, obtains the ordinary `IOUSBInterfaceInterface500`, calls exactly one `USBInterfaceOpen()`, and immediately calls `USBInterfaceClose()` if the open succeeds.

## Explicitly excluded

- No `USBDeviceOpen()`.
- No `USBInterfaceOpenSeize()`, seize flag, or forced ownership.
- No alternate-setting changes.
- No pipe enumeration or endpoint access.
- No control, bulk, interrupt, or isochronous USB requests/transfers.
- No reset, re-enumeration, firmware/LED operation, or service termination.
- No retry if open fails.

A successful result proves only that this process could briefly open and close interface 2. It does not prove that alternate setting 3 can be selected, that interfaces 4/5 are accessible, or that audio streams work.

A failed result is recorded as-is. In particular, `kIOReturnExclusiveAccess` is a hard stop; do not try seize or evict `usbaudiod`.

## Build and run

From the repository root on the M1 Pro:

```sh
clang++ -std=c++17 -Wall -Wextra -Werror \
  -framework IOKit -framework CoreFoundation \
  tools/mbox2-interface-2-open-close-probe.cpp \
  -o /tmp/mbox2-interface-2-open-close-probe

/tmp/mbox2-interface-2-open-close-probe
```

The executable performs the one bounded live open/close operation when run. Building it does not access USB hardware.
