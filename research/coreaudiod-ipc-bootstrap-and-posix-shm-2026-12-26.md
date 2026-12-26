# CoreAudio IPC bootstrap namespaces and the POSIX shared-memory alternative

Date: 2026-12-26

## Decision context

The project requires a user-space USB engine and an AudioServerPlugIn, but the project owner has ruled out a privileged helper / system LaunchDaemon. The engine therefore needs a transport that a per-user LaunchAgent can expose to the CoreAudio plug-in process without requiring a system-domain Mach service.

The ABI-v2 shared-memory layout is transport-neutral. The Mach memory-entry/XPC prototype proves the region and ring layout can be mapped across same-user processes. The POSIX shm test now goes further: the engine-side object is created under the normal runner UID with mode 0666, and the HAL-side test process drops to the real _coreaudiod UID before reopening/mapping it and exchanging capture/playback frames. This proves the cross-UID permissions and ABI path, but the test process is not yet running inside the CoreAudio sandbox.

## Mach-service namespace constraint

Apple QA1811 says an AudioServerPlugIn runs in a restricted host process and may communicate with other processes, but the plug-in must declare the Mach service names it accesses in `AudioServerPlugIn_MachServices` in its Info.plist:

- https://developer.apple.com/library/archive/qa/qa1811/_index.html

The modern `launchctl` domain model distinguishes the privileged `system` domain from per-user `user/<uid>` and GUI-login `gui/<uid>` domains. Modifying the system domain requires root; the GUI and user domains are separate service environments:

- https://manp.gs/mac/1/launchctl

A long-standing AudioServerPlugIn report describes `coreaudiod` using the global/system bootstrap namespace and therefore not seeing Mach services registered only in a per-user namespace. This is community evidence, not a current Apple guarantee; it must be verified on the target macOS release before treating it as definitive:

- https://stackoverflow.com/questions/33138275/core-audio-user-space-plug-in-driver-sandbox-preventing-data-interaction-from

A concrete working precedent for the system-domain route is Background Music. Its HAL plug-in declares `AudioServerPlugIn_MachServices`, while its XPC helper is installed under `/Library/LaunchDaemons`, registered with `launchctl bootstrap system`, and configured to run as a dedicated unprivileged account. The install script uses `sudo` to create that account and install/register the LaunchDaemon:

- https://github.com/kyleneideck/BackgroundMusic/blob/master/BGMDriver/BGMDriver/Info.plist
- https://github.com/kyleneideck/BackgroundMusic/blob/master/BGMApp/BGMXPCHelper/com.bearisdriving.BGM.XPCHelper.plist.template
- https://github.com/kyleneideck/BackgroundMusic/blob/master/BGMApp/BGMXPCHelper/post_install.sh

That arrangement is not acceptable as the Mbox 2 production design under the current no-privileged-helper constraint. The fact that the helper runs unprivileged after installation does not remove the privileged system-domain installation step.

## POSIX shared memory: promising no-helper precedent

The community Line 6 CoreAudio project provides a different IPC arrangement:

- Its capture daemon is installed as a per-user LaunchAgent under `gui/<uid>`; its script explicitly says to run without sudo.
- The daemon creates a named POSIX shared-memory object using `shm_open("/line6_audio", O_CREAT | O_RDWR, 0666)` and maps it with `mmap(MAP_SHARED)`.
- The AudioServerPlugIn itself opens that same name with `shm_open("/line6_audio", O_RDWR, 0666)` and maps it. Its Info.plist does **not** declare `AudioServerPlugIn_MachServices`.
- The two processes exchange audio through a single-producer/single-consumer float32 ring and an atomic write-frame counter.

Sources:
- Architecture: https://github.com/pbannykh/line6-coreaudio/blob/main/docs/ARCHITECTURE.md
- Daemon shared-memory creator: https://github.com/pbannykh/line6-coreaudio/blob/main/daemon/src/shm.rs
- Plug-in shared-memory attachment: https://github.com/pbannykh/line6-coreaudio/blob/main/plugin/Line6HAL.c
- Per-user LaunchAgent installer: https://github.com/pbannykh/line6-coreaudio/blob/main/scripts/launchagent.sh
- Plug-in Info.plist: https://github.com/pbannykh/line6-coreaudio/blob/main/plugin/Info.plist
- Project README and stated limitations: https://github.com/pbannykh/line6-coreaudio/blob/main/README.md

This is strong evidence that POSIX shared memory is usable by an AudioServerPlugIn host while the producer runs as a normal per-user process, avoiding a system-domain Mach service. The repository is a community implementation, and its README's haltest explicitly loads the plug-in in-process rather than under coreaudiod; the exact Mbox engine-created / plug-in-open lifecycle still needs a direct test.

Generic App Sandbox documentation warns that POSIX `shm_open` can return EPERM for sandboxed apps unless they share an application-group entitlement. An AudioServerPlugIn's host sandbox is not necessarily identical to an ordinary App Sandbox profile, and the Line 6 implementation is a direct reason to test the actual CoreAudio-host case rather than infer failure from generic App Sandbox rules:

- https://www.boost.org/doc/libs/master/doc/html/interprocess/acknowledgements_notes.html

## Stronger CoreAudio-host precedent: APM44 Bridge

The APM44 Bridge project is an additional and stronger reference than the Line 6 source alone. Its published HAL-driver documentation describes a production AudioServerPlugIn that creates a POSIX shared-memory ring from the driver side inside CoreAudio, while a normal user-space daemon opens and drains that ring. The implementation's ShmIoHandler creates the ring during driver setup; its POSIX wrapper uses shm_open, ftruncate and mmap, with mode 0666 explicitly chosen because the driver runs as _coreaudiod and the daemon runs as the logged-in user. Its documentation also openly records that this is local IPC, not an authentication boundary.

Sources:
- HAL driver architecture and install/verification flow: https://github.com/Niko96-dotcom/apm44-bridge/blob/main/docs/hal-driver.md
- Driver shared-memory attach/create path: https://github.com/Niko96-dotcom/apm44-bridge/blob/main/Driver/src/ShmIoHandler.cpp
- POSIX shm create/open/mmap implementation: https://github.com/Niko96-dotcom/apm44-bridge/blob/main/Shared/src/MmapShmRing.cpp
- Driver entitlements (empty): https://github.com/Niko96-dotcom/apm44-bridge/blob/main/Driver/APM44Bridge.entitlements

The APM44 direction is driver-created / daemon-opened, whereas the Mbox design wants engine-created / driver-opened. Both parties use the same POSIX shm_open(O_RDWR) and mmap(MAP_SHARED) mechanism; the reference therefore demonstrates that a CoreAudio-hosted HAL plug-in can create and map a named POSIX shared-memory region accessible to a user process. It is strong evidence that the reverse open direction is viable, but the Mbox-specific engine-created / plug-in-open path still needs a direct test.

Important design lessons:
- Mode 0666 is a deliberate cross-UID tradeoff, not an access-control boundary. Treat the ring as untrusted local IPC; do not put secrets or authorization decisions in it.
- Use generation and underlying object identity (st_dev, st_ino, size) to detect replacement/stale mappings.
- Publish the ring name only after its header and geometry are initialized. A custom HAL property is one possible discovery route; avoid guessing a fixed name if the driver can advertise a per-session name.
- Keep ring geometry immutable for a mapping's lifetime. Define field ownership, generation fencing, bounded SPSC operations, and detach/unlink ordering explicitly.
- APM44's installer uses administrator rights to copy the HAL bundle and reload CoreAudio, but its user-space bridge is a normal process; it does not require an always-running privileged XPC helper. That is distinct from the prohibited privileged-helper architecture.

This makes POSIX shared memory the best-supported no-privileged-helper IPC candidate currently identified.

## Mbox 2 implications

1. Keep the ABI-v2 header, ring offsets, generation fencing, frame counters and float32 capture/playback rings transport-neutral.
2. Keep the Mach memory-entry/XPC prototype as a validated same-user transport experiment, but do not make it the assumed production IPC route until its service-namespace requirements are resolved.
3. Prioritise a POSIX shared-memory backend for the ABI-v2 region, with the engine as a per-user LaunchAgent and the AudioServerPlugIn as consumer. Use restrictive layout validation, generation changes, lock-free atomics, bounded ring operations and explicit stale-owner/restart handling.
4. Do not copy Line 6's device protocol, endpoint assignments, S24 little-endian conversion, input-only topology, or its device-specific requirement to send silence on an OUT endpoint. Only the IPC and plug-in lifecycle architecture is relevant.
5. The Mbox 2 target still requires four capture channels (two analogue plus two S/PDIF), two playback channels, packed S24_3BE USB conversion and the project's own clock discipline. The Line 6 driver does not prove any of those Mbox-specific requirements.
6. A POSIX shm test between ordinary processes is necessary but insufficient. The decisive test is an AudioServerPlugIn loaded by the real CoreAudio host successfully opening and mapping the same ABI-v2 region created by a normal per-user process, without a privileged service or paid signing path.

## Current evidence status

- Same-user launchd/XPC memory-entry mapping of the real ABI-v2 rings: **PASS** on hosted Apple Silicon macOS 15 CI.
- POSIX shm ABI-v2 exchange in the intended direction, with the creator running under the normal CI user and the attaching process dropping to the real _coreaudiod UID: **PASS** on hosted Apple Silicon macOS 15 CI. The HAL-side process reads the four-channel capture ring and writes stereo playback back. The test uses a unique object name and unlinks it after the exchange.
- macOS 27.0.1 CI inspection found the system CoreAudio sandbox profile at /System/Library/Sandbox/Profiles/com.apple.audio.coreaudiod.sb contains an unfiltered (allow ipc-posix-shm) rule at line 141. The same runner showed coreaudiod, Core Audio Driver and com.apple.audio.DriverHelper running as _coreaudiod. This is strong platform evidence for POSIX shm, although the exact profile attached to DriverHelper and an actual Mbox plug-in's attach lifecycle remain to be confirmed.
- Actual CoreAudio-host attachment harness: **IMPLEMENTED, CI PENDING** as a test-only NullAudio-derived plug-in in `tools/coreaudio-host-probe/`. The first smoke test uses a small generation-fenced probe record and mode 0666 to isolate host sandbox access; it is not full ABI-v2 validation and is not production-safe. The hosted job must still load it through the real Core Audio host and observe the marker. Full ABI-v2 attach validation remains a follow-up.
- Mbox USB ownership and live USB-to-ring transfer: **NOT RESOLVED**.
- No Mbox hardware was accessed for this research.


## Actual CoreAudio-host attachment test — 26 December 2026

A dedicated test plan has now been added at `research/coreaudio-host-posix-shm-probe-plan-2026-12-26.md` (same PR #58 branch). It defines a test-only standard-C AudioServerPlugIn probe, based on Apple's minimal NullAudio sample, that opens a uniquely named ABI-v2 POSIX shm region created by the ordinary-user engine. The attach/mmap/validation must happen in plug-in initialization, never in realtime callbacks. The test should run only on a disposable hosted macOS runner, install the test-only bundle there, reload the Core Audio host, and record the actual loading executable/PID/parent/effective UID.

Apple's sample is a real standard-C AudioServerPlugIn baseline, not a DriverKit sample. Apple's published instructions install its `.driver` bundle into `/Library/Audio/Plug-Ins/HAL` and restart/reboot to load it. That means a meaningful sandbox test must actually exercise the host; merely compiling the plug-in, running its code in a standalone test process, or dropping a child process to `_coreaudiod` is insufficient. The CI harness must be disposable and must not touch the user's MacBook or Mbox.

The probe's acceptance criteria include successful `shm_open`, expected `fstat` identity/size/mode, `mmap`, ABI-v2 validation, generation-matched write/readback, and clean unmap on teardown. It must not include USB code, Mbox matching, configuration requests, LaunchDaemons, privileged helpers, DriverKit, kernel extensions or SIP changes.

The ACL job `51898417559` remains queued at the time of this note. No conclusion about restrictive ACL support is drawn. No Mbox hardware was accessed.


The new host smoke-test workflow is `coreaudio-host-posix-shm-attach`. Its runner installs the test-only bundle into the disposable hosted macOS HAL directory, restarts Core Audio on that runner, and removes the bundle during cleanup. It records the host PID/effective UID through the shared marker. Do not run this script on a user's Mac: it restarts Core Audio and installs a temporary HAL bundle. It is CI-only and contains no Mbox USB operations. The ACL job remains separate; mode 0666 is used here solely to isolate the sandbox/open/map question.
