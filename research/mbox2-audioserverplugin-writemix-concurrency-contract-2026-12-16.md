# AudioServerPlugIn WriteMix concurrency and playback-ring contract

**Research date:** 16 December 2026  
**Scope:** Apple AudioServerPlugIn API contract review against the current Mbox shared-memory playback ring. No macOS runtime or hardware test was performed.

## Executive finding

The current Mbox playback ring deliberately requires one externally serialized writer and one engine reader. Apple's public AudioServerPlugIn documentation confirms that DoIOOperation is a real-time operation with a per-client identifier, and that WriteMix is the output stage which writes the fully mixed device data into the device ring buffer. The API documentation does **not** state a clear cross-thread serialization guarantee for concurrent WriteMix invocations.

Therefore the current single-writer precondition remains a real integration gate. Do not add a mutex or blocking lock to the real-time callback, and do not silently assume that WriteMix is always serialized just because it is named "WriteMix".

## 1. What Apple's API documentation establishes

The macOS 10.9 SDK AudioServerPlugIn.h is especially relevant because the Mbox project targets the same long-standing AudioServerPlugIn contract:

- The host decomposes device I/O into operations; the header says those operations execute on a real-time thread with a deadline and must avoid blocking and return quickly.
- AudioServerPlugInClientInfo.mClientID distinguishes multiple clients, including multiple clients in one process. The ID is passed to the plug-in during I/O.
- DoIOOperation receives inClientID, stream, operation ID, frame count, cycle information and buffers.
- WillDoIOOperation is queried before I/O starts, and a device may choose different operations for different clients.
- ProcessMix processes the full mix of all clients; ConvertMix converts that fully mixed data; WriteMix then puts data into the device ring buffer. WriteMix is required for a device with output streams.

This describes the stage order and the per-client API surface, but it does not explicitly promise that the plug-in's WriteMix callback can never be entered concurrently or that all client callbacks are serialized by the host.

## 2. Consequence for the existing playback ring

protocol/include/mbox2/playback_ring.h uses atomic slot fields so a reader cannot race a writer while a slot is being replaced. It still requires exactly one serialized writer. Atomic slot publication is not a multi-writer algorithm: two simultaneous writers can both observe the same even sequence and interleave their publications.

The existing 250,000-frame playback reader/writer stress test validates one writer against one reader. It does not validate multiple simultaneous writers, and it should not be described as doing so.

## 3. Safe integration boundary

Before connecting the ring to the HAL callback:

1. Confirm from Apple's complete callback contract and a minimal test plug-in whether WriteMix is called once per device cycle after the full client mix, or can be invoked concurrently/per client on supported macOS versions.
2. Keep the current single-writer ring API unchanged until that is proven.
3. If one WriteMix per cycle is guaranteed, make that callback the sole playback-ring publisher and use the supplied output sample time as the absolute timestamp.
4. If concurrent calls are possible, design a separate bounded, nonblocking submission/aggregation layer outside the hardware-facing ring. Do not serialize callbacks with a mutex, spin lock, condition variable, or wait.
5. Run a multi-client HAL test and ThreadSanitizer on the M1 Mac before claiming the writer contract is satisfied.

The host-side ring stress tests remain useful, but they are not evidence of AudioServerPlugIn scheduling behaviour or real-time suitability.

## 4. Status

- Shared-memory ABI and SPSC capture ring: implemented as host-independent scaffolding; not connected to HAL or USB.
- Playback ring: time-addressed, atomic per-slot publication, one serialized writer; multi-writer safety not implemented.
- Apple callback semantics: stage order and real-time constraints are documented; WriteMix serialization remains unproven.
- No locks or blocking operations are proposed for DoIOOperation.
- No USB access, interface ownership changes, device reset, or firmware operation is involved.

## Sources

- Apple macOS 10.9 SDK AudioServerPlugIn.h: https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX10.9.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioServerPlugIn.h
- Apple DoIOOperation API reference: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation
- Apple WillDoIOOperation API reference: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/willdoiooperation
