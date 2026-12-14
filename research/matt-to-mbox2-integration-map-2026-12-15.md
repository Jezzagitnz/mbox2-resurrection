# Matt Housley Eleven Rack → Mbox 2 Integration Map

**Status:** Architecture and source-review plan  
**Updated:** 2026-12-15  
**Reference:** [Matt Housley's eleven-rack-driver](https://github.com/Matt-Housley/eleven-rack-driver)  
**Licence:** MIT (retain original notices wherever code is copied or substantially adapted)

## 1. Purpose

Use Matt's project as the architectural and implementation-pattern foundation for the Mbox 2 user-space driver. Do not transplant its Eleven Rack hardware protocol or assume its code is directly compatible with the Mbox.

The agreed Mbox architecture is:

1. Existing Mbox application/UI, retained.
2. Engine supervisor, integrated with that UI.
3. Mbox-specific user-space USB engine.
4. Shared-memory float32 audio transport.
5. Mbox-specific Core Audio HAL plugin.

The engine owns USB and device protocol. The HAL plugin publishes the Core Audio device and streams. The existing UI supervises and controls the engine through a defined control interface; it must not become a second USB owner.

## 2. Source mapping

| Matt source | Reusable design/pattern | Mbox work |
|---|---|---|
| `ElevenRackBridge/erengine.c` | Engine lifecycle, USB discovery structure, transfer coordination | Rewrite device identity, protocol, interface selection, rate control and all hardware-specific logic |
| `ElevenRackBridge/erstream.c` | Focused asynchronous isochronous transfer example | Use as study/reference only; remove seize and Eleven Rack assumptions |
| `ElevenRackBridge/ERAudioRing.h` | Shared-memory ring layout and lock-free transport concepts | Mbox-specific namespace; hardware has 4 capture channels (2 analogue + 2 S/PDIF) and 2 playback channels; Linux quirk exposes stereo capture, so determine source selection/routing before defining the USB-facing capture layout |
| `ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp` | AudioServerPlugIn object/property/stream model | Adapt channel layout, rates, timing and ring connection |
| `ElevenRackApp/EngineController.swift` | Engine process supervision and control | Integrate into existing Mbox application |
| `ElevenRackApp/RingReader.swift` | Ring reader and status observation | Adapt to Mbox-specific ring |
| `docs/PLAYBACK_DROPOUT_ANALYSIS.md` | Playback timing and multi-client analysis | Preserve time-addressed playback model; validate Mbox implementation |

Source paths are from Matt's repository and may change as that project evolves. Re-review the exact revision before copying code.

## 3. Mbox-specific replacements

The Eleven Rack hardware implementation must be replaced, not renamed.

| Area | Mbox target |
|---|---|
| USB identity | VID `0x0dba`, PID `0x3000` |
| Audio playback interface | 2, endpoint `0x03`, alt 2 (pending descriptor reconciliation) |
| Audio capture interface | 4, endpoint `0x85`, alt 2 (pending descriptor reconciliation) |
| MIDI | Interface 6; keep separate from audio engine |
| Physical I/O capability | 4 capture channels (2 analogue + 2 S/PDIF over one RCA) / 2 outputs; USB exposure/routing still to be established |
| Initial sample-rate target | 48 kHz |
| Additional sample rate | 44.1 kHz requires reconciliation |
| USB speed | Full-speed, 1 ms frame scheduling |
| USB sample format | Packed 24-bit; wire byte order must be confirmed |
| HAL/shared-ring format | Float32 host-side audio |
| USB protocol | Mbox-specific firmware and stream protocol |

## 4. Timing and transfer management

Matt's transfer-pool, in-flight tracking, callback re-arming, orderly drain and recovery concepts are useful. His high-speed scheduling is not.

The Mbox engine must use full-speed USB timing and actual Mbox endpoint descriptors. In particular:
- Do not copy 125 μs high-speed microframe arithmetic.
- Derive packet sizes and service intervals from Mbox descriptors.
- Account for asynchronous playback and synchronous capture as indicated by the Mbox-specific Linux quirk.
- Keep sufficient requests in flight without unbounded queueing.
- Track each request's lifecycle and completion status.
- Drain outstanding requests before stopping or changing stream state.
- Handle isolated bad packets/frames without corrupting ring timing.
- Expose counters for underrun, overrun, failed transfers and recovery.

PR #3 in Matt's repository is a reference for error recovery only. It is not known to be hardware-tested and includes paths that are excluded from the Mbox design.

## 5. Shared-memory and HAL design

Use float32 audio across the engine/HAL boundary, converting to/from the Mbox's packed 24-bit wire format at the USB boundary. Hardware capture capability is four channels: two analogue inputs (each supports Mic XLR, TS instrument or TRS line) plus two S/PDIF channels on one coaxial RCA connector. Treat analogue capture as the primary input path and S/PDIF as a secondary/optional source path, consistent with its limited role in the product. Do not assume the Linux stereo capture stream transports all four hardware channels simultaneously: establish whether the two-channel stream selects analogue or S/PDIF, or whether another mode exists.

| Direction | Producer | Consumer | Initial confirmed channel count |
|---|---|---|---:|
| Capture | Mbox USB engine | HAL/Core Audio | 4 physical channels; Linux quirk exposes 2 at a time/unknown source routing |
| Playback | HAL/Core Audio | Mbox USB engine | 2 |

Preserve the time-addressed playback approach from Matt's work. Do not regress to a simple FIFO-only playback model without a demonstrated reason; Matt's playback dropout analysis identifies multi-client timing problems associated with FIFO assumptions.

The real-time HAL I/O callback must not perform blocking shared-memory creation, mapping or logging. Ring attachment and lifecycle work should occur outside the time-critical callback, with a safe non-blocking handoff.

## 6. Existing Mbox code to preserve and adapt

The current Mbox project already contains Mbox-specific groundwork:
- `Mbox2USBService.swift`
- `Mbox2USBPluginBridge.m`
- `Mbox2AudioBufferPool.swift`
- `Mbox2AudioStreamLifecycle.swift`
- `Mbox2AudioStreamTopology.swift`
- existing SwiftUI application and diagnostics.

These are not a complete streaming engine or HAL plugin. They should be reviewed and selectively ported/adapted, not discarded wholesale.

Known discrepancy to reconcile: the service's audio interface list was `[2,4,5]`, while the topology assigned playback to 2/3 and capture to 4/5. Independent Linux evidence points instead to interfaces 2 and 4 for audio. Reconcile against captured descriptors and original-driver evidence before changing source.

## 7. Explicit exclusions

Do not import or implement:
- `USBDeviceOpenSeize()` or `USBInterfaceOpenSeize()`, even as fallback;
- forced USB interface capture;
- device reset/re-enumeration recovery in the initial engine;
- Eleven Rack vendor requests, firmware protocol, endpoint maps or clock controls;
- high-speed microframe scheduling;
- broad process-kill cleanup that could terminate unrelated processes.

The engine must use ordinary USB open calls. If macOS denies access because another service owns an interface, stop and report the conflict. Do not bypass it.

## 8. Licensing and attribution

Matt's repository is MIT-licensed. Preserve the complete MIT copyright and permission notice in any copy or substantial adaptation, and identify adapted files and modifications.

The Mbox project has its own GPL-3.0-only code licence and CC BY 4.0 documentation licence. Keep third-party material clearly identified; do not imply that Matt authored Mbox-specific research or that his repository endorses this project. Confirm the intended file-level licensing treatment before importing code.

See [Matt's repository](https://github.com/Matt-Housley/eleven-rack-driver) and its [LICENSE](https://github.com/Matt-Housley/eleven-rack-driver/blob/main/LICENSE).

## 9. First implementation boundary

Do not start with audio streaming or HAL code. First:
1. Reconcile the Mbox USB interface and endpoint specification.
2. Inspect the existing Mbox USB service and bridge.
3. Establish ordinary access feasibility for audio interfaces 2 and 4.
4. Create the Mbox engine target and lifecycle skeleton.
5. Review the Mbox firmware state machine before any state-changing transfer.

This order prevents building the engine around incorrect interface assumptions or an access model that macOS will not permit.
