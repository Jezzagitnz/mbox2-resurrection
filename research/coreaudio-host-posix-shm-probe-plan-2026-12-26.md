# Actual AudioServerPlugIn-host POSIX shared-memory probe plan

Date: 2026-12-26

## Purpose

The existing ABI-v2 POSIX shared-memory test proves that a normal user process can create the region and a second process running with the `_coreaudiod` UID can reopen, map, read the four-channel capture ring and write stereo playback. It does not prove that the actual AudioServerPlugIn host sandbox permits the same operation.

This note defines the next decisive test. It is a test-only virtual audio driver and must not open, match, configure, reset or communicate with Mbox USB hardware.

## Evidence boundary

- Apple's standard-C *Creating an Audio Server Driver Plug-in* sample is explicitly designed to publish a minimal virtual device with two-channel float32 input and output. Apple documents that the sample bundle is installed in `/Library/Audio/Plug-Ins/HAL` and the host must reload/restart before the device is visible: https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- Apple documents that AudioServerPlugIn code runs in a sandboxed host. A plug-in that accesses a named Mach service must list it in `AudioServerPlugIn_MachServices`; that key is not a generic POSIX-shm entitlement: https://developer.apple.com/library/archive/qa/qa1811/_index.html
- The existing macOS 27 runner inspection found `(allow ipc-posix-shm)` in the system `com.apple.audio.coreaudiod.sb` profile. This is encouraging platform evidence, not proof that the exact Core Audio Driver Service helper profile and its current sandbox permit our chosen object name and permission model.
- APM44 Bridge demonstrates a real AudioServerPlugIn-hosted driver creating POSIX shm and a normal user daemon opening it. Its direction is driver-created / daemon-opened and its mode 0666 is a deliberate local IPC tradeoff. Mbox needs the reverse direction (normal user engine creates; plug-in opens), so a direct test is still required.
- The current ACL probe attempts to replace world-accessible mode 0666 with mode 0600 plus a named-user ACL for `_coreaudiod`. Its CI job is queued; do not infer its outcome.

## Minimal test architecture

1. Start with Apple's standard-C NullAudio sample as the AudioServerPlugIn object-model reference. Keep it in a test-only directory/target and retain its upstream license/attribution. Do not copy DriverKit sample code or introduce a dext.
2. Add one test-only attach operation to the plug-in's non-realtime initialization path. It attempts `shm_open(O_RDWR)`, `fstat`, `mmap(MAP_SHARED)`, and the existing ABI-v2 header/layout validation. It must not open the object or perform mapping from `DoIOOperation`.
3. Use a unique per-run object name and generation. The first smoke-test harness now uses a small fixed-layout probe record (magic, version, byte count, generation, host PID/UID and marker), not the full ABI-v2 region. This deliberately isolates the OS sandbox/open/map boundary. After this host-attach gate passes, extend the exact same harness to create the full ABI-v2 region and invoke the production layout validator. The plug-in receives the exact per-run name as a compile-time test constant; do not guess a fixed global name.
4. The plug-in writes a small test marker into a dedicated test field/ring slot and records the observed effective UID, PID, object mode, object size, generation and validation result in a bounded diagnostic record. Do not log audio samples or sensitive data.
5. A normal-user verifier checks the marker and exact generation, then removes the test object. The first smoke test uses mode 0666 solely to separate host sandbox permission from the ACL/permission question; it is not a production security design. The plug-in has a destructor to close/unmap, and the runner removes the bundle and restarts Core Audio during cleanup. The current smoke test does not yet prove that the destructor ran; add an observable detach marker in the follow-up lifecycle phase. The harness has a bounded timeout and cleanup trap.
6. Run only on an ephemeral hosted macOS runner. Install the test-only `.driver` bundle into the runner's HAL plug-in directory, reload the Core Audio host in that disposable runner, and verify that the expected test device appears and the attach marker is present. Do not install this probe on the user's MacBook or include it in the companion-app DMG.
7. Record the actual process that loaded the plug-in (executable, PID, parent, effective UID), not an assumed `coreaudiod` identity. On Apple Silicon the host may be a Core Audio Driver Service helper.

## Pass criteria

A meaningful pass requires all of the following in the real host process:

- plug-in load/initialization succeeds;
- `shm_open` succeeds for the normal-user-created region;
- `fstat` reports the expected object identity/size and permission mode;
- `mmap` and probe-record validation succeed (the follow-up ABI-v2 phase must also pass the project's full layout validator);
- the plug-in writes the generation-matched marker and the engine observes it;
- the smoke test records the plug-in host PID and effective UID. The current harness includes a bundle destructor to close/unmap, but does not yet assert a teardown marker; explicit detach/unmap verification remains a follow-up lifecycle test;
- no LaunchDaemon, privileged helper, DriverKit extension, kernel extension, SIP change, forced interface ownership, or Mbox USB operation is involved.

A process-level test under UID `_coreaudiod` is not a substitute. A plug-in loaded in-process by a standalone HAL test app is also not a substitute for the real Core Audio host.

## Security and lifecycle requirements

- Do not treat writable shared memory as an authentication boundary. Treat the region as untrusted local IPC and validate all lengths, offsets, alignments, channel counts, ring capacities and generation values before use.
- Prefer mode 0600 plus a working named-user ACL if the ACL probe proves it is supported by the POSIX shm backing object and the real host can use it.
- If the ACL probe fails, mode 0666 remains test evidence only, not an accepted production security design. Evaluate an alternate secure discovery/permission design or return to the Mach memory-entry candidate only if its LaunchAgent namespace is independently shown to be accessible from the real host.
- Keep control-plane lifecycle (creation, generation, attach/detach, restart, stale-owner cleanup) out of realtime callbacks. The shared region should carry the fixed-layout audio data plane only.
- Do not publish a production HAL device or connect USB streams until the host attach, lifecycle, and USB ownership gates are independently green.

## Current status

- Review correction before CI execution: the vendored NullAudio sample's internal `kPlugIn_BundleID` was aligned with the test bundle's `CFBundleIdentifier` (`org.mbox2.hostprobe.ci`) in commit `058c3154dfaa6b30fe2f90ade196c091c7103673`. This avoids a sample-identity mismatch in bundle resource lookup (notably the device-icon property). The host-load result remains pending; this source correction is not runtime evidence.

- ABI-v2 normal-user to `_coreaudiod` process exchange: PASS.
- Actual CoreAudio-host sandbox attach: NOT YET IMPLEMENTED / TESTED.
- Mode-0600 named-user ACL: QUEUED in Actions run 51898417559.
- Mbox hardware: not accessed.
