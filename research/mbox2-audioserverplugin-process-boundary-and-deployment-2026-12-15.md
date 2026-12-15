# AudioServerPlugIn process boundary and deployment constraints

Status: architecture research, 2026-12-15. This is a design note for the user-space HAL + engine approach. It does not introduce DriverKit, a kernel extension, USB seizure, or a new device-access path.

## Why the process boundary matters

An AudioServerPlugIn is loaded by the Core Audio host as a driver plug-in; it is not an ordinary unrestricted application process. Apple's historical AudioServerPlugIn header documents a constrained environment:

- The plug-in must not call the client HAL API from inside the plug-in.
- The host process is sandboxed. The plug-in may read its own bundle and system frameworks, but must not assume it can read arbitrary user documents or write arbitrary filesystem locations.
- Inter-process Mach services must be declared in the plug-in bundle's `AudioServerPlugIn_MachServices` information property list key.
- Device I/O and structure changes must go through `RequestDeviceConfigurationChange`; the host calls `PerformDeviceConfigurationChange` when it is safe to make the change.
- The host controls I/O start/stop and drives timing from the device's timestamp implementation.
- I/O operations run on real-time threads with deadlines.

Primary reference: Apple SDK's AudioServerPlugIn.h header (10.9 SDK mirror), especially the Overview and IO Operations commentary:
https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX10.9.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioServerPlugIn.h

Current API references:
- DoIOOperation (explicitly declared nonblocking): https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation
- RequestDeviceConfigurationChange: https://developer.apple.com/documentation/coreaudio/audioserverpluginhostinterface/requestdeviceconfigurationchange
- AudioServerPlugInDriverInterface: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface

## Mbox architecture implications

1. Keep the engine as a distinct user-space process that owns ordinary USB device/interface handles. The HAL plug-in must not open USB or become a second owner of device interfaces.
2. Do not assume the HAL plug-in can launch, locate, or supervise the engine by reading arbitrary files in the user's home directory. Bundle resources and declared IPC are the supported design surface to investigate.
3. If using a Mach service, its name must be declared in the plug-in bundle metadata. The exact service bootstrap/registration mechanism, launch model, entitlement requirements, and lifetime policy must be checked against the target macOS release before implementation.
4. If audio samples use shared memory, the control channel and mapping handoff must be designed explicitly. The Apple header's permission for declared Mach-service communication does not itself prove that a proposed POSIX shared-memory name, file-backed mapping, or Mach memory-entry approach is available under the plug-in's sandbox.
5. Keep the real-time audio data path independent of synchronous IPC. Any Mach messaging belongs on a non-real-time control path; the I/O callback uses only an already-established, validated mapping and bounded lock-free operations.
6. Engine restart must not leave the plug-in using a stale mapping. A new engine instance must establish a new generation and mapping identity; the HAL must reject stale status/transport generations and publish silence/empty capture until a valid generation is installed.
7. Do not put user-facing UI, diagnostics files, or application data management inside the HAL plug-in. Those belong in a separate app/supervisor or standard system logging path outside the real-time callback.

## Important caution from third-party examples

Some existing third-party AudioServerPlugIn implementations contain mutex acquisition inside `DoIOOperation`. For example, the open-source Background Music driver does so in its current source. That is evidence of a real implementation choice, not evidence that it satisfies Apple's explicit nonblocking declaration or that it is safe for this Mbox deadline. Do not copy that mutex pattern into Mbox. The Mbox callback remains strictly bounded and nonblocking.

Reference for comparison only:
https://github.com/kyleneideck/BackgroundMusic/blob/master/BGMDriver/BGMDriver/BGM_Device.cpp

## DriverKit exclusion

Apple's newer sample titled “Building an Audio Server Plug-in and Driver Extension” demonstrates a DriverKit extension paired with an AudioServerPlugIn. Its DriverKit entitlement and SIP/local-signing setup are not applicable to this project. Mbox 2 remains on the agreed ordinary user-space USB engine + HAL plug-in architecture, with normal macOS security enabled. Do not adopt the sample's DriverKit target, entitlements, reduced-security steps, or installation model.

Reference:
https://developer.apple.com/documentation/coreaudio/building-an-audio-server-plug-in-and-driver-extension

## Validation gates before implementation

On the actual M1 Pro and target macOS release:

- Confirm the AudioServerPlugIn bundle's sandbox and declared Mach-service behaviour.
- Prove the engine can be launched/registered independently and the plug-in can connect without relying on user-home file access.
- Establish a supported shared-memory creation and mapping handoff between the engine and HAL host process.
- Verify mapping lifetime, engine crash/restart, stale generation rejection, and cleanup.
- Confirm the HAL plug-in can be installed and loaded under the user's normal security posture, without SIP changes or DriverKit.
- Exercise multi-client I/O while proving that no synchronous IPC, mutex, wait, allocation, USB call, or logging occurs in `DoIOOperation`.

## Explicit non-decisions

This note does not choose Mach/XPC/POSIX shared memory or a launchd job model. It does not claim any specific sandbox entitlement is granted. Those choices require a target-macOS prototype and documented permission checks. No transport ABI changes are made here.
