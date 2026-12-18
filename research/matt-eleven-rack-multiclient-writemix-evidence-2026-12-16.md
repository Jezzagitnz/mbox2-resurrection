# Matt Eleven Rack multi-client WriteMix evidence — Mbox adaptation

**Research date:** 16 December 2026  
**Upstream:** Matt-Housley/eleven-rack-driver, main  
**Purpose:** validate the Core Audio output-callback pattern relevant to the Mbox AudioServerPlugIn playback ring.

## Executive finding

Matt's repository contains direct runtime evidence that Core Audio calls WriteMix in interleaved per-client sample-time ranges. His diagnostics found that, when a second client attaches, the client IDs alternate and the output sample-time sequence is no longer a simple FIFO. The FIFO implementation was the source of the multi-client playback fault. His subsequent time-addressed ring writes each callback at mOutputTime.mSampleTime and his 1.0.2 change log records clean multi-client playback testing.

This resolves the key Mbox design question: **the playback transport must use absolute Core Audio sample time, not callback-arrival order.** The Mbox playback ring already follows that model and now has a regression test simulating interleaved client time ranges.

It does not prove that callbacks can never overlap on separate threads. Matt's recorded diagnostics show interleaved calls, not a formal API guarantee of single-threaded execution. The Mbox ring's one serialized writer precondition therefore remains until the target HAL callback behaviour is verified. No mutex or blocking lock belongs in DoIOOperation.

## 1. Runtime evidence from Matt

Upstream commit 3716f13d11c93a6b36de127ebd0a16e90eb4e417 is titled "CONFIRMED: multi-client uses per-client interleaved WriteMix (FIFO is the bug)". Its commit message records:
- one client: approximately 500 WriteMix calls/second, 100% sequential sample times, one client ID;
- after a second client attaches: calls interleave between client IDs approximately 100 times/second;
- sample times jump, with gaps and nonsequential ordering;
- the old FIFO append model therefore misplaces frames.

That is experimental evidence from Matt's actual Eleven Rack/Core Audio setup, not a generic assumption drawn from the API name.

## 2. The implemented upstream correction

Commit 91ef6e307a437a1f540ebcf0160508130bbd57bd introduced the canonical time-addressed playback ring. The current upstream source confirms:
- plugin WriteMix uses inIOCycleInfo->mOutputTime.mSampleTime as the absolute start position;
- each callback overwrites the corresponding sample-time positions in a fixed-size ring, including wrap-split writes;
- the furthest written sample time is published as outWriteMax;
- the engine consumes at an independent play head trailing the write head, and outputs silence beyond the written range;
- capture remains a separate SPSC FIFO because the multi-client problem concerns playback WriteMix.

The current source files reviewed:
- ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp, SHA 0a7390a4b992daef791360bc39873d434f607077
- ElevenRackBridge/ERAudioRing.h, SHA bf17b457e909b97fe6c88044aca4f0841b6411e2

Commit f2f9c65054c30352bb5d27366caafb385ca6feca records later 1.0.2 multi-client edge-case fixes and reports clean mixing with Music plus multiple browser videos, working 8-channel recording, clean silence on pause and no false dropout warnings.

## 3. Stale upstream analysis document

The current docs/PLAYBACK_DROPOUT_ANALYSIS.md still says the root cause is confirmed but the fix is not implemented. That statement is stale relative to the later commits above: the time-addressed ring landed in August 2026, and the later 1.0.2 commit records successful multi-client testing. Use the current plugin/ring source and commit history as the authoritative implementation evidence, not that document's old status banner.

## 4. Mbox implementation consequences

The Mbox branch already has:
- absolute-sample-time playback slots;
- exact timestamps stored per slot to reject stale modulo-slot collisions;
- atomic slot publication for the engine reader;
- a single externally serialized writer requirement;
- a 250,000-frame writer/reader stress test.

A new deterministic test in protocol/tests/playback_ring_tests.cpp now simulates two clients' callbacks arriving in interleaved, non-monotonic sample-time order, with a repeated write to an already-published timestamp. It verifies that frames remain at their absolute positions and that a replacement affects only the exact timestamp.

This is a host-independent ring test. It does not claim that the HAL plug-in is implemented or that Core Audio callback threading has been measured on the Mbox target.

## 5. What must not be copied from Matt

The open upstream PR #3 is a useful reference for isochronous request draining and transient-error recovery, but its recovery strategy includes USBDeviceOpenSeize fallback and USB device re-enumeration/reset. The Mbox 2 implementation must not adopt either behaviour under the user's explicit constraints. The Mbox path remains ordinary user-space ownership only, no seizure, no forced reset, and no service eviction.

## Sources

- Matt diagnostic commit: https://github.com/Matt-Housley/eleven-rack-driver/commit/3716f13d11c93a6b36de127eb0d16e90eb4e417
- Matt time-addressed ring commit: https://github.com/Matt-Housley/eleven-rack-driver/commit/91ef6e307a437a1f540ebcf0160508130bbd57bd
- Matt multi-client verification commit: https://github.com/Matt-Housley/eleven-rack-driver/commit/f2f9c65054c30352bb5d27366caafb385ca6feca
- Current plugin source: https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp
- Current ring source: https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/ERAudioRing.h
- Upstream recovery PR #3: https://github.com/Matt-Housley/eleven-rack-driver/pull/3

**Status:** strong reference evidence for the time-addressed playback model. The Mbox test is added; CI and Apple Silicon HAL validation remain pending. No Mbox hardware or USB state was touched.
