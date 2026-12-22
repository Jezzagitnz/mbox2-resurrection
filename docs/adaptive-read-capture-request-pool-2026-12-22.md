# AdaptiveRead capture request ownership — 22 December 2026

## Why this piece was missing

The existing protocol core already had the packed-S24 capture-pair rings and the original-driver evidence that interfaces 4 and 5 use AdaptiveRead with two USB frames per frame list. It did not yet have the matching bounded request-lifetime model for asynchronous capture submissions and completions. Playback had a dedicated AsyncWrite request pool; capture did not.

## Added

`protocol/include/mbox2/adaptive_read_request_pool.h` adds a transport-independent, caller-sized request pool:

- Two full-speed USB frames per request, matching the decoded AdaptiveRead frame-list shape.
- Explicit FREE → COMPOSING → READY → SUBMITTED → COMPLETED/FAILED ownership.
- Caller-selected pool capacity. No original capture request count is invented.
- Per-frame expected sample-frame count and requested byte count.
- Per-frame actual byte counts and status retained independently of aggregate transfer status.
- Short packets and per-frame errors are recorded without silently advancing or compressing the sample timeline.
- Generation and request identifiers reject stale completions.
- Submitted buffers cannot be cancelled or recycled until completion has been processed.
- No locks, allocation, USB API, logging, waits, or HAL callbacks in the header.

The existing capture-ring ingestion path remains responsible for applying the explicit short-packet zero-fill policy and advancing each interface's producer timeline. The paired reader continues to consume the common sample-time range from interfaces 4 and 5.

## Tests

The C11 regression test covers 44.1 kHz alternating 264/270-byte packets, 48 kHz 288-byte packets, bounded in-flight admission, cancellation rules, short packets, per-frame errors, aggregate failure, release, and stale-generation rejection.

The pool does not choose queue depth, USB frame numbers, endpoint pipes, alternate settings, or when to submit requests. Those remain responsibilities of a later IOUSBHost adapter and a separately approved hardware validation pass.

No device was opened and no USB operation was performed.
