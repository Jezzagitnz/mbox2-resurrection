# Mbox 2 (DIY) — complete upstream repository audit

**Review date:** 18 December 2026  
**Upstream:** https://github.com/simonwjc/mbox2-macos-driver  
**Pinned upstream commit:** `0d34c7b883e0ecb6caa07e8a72902b5866c594e4`  
**Upstream release:** v1.1 (release asset `MboxDIY-1.1.pkg`)  
**Upstream licence:** MIT, copyright (c) 2026 Simon Clayden  
**Project branch:** `mbox2-matt-integration`

## Executive finding

MboxDIY is a substantive, working-looking modern macOS AudioServerPlugIn implementation, not just a README or a boot-poll experiment. Its main source contains a duplex USB transport, Core Audio input/output stream publication, 24-bit USB sample conversion, USB-frame-based clock tracking, asynchronous isochronous capture and playback, and reconnect handling. Its README explicitly reports that the green USB LED comes on and the device becomes available in Core Audio.

However, the repository does **not** establish which operation causes the USB LED to illuminate. The READY poll is not a gate: the code continues after a failed/no READY response. It then changes configuration, opens interfaces, changes alternate settings, sets endpoint sample rates and starts streaming. The source does not write an LED register or send a firmware image. No public test logs, audio samples, screenshots or independent hardware reports accompany the claims.

The repository is highly useful as a technical reference and can be included in Mbox 2 Resurrection. Its MIT licence is compatible with this project's GPL-3.0 licence. The root project licence does not need to change. Preserve the upstream MIT notice for the imported work.

**Do not use the upstream installer/helper/probe unchanged.** The macOS 14+ helper deliberately sends SIGTERM to Apple's `usbaudiod`; the separate diagnostic probe has a `USBInterfaceOpenSeize` fallback. Both conflict with the project's explicit no-eviction/no-seize rules. The main plug-in itself uses ordinary opens, but it relies on the helper workaround on newer macOS.

## Repository inventory — all tracked paths

The recursive Git tree at the pinned commit contains 14 tracked files:

| Path | Type / role | Review result |
|---|---|---|
| `.gitignore` | Build-output exclusions | Simple exclusions for build, package, WAV and Finder metadata. |
| `Info.plist` | AudioServerPlugIn bundle metadata | Factory UUID, HAL plug-in type and an `AudioServerPlugIn_IOKitUserClients` list for USB user clients. |
| `LICENSE` | MIT licence | Copyright Simon Clayden (2026); preserve with copied portions. |
| `MboxDIY.c` | Main HAL driver and USB transport | Full 1,165-line source reviewed; details below. |
| `README.md` | User/build documentation | Claims Catalina Intel through macOS 26 Apple Silicon; 2-in/2-out 24-bit 48 kHz; reports USB LED illumination. |
| `Uninstall MboxDIY.command` | System uninstaller | Removes the HAL bundle, helper, LaunchDaemon and package receipt; restarts Core Audio. Do not run as part of this project. |
| `docs/mbox2.png` | Full-size Mbox 2 reference photo | Documentation image only. |
| `docs/mbox2-mini.png` | Mini reference photo | Documentation image only; Mini is outside this project's target scope. |
| `helper/mboxdiy-helper.c` | Root helper | Inspects IORegistry and terminates `usbaudiod`; incompatible with project policy. |
| `helper/uk.co.hlsaudio.MboxDIY.helper.plist` | LaunchDaemon configuration | Runs helper at load and on matching Mbox USB attach events. |
| `install.sh` | Build/install/uninstall script | Builds plug-in and helper, installs system-wide, bootstraps helper and restarts Core Audio. Not suitable to run unchanged. |
| `make_installer.sh` | Package builder | Builds HAL bundle and root helper, packages both, installs LaunchDaemon in postinstall, restarts Core Audio. |
| `tools/halrec.c` | Core Audio capture/timing utility | Records the HAL input stream and reports timestamp jumps, observed rate and silent runs. No test output is committed. |
| `tools/mbox2probe.c` | Direct USB diagnostic utility | Performs USB control requests, configuration/alternate-setting changes and isochronous capture; includes a seize fallback. Do not run under project constraints. |

There are no tracked unit-test directories, CI workflows, automated hardware qualification reports or sample recordings in this repository. The two files under `docs/` are photographs, not additional technical documentation.

## Main driver: `MboxDIY.c`

### Startup and USB sequence

The `usb_start()` path (lines 486–591) does this:

1. Match USB VID `0x0dba`, PID `0x3000` as an `IOUSBHostDevice`.
2. Obtain an `IOUSBDeviceInterface320` and call ordinary `USBDeviceOpen()`.
3. Send up to 12 IN vendor/device requests: `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1`, `wIndex=0`, `wLength=18`. It treats response byte 0 equal to `0x02` as READY, sleeping 500 ms between attempts.
4. Log either READY or “no READY reply, continuing”.
5. If the device open succeeded, call `SetConfiguration(1)`.
6. Find and ordinarily open capture interface 4 and playback interface 2.
7. Select capture interface 4 alternate setting 2.
8. Send Audio-class endpoint `SET_CUR` requests for 48 kHz to endpoint addresses `0x85`, `0x86` and `0x03`, using the three-byte value `80 bb 00`.
9. Set playback interface 2 alternate setting 2, locate endpoint `0x03`, and start asynchronous isochronous capture/playback.

The code's `ctl()` helper discards the actual transferred-byte count. The READY loop does not check the request's IOReturn or returned length before examining response byte 0, and it does not log the response bytes. The endpoint-rate SET_CUR calls also ignore their return values and do not read the rate back.

### The USB LED question

The poll is **not** a hard prerequisite. A timeout or non-READY response does not stop startup; the code proceeds to `SetConfiguration(1)`, interface opens, alternate settings, endpoint-rate requests and isochronous transfers.

Consequently, the README's reported green LED does not prove that the poll caused the LED to turn on. Candidate later events include configuration selection, activation of the audio alternate settings, endpoint-rate setup, or actual stream submission. There is no explicit LED write in the source. The exact cause remains unisolated.

The MboxDIY order is also distinct from the original Mavericks Mac driver: MboxDIY polls before `SetConfiguration(1)`; the original Mac path configured first, rematched interfaces, then polled using its one-byte/wIndex-1 form. MboxDIY agrees with Linux on the 18-byte/wIndex-0 status tuple. This is useful protocol evidence, not permission to repeat a live request.

### Audio transport and Core Audio implementation

- Capture: interface 4, alternate 2, isochronous endpoint `0x85`; stereo packed 24-bit big-endian USB samples.
- Playback: interface 2, alternate 2, isochronous endpoint `0x03`; stereo packed 24-bit USB samples.
- The code exposes separate Core Audio input and output streams. The HAL-facing format is stereo Float32 at fixed 48 kHz; capture converts packed 24-bit USB samples to float and playback converts float back to packed 24-bit.
- Capture and playback use asynchronous isochronous transfers scheduled against the USB bus-frame counter.
- A ring buffer bridges USB callbacks and Core Audio I/O.
- A clock model tracks the relation between USB frame/sample time and Mach host time, with a bounded drift correction.
- The HAL zero-timestamp callback maintains a stable zero-timestamp period, and the I/O callbacks move samples between the HAL buffers and the rings.
- A detached, time-constrained USB thread owns discovery, streaming and reconnect attempts from inside `coreaudiod`.
- The code advertises one input stream and one output stream. The README's “2 in / 2 out” means stereo analog capture plus stereo playback, not four capture channels.

The file header still says “Input only”, but the body contains a playback path and the HAL exposes an output stream. That header is stale. The implementation does not support the full-size Mbox 2's additional S/PDIF capture pair, S/PDIF controls or MIDI. It is therefore not a complete match for this project's 4-in/2-out target.

### HAL property and lifecycle caveats

The plug-in publishes a fixed device/stream model with a single 48 kHz format. It reports the device as alive regardless of physical connection, and the stream-active state is a single shared boolean for both directions. Playback may fail to open while capture continues, but the output stream remains advertised. The USB worker is detached and loops indefinitely; there is no corresponding plug-in shutdown/join path in the reviewed source. These are implementation details to assess before adopting the HAL layer wholesale.

The Info.plist explicitly lists USB device/interface user-client classes under `AudioServerPlugIn_IOKitUserClients`. This is an important packaging/access detail to study for any future HAL-based implementation. It does not itself solve Apple's ownership of the audio interfaces.

## Helper and installer review

### Root helper

`helper/mboxdiy-helper.c` matches the Mbox by VID/PID, walks its IORegistry subtree looking for `usbaudiod`, enumerates processes, and sends SIGTERM to each matching `usbaudiod` PID. It can repeat this up to three times. Its LaunchDaemon plist subscribes to IOKit attach events for the Mbox and also runs at load.

This is explicitly an ownership-eviction mechanism. The README acknowledges that other class-compliant USB audio devices drop out for about one second while `usbaudiod` restarts. **Do not import this helper into the active product or run it.** It is retained only as part of the pinned upstream reference.

### Build/install scripts and uninstaller

Both build paths compile an AudioServerPlugIn and the root helper. The installer path creates a package that installs the plug-in, helper and LaunchDaemon; its postinstall bootstraps the helper and restarts `coreaudiod`. The shell installer performs similar system-wide writes and restarts Core Audio. The uninstaller removes those system paths and restarts Core Audio. The published package is not notarised according to the README/release notes.

These scripts are useful for understanding the required HAL bundle layout and package metadata, but must not be used as our installer template without redesign. In particular, do not include the helper or a system-wide service restart in our product without a separately approved design.

## Diagnostic tools

### `tools/halrec.c`

This utility locates the HAL device by UID, creates an AudioDevice IOProc, records the Float32 input stream to a WAV file, reports callback timestamp jumps, estimates the observed sample rate and counts longer silent runs in channel 1. It is a useful test-harness pattern. It is not evidence that tests passed: the repository includes no captured output, WAV or qualification report. Its silence check is only on the first channel.

### `tools/mbox2probe.c`

This standalone tool opens the USB device, prints descriptors, polls the 18-byte READY status, calls `SetConfiguration(1)`, opens capture interface 4, selects alternate 2, sets endpoint sample rates, and captures stereo 24-bit audio. If ordinary interface open returns exclusive access, it tries `USBInterfaceOpenSeize()`.

This tool is not the production HAL path, is capture-only, and contains an explicitly prohibited seize fallback. Its documented instruction to uninstall the driver first is not sufficient to make it safe for our project. Do not run it or adapt its seize fallback.

## Licensing and provenance decision

The upstream `LICENSE` is the MIT License and names **Simon Clayden, copyright 2026**. The current Mbox 2 Resurrection root `LICENSE` is GNU GPL version 3. MIT is GPL-compatible: MIT-derived code can be included in a GPL-3.0 project, provided the MIT copyright and permission notice remain with all copies or substantial portions. The combined project may remain GPL-3.0; the MIT component's original notice must not be removed or represented as Simon's code being authored by this project.

The project already has a `LICENSES/` directory for third-party notices. The chosen approach is to pin the complete upstream repository as a Git submodule under `third_party/mbox2-macos-driver`, preserving its complete file set, images and original MIT licence at the exact upstream commit. Keep the root GPL-3.0 licence unchanged. If code is later copied/adapted out of the submodule, retain a per-file attribution and MIT notice in the adapted component and record our modifications. Do not relicense the upstream source as though it were originally ours.

This is a technical licence-compatibility assessment, not legal advice.

## Integration assessment for Mbox 2 Resurrection

**Good candidates to study and selectively port:**

- USB isochronous transfer scheduling and frame accounting.
- Packed 24-bit big-endian to/from Float32 conversion.
- Ring-buffer boundaries and callback handoff patterns.
- USB bus-frame to host-time clock model and drift correction.
- HAL object/stream property model and the required plug-in bundle metadata.
- The simple HAL capture/timestamp test concept.

**Do not adopt unchanged:**

- The root helper's SIGTERM/restart of `usbaudiod`.
- `USBInterfaceOpenSeize()` from the probe.
- Direct USB ownership from inside `coreaudiod` as the assumed final architecture: our current direction keeps the USB process separate from the HAL side and uses a shared-memory transport.
- The published installer/uninstaller scripts or their helper LaunchDaemon.
- The fixed stereo-only topology as the final device model.

The most productive reuse strategy is to keep the upstream repository pinned and intact as a reference, then port only the transport/clock/HAL concepts into the project's separate user-space USB process plus shared-memory/HAL architecture. That preserves provenance and lets us compare behavior without importing the ownership workaround.

## What this review establishes — and what it does not

Established by source inspection:
- A modern macOS AudioServerPlugIn exists for VID/PID 0dba:3000.
- Its author reports the green USB LED coming on and stereo duplex audio becoming available.
- The code's status request is the Linux-style 18-byte/wIndex-0 IN request.
- The code continues even without READY.
- It performs configuration, interface, alternate-setting and endpoint-rate operations before streaming.
- The code is a 2-in/2-out analog stereo implementation and relies on a prohibited `usbaudiod` eviction helper on newer macOS.

Not established:
- Independent reproduction on the standard full-size Mbox 2 revision 1.38.
- The exact operation that causes the USB LED to illuminate.
- Whether the poll itself has a device-side side effect.
- Reliable four-channel capture, S/PDIF or MIDI.
- Successful operation under our no-eviction/no-seize ownership rules.
- Whether the release package exactly matches every source detail in the current main branch.

**No Mbox hardware operations were performed during this review.**
