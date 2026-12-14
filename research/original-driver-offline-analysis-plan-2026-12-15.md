# Original Mbox 2 Driver — Offline Binary Analysis Plan

**Date:** 15 December 2026  
**Reference system:** 2012 Mac mini, OS X Mavericks 10.9.5 (13F1911)  
**Target binary:** `/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2`  
**Status:** Preparation only; the executable is not currently attached to this analysis workspace.

## 1. Preserve and identify the reference binary

The previously inspected x86_64 executable was recorded as:

- Size: 434,424 bytes
- File date: 4 October 2014
- SHA-256: `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`
- Driver version: 10.3.9f4 / short version 10.3.9.12

When the file is acquired, calculate its SHA-256 and size before analysis. If they differ, retain the new binary as a separate version and do not assume the existing addresses or findings apply unchanged.

Keep the original bundle immutable. Perform disassembly and annotations against a working copy. No binary patching or execution is required.

## 2. Existing reverse-engineering baseline

The existing project notes already establish the following static facts:

- `initHardware()` configures USB configuration 1, rematches interfaces 0 and 6, performs `FirmwareHandshake(false)`, then calls `RayDevice::CreateAudioEngines()` on the successful path.
- The original driver's streaming-interface table contains four records for interface numbers 2, 3, 4 and 5.
- The separate alternate-setting table contains 12 records with a 28-byte stride, keyed by interface number and alternate-setting number.
- The interface-service factory maps selectors 3–6 to `AdaptiveRead`, `AdaptiveWrite`, `AsyncRead` and `AsyncWrite`.
- The engine has separate input and output transfer paths, low-latency isochronous frame-list submission, asynchronous completion handlers and USB-frame-clock-based stream start coordination.
- The explicit valid sample-rate table contains 44.1 kHz and 48 kHz.
- The driver constructs USB Audio Class-style endpoint sampling-frequency SET_CUR and GET_CUR requests.
- Existing analysis has not yet resolved the meaning of all stream-table fields, the selector call sites, the complete transfer API mapping, or the physical/USB capture-source routing.

These are static-analysis findings, not proof of runtime behaviour on modern macOS.

## 3. Highest-priority analysis tasks

### A. Decode the four stream-interface records

Known table locations in the recorded binary:

- `kStreamInterfaceE`: `0x1dab0`
- `kStreamInterfaceCount`: `0x1dae0`

The four 12-byte records currently recorded are:

| Interface | Raw 12-byte record |
|---:|---|
| 2 | `02 00 00 00 00 00 00 00 00 00 00 00` |
| 3 | `03 00 00 00 00 00 00 00 01 00 00 00` |
| 4 | `04 00 00 00 01 00 00 00 03 00 00 00` |
| 5 | `05 00 00 00 01 00 00 00 02 00 00 00` |

Trace every read of the remaining fields and identify their actual consumers before assigning meanings such as direction, channel count, stream index or transfer type.

This is particularly important because the current Mbox source has an inconsistency: the topology model assigns interfaces 2 and 3 to playback and 4 and 5 to capture, while the USB service's attempted-open list is `[2, 4, 5]`. Do not edit that list until the original table and descriptor evidence have been reconciled.

### B. Decode all 12 alternate-setting records

Known table and method:

- `kAltInfoE`: `0x1db30`
- `GetAlternateSettingInfo()`: `0x7dc4`
- Entry count: 12
- Entry stride and copied structure size: 28 bytes
- Lookup key: first two bytes (interface number, alternate-setting number)

Dump the complete table and trace each copied field to its consumers. Correlate each record with the raw USB configuration descriptors, including endpoint address, direction, transfer type, maximum packet size, interval, format and channel information where present.

### C. Resolve transfer-class selection and concrete USB calls

- Factory: `MaudioShDrRayUsbInterfaceService::CreateAudioInterface()` at `0x45b2`.
- Selector mapping: 3 = AdaptiveRead, 4 = AdaptiveWrite, 5 = AsyncRead, 6 = AsyncWrite.
- Trace every call site that supplies the selector.
- Resolve the concrete class selected for each interface and stream direction.
- Follow the underlying transfer virtual calls through the interface object's vtable and identify the actual low-latency isochronous submission/completion API mapping.
- Decode the feedback structures and determine which stream requires feedback and how it is consumed.

Do not infer the mapping from class names alone.

### D. Resolve input routing and capture capability

The physical Mbox 2 has two analogue input channels plus two S/PDIF channels. The Linux quirk exposes a two-channel capture stream, while the original driver creates four interface services.

Trace the original engine's input-interface selection, channel counts, buffer offsets, stream configuration and any source-selection controls. Determine whether the original driver exposes analogue and S/PDIF as separate selectable stereo modes, whether both are represented simultaneously, or whether another routing arrangement is used.

Keep physical connector capability distinct from the active USB stream topology. Treat the analogue pair as the primary capture path and S/PDIF as secondary.

### E. Reconstruct initialisation and clock/rate state machines

Trace the call sites and state transitions for:

- `FirmwareHandshake()` and the five `DigiHandshake::Do` stages (0–4).
- Configuration and interface rematching before audio-engine creation.
- The 44.1/48 kHz selection and reconfiguration paths.
- Endpoint SET_CUR / GET_CUR sampling-frequency requests.
- External clock detection, feedback and frame-list handling.
- Alternate-setting selection and coordinated stream start.

Keep the Linux 18-byte boot-status request separate from the Mavericks one-byte `C0/85` handshake until call-site evidence proves how they relate. Do not combine them into one guessed sequence.

## 4. Required analysis outputs

Produce the following as separate, reviewable research artifacts:

1. Binary identity record: file size, SHA-256, version metadata and architecture.
2. Annotated stream-interface and alternate-setting tables.
3. Interface-to-direction-to-transfer-class mapping, each row labelled with evidence/confidence.
4. Function/call graph for device startup, engine creation, stream configuration and transfer submission.
5. Capture-source routing explanation distinguishing physical channels from active USB transport.
6. Stage-by-stage handshake and clock/rate state-machine diagrams or tables.
7. A discrepancy list comparing original Mavericks, Linux quirk, captured descriptors and current Mbox source.

Every conclusion must cite the relevant function address, table offset, disassembly range or descriptor evidence. Preserve unresolved items as open questions rather than guessing.

## 5. Safety and project boundaries

- This is read-only binary analysis. Do not execute or patch the legacy kernel extension.
- Do not send vendor requests, change USB configuration or alternate settings, reset/re-enumerate the device, or start audio transfers as part of this analysis.
- The modern implementation remains ordinary user-space USB access only.
- No seize calls or seize fallback; if ordinary access is denied, stop.
- Keep SIP and normal Startup Security / Full Security enabled.
- DriverKit remains parked.
- Keep the Mbox 2 work separate from RAVUNA.
- Preserve all upstream and project licensing notices. Keep the proprietary reference binary private and out of public source releases.

## 6. Acquisition and storage

The original bundle can be copied from the Mavericks machine to a private archival location when the machine is available. The binary is small enough for ordinary Git object storage, but it is proprietary Avid/Digidesign software: do not place it in a public repository or public release. Prefer a private, access-restricted archive or a direct attachment to the analysis conversation. Keep the source bundle unchanged and record its hash before sharing it for analysis.
