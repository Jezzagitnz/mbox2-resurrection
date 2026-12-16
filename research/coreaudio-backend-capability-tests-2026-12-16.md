# Core Audio backend capability tests

These tests separate the read-only discovery gate from a later, explicitly approved live I/O test.

## Offline classifier tests

`tests/mbox2_coreaudio_capability_tests.cpp` tests the verdict logic with synthetic snapshots. It verifies device absence, no streams, one-way-only devices, missing formats, and a complete-duplex candidate. These tests do not prove anything about a physical Mbox.

## Hardware discovery

The existing `tools/mbox2-coreaudio-readonly-inventory.cpp` queries Core Audio properties only. The updated version prints a machine-readable verdict:

- `DEVICE_NOT_FOUND`
- `NO_USABLE_STREAMS`
- `INCOMPLETE_DUPLEX`
- `MISSING_FORMATS`
- `CANDIDATE_FOR_IOPROC_TEST`

A candidate verdict means only that Core Audio advertises input and output streams and formats. It does not prove that an IOProc can be created or started.

## Live IOProc test deliberately not included

Apple's `AudioDeviceStart` starts I/O for the selected IOProc. That is a real hardware/audio operation, not a property query. It is intentionally excluded until the read-only report is reviewed and the user separately approves a short, bounded start/stop test. No sample rate, buffer size, default device, hog mode, or format changes are made by the read-only phase.

Apple references:
- https://developer.apple.com/documentation/coreaudio/audiodevicecreateioprocid
- https://developer.apple.com/documentation/coreaudio/audiodevicestart
- https://developer.apple.com/documentation/coreaudio/audiodevicestop
