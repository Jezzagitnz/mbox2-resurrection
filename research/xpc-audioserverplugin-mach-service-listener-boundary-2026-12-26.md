# AudioServerPlugIn Mach-service listener boundary

Date: 2026-12-26

## Finding

Do not assume the AudioServerPlugIn can create its own named XPC/Mach-service listener inside `coreaudiod` as a way around the user-LaunchAgent versus system-bootstrap namespace problem.

Apple documents three separate rules:

1. **Plug-in access allowlist:** QA1811 says the AudioServerPlugIn host is sandboxed and that the plug-in may communicate with other processes when the names of the Mach services it accesses are listed in the plug-in bundle's `AudioServerPlugIn_MachServices` Info.plist key.
2. **Named service discovery:** `xpc_connection_create_mach_service` requires the named service to exist in a bootstrap namespace accessible to the caller and to be advertised in a `launchd.plist`.
3. **Listener registration:** `XPC_CONNECTION_MACH_SERVICE_LISTENER` is only for a service declared in the *current process's* launchd plist. Apple explicitly says this flag cannot be used to dynamically add a service to the Mach bootstrap namespace.

The plug-in Info.plist allowlist is therefore not evidence that the plug-in can dynamically register a new named service in the host's bootstrap namespace. A reverse-listener design in which the plug-in creates a named listener from its vtable is not a valid workaround under the documented XPC API contract.

Apple also documents that `XPC_CONNECTION_MACH_SERVICE_PRIVILEGED` selects a service advertised by a LaunchDaemon in the privileged Mach bootstrap; the corresponding plist belongs in `/Library/LaunchDaemons`. That deployment path requires privileged installation and is excluded by the project constraints. Do not adopt it.

## Consequence for the Mbox 2 design

The only currently admissible named-service candidate remains:

- a normal per-user LaunchAgent owns the user-space USB engine and advertises the XPC Mach service in its launchd plist;
- the AudioServerPlugIn lists that service name in `AudioServerPlugIn_MachServices`;
- the plug-in, running in its actual Core Audio host process, connects as a client and receives a Mach memory-entry send right;
- all mapping, ABI validation, attach/detach and IPC remain outside realtime audio callbacks.

This candidate is **not yet proven**. The decisive unknown is whether the actual process hosting the AudioServerPlugIn on the target macOS release can resolve the LaunchAgent service from its bootstrap namespace. The parent `coreaudiod` process must not be assumed to be the plug-in host: prior research reports a separate Core Audio Driver Service helper on Apple Silicon. Record the actual host executable, parent, effective UID and bootstrap context during the next plug-in proof of concept.

If the actual host cannot resolve the per-user LaunchAgent service, stop this XPC design under the current no-privileged-helper rule. Do not silently switch to a LaunchDaemon, DriverKit, a kernel extension, SIP changes or a forced takeover. Investigate only another documented non-privileged rendezvous mechanism before declaring this branch unavailable.

## Required proof sequence

1. Build a minimal fake-transport AudioServerPlugIn with a device and streams; no Mbox USB operation is needed.
2. Put the intended service name in `AudioServerPlugIn_MachServices`.
3. Load the plug-in through the supported Core Audio host path and record the real host process identity and bootstrap context.
4. Have the plug-in attempt a normal client connection to the per-user LaunchAgent service.
5. If connection succeeds, pass a test Mach memory entry and verify shared writes in both directions, attach acknowledgement, detach and cleanup.
6. If name resolution fails, record the exact XPC error and sandbox log. Do not install a privileged LaunchDaemon as a workaround.

No firmware, USB ownership, USB configuration, reset or Mbox hardware operation is involved in this test.

## Sources

- Apple Technical Q&A QA1811, *Audio Server PlugIn — The AudioServerPlugIn_MachServices plist Key*: https://developer.apple.com/library/archive/qa/qa1811/_index.html
- Apple XPC `xpc_connection_create_mach_service` reference (service must be in a bootstrap accessible to the caller and advertised in a launchd plist): https://developer.apple.com/documentation/xpc/xpc_connection_create_mach_service%28_%3A_%3A_%3A%29
- Apple `XPC_CONNECTION_MACH_SERVICE_LISTENER` reference (listener flag only for services in the process's launchd plist; cannot dynamically add a bootstrap service): https://developer.apple.com/documentation/xpc/xpc_connection_mach_service_listener
- Apple `XPC_CONNECTION_MACH_SERVICE_PRIVILEGED` reference (privileged service belongs in `/Library/LaunchDaemons`): https://developer.apple.com/documentation/xpc/xpc_connection_mach_service_privileged

This is a static API/documentation review. No hardware was accessed.
