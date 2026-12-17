# Mbox 2 USB ownership diagnostics

This directory contains two deliberately separate diagnostics because reading interface ownership and opening the USB device are different operations.

## Read-only inventory (preferred first step)

`mbox2-usb-ownership-inventory.cpp` performs only a read-only IORegistry lookup of `UsbExclusiveOwner` on Mbox 2 interfaces 2, 4, 5 and 6.

It does **not**:
- call `USBDeviceOpen()` or `USBDeviceClose()`;
- open any USB interface;
- send a USB control or endpoint request;
- change configuration or alternate settings;
- reset or re-enumerate the device;
- seize/capture the device or stop any system service.

Build and run from the repository root on the target M1 Mac:

```sh
clang++ -std=c++17 -Wall -Wextra -Werror \
  -framework IOKit -framework CoreFoundation \
  tools/mbox2-usb-ownership-inventory.cpp \
  -o /tmp/mbox2-usb-ownership-inventory

/tmp/mbox2-usb-ownership-inventory
```

A missing `UsbExclusiveOwner` property is not proof that an interface can be opened. The result is a snapshot of the registry at the time of the read.

## Separate device-level open/close probe

`mbox2-usb-ownership-probe.cpp` first reports the interface owner properties, then performs exactly one ordinary IOUSBLib `USBDeviceOpen()` followed immediately by `USBDeviceClose()`.

This is a live device-level operation, not a read-only inventory. It does not open an interface, send a request, change configuration or alternate settings, reset/re-enumerate, seize/capture, or stop a system service.

The distinction matters: a successful device-level open does **not** grant access to isochronous audio endpoints on interfaces 2, 4 or 5. Matt Housley's Eleven Rack explanation distinguishes device-level `USBDeviceOpen()` from interface-level `USBInterfaceOpen()`; whether the device-level open can coexist with Apple's interface ownership must be observed on the actual Mbox/macOS combination.

If macOS denies access, record the exact return code and stop. Do not try a seize/capture option or a more privileged workaround.

## Integrated build script behaviour

From the repository root:

```sh
bash tools/build-mbox2-hardware-candidate.sh --build-only
```

Builds and runs offline tests only; no hardware diagnostics.

```sh
bash tools/build-mbox2-hardware-candidate.sh
```

Builds the tools, then runs the read-only USB ownership inventory and read-only Core Audio inventories. It does not perform a device-level open.

Only after a separate decision to perform that live operation, use:

```sh
bash tools/build-mbox2-hardware-candidate.sh --device-open-probe
```

That option adds the single ordinary device-level open/close probe. It still does not open interfaces or send USB requests. No seize, reset, interface open, vendor request, firmware operation or system-service action is available through this script.
