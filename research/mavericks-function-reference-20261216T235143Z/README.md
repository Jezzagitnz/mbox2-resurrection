# Mbox 2 — Original Driver Function Reference

Source: original Digidesign driver on OS X 10.9.5.
Architecture: x86_64.

These files are extracted from the archived original driver disassembly.
They are research references, not evidence of successful modern hardware
operation.

## Areas covered

- Device initialisation
- Firmware handshake
- Audio-engine creation
- USB audio interface acquisition and release
- Input and output audio transfer
- Alternate interface settings
- Stream creation

## Important distinction

The function labelled MaudioShDrRayUsbDevice::CreateAudioEngines
at address 0x547a returns an I/O error. It must not be confused
with the separate RayDevice::CreateAudioEngines implementation.

The startup sequence and virtual dispatch still require careful
reconstruction before drawing conclusions about modern macOS feasibility.

Firmware-related research is retained as a separate investigation.
