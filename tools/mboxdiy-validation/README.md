# MboxDIY validation pack

This directory provides a **build-only, offline source-contract validation** of
the pinned upstream MboxDIY AudioServerPlugIn. It is deliberately not an
installer and does not perform USB operations.

## What it checks

1. The exact upstream commit pinned by this repository is present.
2. The upstream `Info.plist` parses and contains the expected HAL plug-in metadata.
3. The original upstream `MboxDIY.c` compiles for Apple Silicon using the installed
   macOS SDK and links CoreAudio, CoreFoundation and IOKit.
4. The resulting bundle can be ad-hoc signed and structurally verified.
5. Offline Python tests confirm the source-level claims: VID/PID, 18-byte READY
   request, non-gating READY result, configuration order, interface/alternate
   settings, endpoint-rate requests, duplex HAL objects, and the location of
   the `usbaudiod` termination and seize workarounds.

## Run on the Mac

From the repository root:

```bash
git submodule update --init --recursive
python3 tools/mboxdiy-validation/test-source-claims.py
bash tools/mboxdiy-validation/validate-mboxdiy.sh
```

The build script creates a temporary `MboxDIY.driver` bundle and ZIP. It does
**not** install the bundle, load it into `coreaudiod`, restart Core Audio, build
or run the privileged helper, run the direct USB probe, change USB configuration,
open USB interfaces, send control requests, or access the Mbox hardware.

The Apple Silicon build uses a macOS 11.0 deployment target. The upstream
installer uses 10.13 for both architectures; this validation intentionally uses
a valid Apple Silicon deployment target and tests the source on the current
SDK, rather than reproducing the upstream packaging script.

## What a PASS means

A PASS proves only that the source compiles and that selected source-level
claims match the pinned source. It does **not** prove:
- that the HAL plug-in loads successfully in the target macOS Core Audio service;
- that the Mbox USB LED illuminates;
- that the READY query changes device state;
- that the USB interfaces can be opened without evicting `usbaudiod`;
- that capture or playback works, or that the 24-bit stream is clean.

## Hardware validation status

Hardware validation is intentionally deferred. The upstream installation path
installs a privileged LaunchDaemon that terminates Apple's `usbaudiod`, then
restarts Core Audio. The standalone USB probe includes `USBInterfaceOpenSeize`.
Neither is part of this validation pack.

A separate, explicitly approved hardware-test design is required before any
installation, Core Audio restart, interface open, configuration/alternate-setting
change, endpoint request, or isochronous streaming test. No such operation is
started by this pack.
