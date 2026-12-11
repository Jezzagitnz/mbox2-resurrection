# Legacy Mbox 2 audio transport — static analysis (11 December 2026)

## Scope and evidence

This note records read-only disassembly of the original Mavericks x86_64 driver:

`/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2`

Reference system: OS X Mavericks 10.9.5, build 13F1911. The work was static analysis only. No USB requests, hardware tests, repository code changes, or device-state changes were performed.

This documents the legacy kernel driver's audio-transfer design. Its kernel-only interfaces are evidence about the protocol and scheduling model, not APIs to copy directly into the modern user-space implementation.

## High-level transfer model

The original driver has separate asynchronous capture (`AsyncRead`) and playback (`AsyncWrite`) engines. Both prepare reusable transfer structures and submit isochronous frame lists against USB frame numbers. Completion handlers retire in-flight work and keep the queues supplied.

| Property | Capture / input | Playback / output |
|---|---:|---:|
| Reusable frame-list slots | 200 | 100 |
| USB frames per submission | 2 | 4 |
| Initial submissions queued by `Start` | 50 | 20 |
| Completion queue entries allocated | 200 | 100 |
| Isochronous frame structures requested | 400 | 400 |

These are legacy-driver scheduling parameters, not yet validated settings for the modern implementation.

### Frame-list descriptors

The read and write frame-list initialisers use 16-byte records. The visible fields include:

- a constant 32-bit marker, `0x6c6c6974` (little-endian bytes spell `till`);
- the packet length for that frame;
- a zero-initialised status field.

The marker's meaning has not been established and should not be assigned semantics without further tracing.

Capture submits two frames per list. Playback initialises four frames per list and uses feedback/timing state to calculate packet lengths. Playback packet sizes are therefore adaptive rather than simply copied from one fixed packet-size assumption.

Both submit paths obtain the current USB frame number, maintain a circular list index, track in-flight submissions, and advance their scheduled frame number by the number of frames submitted. Capture uses a 200-slot ring; playback uses a 100-slot ring. The completion paths update in-flight state and replenish submissions. Playback also checks completed frames when the audio buffer approaches its scheduling boundary.

## Capture allocation and startup

`AsyncRead::init` at `0x2e12`:

- invokes base asynchronous initialisation through a virtual call;
- allocates an `IOLock` and stores it at object offset `0x290`;
- invokes another virtual initialisation method with argument 1;
- sets its initial sample-rate tracking value to 48,000 Hz;
- clears several timing/state fields and marks the relevant initialisation flags.

The meanings of the two virtual slots have not yet been independently resolved.

`AsyncRead::FinalizeBuffers` at `0x3692`:

1. obtains the interface's maximum transfer size;
2. derives packet sizing from the frame size;
3. configures 200 frame-list slots, with two frames per list;
4. allocates the base transfer buffer and USB buffer;
5. requests 400 isochronous frame structures;
6. allocates 200 completion records and the sample buffer;
7. sets the object state to ready when allocation succeeds.

`AsyncRead::Start` at `0x2f42` initialises its counters and timing state, then primes the queue with 50 calls to the frame-list submit routine before marking the stream active.

## Playback allocation and startup

`AsyncWrite::FinalizeBuffers` at `0xe578`:

1. obtains the maximum transfer size and derives packet sizing;
2. configures 100 frame-list slots, with four frames per list;
3. prepares the output buffer references;
4. allocates the per-list USB buffer descriptors;
5. requests 400 isochronous frame structures;
6. allocates 100 completion records;
7. finalises the feedback object when one is present;
8. sets the object state to ready on success.

`AsyncWrite::Start` at `0xdbb8` clears the sample buffer, starts the feedback path when present, primes 20 playback submissions, and then marks the stream active.

### Playback USB descriptor allocation

`AsyncWrite::UsbBufferDescAllocate` at `0xe6e8` allocates an `IOBufferMemoryDescriptor` for the descriptor records using:

- allocation options value 3;
- 16 bytes per record;
- an alignment argument of `0x1000`;
- a record count supplied by the caller.

It obtains the mapped address, stores the descriptor object, mapped base address and count in the playback USB-buffer structure, then iterates over the records. Each record receives a mapped USB buffer descriptor for its corresponding region, and its transfer length is stored at record offset +8. If a required per-record descriptor cannot be obtained, the routine frees the descriptor allocation and returns an error.

The exact meaning of the allocation options, alignment requirement, and underlying virtual mapping calls should be confirmed against the matching Mavericks IOKit implementation before drawing conclusions about modern equivalents.

## Shared allocation routines identified

The symbol table identifies these common base routines:

- `BufferAllocate` — general buffer allocation;
- `UsbBufferAllocate` and `UsbBufferAllocateDesc` — USB buffer setup;
- `SampleBufferAllocate` — audio sample storage;
- `IsocFramesAllocate` — isochronous frame structures;
- `IsocCompletionsAllocate` — completion callback structures.

Capture's cleanup path frees its sample buffer, completion records, frame structures, USB buffer, and base buffer. Playback has corresponding buffer and descriptor cleanup routines.

## Implications for the modern user-space design

The durable architectural lessons are:

1. Prepare transfer memory and completion bookkeeping before starting the stream.
2. Use bounded reusable rings rather than allocating transfer structures in the real-time audio path.
3. Keep capture and playback scheduling distinct; their ring depths and frames-per-submission differ.
4. Treat playback feedback and packet-length calculation as part of the output transport, not as an optional fixed-packet detail.
5. Make completion handling responsible for retiring work and replenishing the transfer queue, with explicit in-flight accounting.
6. Keep sample conversion/audio buffering separate from USB submission and completion.

The legacy implementation uses kernel-specific `IOUSBLowLatencyIsocFrame`, `IOBufferMemoryDescriptor`, and related interfaces. Their presence does not establish that the same calls are available to an ordinary modern macOS user-space process. The implementation must use supported user-space USB facilities and preserve normal macOS device ownership; no seize/forced-capture fallback is part of the agreed design.

## Remaining questions

- Resolve the exact pipe/endpoint mapping used by each read, write, and feedback submission.
- Identify the underlying USB-interface virtual methods used for low-latency frame-list submission and establish the supported user-space equivalent.
- Trace feedback packet interpretation and the precise playback packet-size calculation.
- Confirm buffer ownership, mapping lifetime, completion threading, and error recovery before implementing the modern transfer engine.
- Reconcile the original driver's interface table (interfaces 2, 3, 4, and 5) with the current app's narrower audio-interface list before making any topology changes.

## Status

This is static reverse-engineering evidence only. It does not demonstrate working audio I/O on current macOS, successful device firmware initialisation, or compatibility with LUNA. The agreed development order remains: **handshake, then two-way audio, then confirmation**.
