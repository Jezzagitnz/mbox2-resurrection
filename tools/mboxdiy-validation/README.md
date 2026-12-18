# MboxDIY validation pack

This directory provides build-only, offline source-contract validation and
optional Core Audio checks for the pinned upstream MboxDIY AudioServerPlugIn.
It is deliberately not an installer and does not perform direct USB operations.

## Build/source checks

From the repository root:

```bash
git submodule update --init --recursive
python3 tools/mboxdiy-validation/test-source-claims.py
bash tools/mboxdiy-validation/validate-mboxdiy.sh
```

The build script checks the pinned revision, validates `Info.plist`, compiles
the original upstream `MboxDIY.c` for Apple Silicon against the current macOS
SDK, ad-hoc signs/verifies the bundle, and builds the test utilities. It does
not install or load the bundle, restart Core Audio, compile/run the privileged
helper, run the direct USB probe, or communicate with the Mbox.

The Apple Silicon build uses a macOS 11.0 deployment target. The upstream
installer uses 10.13 for both architectures; this validation intentionally uses
a valid Apple Silicon deployment target.

## Core Audio tests (only after an approved driver load)

The following tools test the HAL side, not the direct USB protocol:

- `mboxdiy-hal-inspect`: read-only inspection of the `MboxDIY_Device_UID`
  device, alive state, nominal sample rate, and input/output stream channel
  counts. It does not start audio I/O.
- `mboxdiy-halrec`: upstream MIT-licensed capture/timing recorder. It starts
  input capture, writes `hal_test.wav`, and reports callback count, channel
  count, observed sample rate, timestamp jumps and silent runs.
- `mboxdiy-hal-play-tone`: emits a 440 Hz tone at approximately -26 dBFS for
  two seconds. This is an active audio-output test. Set the Mbox as the output
  and keep headphone/speaker volume low before running it.

Example commands after an approved MboxDIY HAL load:

```bash
./mboxdiy-hal-inspect
./mboxdiy-halrec 5
./mboxdiy-hal-play-tone
```

A successful inspection confirms only that Core Audio advertises the expected
stereo input/output at 48 kHz. A successful recording with no timestamp jumps
and audible input confirms the capture path. Hearing the tone confirms the
playback path. None of these tests verifies four-channel S/PDIF capture or MIDI.

## Safety and scope

Hardware validation is intentionally gated. The upstream installer installs a
privileged LaunchDaemon helper that terminates Apple's `usbaudiod` and restarts
Core Audio. The standalone USB probe includes `USBInterfaceOpenSeize`. Neither
is used here.

Do not install or load the HAL plug-in until a separate hardware-test plan has
been explicitly approved. Loading it can open the device, select configuration
and alternate settings, send endpoint sample-rate requests, and start
isochronous transfers. The optional capture and tone tools start Core Audio I/O.
No part of the build/source validation does these things.

A PASS from GitHub Actions proves that the upstream source compiles on a
macOS 26 Apple Silicon runner and that selected source claims match the pinned
source. It does not prove USB startup, LED illumination, device READY
transition, interface ownership, or actual audio streaming.


## Fail-closed diagnostic variant

`make-safe-variant.py` generates a separate source file from the exact pinned
upstream `MboxDIY.c`. The upstream submodule is not modified. The generated
variant is compiled by `validate-mboxdiy.sh` as
`MboxDIY-SafeDiagnostics.driver`.

Safety properties of this derived source:

- USB startup is **disabled at compile time by default**
  (`MBOXDIY_ENABLE_USB=0`). Loading the default build does not discover, open,
  poll, configure, or stream to a USB device.
- The opt-in code path, which is only compiled for review and is not run by
  validation, performs one READY request and requires both a successful
  `IOReturn` and the full 18-byte transfer with response byte 0 equal to 2.
- It does not call `SetConfiguration`, retry interface opens, wait for
  `usbaudiod`, use a seize API, or terminate Apple's audio service.
- It tries each required interface once and closes any handle it did obtain
  if the other interface cannot be opened.
- Control requests log the request tuple, requested/transferred byte counts,
  and exact `IOReturn`; startup logs identify the failing stage.

The source-contract tests inspect the generated variant as well as upstream.
The build script compiles both source trees but does not load either bundle.
The USB-enabled path is not a hardware-test approval and must not be enabled
or run until a separate operation plan is reviewed and explicitly approved.
This variant is a safety/diagnostic starting point, not a working-driver claim.
