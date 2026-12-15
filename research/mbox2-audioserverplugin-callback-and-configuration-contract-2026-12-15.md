# AudioServerPlugIn callback and configuration-change constraints

Status: Apple API contract review, 2026-12-15. This is a design note only; it does not implement a HAL plug-in or assert runtime callback ordering on a particular macOS release.

## Primary API findings

The current Apple Core Audio documentation describes `AudioServerPlugInDriverInterface.DoIOOperation` as a nonblocking callback. It receives the operation ID, frame count, I/O-cycle information and buffers. The HAL implementation must therefore treat every `DoIOOperation` path as deadline-bound and nonblocking.

Apple's `WillDoIOOperation` documentation says the host asks which operations the plug-in will perform as part of starting I/O, not during each I/O cycle. It may choose operations per client. This is a setup negotiation, not a place to perform per-cycle work.

The operation enumeration includes `kAudioServerPlugInIOOperationWriteMix`, but the existence of this operation does not establish that calls from different clients or callback threads are globally serialized. The Mbox implementation must not assume a single writer merely because its playback ring is single-writer.

For I/O-affecting configuration changes, Apple's `AudioServerPlugInHostInterface.RequestDeviceConfigurationChange` documentation requires the plug-in to request host permission first. The host later calls `PerformDeviceConfigurationChange`; that callback may be deferred to another thread. The plug-in must not publish the new configuration before the host-authorised change has completed.

Sources:
- Apple, [DoIOOperation](https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation)
- Apple, [WillDoIOOperation](https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/willdoiooperation)
- Apple, [AudioServerPlugInIOOperation](https://developer.apple.com/documentation/coreaudio/audioserverpluginiooperation)
- Apple, [RequestDeviceConfigurationChange](https://developer.apple.com/documentation/coreaudio/audioserverpluginhostinterface/requestdeviceconfigurationchange)
- Apple, [PerformDeviceConfigurationChange](https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/performdeviceconfigurationchange)
- Historical SDK header commentary, [macOS 10.9 AudioServerPlugIn.h](https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX10.9.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioServerPlugIn.h), which explicitly describes IO operations as real-time-thread work performed on a deadline. Treat this as historical corroboration, not a substitute for the target SDK.

## Consequences for the Mbox playback ring

The current playback primitive is intentionally single-writer. It must not be called concurrently by multiple HAL callback contexts.

Before integration, introduce a bounded submission-ownership layer with a clearly identified owner. Candidate approaches to evaluate on the target:

1. One designated HAL-side submission context serialises all WriteMix data before it reaches the per-frame ring writer. Any handoff must itself be bounded and real-time safe.
2. If the host guarantees the relevant operation is serialised under the exact supported callback model, document the precise guarantee and test it with multiple clients/callbacks. Do not infer this from the operation name.
3. If neither can be established without blocking or locking in `DoIOOperation`, redesign the playback publication interface rather than adding a mutex around the current writer.

A spinlock, mutex, waiting queue, or unbounded retry in `DoIOOperation` is not an acceptable shortcut. A lock-free multi-producer design is not automatically correct either; it would need a separate proof for slot ownership, overlapping sample-time submissions, stale-block rejection, and bounded reader behaviour.

The host-side test suite should eventually include concurrent producer attempts that intentionally overlap sample-time ranges and contend for the same modulo slots. Expected policy must be explicit: serialize before publication, reject a conflicting submission, or use a separately proven multi-writer protocol. The current tests exercise one writer and one reader only.

## Sample-rate and stream-format changes

A request to change nominal sample rate or stream format must follow the host configuration-change handshake:

1. Validate the requested Mbox rate against verified hardware capability. The legacy evidence currently supports 44.1 and 48 kHz; do not advertise additional rates without evidence.
2. Request the host configuration change through `RequestDeviceConfigurationChange`.
3. Wait for the host's `PerformDeviceConfigurationChange` callback before changing the published stream configuration.
4. In that non-I/O configuration phase, stop/quiesce the engine as required, perform the hardware-side rate transition through the engine control path, and rebuild/reset generation-scoped transport state only when both participants are quiesced.
5. Publish the new rate, active channel counts, stream format and generation as one validated configuration outcome. On failure, retain or restore the previous published configuration and report a fault; do not claim the requested rate became active.
6. Resume I/O only after the engine and HAL agree on the same generation and format.

The exact division of host callback work versus engine-control work remains to be implemented and tested. In particular, the callback may run on a different thread, so it must not rely on thread-local assumptions from the request caller.

## Target validation gates

On the M1 Pro and the actual supported macOS version:

- Record the thread/callback behaviour observed for `WriteMix` with one and multiple clients; do not treat an observation as a universal API guarantee.
- Verify no lock, wait, allocation, logging, USB call, or blocking IPC occurs in any `DoIOOperation` path.
- Measure worst-case callback duration under concurrent clients and ring pressure.
- Exercise rate changes while stopped and while clients are attached; verify the host handshake and generation transition.
- Inject engine refusal, timeout, crash and partial configuration failure; ensure the HAL does not publish a format the engine did not activate.
- Keep the USB engine as the sole owner of ordinary USB interfaces and all device control. HAL callbacks never issue USB requests.

## Explicit non-decisions

This note does not decide whether the final design needs a dedicated HAL submission thread, nor does it assume the AudioServerPlugIn host serialises WriteMix operations. It does not implement a multi-writer ring, change ABI v1, add sample rates, or alter Mbox USB startup. These remain gated on exact API/runtime validation and the original-driver/device evidence.
