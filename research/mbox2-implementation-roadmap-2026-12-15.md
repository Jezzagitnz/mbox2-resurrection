# Mbox 2 User-Space Driver — Implementation Roadmap

**Status:** Working plan  
**Updated:** 2026-12-15  
**Development mode:** GitHub-first until the development Mac is available

## Project objective

Deliver a working Mbox 2 user-space USB engine and Core Audio HAL integration on modern macOS, retaining normal macOS security and the existing Mbox application/UI.

## Non-negotiable constraints

- SIP enabled and normal Startup Security / Full Security retained.
- Ordinary USB device/interface opens only.
- No seize calls or seize fallback.
- No forced capture of interfaces owned by Apple's services.
- No DriverKit or kernel-extension path unless explicitly reopened by the project owner.
- No device reset/re-enumeration in the initial implementation.
- No hardware-changing transfer without explicit review and approval.
- Existing Mbox UI retained; UI does not independently own USB.
- Mbox 2 work remains separate from RAVUNA.

## Milestones

### M1 — Safe device initialisation and LED response

**Already completed groundwork:** ordinary USB discovery, descriptor reading, identification of interface 6, and Mbox visibility in Audio MIDI Setup. These are not future milestones.

**Remaining work:**
- Consolidate exact firmware state machine from Linux and original-driver evidence.
- Reconcile audio/MIDI interface mapping.
- Establish ordinary access feasibility for required interfaces.
- Implement reviewed Mbox-specific initialisation.
- Confirm expected Mbox LED response.

**Completion:** correct, safe initialisation with expected LED response, without seize or security changes.

### M2 — Genuine two-way USB audio

- Confirm ordinary access to audio interfaces 2 and 4.
- Implement full-speed asynchronous playback and synchronous capture transfer scheduling.
- Confirm packed 24-bit wire byte order.
- Convert between packed 24-bit USB samples and float32 engine buffers.
- Implement capture/playback request pools and lifecycle.
- Measure underruns, overruns and transfer errors.

**Completion:** real, stable capture and playback through USB in both directions.

### M3 — Shared-memory audio transport and Core Audio HAL

- Adapt Matt's shared-memory ring design to the verified Mbox channel topology. Hardware capture capability is four channels: two analogue inputs (each supporting Mic XLR, TS instrument or TRS line) plus two S/PDIF channels over one coaxial RCA connector. The Linux quirk exposes a two-channel capture stream, so establish whether the USB stream selects the analogue pair or S/PDIF pair, or whether another mode exists, before fixing the HAL's advertised capture layout. Treat S/PDIF as a secondary input feature.
- Preserve time-addressed playback.
- Implement safe ring lifecycle outside real-time callbacks.
- Adapt AudioServerPlugIn device, stream, property and timing model.
- Publish real Mbox channels and supported sample rates.

**Completion:** Mbox appears in Core Audio with the verified channel layout and stable two-way audio.

### M4 — Existing UI integration

- Retain current Mbox UI, branding, diagnostics and future controls.
- Add engine supervisor and defined control/status interface.
- Ensure one owner for USB device and interface operations.
- Avoid broad process termination.

**Completion:** existing app starts, monitors and controls the new engine without duplicating USB ownership.

### M5 — DAW validation

Only after M2 and M3 are complete:
- Validate ordinary playback and recording.
- Validate simultaneous playback and recording.
- Validate multiple Core Audio clients.
- Validate LUNA.

## Critical feasibility gate

The most important unresolved technical risk is whether ordinary user-space access to Mbox audio interfaces 2 and 4 is possible while macOS's existing audio service may own interfaces 1–5.

This must be established before significant streaming/HAL implementation. If ordinary access is denied, stop and reassess. Never seize or force capture.

## GitHub-first work while Mac is unavailable

Permitted work:
- consolidate research and source references;
- review Matt's repository and PRs;
- refine the interface/protocol specification;
- map existing Mbox code to Matt's architecture;
- prepare code changes that do not claim hardware validation;
- maintain an explicit list of unverified assumptions.

Not possible without the Mac/device:
- confirm Xcode/macOS build success;
- confirm ordinary USB interface opens;
- observe LED response;
- validate actual isochronous transfer behaviour;
- prove two-way audio or LUNA operation.

Every untested change must be labelled as unbuilt/unverified.

## First session when the Mac returns

1. Confirm repository, branch and working-tree status.
2. Preserve all local commits and modified research files.
3. Fetch remote branches and compare local and remote histories before merging.
4. Do not reset, force-push or overwrite the local worktree.
5. Review the consolidated specification against existing descriptor captures.
6. Inspect the current USB service/bridge and reconcile interface numbers.
7. Establish ordinary access feasibility without seize.
8. Only then begin the engine integration.

## Definition of done for this roadmap

The project is not complete merely because:
- the device enumerates;
- it appears in Audio MIDI Setup;
- a process opens interface 6;
- the HAL device is visible without active audio;
- code compiles.

The meaningful outcomes are correct initialisation, genuine two-way USB audio, genuine Core Audio channels, and DAW validation.
