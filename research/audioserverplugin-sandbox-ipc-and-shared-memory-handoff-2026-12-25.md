# AudioServerPlugIn sandbox IPC and shared-memory handoff

Date: 2026-12-25

## Executive finding

The current transport ABI and ring algorithms remain usable, but the proposed production attachment mechanism needs to be revised before the HAL/engine lifecycle is implemented.

The current design candidate has the engine create a named POSIX shared-memory object and the AudioServerPlugIn open/map it. That is not yet proven under the actual `coreaudiod` sandbox. Apple's AudioServerPlugIn guidance explicitly supports communication with other processes through named Mach services declared in the plug-in bundle's `AudioServerPlugIn_MachServices` Info.plist key. macOS sandbox guidance also documents that POSIX shared memory access from sandboxed processes is restricted and commonly requires an application-group entitlement.

**Preferred next design to prototype:** keep the existing offset-based transport ABI, but pass a Mach memory-entry send right from the user-space engine to the plug-in over an explicitly declared XPC/Mach service. The plug-in maps the received memory entry outside real-time callbacks and validates the existing ABI before attaching.

This is a design recommendation, not yet a verified production path. The Mach service namespace, cross-UID mapping permissions and coreaudiod sandbox behavior still require a real macOS proof of concept.

## Evidence

### AudioServerPlugIn process communication

Apple Technical Q&A QA1811 states that the plug-in runs in a sandboxed host with restricted filesystem access. It may communicate with other processes, but must list each Mach service it accesses in `AudioServerPlugIn_MachServices` in its bundle Info.plist.

Apple reference:
- https://developer.apple.com/library/archive/qa/qa1811/_index.html

### POSIX shared memory is a real sandbox concern

macOS sandbox documentation and the Boost.Interprocess macOS notes describe POSIX shared memory and named semaphores as restricted for sandboxed processes. The Boost notes report `shm_open` / `sem_open` failures with `EPERM` unless the process has the required application-group entitlement and uses an application-group-qualified name.

References:
- https://www.boost.org/doc/libs/latest/doc/html/interprocess/acknowledgements_notes.html
- https://developer.apple.com/documentation/security/accessing-files-from-the-macos-app-sandbox

This does not prove that every AudioServerPlugIn POSIX shared-memory open will fail. It does mean the existing design's arbitrary per-session `shm_open` attachment must not be treated as validated.

### Mach memory entries can be transferred and mapped

Apple documents `mach_make_memory_entry_64` as creating a memory-entry handle for a region and `mach_vm_map` as mapping that object into a task's address space. Apple's archived VM programming guide describes named entries as shareable memory objects whose handles can be passed to other tasks via IPC and mapped in the receiving task.

References:
- https://developer.apple.com/documentation/kernel/1585405-mach_make_memory_entry_64
- https://developer.apple.com/documentation/kernel/1402481-mach_vm_map
- https://developer.apple.com/library/archive/documentation/Darwin/Conceptual/KernelProgramming/vm/vm.html

Apple's XPC API includes `xpc_connection_create_mach_service` for connecting to a service advertised in a launchd plist, and `xpc_dictionary_set_mach_send` for placing a Mach send right in an XPC dictionary.

References:
- https://developer.apple.com/documentation/xpc/xpc_connection_create_mach_service%28_%3A_%3A_%3A%29
- https://developer.apple.com/documentation/xpc/xpc_dictionary_set_mach_send%28_%3A_%3A_%3A%29

## Candidate ownership and attach protocol

1. The ordinary user-space engine/LaunchAgent owns the transport region and its lifecycle.
2. It allocates a page-aligned region using Mach VM, initializes the existing Mbox2Transport ABI and creates a memory-entry handle for the region.
3. The AudioServerPlugIn connects to the engine's named Mach service. The service name is explicitly listed in `AudioServerPlugIn_MachServices`.
4. The engine sends the memory-entry send right plus ABI version, region byte count, generation and session identity over XPC/Mach IPC.
5. The plug-in receives the send right and maps the memory entry outside the real-time callback.
6. The plug-in validates magic, ABI version, fixed-header length, region size, ring offsets, capacities, channel counts and generation using the existing pure validator.
7. The plug-in sends an attach acknowledgement. The engine does not publish audio until the acknowledgement succeeds.
8. On stop/reload, the plug-in stops IO, detaches/unmaps, and acknowledges teardown. The engine then releases its memory-entry right and backing allocation.

The ring data structures, offsets and sample formats do not need to change merely because the OS-level mapping mechanism changes. The transport ABI remains independent of POSIX shm, Mach VM and XPC.

## Critical bootstrap namespace risk

The Mach memory-entry/XPC mechanism does not solve service discovery by itself. A third-party AudioServerPlugIn developer reported that the plug-in host `coreaudiod` used the global bootstrap namespace while their LaunchAgent registered its Mach service in the per-user namespace. The plug-in could not resolve the service even after adding the QA1811 plist key. The reported workaround was to register the service as a system LaunchDaemon.

Sources:
- Apple QA1811 documents the plug-in's `AudioServerPlugIn_MachServices` allowlist, but does not state that this makes a per-user service visible across bootstrap namespaces: https://developer.apple.com/library/archive/qa/qa1811/_index.html
- Third-party report and accepted answer describing the global-vs-user bootstrap namespace issue: https://stackoverflow.com/questions/33138275/core-audio-user-space-plug-in-driver-sandbox-preventing-data-interaction-from
- Apple's launchctl manual distinguishes system-wide LaunchDaemons from per-user LaunchAgents and documents bootstrap namespaces: https://github.com/apple-oss-distributions/launchd/blob/main/man/launchctl.1
- Apple's Service Management overview describes LaunchAgents as user-context processes and LaunchDaemons as system-wide root-managed processes: https://developer.apple.com/documentation/servicemanagement

This is a deployment gate, not a small implementation detail. The current same-user harness runs both processes in the GUI user's namespace and therefore does **not** test the namespace relationship between the real AudioServerPlugIn host and the engine. The next sandbox-stage test must establish which process actually hosts the plug-in on the supported macOS release, what bootstrap namespace it uses, and whether the declared allowlist permits the chosen service endpoint.

A system LaunchDaemon would require privileged installation, even if configured to drop privileges to a normal user. That conflicts with the explicit no-privileged-helper constraint. Do not adopt it as a workaround. If the modern host still requires a global service, the per-user XPC design is not viable under the current project rules; pause it and investigate a non-privileged communication path or return to native Apple USB/CoreAudio transport if the interface-6 readiness experiment exposes streams.

## Why this is preferable to simply opening named POSIX shared memory

- The plug-in uses the Mach service channel that Apple explicitly documents for cross-process communication.
- The memory-entry right is passed directly to the receiving process; the plug-in does not need to discover or open an arbitrary filesystem-backed shared-memory name.
- The engine remains the single creator and lifecycle owner.
- The existing ABI validator can validate the mapped region exactly as before.
- The real-time callback only uses already-mapped pointers; it does not perform IPC, memory mapping, file operations or allocation.

## Risks and questions that must be tested

1. **Bootstrap namespace:** the engine is intended to run as a normal per-user LaunchAgent, not a privileged helper. Verify that the sandboxed plug-in hosted by `coreaudiod` can resolve/connect to the LaunchAgent's Mach service from its bootstrap namespace. Apple's `xpc_connection_create_mach_service` documentation says the service must exist in a bootstrap accessible to the caller.
2. **Plug-in allowlist:** verify that the declared `AudioServerPlugIn_MachServices` entry permits the intended service and that no additional entitlement is required.
3. **Memory-entry creation flags:** validate the exact sharing and protection flags for a writable shared mapping on the minimum supported macOS version. Do not assume a default memory-entry mapping is writable shared memory; verify cross-process writes in both directions.
4. **Cross-UID mapping:** verify that the engine and `coreaudiod` identities can map the passed memory entry without broadening filesystem permissions.
5. **Lifetime:** prove that the engine cannot free/reuse the backing region while the plug-in still has it mapped. Use explicit attach/detach acknowledgements and a monotonically increasing generation.
6. **Failure handling:** handle engine crash, XPC interruption, plug-in reload, stale memory-entry rights, partial attach and timeout without blocking the audio callback.
7. **Real-time boundary:** all XPC, Mach, map/unmap and validation work must occur before IO starts or during non-real-time lifecycle transitions.

If the Mach service cannot be resolved from the plug-in's sandbox, test a separately approved alternative before reverting to named POSIX shm. Do not add an app-group entitlement or privileged helper implicitly.

## Prototype sequence

- **First harness added:** `tools/mach-memory-entry-xpc-service.c`, `tools/mach-memory-entry-xpc-client.c`, `tools/test-mach-memory-entry-xpc.sh`, and `.github/workflows/mach-memory-entry-xpc-prototype.yml`. The per-user launchd service receives the memory-entry send right via `xpc_dictionary_set_mach_send` / `xpc_dictionary_copy_mach_send`, maps it with `mach_vm_map(copy=FALSE)`, validates a generation marker, writes a response and releases its mapping/right. The client verifies the write through its original mapping. The harness is intentionally a same-user process test; its macOS CI run is pending at the time of this update.
- The harness currently verifies shared read/write visibility and cleanup paths. It does not yet exercise read-only protection, malformed generation rejection, service interruption or repeated attach/detach cycles; add those before treating the harness as complete.
- Second, after the first harness passes, run the same handoff from a minimal AudioServerPlugIn test bundle using the declared Mach service allowlist.
- Third, integrate the already-tested Mbox2Transport ABI and validator.
- Only then implement the production engine/plug-in attach lifecycle.

The first harness proves Mach VM and XPC mechanics only. It does not prove the coreaudiod sandbox gate; the second test is mandatory.

## Project impact

- Keep **Shared-memory transport foundations** Green: the ABI, validation, rings and bridge are independent of the mapping primitive.
- Keep **HAL / engine integration** Red: the actual cross-process attach lifecycle is not implemented.
- Update I1 to prefer Mach-service transfer of a Mach memory-entry handle, with POSIX shm retained only as a fallback candidate pending sandbox evidence.
- No USB ownership, firmware, EEPROM or hardware work is involved in this investigation.


## 2026-12-25 follow-up: actual HAL host and Box object

A further search narrowed the modern host question. An Apple Silicon CoreAudio developer report describes the plug-in execution moving from `coreaudiod` to `com.apple.audio.Core-Audio-Driver-Service.helper.xpc`. More recent macOS crash-report evidence also identifies a separate Core Audio Driver process running under the reserved `_coreaudiod` account and responsible to `coreaudiod`. This means the actual process hosting the plug-in—not simply the parent daemon—must be inspected for effective UID, bootstrap namespace and Mach-service visibility.

Apple's public Core Audio API includes `kAudioPlugInPropertyBoxList` and Box UID translation. Recent third-party guidance specifically reports that for macOS 14–26 the plug-in must publish at least one acquired Box and include its device in the Box's device list or the device may never enumerate in system tools. The report is not an Apple guarantee and must be validated on the target OS, but it is concrete enough to make Box publication part of the initial HAL skeleton acceptance criteria.

### Revised test order

1. Build a fake-transport AudioServerPlugIn with a Box, device and streams; do not require the USB engine or XPC connection merely to publish the object hierarchy.
2. Test enumeration through the actual system host and Core Audio APIs. An in-process vtable harness is insufficient evidence.
3. Record the host executable, parent, effective UID, audit/session context where available, and bootstrap namespace.
4. Test the named Mach-service allowlist and memory-entry transfer from that actual host.
5. If the host requires a system LaunchDaemon for rendezvous, stop: that is outside the project's permitted architecture. Do not install one as a workaround.

Sources:
- Apple minimal AudioServerPlugIn sample: https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- Apple Box-list property: https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertyboxlist
- Apple device-list property: https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertydevicelist
- Apple Silicon host-process report: https://www.mail-archive.com/coreaudio-api%40lists.apple.com/msg01796.html
- Third-party Box enumeration guidance for macOS 14–26: https://agents.stackoverflow.com/tils/9a53a2f4-483b-4e90-b7aa-62fe4415f3a9?sort=trust&tag=hal

This update changes the HAL prototype order, not the project's traffic-light status. No hardware was accessed.


## 2026-12-25 correction: physical device enumeration versus HAL stream publication

The current user observation is that the **physical Digidesign Mbox 2 already appears in Audio MIDI Setup but reports zero audio channels/streams**. This is not the same problem as a custom AudioServerPlugIn failing to enumerate its own virtual device. Do not spend the immediate work phase trying to make the physical device appear or assume that its missing channels are caused by a missing Box object.

Source inspection of the pinned MboxDIY commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4` provides a concrete comparison:
- MboxDIY defines two stream object IDs: one input and one output.
- Its `device_streams()` function explicitly returns those IDs for global/input/output scopes.
- `kAudioDevicePropertyStreams` and `kAudioObjectPropertyOwnedObjects` return the stream IDs and byte counts.
- Each stream answers class, owner, name, active state, direction, terminal type, starting channel, latency, and virtual/physical format properties.
- The input and output stream each advertise two channels at 48 kHz.
- MboxDIY's `kAudioPlugInPropertyBoxList` returns an empty list, despite its reported 2-in/2-out virtual device. This contradicts the blanket claim that a Box object is necessarily required for every AudioServerPlugIn device to expose streams. Treat the recent macOS 14–26 Box guidance as a version-specific hypothesis, not a project blocker.

This is evidence that MboxDIY's **own virtual HAL device** can publish 2-in/2-out independently of successful physical USB streaming. It does not prove that Apple's physical USB audio device can be made to publish streams while `usbaudiod` owns its interfaces, and it does not provide the required four capture channels.

Revised immediate investigation:
1. Keep the existing physical Mbox Audio/MIDI entry as a known-good enumeration baseline.
2. Identify exactly which Core Audio object owns that entry and query its stream-list and channel-configuration properties; compare the zero-stream state with the MboxDIY virtual device.
3. Map the physical device's missing streams back to the Apple USB audio service's interface/alternate-setting readiness and ownership state. Avoid repeating generic device-inventory checks already completed.
4. Use MboxDIY's stream-object property implementation as a reference for our own HAL's independent virtual device publication, while retaining the required 4-in/2-out target and separating virtual publication from USB transport health.
5. Keep Box publication as a compatibility experiment only if the target macOS host demonstrably requires it; do not let it displace the known zero-channel physical-device problem.

The distinction between the Apple-created physical device and the MboxDIY-created virtual device must be explicit in future progress reports. No hardware was accessed for this source review.
