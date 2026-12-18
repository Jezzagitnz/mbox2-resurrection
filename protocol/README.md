# Transport-independent Mbox 2 protocol core

This small C++17 library records Mbox 2 protocol and backend-policy facts that can be tested without a connected Mbox 2 or a particular USB API.

It deliberately contains no USB transport, device discovery, interface claiming, device capture, audio I/O, or system configuration. The selected architecture keeps this protocol layer independent of the user-space control service and CoreAudio integration. DriverKit/dext is not an active implementation path or fallback.

## Currently represented

- The one-byte Mavericks firmware-handshake request shape and retry condition.
- The distinct 18-byte Linux boot-status request and response-byte interpretation.
- The explicit 44.1 kHz and 48 kHz entries in the inspected Mavericks driver's valid-rate table.
- Packed signed 24-bit big-endian PCM encode/decode helpers. These preserve 24-bit integer samples and perform no float conversion, clipping or implicit wrapping.
- A no-dext native-CoreAudio backend gate. It accepts only a real CoreAudio profile with four input channels, two output channels, packed signed 24-bit samples and an available supported sample rate. It has no direct-USB or seize fallback.
- A bounded two-endpoint capture-pair synchronisation model. Interface 4 and interface 5 samples are joined only when their absolute sample-time keys match; missing, duplicate, stale, out-of-range and desynchronised samples are reported rather than silently combined or overwritten.
- A fail-closed engine lifecycle model. Startup becomes RUNNING only after backend readiness; stop completes only after transfer drain; FAULTED never restarts automatically.

The Mavericks and Linux request variants remain separate. They share request type/code but differ in value, index, response length and polling behaviour. Their relationship has not been established, so this library does not combine them or invent an order between them.

The Boolean passed to the Mavericks request builder is intentionally named only `flag`; its higher-level meaning is not assigned here. Likewise, the rate table does not claim that every rate is available in every bit-depth, clock or stream mode.

The backend gate is a policy model, not a claim that Apple's native driver currently exposes working Mbox streams. It is expected to return a blocked/waiting decision until a read-only CoreAudio inventory proves the exact profile. The capture synchroniser is a deterministic reference model, not yet a real-time packet scheduler or USB callback implementation.

## Build and test

From the repository root:

```sh
cmake -S protocol -B build/protocol
cmake --build build/protocol
ctest --test-dir build/protocol --output-on-failure
```

The tests are hardware-independent and use only the C/C++ standard libraries.
