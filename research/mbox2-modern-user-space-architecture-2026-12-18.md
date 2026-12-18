# Mbox 2 modern user-space architecture and transport plan

**Status:** software-only design/prototype; no hardware validation  
**Target:** standard full-size Mbox 2, 0dba:3000, revision 0x0138  
**Branch:** `mbox2-transport-foundation`

## Executive decision

Keep the device protocol/USB engine separate from the Core Audio AudioServerPlugIn. Use a versioned shared-memory ABI for audio samples and timing metadata. The USB engine is the only component that may own USB objects; the HAL plug-in never opens USB. The existing Mbox 2 Control application remains a configuration/status client and must not become a second USB owner.

This is an architecture to prototype, not evidence that the Mbox can currently be driven this way.

## Important feasibility gate

The upstream MboxDIY driver demonstrates a useful stereo 24-bit duplex design, but it does not solve this project's ownership constraint. Its main plugin ordinarily opens audio interfaces 4 and 2; on current macOS those interfaces are associated with Apple's `usbaudiod`. The upstream helper terminates `usbaudiod`, and its diagnostic probe has a seize fallback. Both are excluded. A no-seize ordinary-open attempt that receives exclusive access must stop. No architecture document can make an interface available when the OS owns it.

The current safe diagnostic derivative remains USB-disabled by default. Do not enable it, load it, install it, or invoke its USB path as part of this software-only milestone.

## Process responsibilities

### USB engine (future process)

- Owns device matching and any approved ordinary USB session.
- Contains a transport-independent Mbox protocol state machine.
- Owns endpoint discovery, isochronous scheduling, packet accounting, sample conversion and USB clock observations.
- Publishes capture frames and consumes time-addressed playback frames through shared memory.
- Exposes a small control/status IPC surface to the configuration application.
- On ordinary open failure, exits the attempt and reports the exact status. No seize, service termination, reset, re-enumeration, or retry loop that waits for Apple's owner.

The engine must not be implemented as part of the HAL plug-in. A crash or blocked USB call must not block Core Audio's real-time callbacks.

### Core Audio AudioServerPlugIn

- Publishes the device and its stream formats.
- Implements the Core Audio device/stream lifecycle and IO cycle.
- Reads capture from the shared ring and supplies silence plus an underrun counter when no matching frame is available.
- Writes mixed output against the Core Audio output sample time, not by appending to a simple FIFO.
- Never performs USB I/O, waits on a mutex, allocates memory, logs synchronously, or makes IPC round trips in a real-time callback.

### Configuration application

- Displays engine/device state and supported settings.
- Sends requests to the engine over a separate control channel.
- Does not open the device or compete for interface ownership.

## Shared-memory contract

The prototype ABI is versioned and fixed-width. It defines:
- 48 kHz as the first software test rate (not a hardware claim).
- Packed signed 24-bit little-endian sample bytes.
- Up to four capture channels (12 bytes per sample frame) and two playback channels (6 bytes per sample frame).
- A bounded 32,768-frame capture SPSC ring.
- A time-addressed playback ring keyed by Core Audio sample time.
- Monotonic counters and explicit underrun/overrun accounting.
- No pointer values in the shared ABI; offsets and capacities are validated before use.

The playback design follows the lesson from the Eleven Rack reference: AudioServerPlugIn WriteMix is time-addressed. An append-only playback FIFO is not an adequate contract for multi-client Core Audio scheduling. The engine must handle missing/late sample times deterministically.

The header is a software prototype only. Its atomics, layout, alignment and memory mapping still need platform-specific ABI review before two independent processes use it. It is not yet a production shared-memory implementation.

## Audio format and channel topology

MboxDIY is evidence for one stereo analog capture path and stereo playback at packed 24-bit/48 kHz. It does not establish four-channel capture. The target requirement remains four inputs (two analog plus two S/PDIF) and two outputs.

The preserved 646-byte configuration-descriptor parse gives a more concrete topology:

| Interface / alternate | Descriptor endpoints | Interpretation supported by current evidence |
|---|---|---|
| 2 alt 2/3 | 0x03 OUT isochronous, 296 bytes; 0x83 IN isochronous, 3 bytes | Two-channel PCM output path plus a small IN endpoint whose role remains unresolved |
| 3 alt 2/3 | 0x04 OUT isochronous, 296 bytes; 0x84 IN isochronous, 3 bytes | Additional OUT path plus small IN endpoint; default original-driver mode disables interface 3 |
| 3 alt 6 | 0x04 OUT isochronous, 192 bytes | Special output mode; legacy code associates alt 6 with AC-3, not normal PCM |
| 4 alt 2/3 | 0x85 IN isochronous, 296 bytes | Two-channel PCM capture descriptor |
| 5 alt 2/3 | 0x86 IN isochronous, 296 bytes | Second two-channel PCM capture descriptor |

The AudioStreaming Type-I PCM descriptors advertise two channels, three-byte subframes and 24-bit samples. Interfaces 4 and 5 therefore provide a strong descriptor-level explanation for the four physical capture channels (two analogue plus two S/PDIF) as two separate stereo capture streams. This is a topology inference from the descriptor plus the user-confirmed physical I/O; it is not yet proof of how the original driver labels/routes those channels or that both streams work concurrently on modern macOS.

The original driver's normal preference path enables interfaces 2, 4 and 5 while interface 3 is disabled; its stream table enumerates all four interfaces. MboxDIY uses only interface 4 for stereo capture and interface 2 for stereo playback, explaining its 2-in/2-out limit. The tiny IN endpoints 0x83 and 0x84 and their role (feedback/status/other) remain unresolved. The original engine also contains separate read/write and adaptive/asynchronous implementations, USB-frame scheduling and feedback state. A correct modern transport must resolve these before claiming full-duplex or external-clock support.

Therefore the ABI reserves four capture channels, but the device backend must publish only channels actually proven by descriptor/source correlation and later approved hardware evidence. No fake channels or duplicated analog data.

## USB topology and ownership

- Interface 6: vendor-specific, alternate setting 0, observed endpoints 0x81 interrupt IN, 0x02 bulk OUT, 0x82 bulk IN. Read-only descriptor evidence exists; protocol semantics and safe active use are not established.
- AudioStreaming interfaces: 2, 3, 4 and 5. The original Mac driver enumerates all four; MboxDIY uses interface 4 for stereo capture and interface 2 for stereo playback.
- Current macOS ownership evidence associates Apple's USB audio service with interfaces 1–5. The project must not seize or evict that owner.
- A separate process does not bypass IOKit ownership. If Apple's class driver owns the required interfaces, the proposed ordinary user-space USB engine may be blocked. This is an explicit go/no-go gate, not an implementation detail to work around.

## Milestones

1. **Software contract:** compile and test the shared-memory data structures with synthetic sample data; no device or Core Audio plug-in.
2. **Static protocol reconciliation:** map all four original streaming interfaces, alternate settings, endpoints, channel counts, format, feedback and sample-rate controls from the preserved descriptor and original driver dump. No live USB requests.
3. **macOS API prototype:** compile a standalone process skeleton and a separate HAL skeleton without installing/loading either; confirm supported API signatures and packaging.
4. **Ownership feasibility review:** document exactly which interfaces each component needs and the OS ownership boundary. No active open attempt without a separately approved test plan.
5. **Approved hardware bring-up:** only after explicit approval, with exact operations, risks, stop conditions and recovery plan stated in advance.
6. **Core Audio validation:** inspect published streams, then separately approved capture and playback tests. LUNA comes only after genuine duplex audio is proven.

## Explicit non-goals

No DriverKit/dext, kernel extension, SIP reduction, paid Developer membership requirement, `USBDeviceOpenSeize`, `USBInterfaceOpenSeize`, `usbaudiod` termination, USB reset/re-enumeration workaround, firmware flashing, or automatic hardware test.

## Evidence boundary

A passing unit test proves only the in-memory data contract. A successful compile proves only source/API compatibility. Neither proves device ownership, firmware readiness, USB transfer success, LED state, audio stream publication, S/PDIF lock or audible audio.
