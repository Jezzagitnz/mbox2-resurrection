# Core Audio backend bridge: process-boundary constraints

Date: 16 December 2026

This note supplements `apple-usb-device-control-vs-interface-ownership-and-coreaudio-backend-2026-12-16.md`.

## Important correction to the bridge sketch

An AudioServerPlugIn cannot call the client HAL API in CoreAudio.framework from inside the plug-in. Apple's Technical Q&A QA1811 says doing so is undefined (and generally bad) behaviour. The plug-in is hosted in a sandboxed audio-server process. It can communicate with another process, but must declare the permitted Mach service names in `AudioServerPlugIn_MachServices` in its Info.plist.

Apple reference:
https://developer.apple.com/library/archive/qa/qa1811/_index.html

Therefore the conditional bridge must be split into two processes:

1. **User-space backend/helper process** — an ordinary Core Audio client. It enumerates the real Mbox Core Audio device, verifies stream configuration and formats, registers one C-based IOProc, and starts/stops it through the public Core Audio client API.
2. **AudioServerPlugIn** — publishes the virtual device and exchanges PCM with the helper through a pre-established, bounded shared-memory transport. It must not call client HAL APIs itself. Its real-time callbacks must not block waiting for helper IPC; the helper and plug-in communicate through the shared-memory rings, with Mach/XPC used for control-plane lifecycle/configuration only.

Apple's public Core Audio APIs include `AudioDeviceCreateIOProcID`, `AudioDeviceStart`, and `AudioDeviceStop` for a client to attach an IOProc to an existing AudioDevice:
https://developer.apple.com/documentation/coreaudio/audiodevicecreateioprocid%28_%3A_%3A_%3A_%3A%29
https://developer.apple.com/documentation/coreaudio/audiodevicestart%28_%3A_%3A%29

## Feasibility conditions

This bridge is viable only if all of the following are true:

- Apple publishes the Mbox as a Core Audio device with non-zero input and output stream channel counts.
- The device exposes usable stream formats and a stable sample rate/buffer configuration.
- A normal Core Audio client can create and start an IOProc without any direct USB interface access.
- The helper can maintain capture/playback timing and clock drift safely relative to the virtual device.
- The AudioServerPlugIn can access the declared Mach service for lifecycle/control, while its IO callbacks use only bounded, nonblocking shared-memory operations.

If Core Audio shows zero channels or no usable formats, this bridge cannot recover the missing USB transport. It must not fabricate hardware streams.

## Design implication

The existing pointer-free shared-memory ABI and capture/playback rings are useful foundations for this split, but they are not yet integrated with Core Audio and do not establish timing correctness. A helper-side IOProc adapter and explicit clock-domain/drift policy would be required before any live audio claim.

No USB requests, interface opens, IOProcs, or audio streaming were performed for this research note.
