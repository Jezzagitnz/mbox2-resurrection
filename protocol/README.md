# Transport-independent Mbox 2 protocol core

This small C++17 library records Mbox 2 protocol and backend-policy facts that can be tested without a connected Mbox 2 or a particular USB API.

It deliberately contains no USB transport, device discovery, interface claiming, device capture, audio I/O, or system configuration. The selected architecture keeps this protocol layer independent of the user-space control service and CoreAudio integration. DriverKit/dext is not an active implementation path or fallback.

## Currently represented

- The distinct one-byte Mavericks `FirmwareHandshake(false)` request shape and retry condition.
- The distinct 18-byte Linux/MboxDIY boot-status request and response-byte interpretation. The response parser requires the full 18-byte transfer and does not treat a short transfer as READY.
- The explicit 44.1 kHz and 48 kHz entries in the inspected Mavericks driver's valid-rate table.
- Packed signed 24-bit big-endian PCM encode/decode helpers. These preserve 24-bit integer samples and perform no float conversion, clipping or implicit wrapping.
- A no-dext native-CoreAudio backend gate. It accepts only a real CoreAudio profile with four input channels, two output channels, packed signed 24-bit samples and an available supported sample rate. It has no direct-USB or seize fallback.
- A bounded two-endpoint capture-pair synchronisation model. Interface 4 and interface 5 samples are joined only when their absolute sample-time keys match; missing, duplicate, stale, out-of-range and desynchronised samples are reported rather than silently combined or overwritten.
- A fail-closed engine lifecycle model. Startup becomes RUNNING only after backend readiness; stop completes only after transfer drain; FAULTED never restarts automatically.
- A packed-24-bit shared-memory ABI v2 and SPSC capture / time-addressed playback ring prototypes. Audio frames remain six or twelve bytes of packed 24-bit big-endian PCM; no 32-bit float conversion is part of this ABI.

The earlier `transport_abi.h`, `capture_ring.h` and `playback_ring.h` files are the prior float-based ABI prototype. They are retained for historical comparison and existing tests, but they are **not** the selected Mbox 2 hardware transport. The new packed-24-bit ABI is in `transport_abi_v2.h`, `capture_ring_24.h` and `playback_ring_24.h`.

The Mavericks and Linux request variants remain separate. They share request type/code and value but differ in index, response length and polling semantics. The Mavericks response byte `0x01` means retry; any other successful one-byte response merely ends that legacy loop and is not independently proven READY. The Linux status response byte `0x01` means loading and `0x02` means READY. No sequence between the two protocols is assumed.

The backend gate is a policy model, not a claim that Apple's native driver currently exposes working Mbox streams. It is expected to return a blocked/waiting decision until a read-only CoreAudio inventory proves the exact profile. The capture synchroniser is a deterministic reference model, not yet a real-time packet scheduler or USB callback implementation. The packed-24-bit rings are ABI/algorithm prototypes, not connected to a HAL or USB engine.

## Build and test

From the repository root:

```sh
cmake -S protocol -B build/protocol
cmake --build build/protocol
ctest --test-dir build/protocol --output-on-failure
```

The tests are hardware-independent and use only the C/C++ standard libraries.
