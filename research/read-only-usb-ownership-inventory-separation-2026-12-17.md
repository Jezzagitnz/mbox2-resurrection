# Read-only USB ownership inventory separation — 17 December 2026

## Change

The previous hardware-readiness script ran an ordinary device-level `USBDeviceOpen()` / `USBDeviceClose()` in the same step as the ownership-property read. That made the default hardware diagnostic more active than its description as an initial ownership check warranted.

This change separates the two operations:

1. `tools/mbox2-usb-ownership-inventory.cpp` reads `UsbExclusiveOwner` for Mbox 2 interfaces 2, 4, 5 and 6 from IORegistry only. It does not open the USB device or an interface and sends no USB request.
2. The existing `tools/mbox2-usb-ownership-probe.cpp` remains as the separate one-shot device-level open/close probe.
3. `tools/build-mbox2-hardware-candidate.sh` now defaults to the read-only ownership inventory and Core Audio inventories. The device-level open/close probe is only run when the explicit `--device-open-probe` option is supplied.
4. `--build-only` remains offline and does not run hardware diagnostics.

## Safety boundary

Neither path opens interfaces 2, 4 or 5, sends a USB control or endpoint request, changes configuration or alternate settings, resets/re-enumerates the device, seizes/captures the device, stops `usbaudiod`, or changes macOS security settings.

The default hardware run still queries live IORegistry and Core Audio properties, but it no longer calls `USBDeviceOpen()`. The separate device-level open test remains a live operation and is not implied by approval to run the read-only inventory.

A missing `UsbExclusiveOwner` property is not proof that an interface can be opened. A successful device-level open, if separately tested later, does not grant access to audio interfaces or prove that vendor requests are safe.

## Validation status

The source and build-script changes are committed for CI review. No hardware was accessed and no physical Mbox operation was performed while making this change. A macOS build/test run is still required before the revised hardware inventory should be run on the M1 Pro.
