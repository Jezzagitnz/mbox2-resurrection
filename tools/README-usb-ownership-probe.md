# Mbox 2 USB ownership probe

This is a deliberately bounded diagnostic for the modern macOS Mbox 2 ownership question.

It performs only:

1. A read-only IORegistry lookup of `UsbExclusiveOwner` on Mbox 2 interfaces 2, 4, 5 and 6.
2. One ordinary IOUSBLib `USBDeviceOpen()` followed immediately by `USBDeviceClose()`.

It does **not** open any interface, send a USB control or endpoint request, change the configuration or alternate setting, reset/re-enumerate the device, seize/capture it, or stop/terminate any system service.

## Why this test matters

The audio interfaces (2, 4 and 5) have historically been owned by `usbaudiod`, which prevents an ordinary interface open. Matt Housley's Eleven Rack explanation distinguishes device-level `USBDeviceOpen()` from interface-level `USBInterfaceOpen()`: the former can succeed while another driver owns an interface. This probe checks that distinction on the actual Mbox 2/macOS combination.

A successful device-level open does **not** grant access to isochronous audio endpoints on interfaces 2, 4 or 5. It only establishes that the process can obtain a normal device-level session while the ownership properties are observed. A later, separately reviewed decision would be required before sending any vendor request.

## Build and run

From the repository root on the target M1 Mac:

```sh
clang++ -std=c++17 -Wall -Wextra -Werror \
  -framework IOKit -framework CoreFoundation \
  tools/mbox2-usb-ownership-probe.cpp \
  -o /tmp/mbox2-usb-ownership-probe

/tmp/mbox2-usb-ownership-probe
```

No administrator privileges should be needed for the ordinary diagnostic path. If macOS denies access, record the exact return code and stop; do not try a seize/capture option or run a more privileged workaround.

## Interpretation

- If interfaces 2, 4 and 5 name `usbaudiod` and device-level open succeeds, this confirms that device-level control access can coexist with the audio service's interface ownership. It does **not** solve streaming ownership, but it creates a possible path for separately approved, device-recipient control requests.
- If device-level open fails, the Matt analogy does not carry over to this Mbox/macOS state. Do not attempt to open the audio interfaces.
- If the owner property is absent, that is not proof that an interface can be opened.
- If any interface owner differs, record it; do not infer that it is safe to claim the interface.

The tool reports registry properties as observed at run time. It does not claim that an owner is current after the device is unplugged or re-enumerated.

## Safety boundary

The tool never calls `USBInterfaceOpen`, `USBInterfaceOpenSeize`, `USBDeviceOpenSeize`, `SetConfiguration`, `DeviceRequest`, reset, or device capture. It does not poll or retry. Close the tool after the one report.
