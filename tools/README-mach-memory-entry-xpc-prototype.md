# Mach memory-entry XPC prototype

This is a two-process macOS proof of concept for the proposed HAL/engine shared-memory attachment mechanism.

## What it tests

- A normal per-user launchd Mach service is registered in the per-user bootstrap domain (`user/<uid>`), which is available on headless macOS runners.
- The client allocates a page-aligned Mach VM region and creates a memory-entry send right with read/write permission.
- The client transfers that right through an XPC dictionary using `xpc_dictionary_set_mach_send`.
- The service obtains its own send right with `xpc_dictionary_copy_mach_send`, maps the entry with `mach_vm_map(copy=FALSE)`, validates a magic value and generation, and writes a response into the mapped region.
- The client verifies that the service's write is visible through the original mapping.
- Both sides unmap/release their resources.

Run on macOS:

```sh
bash tools/test-mach-memory-entry-xpc.sh
```

Expected terminal result includes:

```text
reply_received=yes
service_map_result=0
generation_match=yes
shared_write_visible=yes
result=PASS
```

## What a pass establishes

A pass establishes that, on the tested macOS runner, a same-user process can transfer a Mach memory-entry send right through a launchd-registered XPC Mach service, map it as shared writable memory in the receiver, and observe writes in both processes.

## What a pass does not establish

- It does not test the AudioServerPlugIn host or the `coreaudiod` sandbox.
- It does not prove that `AudioServerPlugIn_MachServices` permits the production engine's per-user LaunchAgent service to be resolved from the plug-in's bootstrap namespace.
- It does not establish cross-UID mapping, production entitlements, service installation, reconnect policy, or crash-safe region lifetime.
- It does not prove real-time safety; all mapping and IPC remain outside audio callbacks.

The next mandatory gate after this test is a minimal AudioServerPlugIn bundle using its actual `AudioServerPlugIn_MachServices` declaration and attempting the same attach from the real host sandbox. Do not integrate this prototype directly into the product or add a privileged helper.
