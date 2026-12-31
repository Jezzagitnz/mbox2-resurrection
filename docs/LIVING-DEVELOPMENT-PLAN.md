# Mbox 2 — Living Development Plan and Session Handover

**Status date:** 26 December 2026 (NZ time)  
**Purpose:** This is the shared coordination document for the ChatGPT conversation and the MacBook Work/Codex session. Keep it current as implementation, research and test evidence changes.

> **Rule:** This document is the single shared work queue and handover record. Read it before starting a substantial task; update it in the same work session when decisions, evidence, status or next actions change. Do not create parallel competing plans.

## How both sessions should use this document

1. At the start of a session, read this file and inspect the linked implementation PRs and their current CI state. Do not assume the status below is still current.
2. Before coding, check the relevant branch, commits, open PRs and existing tests. Avoid duplicating work already present in another branch or PR.
3. Work on implementation in the appropriate implementation branch/PR. Do not put driver code into this coordination PR.
4. Update this file when a task changes state, a test provides new evidence, a decision changes, or a new blocker appears. Include commit/PR/run links and the exact evidence.
5. Use the status definitions below. A compile-only result is not proof of runtime behaviour. A hosted test is not a hardware test.
6. Record the next concrete action and its acceptance criteria before handing work to the other session.
7. If both sessions edit this file, fetch the latest branch before editing and resolve any conflict by preserving both sessions' evidence and decisions.

### Status definitions

- **GREEN** — acceptance criteria met with recorded, reproducible evidence at the required layer.
- **ORANGE** — viable and actively investigated, but acceptance criteria are not yet met or target-machine/hardware evidence is missing.
- **RED** — failing, blocked, or known not to meet the required outcome.
- **PARKED** — deliberately deferred or excluded by project-owner constraints. Do not silently reactivate.

Never turn a task green because code exists, it compiles, a simulated test passes, or a device merely appears in Audio MIDI Setup.

## Project goal

Deliver a functional modern macOS driver for the **standard Digidesign Mbox 2** on Apple Silicon, with genuine playback and capture through CoreAudio. The target audio topology is **4 input channels and 2 output channels**. Capture must preserve genuine **24-bit audio**; 16-bit-only capture is not an acceptable final result.

The physical Mbox already appears in Audio MIDI Setup. The established symptom is **zero published audio channels / no valid streams**, not failure to discover the device.

## Non-negotiable constraints and decisions

- Keep this project entirely separate from RAVUNA. Do not reuse its name, namespace, branding, bundle IDs, repositories or architecture.
- Target standard Mbox 2 only: VID 0x0dba, PID 0x3000, bcdDevice 312 / firmware 1.38.
- Preferred direction: ordinary user-space USB process, shared-memory audio transport and CoreAudio integration. Keep USB work out of realtime HAL callbacks.
- No SIP disabling; no forced USB seize/takeover; no forced termination or bootout of Apple services; no privileged helper; no kernel extension; no DriverKit/dext in the main plan. DriverKit is excluded unless the project owner explicitly reopens it after ordinary-access and firmware alternatives are exhausted.
- No paid Developer ID route is assumed for the main plan.
- No firmware writes, EEPROM writes, bootloader operations, USB reset, speculative vendor requests or risky hardware operations without explicit project-owner authorisation.
- Firmware 1.43 is not a solution to the current ownership/stream-publication problem and is ruled out.
- Custom firmware remains a small, static feasibility investigation only; no writes or flashing.
- MboxDIY and Line 6 are reference material, not mandatory implementation dependencies. Reuse useful findings without forcing their architecture onto this project.
- Before any Mbox operation that requires the device connected, the user-facing instruction must prominently say **PLUG IN THE MBOX 2 BEFORE CONTINUING**, and identify whether the action is read-only or opens an interface / changes USB state / sends a request.
- Keep the companion app's diagnostics available in development DMGs. Diagnostics are essential until a working driver is established; they may be removed from a later stable 1.x release only after the driver is working.

## Current status snapshot

This is the last verified snapshot. Recheck live GitHub status at the beginning of each session.

| Workstream | Status | Evidence / remaining gate |
|---|---|---|
| USB discovery and descriptor baseline | GREEN | Physical device discovery and complete 646-byte configuration descriptor are established. Do not repeat basic enumeration/descriptor work. |
| Zero-channel diagnosis | GREEN for diagnosis | Physical device is visible but has zero published channels / no valid streams. This is the established symptom, not a solved driver. |
| S24_3BE / float32 conversion and offline PCM validation | GREEN for offline validation | Reconciled validation branch includes exhaustive signed 24-bit conversion coverage and the hosted protocol suite passed 31/31. No hardware audio proven. |
| Ring buffers, cadence, bridge and synthetic buffering | GREEN for offline tests | Hosted tests pass; production scheduling, clocking, underrun/overrun and device integration still need proof. |
| Same-user XPC memory-entry prototype | GREEN for prototype | Hosted macOS test verified launchd activation, memory-entry transfer, service mapping, shared write visibility and client reply. Does not prove coreaudiod access or production lifecycle. |
| POSIX shm ABI-v2 cross-UID process test | GREEN for process-level proof only | PR #58 hosted test created the region as the normal user and reopened it as `_coreaudiod`, exchanging four-channel capture and stereo playback. It is not sandboxed and currently uses mode 0666; security and actual plug-in attach remain open. |
| AudioServerPlugIn IPC in the real CoreAudio host | ORANGE | POSIX shm is now the preferred no-privileged-helper candidate: PR #58 has a cross-UID process-level ABI-v2 pass, but not an actual AudioServerPlugIn sandbox attach. Mach memory-entry/XPC remains a validated prototype; its named-service bootstrap path is constrained. |
| Physical USB streaming-interface ownership (interfaces 2/4/5) | ORANGE — PRIMARY BLOCKER | Ordinary access/ownership path remains unresolved. Do not treat interface 6 access or a device-level open as proof that streaming interfaces can be opened. |
| Physical CoreAudio stream publication | ORANGE — PRIMARY BLOCKER | Must discover why the already-visible physical device has no valid streams/formats/channel configuration. Read-only CoreAudio inventory is the next evidence step when the MacBook is available. |
| Actual USB isochronous transport | ORANGE | Transport primitives exist, but do not bypass interface ownership and do not yet demonstrate stable live capture/playback. Cancellation/unplug teardown remains conservative and incomplete. |
| AudioServerPlugIn production integration | RED / NOT IMPLEMENTED | No installable production AudioServerPlugIn driver is yet established. The shared-memory/HAL work is prototype/foundation only. |
| Companion-app development DMG | GREEN for development packaging | Xcode 27.1 / macOS 27.0.1 Apple Silicon build succeeded; strict signature verification passed; DMG uploaded as artifact `mbox2-control-local-app-macos`. This is a companion app only, not an audio driver. |
| End-to-end Mbox playback and capture | RED / NOT DEMONSTRATED | No successful live audio round-trip has been demonstrated. |
| Custom firmware feasibility | ORANGE / SECONDARY | Static feasibility only. No firmware writes or flashing. |
| Line 6 / MboxDIY reference research | GREEN as reference review | Useful architectural/diagnostic findings recorded; not proof that those drivers solve Mbox ownership. |

## Active implementation PRs and evidence

- **PR #56 — consolidated driver/app/USB/shared-memory foundation:** https://github.com/Jezzagitnz/mbox2-resurrection/pull/56  
  Last checked 26 Dec NZ afternoon: open draft; head `6851ecd9854cf4c858170c4ccde16c996f332c19`. The cooperative ordinary-open action now reports interfaces 2, 4 and 5 independently. The app source type-checks, and the Apple Silicon development DMG build/signature/artifact upload passed in run `51897676783`. The XPC test remains a prototype milestone, not coreaudiod integration.
- **PR #57 — original offline PCM validation source:** https://github.com/Jezzagitnz/mbox2-resurrection/pull/57  
  Last checked 26 Dec: open draft; head `243a219717eb1a84e3f10c0e62763776ba2ac7a1`. Retain as historical source/reference. Do not close or merge it as part of routine reconciliation without project-owner approval.
- **PR #58 — PCM validation reconciled with latest XPC integration:** https://github.com/Jezzagitnz/mbox2-resurrection/pull/58  
  Last checked 26 Dec: open draft; head `af64c29025303b8dbd3305be40b4f9711c1e844d`. Its hosted Protocol core tests passed **31/31**. It is still a draft and must not be merged without explicit approval.
- **This coordination PR — #59:** https://github.com/Jezzagitnz/mbox2-resurrection/pull/59. Keep it open as the durable shared work plan. Do not merge it while it is serving as the active handover surface.

### Recent verified test details

- Same-user Mach memory-entry XPC prototype: `reply_received=yes`, `reply_error=no`, `service_map_result=0`, `generation_match=yes`, `shared_write_visible=yes`, `result=PASS`.
- Reconciled protocol suite: **100% tests passed, 31/31**, total test time 0.45 s in the recorded hosted run.
- These are hosted tests. No Mbox hardware was accessed for these results.

### App build workflow — recovered

Workflow: `.github/workflows/mbox2-control-app-build.yml`  
Successful run: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51897676783

The earlier zero-job runs were caused by a malformed YAML block: the README here-document body and terminator were not indented within the `run: |` scalar. This has been fixed. The corrected workflow ran on `xcode-27-arm64` / macOS 27.0.1 with Xcode 27.1; `xcodebuild -list`, full Debug build, strict deep signature verification, DMG creation and artifact upload all passed. Bundle ID: `org.mbox2control.app`. Artifact `mbox2-control-local-app-macos` (ID `17892033724`, 14-day retention) contains `mBox2-Control-0.1-build-235.dmg` and the app bundle. This proves companion-app packaging only, not audio-driver installation or streaming.

## Ordered work queue

### P0 — resolve the physical stream-publication / ownership blocker

1. **Run the app's read-only CoreAudio inventory on the target MacBook when available.**
   - Record physical AudioDeviceID, UID/model UID, transport, alive/running state, stream IDs, direction, stream format and channel configuration.
   - Determine whether CoreAudio publishes zero stream objects or publishes streams with unusable formats/configuration.
   - Prepared command: `bash tools/run-mbox2-preflight-inventory.sh` from the PR #56 repository root. It compiles and runs the existing read-only USB ownership and CoreAudio inventories, saving a timestamped evidence folder under `~/Documents/Mbox2/hardware-evidence/`.
   - Acceptance: run it on the target MacBook with the Mbox connected, then retain the complete USB ownership and CoreAudio reports. No USB state change in this stage.
2. **Continue ordinary-access ownership investigation for interfaces 2/4/5.**
   - Distinguish device-level open, interface open, interface claim, alternate-setting selection and pipe creation.
   - Compare ordinary open behaviour and IORegistry ownership evidence without seizing or forcibly stopping Apple's service.
   - Use existing evidence first; do not repeat completed basic inventory.
   - Acceptance: a reproducible ordinary-access path that obtains the required streaming interface(s), or a clear, evidence-backed finding that the constrained path is unavailable on the tested macOS version.
3. **Reconcile startup/firmware readiness evidence.**
   - Keep the Mavericks one-byte handshake (0xC0/0x85, value 1, index 1, length 1) distinct from the Linux 18-byte boot-status request (same request pair, index 0, length 18).
   - Static review first. Do not send new vendor requests without explicit approval.
   - Acceptance: a source-backed startup sequence and safe, bounded test proposal.
4. **Compare other non-class-compliant USB audio devices and Apple class-driver behaviour.**
   - Focus on how macOS exposes streams, ownership, matching and AudioControl/AudioStreaming descriptor acceptance.
   - Do not drift into generic research; every finding must answer a concrete Mbox 2 question.

### P1 — make the transport/HAL foundation production-capable

5. Validate the preferred POSIX shm ABI-v2 path in an actual AudioServerPlugIn loaded by the real Core Audio host. The cross-UID process test is already green; next prove the host sandbox can open/map an engine-created region, test a restrictive per-user ACL alternative to world-writable mode 0666, and implement safe discovery, generation, object identity, restart and stale-owner recovery. Keep Mach XPC as a prototype/reference unless the named-service bootstrap gate is solved.
6. Integrate the existing ring bridge with a clearly defined producer/consumer lifecycle, clock model, sample-time progression and non-realtime wakeup strategy.
7. Complete isochronous transport stop/cancel/unplug teardown only where Apple API guarantees support it. Do not free interface/session/transaction memory while callbacks may still be outstanding.
8. Add a real AudioServerPlugIn target only when its USB ownership and macOS matching strategy is technically viable within project constraints. Do not present a virtual 2-in/2-out device as a working Mbox until actual USB capture/playback is connected.
9. Preserve 4-in/2-out topology and prove 24-bit capture end to end. Keep S/PDIF/MIDI lower priority than stable analog capture/playback, but do not silently reduce the required capture bit depth.

### P2 — companion app and release engineering

10. **COMPLETE:** fixed the app-build workflow's YAML heredoc indentation and produced a verified Apple Silicon development DMG (run `51897676783`; see above).
11. Keep the complete diagnostics UI and code in development builds, with read-only checks clearly separated from state-changing tests.
12. Ensure the DMG readme states that the package is a companion app only unless/until it genuinely includes a functional driver installer.
13. Add a release checklist that verifies app signature, bundle contents, diagnostic coverage, architecture and actual driver installation/streaming separately.

### P3 — constrained fallback / reference work

14. Continue only small static custom-firmware feasibility work; no flashing, EEPROM writes or risky requests.
15. Keep Line 6 and MboxDIY as reference implementations/findings. Do not copy seizure, privileged, DriverKit or incompatible USB ownership mechanisms.

## Hardware test boundary

**Last verified coordination update: no Mbox hardware was accessed in the hosted CI runs listed above.**

Before a hardware session:
- Say **PLUG IN THE MBOX 2 BEFORE CONTINUING**.
- State exactly what will be read or changed.
- Prefer read-only CoreAudio/IORegistry inspection first.
- Separate ordinary open/close from interface claim, alternate-setting changes, USB reset and vendor requests.
- Save raw output and a concise interpretation in the repository under an appropriately dated research/session-record path.
- Do not ask the user to repeat tests already captured in the repository.

## Session handover — 26 December 2026

**Completed in the latest ChatGPT GitHub pass**
- Reconciled the offline PCM validation files from PR #57 onto the latest XPC integration lineage, retaining both parent histories.
- Opened PR #58; its hosted protocol test suite passed 31/31.
- Confirmed the XPC memory-entry prototype remains green on the consolidated branch.
- Identified the companion-app workflow failure as a zero-job run; root cause remains unknown.
- Created this living coordination plan so both sessions share one current queue and handover record.

**Next session should do, in order**
1. Read this file and recheck PR #56, #58 and their latest workflow runs.
2. Investigate the app-build zero-job failure from Actions metadata; do not guess its cause.
3. Continue P0 physical CoreAudio stream-publication and ordinary interface ownership research, avoiding duplicated descriptor/discovery work.
4. When the MacBook is available, run the read-only CoreAudio inventory before any USB state-changing test.
5. Update this file with exact commits, CI evidence, decisions and the next handover.

**Do not merge PR #56, #57, #58 or this coordination PR without explicit project-owner approval.**


## Additional review — 26 December 2026, afternoon (NZ)

### Live repository recheck
- PRs #56, #57, #58 and #59 remain open drafts and mergeable. No PR was merged or closed.
- PR #56 remains at head `7b84d1abb06c8e82f4f370c3773d2da4bed8ccc9`; its latest commit only changes `tools/test-mach-memory-entry-xpc.sh` (23 additions, 3 deletions). The XPC workflow run on that commit succeeded; the app workflow run failed.
- The app workflow run `51873691017` is completed/failure, event `push`, head `7b84d1a`, check-suite ID `140213300464`; its jobs endpoint returns an empty array and its artifacts endpoint reports zero artifacts. The run's timing endpoint contains no billable job time.
- The app workflow definition at that commit contains one job, `build-macos-app`, with `runs-on: xcode-27`. Its push trigger is restricted to the integration branch and paths under `Mbox2Control/**`, `Mbox2Control.xcodeproj/**`, or the workflow file itself. The triggering commit's GitHub commit record lists only `tools/test-mach-memory-entry-xpc.sh` as changed.
- This is an unexplained mismatch between the push event/run and the workflow's declared path filters, followed by a zero-job failure. It is not evidence of an Xcode compile error. The runner label is present in the job definition, but zero jobs means runner availability has not been tested by an actual queued job. Do not change the runner label without evidence.
- No DMG artifact was produced. The app-build blocker remains RED / UNVERIFIED.

### CoreAudio inventory review
- Reviewed `tools/mbox2-coreaudio-readonly-inventory.cpp`, its README and `research/coreaudio-stream-publication-diagnostic-semantics-2026-12-25.md` on the integration branch.
- The standalone inventory already queries the key layers needed to classify the zero-channel symptom: device UID/model UID, transport, nominal and available rates, alive/running state, owned stream objects filtered by `kAudioStreamClassID`, stream IDs by global/input/output scope, stream configuration buffers/channel counts, stream owner/direction/terminal/starting channel, active state, current physical/virtual formats, available formats, and hog PID.
- The diagnostic is explicitly read-only: CoreAudio property getters only; no IOProc start, device setting changes, USB open, or USB request. Its README already gives the build/run commands and interpretation cases.
- Therefore do not create another overlapping inventory tool or repeat basic descriptor discovery. The remaining P0 action is to run this existing diagnostic on the target MacBook with the physical Mbox connected, save the complete output, and compare the physical device against MboxDIY only if it is already installed.
- No Mbox hardware was accessed in this review.

### Next actions from this pass
1. Resolve the app workflow event/zero-job anomaly from GitHub's check-suite or workflow-run diagnostics. Confirm whether the run was created for a path-filtered push, whether a workflow-level validation failure occurred, and whether the custom `xcode-27` label exists in the repository's actual runner configuration. Do not infer runner availability from the label alone.
2. If GitHub's API surface cannot expose the missing check-suite annotations or runner configuration, record that as the exact evidence gap and use a controlled workflow_dispatch or a minimal test workflow only when the repository has an authorised dispatch mechanism. Do not rewrite the build workflow speculatively.
3. When the MacBook is available, use the existing read-only CoreAudio inventory before any USB ownership experiment. This is a no-USB-state-change diagnostic.
4. Continue the ordinary-access ownership investigation from existing IORegistry/interface evidence; do not repeat completed device enumeration and do not use forced takeover, daemon bootout, SIP reduction or privileged paths.


### Apple IOUSBHost API boundary review — 26 December 2026

Official Apple documentation clarifies two important points relevant to P0:

- `IOUSBHostObject.initWithIOService(...)` establishes exclusive ownership of the selected `IOUSBHostDevice` or `IOUSBHostInterface` service. Apple says initialisation fails if that kernel service is already open for exclusive access. This matches the observed ordinary-open ownership barrier; it is not a shared-open API. Source: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler%3A
- `IOUSBHostDevice.configureWithValue:matchInterfaces:error:` sends a configuration selection and uses `matchInterfaces` to decide whether the new interfaces are registered for matching. With `NO`, interface matching is skipped. Source: https://developer.apple.com/documentation/iousbhost/iousbhostdevice/configurewithvalue%3Amatchinterfaces%3Aerror%3A
- Apple's USBDriverKit `IOUSBHostDevice::SetConfiguration` documentation states that selecting a configuration terminates all previously configured child interfaces and sends a USB `SET_CONFIGURATION` request; `matchInterfaces=false` skips matching. Source: https://developer.apple.com/documentation/usbdriverkit/iousbhostdevice/setconfiguration

**Interpretation / plan adjustment:** the existing `performNoMatchConfigurationHandoff()` diagnostic is not a passive or ordinary-access workaround. It performs a state-changing configuration request, terminates the current child-interface services, and deliberately suppresses automatic matching for the replacement interfaces. Although it does not set the explicit `deviceCapture` or `deviceSeize` option, it is still a disruptive ownership-handoff experiment and can interrupt Apple's USB-audio service. Keep it separate from the primary cooperative ordinary-open investigation. Do not run it as part of routine diagnostics or without a separately approved hardware test plan that includes a reliable restore path.

The cooperative ordinary-open probe remains the non-seize path worth investigating first: it uses options=0, observes `kIOMessageServiceIsAttemptingOpen` / `kIOMessageServiceWasClosed`, and retries only once after a close notification. It must not be described as a bypass unless a reproducible successful open of interfaces 2/4/5 is actually observed.

This API review was documentation/source review only. No Mbox was connected or accessed, no USB request was sent, and no configuration was changed.


### Dynamic USB arbitration protocol review — 26 December 2026

Reviewed Apple's archived *User-Mode USB Device Arbitration* documentation alongside current XNU `IOService::open` implementation and the existing cooperative-open diagnostic.

- XNU's `IOService::open` broadcasts `kIOMessageServiceIsAttemptingOpen` to interested clients before it enters open arbitration. The notification is advisory; it does not grant access or override an exclusive owner. Source: https://github.com/apple-oss-distributions/xnu/blob/main/iokit/Kernel/IOService.cpp
- Apple's documented dynamic arbitration model describes the intended cooperation explicitly: the existing owner must register for general-interest notifications, receive an ordinary-open request, decide to release the device/interface, close it, and then the requester observes `kIOMessageServiceWasClosed` and retries. Source: https://leopard-adc.pepas.com/documentation/DeviceDrivers/Conceptual/ClassicUSBDeviceArb.html
- The archived document's example owner (Classic) releases only after its own activity timer says no I/O has occurred recently. This is a cooperative policy implemented by that owner, not a general macOS rule that every driver must yield.
- The same document warns each client to ignore notifications caused by its own open/close operations to avoid self-arbitration loops. Our probe's observation is bounded and does not retry after a successful open; retain this safeguard if the probe is extended.

**Assessment:** the cooperative-open path is technically valid only if the current owner voluntarily participates in this notification protocol. There is no documented mechanism by which our ordinary open can force `usbaudiod` to release an interface. The current diagnostic correctly tests for evidence of participation, but a timeout/no-`WasClosed` result means no cooperative release was observed in that test window; it does not establish that the protocol is impossible for every owner or macOS version.

**Next evidence needed:** run the existing bounded diagnostic against interfaces 2, 4 and 5 on the MacBook and retain the exact per-interface open result, IOReturn, AttemptingOpen/WasClosed observations, and any seize-option observation. Compare those observations with the already-recorded usbaudiod ownership state. Do not add polling loops, seizure, daemon termination, or configuration changes as substitutes.

This is source/documentation review only. No hardware was accessed.


### Prepared MacBook hardware test — 26 December 2026

A focused, bounded test package is now present on the PR #56 implementation branch (integration/consolidated-driver-2026-12-25), latest commit `66e9f6a4aa107fa7773f6db91c9ed43202b2d8c8`:

- `tools/run-mbox2-preflight-inventory.sh` builds and runs the existing read-only IORegistry ownership inventory and CoreAudio stream inventory. It records host/macOS/source metadata, interface-owner observations for 2/4/5/6, CoreAudio stream/channel/format data, and SHA-256 hashes in a timestamped folder under `~/Documents/Mbox2/hardware-evidence/`.
- `docs/MBOX2-HARDWARE-TEST-RUN-SHEET.md` gives the exact two-stage test sequence, safety boundary, expected outcomes, and evidence to return.
- The existing app action `Diagnostics → Cooperative ordinary-open request` is already implemented in the same PR #56 source. It attempts ordinary IOUSBHostInterface opens (options=0) on interfaces 2, 4, then 5; on failure it waits for WasClosed and retries at most once only when that notification arrives. It stops at the first interface that remains unavailable. It does not seize, change configuration/alternate settings, create pipes, send transfers, reset the device, or stop `usbaudiod`.

**Run sequence:** first run `bash tools/run-mbox2-preflight-inventory.sh` from the repository root; inspect/save both inventory outputs; then run the cooperative-open action once in a companion-app build containing the current PR #56 code and save the full per-interface messages. The test run sheet begins with the required **PLUG IN THE MBOX 2 BEFORE CONTINUING** instruction.

**Build caveat:** the companion-app build workflow is still RED / UNVERIFIED because the previously investigated Actions run failed with zero jobs. The source action exists, but a fresh packaged app containing it has not yet been verified. Use a locally built app from the current PR #56 branch if available; do not assume an older installed app contains this diagnostic. The read-only shell preflight can be run independently of the app.

**Hardware status:** this preparation changed repository files only. No Mbox hardware was accessed, no USB operation was attempted, and no app build or MacBook test was run in this pass.


### Cooperative-open test refinement and app build recovery — 26 December 2026

The cooperative ordinary-open action was refined on PR #56 implementation branch. It now records a result for each of interfaces **2, 4 and 5 independently**, rather than stopping at the first unavailable interface. A failure to enumerate or observe one interface is recorded against that interface and does not prevent the other two from being assessed. The per-interface operation remains bounded: ordinary IOUSBHostInterface open with options=0, one retry only after WasClosed, destroy any successful handle, and no seize, configuration/alternate-setting change, pipe creation, transfer, reset, or Apple service action.

- Implementation commit: `9b3717e0205fef24069ea81ac74c83d84be0b64b`.
- Run-sheet correction: commit `5eacc9c90f4b6be3ec37090a6c0e746d824c1f23`.
- Xcode 27 source validation at the implementation commit passed: Swift parse, service/device-model typecheck with bridging header, isochronous transport typecheck, USB frame scheduler regression tests, and stream-topology regression tests. Exact hosted log confirms the changed `Mbox2USBService.swift` passed parse and typecheck.
- The first zero-job app workflow runs were caused by malformed YAML indentation around the README here-document in the workflow's `run: |` block. This was confirmed by inspection: the heredoc body and terminator were at column zero, ending the YAML block before the remaining shell commands. The workflow has been corrected at commit `d10422667c9a89b9cb566e6fe76df41149d5f3ef`. This is not evidence of an unavailable Xcode runner.
- Corrected app workflow run `51897676783` is now executing on the configured Xcode 27 runner. Job `build-macos-app` has completed checkout and `xcodebuild -list`; full app build, signature verification and DMG artifact upload are pending at time of this update.

**Hardware status:** no Mbox hardware was accessed. The test refinement and CI work are repository/hosted-build only. The MacBook hardware test remains pending.


### Companion app build recovered and DMG published — 26 December 2026

The malformed heredoc indentation in `.github/workflows/mbox2-control-app-build.yml` is fixed. The dedicated app workflow now creates a real job and completed successfully:

- Run: `51897676783` — [Build mBox 2 Control app](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51897676783).
- Commit: `d10422667c9a89b9cb566e6fe76df41149d5f3ef`.
- Runner: `xcode-27-arm64`, macOS 27.0.1, Xcode 27.1.
- `xcodebuild -list`: passed.
- Full Debug app build: **BUILD SUCCEEDED**.
- Strict deep code-signature verification: passed; bundle identifier `org.mbox2control.app`.
- DMG creation and artifact upload: passed.
- Artifact: `mbox2-control-local-app-macos`, ID `17892033724`, 2,671,689 bytes, 14-day retention. ZIP contains `mBox2-Control-0.1-build-235.dmg` and the app bundle.

The run sheet now links directly to this successful run and identifies the artifact to download. This is an ad-hoc signed Apple Silicon companion app, not a driver installer; it does not itself publish audio streams or enable audio I/O.

The separate hardware-readiness candidate build also passed on PR #56 merge commit `f0287216ebbd89cf0da6ff86b93b6aacfeb1d3b0`: read-only USB ownership inventory, device-open probe, CoreAudio inventory, backend gate, offline sample-rate encoding tests, and IOUSBHost isochronous API compile check all built/passed. Its `--build-only` mode did not access hardware.

**Current test readiness:** the MacBook can use the newly built app for the cooperative ordinary-open test. First run the read-only preflight script, then run the app diagnostic once and capture all three interface results. Hardware test still pending.

**Hardware status:** no physical Mbox was connected or accessed during these hosted builds. No USB operation or hardware test was performed.


## Current verified handover — 26 December 2026, NZ afternoon

**Implementation branch:** PR #56, head `6851ecd9854cf4c858170c4ccde16c996f332c19`.  
**Coordination branch:** this PR #59, head will advance with this update.  
**App build:** green for companion-app packaging. Successful run `51897676783` created the current Apple Silicon development DMG and uploaded artifact `mbox2-control-local-app-macos`. Download it from the [Actions run](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51897676783).  
**Test preparation:** run sheet `docs/MBOX2-HARDWARE-TEST-RUN-SHEET.md` is updated with the artifact link. The first-stage script `tools/run-mbox2-preflight-inventory.sh` uses the existing read-only IORegistry and CoreAudio inventories. Their compile paths passed the hosted hardware-readiness build-only job.  
**Cooperative ownership probe:** now tests interfaces 2, 4 and 5 independently; a failure on one no longer suppresses evidence from the others. The test still uses options=0, a single retry only after WasClosed, and no configuration/alternate-setting changes, pipe creation, transfer, reset or daemon action. The revised Swift source passed Xcode 27 parse/typecheck and existing scheduler/topology tests.

### Next actions

1. When the MacBook is available, run the read-only preflight script and save the complete output.
2. Download the successful DMG artifact from run `51897676783`, install/run the companion app, and perform the cooperative ordinary-open diagnostic once. Return all three interface results and exact notification/IOReturn details.
3. Analyse the physical CoreAudio inventory and per-interface ownership snapshot together; decide whether ordinary cooperative ownership is viable on this macOS version.
4. Continue the XPC/coreaudiod security and lifetime investigation in parallel, but do not promote the shared-memory prototype to production until real CoreAudio-process access and restart/recovery are proven.
5. Keep end-to-end audio, production AudioServerPlugIn and physical stream publication orange/red until actual hardware evidence exists.

**Hardware status:** no Mbox hardware was accessed in this pass. All results above are hosted builds or source changes. No USB open, request, reset or device setting change was performed.


### XPC bootstrap/listener constraint — 26 December 2026

A new static API review is recorded in `research/xpc-audioserverplugin-mach-service-listener-boundary-2026-12-26.md` on PR #56.

- Apple QA1811's `AudioServerPlugIn_MachServices` key is a plug-in sandbox allowlist for named services it accesses; it is not documented as registering a new named service in the host's bootstrap namespace.
- Apple says a named XPC Mach service must already exist in a bootstrap accessible to the caller and be advertised in a launchd plist.
- Apple says `XPC_CONNECTION_MACH_SERVICE_LISTENER` may only be used for services in the current process's launchd plist; it cannot dynamically add a service to the bootstrap namespace.
- `XPC_CONNECTION_MACH_SERVICE_PRIVILEGED` selects a LaunchDaemon service in `/Library/LaunchDaemons`, which would require the privileged installation path explicitly excluded by this project.

**Decision:** do not pursue a reverse-listener implementation inside the plug-in as a namespace workaround. The per-user LaunchAgent remains the only current admissible named-service candidate, but must be tested from the actual AudioServerPlugIn host process. The host may be a separate Core Audio Driver Service helper rather than `coreaudiod`; record the real executable, parent, effective UID and bootstrap context. If it cannot resolve the LaunchAgent service, stop this XPC path under the current constraints rather than introducing a LaunchDaemon.

No Mbox hardware or USB operation is involved in this static review.


Latest PR #56 head update: `6851ecd9854cf4c858170c4ccde16c996f332c19` adds the static XPC listener/bootstrap boundary research note. No product code or hardware behaviour changed in that commit.


PR #56 run-sheet refinement: the test instructions now include safe download/mount/launch steps for the ad-hoc app artifact and explicitly say not to change Gatekeeper or system security if macOS blocks launch. Latest PR #56 head: `6851ecd9854cf4c858170c4ccde16c996f332c19`.


The hardware run sheet now also pins the current PR #56 implementation head and tells the MacBook operator to check local Git status before updating, without discarding any Work/Codex changes. Latest PR #56 head: `6851ecd9854cf4c858170c4ccde16c996f332c19`.


### POSIX shared-memory IPC evidence from PR #58 — 26 December 2026

The parallel PCM/integration branch `integration/pcm24-reconciled-2026-12-26` (PR #58, current observed head `af64c29025303b8dbd3305be40b4f9711c1e844d`) now contains a stronger no-privileged-helper IPC candidate than the named XPC path:

- Its hosted run `51880195775` passed the ABI-v2 POSIX shm exchange. The creator ran as the normal CI user, created the shared region, and the receiver reopened/mapped it after switching to UID `_coreaudiod`. The receiver read the four-channel capture ring and wrote stereo playback; the engine observed the playback write. Exact log: `hal_plugin_uid=_coreaudiod`, `hal_plugin_reopen=yes`, `hal_plugin_read_capture=yes`, `engine_read_playback=yes`, `result=PASS`.
- This proves cross-UID POSIX shm access and ABI-v2 ring exchange at process level. It does **not** run inside the actual CoreAudio Driver Service sandbox or load an AudioServerPlugIn.
- The test uses mode `0666`; this is world-readable/writable and is not an acceptable security conclusion by itself. APM44 Bridge and Line 6 provide real-world HAL/POSIX-shm precedents, but APM44 also documents the local IPC security tradeoff.
- I added a focused ACL probe to PR #58: `tools/posix-shm-acl-cross-uid-probe.c` and `tools/test-posix-shm-acl-cross-uid.sh`. It creates a mode-0600 POSIX shm object as the normal user, attempts to grant only the `_coreaudiod` user an extended ACL, then tests reopen/map/write as that account. Its Xcode 27 CI job is queued in run `51898417559`. The result will determine whether a more restrictive per-user permission model is available on this OS.
- Production direction is now **POSIX shm as the preferred candidate**, subject to actual plug-in sandbox proof and a safe permission/discovery design. The Mach memory-entry/XPC prototype remains useful technical evidence but is no longer the assumed production IPC path. No LaunchDaemon, privileged helper, DriverKit, kernel extension or SIP change is permitted.
- PR #58 currently reports mergeable=true. The last direct API read showed its base ref as `integration/consolidated-driver-2026-12-25` at `7b84d1a`, while PR #56 is now at `6851ecd`; verify branch alignment before any merge. Do not merge either PR without explicit project-owner approval.

No Mbox hardware was accessed for the POSIX test or ACL probe preparation.


ACL permission probe status: run `51898417559` is queued with both the existing same-user XPC test and the new `posix-shm-acl-cross-uid` job on `xcode-27-arm64`. It will report whether a normal user can grant `_coreaudiod` access to a mode-0600 POSIX shm object using a named-user ACL. No MacBook or Mbox hardware is involved.


### Actual AudioServerPlugIn-host shared-memory test preparation — 26 December 2026

PR #58 now contains a focused test plan: `research/coreaudio-host-posix-shm-probe-plan-2026-12-26.md` (created in commit `63b62deccb503a6d0674b60bdebbd578e7386633`, then linked from the IPC research note in commit `451ce20b992ef0ced4270e338f24d99de8c10ed4`). It specifies and now implements a test-only standard-C AudioServerPlugIn based on Apple's minimal NullAudio sample. The first smoke-test harness opens/maps a uniquely named normal-user-created POSIX shm record in the plug-in's non-realtime initialization path, validates magic/version/size/generation, writes a marker and records host PID/effective UID. A bundle destructor closes/unmaps, but this first smoke test does not yet observe a detach marker; explicit teardown verification remains a follow-up. It intentionally uses mode 0666 only to isolate host sandbox access from the separate ACL/security question; it is not production-safe. A follow-up phase must exercise the full ABI-v2 region and production validator, and verify teardown with an observable detach marker. The test must run on an ephemeral hosted macOS runner, identify the actual host process/UID, and must not install anything on the user's MacBook or touch Mbox USB.

This is now the next implementation gate after the queued ACL test. Merely compiling the plug-in or repeating a process-level `_coreaudiod` UID test is insufficient; the test must load the bundle through the real Core Audio host. Apple's standard-C sample is an appropriate baseline; do not use the DriverKit sample or add a dext.

Hosted workflow: `coreaudio-host-posix-shm-attach` and `posix-shm-acl-cross-uid` are now jobs in PR #58's IPC workflow. Run `51898417559` had its ACL job cancelled by later rapid pushes before it started; the next consolidated run `51902937498` has both jobs queued, with the same-user XPC/ABI-v2 job already passing. Workflow concurrency was changed to preserve queued host/ACL tests instead of cancelling them on every new commit. No ACL or actual-host result is claimed yet. POSIX shm remains the preferred candidate, not production-validated. No Mbox hardware was accessed.


PR #58 implementation update: a disposable actual-host smoke-test harness has been added under `tools/coreaudio-host-probe/` (Apple NullAudio sample source with its MIT license and upstream attribution, a tiny engine-side shm creator/verifier, test-only bundle Info.plist, and install/reload/cleanup script). The workflow now builds and ad-hoc signs this test-only `.driver`, creates a per-run mode-0666 shared-memory record as the normal CI user, installs the bundle only on the ephemeral `xcode-27-arm64` runner, restarts Core Audio there, and checks for a generation-matched marker written by the plug-in. The probe records the actual host PID and effective UID. It does not touch USB or the Mbox and is never packaged in the companion app. This is a host-open/mmap smoke test, not full ABI-v2 integration or a production security test. CI has not completed yet.


### Live CI refresh — 26 December 2026, evening (NZ)

- PR #58 implementation head under test: `0ebe4bdf455180904ae0b367cedd10e938efb94f`.
- Protocol core workflow run `51903083368`: completed successfully.
- Companion app build run `51903083393`: completed successfully on `xcode-27-arm64`; build, strict signature verification and artifact upload all passed. Artifact `mbox2-control-local-app-macos`, ID `17894781646`, SHA-256 `7175cd3e6e6f648a5d7eeefc831869d5d2ca265d44673e46f7dbecfe307900aa`, expires 9 January 2027. This is a companion-app build, not a driver.
- Actual CoreAudio-host/ACL workflow run `51903083410`: status `pending`; latest jobs endpoint currently returns 0 job records. No host-attach or ACL result is available yet. Do not count this as a pass or failure until GitHub assigns and completes the jobs.
- The host smoke-test implementation is present in PR #58. It uses a disposable test-only NullAudio-derived AudioServerPlugIn, a per-run mode-0666 POSIX shm smoke-test record, and a marker written during plug-in initialization. It is deliberately not the full ABI-v2 region, not a production ACL design, and does not yet assert an observable detach marker.
- Next CI gate: obtain actual runner execution for `coreaudio-host-posix-shm-attach` and `posix-shm-acl-cross-uid`. If the host test fails, inspect whether the plug-in loaded before interpreting shm errors; distinguish bundle/factory/host-loading failure from `shm_open` or `mmap` denial. If it passes, extend to full ABI-v2 validation and observable teardown.
- No Mbox hardware was accessed. These results are hosted CI and repository inspection only.


### CoreAudio host probe source review correction — 26 December 2026, evening (NZ)

Static review found that the vendored NullAudio sample still declared its upstream bundle identifier `com.apple.audio.NullAudio`, while the test bundle's Info.plist correctly declares `org.mbox2.hostprobe.ci`. The mismatch could make the sample's bundle-resource lookup fail (including its device-icon property). Corrected the internal constant to match the test bundle in PR #58 commit `058c3154dfaa6b30fe2f90ade196c091c7103673`, and recorded the correction in the probe plan. This is a source-level correctness fix only; it does not establish that the host loads the plug-in or that POSIX shm access succeeds.

The push should trigger a fresh PR workflow run for the corrected head. Recheck the run and wait for actual job assignment before interpreting any result. The prior host/ACL run remained pending with no job records at the last poll. No Mbox hardware was accessed.


### Corrected-head workflow scheduling — 26 December 2026, evening (NZ)

- The first workflow run after the bundle-identity correction (`51904168318`) was cancelled when a second commit landed on the same PR branch before its pending workflow had started. This is consistent with GitHub concurrency allowing only one pending run per group; `cancel-in-progress: false` does not preserve multiple pending runs. Avoid stacking rapid commits on PR #58 while its runner is queued.
- The latest consolidated PR #58 head is the probe-plan documentation correction commit `9ccd7d905fd8c22ffbe0b370df9d6ba035efe062`. Its workflow run `51904183421` is pending; the jobs endpoint currently returns no job records, so the CoreAudio-host and ACL jobs have not started.
- On the same head, protocol core run `51904183440` has built and passed its test step; the job is still finalising. Companion app build run `51904183443` is executing on `xcode-27-arm64` and has passed checkout, toolchain reporting and read-only CoreAudio/sandbox inspection; project target listing is in progress. No new app artifact should be claimed until upload completes.
- Next: leave PR #58 implementation branch untouched until run `51904183421` gets its runner and completes; poll the host/ACL jobs and inspect logs before making further commits. The corrected NullAudio bundle identity is included in the PR head under test.
- No Mbox hardware was accessed.


### Latest polling update — 26 December 2026, evening (NZ)

- Corrected-head protocol core run `51904183440` is now fully completed with conclusion **success**; Build and Run tests both completed successfully.
- Companion app run `51904183443` remains in progress on `xcode-27-arm64`; the build step is active. The previous app artifact from run `51903083393` remains the latest completed artifact until this run finishes signature verification and upload.
- CoreAudio-host/ACL run `51904183421` remains pending with an empty jobs list. The host/ACL tests have not started; do not infer a failure or pass from the queue delay.
- PR #58 is intentionally being left unchanged while that workflow is pending, to avoid replacing its single pending concurrency slot with another commit.
- No Mbox hardware was accessed.


### Companion release documentation — 26 December 2026

- Started P2 items 12–13 in [draft PR #60](https://github.com/Jezzagitnz/mbox2-resurrection/pull/60), based on the current PR #56 branch. It adds a companion-app release checklist, an evidence record and suggested DMG readme text.
- The checklist separates package evidence from driver installation and live streaming acceptance. It remains a template until a package is checked against it.
- No hardware was accessed and no implementation branch was changed in this pass.
- Next action is to review the checklist against the next development artifact and record the actual package evidence. Keep PR #59 open as the shared handover surface.
- A device-only hourly check named “Mbox 2 GitHub work check” was scheduled to watch for meaningful GitHub changes and eligible offline work.

### Companion app and Core Audio status recheck

- PR #58 head `9ccd7d905fd8c22ffbe0b370df9d6ba035efe062` completed [app build 51904183443](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51904183443). The build, signature verification and artifact upload steps succeeded. Its unexpired `mbox2-control-local-app-macos` artifact is ID `17895315825`.
- PR #56 head `6851ecd9854cf4c858170c4ccde16c996f332c19` also has a successful [app build 51898158280](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51898158280), artifact ID `17892469817`. The two heads have different app source in `Mbox2Control/Services/Mbox2USBService.swift`. The PR #56 change `9b3717e` is not in the PR #58 app source. A newer artifact timestamp alone does not establish that the app includes every PR #56 change.
- The companion app, read-only Core Audio inventory and offline HAL bridge are separate from a production AudioServerPlugIn. The host probe in PR #58 is test-only. No live Mbox playback/capture or production plug-in has been demonstrated.
- [Protocol run 51904183440](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51904183440) completed successfully. The Core Audio host/IPC run `51904183421` still returned no job records at this check. Its result remains unverified.
- [Draft PR #60](https://github.com/Jezzagitnz/mbox2-resurrection/pull/60) provides the companion release checklist. Use the source SHA and artifact identity when selecting a build, and keep package evidence distinct from driver acceptance.

No hardware was accessed in this recheck. The next app packaging step is to establish a single reconciled source head and verify its own build artifact before describing it as the latest complete companion app.

The standalone Swift audio buffer-pool, stream-lifecycle and topology tests and the C HAL audio bridge test were compiled and passed locally on arm64 from PR #58 head `9ccd7d9`. These are offline model/bridge checks and do not validate a loaded production AudioServerPlugIn.


### Companion app artifact and static probe audit — 26 December 2026, evening (NZ)

- Corrected-head companion app workflow `51904183443` completed successfully. Build, strict signature/bundle verification and artifact upload all passed. Artifact `mbox2-control-local-app-macos`, ID `17895315825`, SHA-256 `e1618961f40fdee30cfb63ce3de536368290ecb36c446969a8719f172418540a`, expires 9 January 2027. Download via Actions run: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51904183443. This is the companion app only, not a driver.
- Corrected-head protocol core workflow `51904183440` remains fully green (Build + Run tests success).
- Re-polled CoreAudio-host/ACL workflow `51904183421`: still pending and jobs endpoint returns no jobs. This is a queue/no-assignment state, not a test result. Keep PR #58 unchanged until the runner starts to avoid replacing the pending concurrency slot.
- Static source audit confirms the test AudioServerPlugIn Info.plist factory/type UUIDs and internal bundle ID now agree with the compiled sample. The disposable host probe still uses a mode-0666 test record, checks a generation-bound marker, and records actual host PID/effective UID. It is not a production security design and does not test the full ABI-v2 layout or observable detach.
- Next work: obtain actual host/ACL runner execution; if queued for an extended period, inspect workflow-level concurrency/runner queue and consider separating the host/ACL tests into an independent workflow without adding another competing roadmap. Once executed, inspect logs before drawing conclusions. If host attach passes, extend harness to full ABI-v2 validator and an observable detach/unmap marker; if it fails, establish whether plugin loading succeeded before diagnosing sandbox permissions.
- No Mbox hardware was accessed.


### Queue root-cause clarification — 26 December 2026, evening (NZ)

- The no-jobs state on newer run `51904183421` is explained by an older PR workflow, `51902937498`, which already has a completed `same-user-memory-entry-handoff` job (success) but still has both `coreaudio-host-posix-shm-attach` and `posix-shm-acl-cross-uid` jobs queued. Those queued jobs hold the workflow's concurrency group for this PR ref; subsequent runs `51903083410` and `51904183421` are pending behind it. This is not a test failure and not evidence the tests have run.
- Keep the oldest run's queued host/ACL jobs alive; do not cancel it just to force newer runs. The same-user/XPC/ABI-v2 job already passed in run `51902937498`; the missing evidence is specifically actual CoreAudio-host attachment and mode-0600 ACL access.
- Companion app run `51904183443` has now completed successfully and uploaded artifact ID `17895315825` (SHA-256 `e1618961f40fdee30cfb63ce3de536368290ecb36c446969a8719f172418540a`).
- Next: poll jobs `160470405246` (CoreAudio host) and `160470405326` (ACL) on run `51902937498`; when either starts, capture full logs and record exact outcome. Once the older workflow completes, the latest corrected-head run can proceed if needed.


### Work-session queue refresh — 26 December 2026, evening (NZ)

**Completed in this pass**

- Reconciled the cooperative USB-open diagnostic in PR #58 with the more defensive version already present in PR #56. PR #58 now catches interface lookup/observer setup failures per interface and continues through interfaces 2, 4 and 5 instead of stopping after the first unsuccessful result. It retains the bounded ordinary-open attempt, single retry only after an observed `WasClosed`, and no-seize/no-reset behavior. Commit: `509b9de29c72d06ec20794ff36341d2a064ae6f7`.
- Verified the corrected cooperative probe method is present in the PR #58 branch and that the old stop-on-first-failure guard is gone.

**CI now running**

- Companion app build run `51907923562` (run #255) is executing on `xcode-27-arm64`; checkout, toolchain reporting and read-only CoreAudio/sandbox inspection passed, and project target listing is in progress. Do not claim a new DMG/artifact until build, signature verification and upload all complete.
- Interface-6 Mac/Linux status-probe workflow run `51907929712` (run #386) has its standalone host-access probe job in progress; compile job is queued. This is repository/host-access validation, not Mbox hardware testing.
- Actual CoreAudio-host POSIX-shm workflow run `51904183421` still has no job records and remains unverified. The latest PR #58 Swift-only commit did not change the host-probe workflow paths, so it did not trigger a replacement host-probe run. Keep this as an outstanding CI gate; don't label it passed or failed.
- Latest completed companion artifact remains run `51904183443`, artifact ID `17895315825`, from PR #58 head `9ccd7d905fd8c22ffbe0b370df9d6ba035efe062`. It predates commit `509b9de`, so it does not contain the per-interface continuation correction. Wait for run #255 before selecting a refreshed app build.

**Next actions for the Work/Codex session**

1. Read this plan first. Do not duplicate the cooperative-open changes; PR #58 now contains the per-interface continuation correction.
2. Poll run `51907923562` and use its artifact only after all build/sign/upload steps pass. Confirm the packaged diagnostics UI remains present.
3. Poll run `51907929712`; inspect logs if the standalone host-access probe fails, and keep its result separate from physical Mbox ownership evidence.
4. Continue polling the real AudioServerPlugIn-host POSIX-shm run `51904183421`. If GitHub still does not assign a runner, investigate runner/queue capacity rather than adding more commits to the same pending concurrency group.
5. Once the actual-host job executes, diagnose plugin discovery/loading separately from shm open/map permissions. If it passes, extend the harness to the full ABI-v2 validator and observable detach/unmap verification. If it fails, preserve the exact host executable, PID, UID and sandbox/error evidence.
6. Keep P0 physical USB ownership unresolved until the user runs the companion diagnostic and read-only inventory on the MacBook. No hardware was accessed in this pass.

No PR was merged. PR #59 remains the sole shared work queue.


### Hosted probe artifact — 26 December 2026, evening (NZ)

- The standalone non-root Apple Silicon IOUSBHost access probe compiled and was ad-hoc signed successfully in workflow run `51907929712`, job `build-standalone-host-access-probe`. Artifact `mbox2-io-usb-host-access-probe-macos-arm64`, ID `17896461954`, SHA-256 `f2b5c3ff2bb2a481af5385e1fc290f3a0eca76f91720624fa650fa739813d3e3`, expires 9 January 2027. It was compiled on a hosted runner; it was not run against Mbox hardware and does not prove physical interface access.
- The same workflow's `compile` job is still queued. The app build run `51907923562` is still in its build step; artifact/signature checks remain outstanding.
- The actual AudioServerPlugIn host POSIX-shm job remains unassigned (run `51904183421`, zero job records at last poll). Keep the actual-host sandbox question open.


### Companion build #255 completed — 26 December 2026, evening (NZ)

- The app build for PR #58 source commit `509b9de29c72d06ec20794ff36341d2a064ae6f7` completed successfully in run `51907923562`. Build, strict signature verification and artifact upload all passed.
- Artifact: `mbox2-control-local-app-macos`, ID `17896671351`, SHA-256 `064e049eeba8127bf9b68f9b69d80772be21f24ecd1ae65b75f494a31cb5c4b1`, expires 9 January 2027. This is the current app artifact and includes the cooperative diagnostic's per-interface continuation fix. It remains a companion app, not a functioning audio driver.
- The real CoreAudio-host/ACL workflow on the same PR head is run `51907929747`; status remains `pending`, with no job records. No host attach or ACL test has executed. The earlier pending run `51904183421` is superseded by the newer run; continue monitoring run `51907929747`.
- The standalone Apple Silicon IOUSBHost probe artifact `17896461954` is also available, but its separate compile job remains queued. It has only been compiled/signed, not run against the Mbox.
- No hardware was accessed. PR #59 remains the shared work queue; no PR was merged.


### Runner-queue recheck and current artifact confirmation — 26 December 2026, evening (NZ)

- Re-polled older workflow run `51902937498`. The `same-user-memory-entry-handoff` job completed successfully, including both the launchd XPC memory-entry exercise and cross-process ABI-v2 POSIX shared-memory exercise. The two remaining jobs are explicitly still `queued`: `coreaudio-host-posix-shm-attach` (job `160470405246`) and `posix-shm-acl-cross-uid` (job `160470405326`). These are the outstanding actual-host and mode-0600 ACL checks.
- Newer actual-host workflow run `51907929747` still has no job records and no artifacts; it has not executed. The earlier corrected-head run `51904183421` is now cancelled/superseded, so do not continue treating it as the active queued run.
- Confirmed the current cooperative-diagnostic app build #255, run `51907923562`, completed successfully. Build, strict signature verification and artifact upload all passed. Artifact `mbox2-control-local-app-macos`, ID `17896671351`, SHA-256 `064e049eeba8127bf9b68f9b69d80772be21f24ecd1ae65b75f494a31cb5c4b1`, expires 9 January 2027. It is built from PR #58 commit `509b9de29c72d06ec20794ff36341d2a064ae6f7` and includes the per-interface continuation correction.
- The separate non-root Apple Silicon IOUSBHost probe job completed and uploaded artifact ID `17896461954` (SHA-256 `f2b5c3ff2bb2a481af5385e1fc290f3a0eca76f91720624fa650fa739813d3e3`). Its separate `compile` job remains queued. This is a compile/sign artifact only, not physical Mbox testing.
- The app artifact is now confirmed and can be treated as current for PR #58 commit `509b9de`. Do not confuse it with the earlier artifact from `9ccd7d9`.
- Queue interpretation: the older run's two xcode-27-arm64 jobs are waiting for runner assignment; the successful macos-15 job does not satisfy either check. Keep both outstanding until their own logs show completion. Avoid changing paths in the host-probe workflow while these jobs are queued, since that can supersede/cancel the pending run.
- No Mbox hardware was accessed. No PR was merged. PR #59 remains the sole shared Work/Codex queue.

### MacBook companion app installation and checks — 26 December 2026

- Installed companion build #255 from [run 51907923562](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51907923562), artifact `mbox2-control-local-app-macos` ID `17896671351`, source `509b9de29c72d06ec20794ff36341d2a064ae6f7`. The previous app was preserved locally for rollback. The installed arm64 app launched and its process was observed running.
- Compiled and ran the standalone audio tests from that source head on Apple Silicon. All 13 passed, covering Swift buffer pool, lifecycle and topology, PCM conversion, signal fidelity, level meter, cadence, buffer timing, capture/playback ring unit and stress tests, and the HAL audio bridge. Synthetic fidelity measured 142.07 dB SNR.
- Read-only host inventory found the connected Mbox 2 in USB and Core Audio at 48 kHz with **0 input and 0 output channels**. No device settings were changed and no audio was streamed.
- System-ownership, USB state-changing and system-access tests were not run. The basic app launch does not establish driver installation or working audio.
- Next: retain the read-only findings and keep live audio acceptance open. PR #59 remains the shared plan.


### Immediate MacBook Work/Codex task — cooperative USB ownership evidence

This is the next useful physical-MacBook task. The offline audio tests and read-only inventory are already complete; do not repeat them.

**Purpose:** determine whether Apple's current `usbaudiod` owner voluntarily releases any of the Mbox audio interfaces when an ordinary competing client requests access. This directly tests the remaining allowed ownership path without daemon termination, forced seizure, SIP changes or a privileged helper.

**Before starting:** `PLUG IN THE MBOX 2 BEFORE CONTINUING`. This diagnostic performs ordinary USB interface open attempts and registers for IOKit service-interest notifications. It is not a read-only inventory, but it must not send vendor requests, change configuration/alternate settings, reset the device, start audio streaming, or use `kIOServiceSeize`.

1. Use the current companion app build #255 (artifact ID `17896671351`, run [`51907923562`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51907923562)); preserve the existing app installation/rollback copy.
2. In the app's Diagnostics section, run the **cooperative ordinary-open ownership test** for interfaces **2, 4 and 5**. The test must run each interface independently and continue even if one fails. Do not run the interface-6 initialisation/bulk-transfer diagnostics as part of this task.
3. For each interface, record: open result; exact IOReturn/error; whether `kIOMessageServiceIsAttemptingOpen` was observed; whether `kIOMessageServiceWasClosed` was observed; whether any observed attempt included `kIOServiceSeize` (expected: no); and the bounded wait/retry result. Preserve the complete app diagnostic output/log.
4. Capture a fresh **read-only** USB ownership inventory immediately before and after the cooperative test, so we can correlate interface ownership/PIDs with any close notification. Do not use SIGTERM, launchctl bootout, force-quit, or otherwise manipulate `usbaudiod`.
5. Report results in this plan before attempting any alternative ownership mechanism. If an interface returns `WasClosed` and the ordinary retry succeeds, preserve that as positive evidence for the cooperative handoff path. If no notification occurs, report only that cooperation was not observed in this bounded test—not that it is impossible.
6. Stop after evidence capture. No audio stream, vendor control request, firmware operation, interface seizure or configuration change is authorised by this task.

**Acceptance:** one evidence bundle with before/after inventories and per-interface diagnostic results for 2, 4 and 5. This is the current highest-value MacBook task because it addresses the actual hardware ownership blocker; do not spend the session repeating synthetic PCM tests or the already-green companion build.



### GitHub verification refresh — 26 December 2026, latest check

- Rechecked PR #59: still open, draft, mergeable and unmerged. The canonical plan branch head before this refresh was `180e1b2130aa6c2d5077e53af5cbfd27e9695a34`. No merge or branch reset was performed.
- Rechecked PR #58: still open, draft and unmerged; current implementation head remains `509b9de29c72d06ec20794ff36341d2a064ae6f7`. The cooperative USB ownership diagnostic and build #255 remain the relevant app source.
- Rechecked shared-memory workflow run [`51902937498`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51902937498): `same-user-memory-entry-handoff` is completed/successful; `coreaudio-host-posix-shm-attach` (job `160470405246`) and `posix-shm-acl-cross-uid` (job `160470405326`) are still explicitly queued. Neither decisive test has run. Do not infer pass or failure from queue status.
- Rechecked [USB host probe workflow `51907929712`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51907929712): both `compile` and `build-standalone-host-access-probe` jobs completed successfully. The compile job passed IOUSBLib bridge compilation, Swift source parsing/type-checking, isochronous transport type-checking, original frame-scheduler regression tests and corrected default-topology regression tests. The standalone non-root Apple Silicon probe compiled and was ad-hoc signed, and its artifact upload succeeded. This is hosted compile/regression evidence only; it is not a physical Mbox interface-open test.
- Current companion artifact remains build #255 from [run `51907923562`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51907923562), artifact ID `17896671351`, SHA-256 `064e049eeba8127bf9b68f9b69d80772be21f24ecd1ae65b75f494a31cb5c4b1`. The MacBook Work session's recorded offline 13-test pass and read-only 0-in/0-out inventory remain the only MacBook evidence; the cooperative USB ownership test has not yet been reported.
- PR #60, [companion app release evidence checklist](https://github.com/Jezzagitnz/mbox2-resurrection/pull/60), is open, draft and unmerged. It adds a checklist template only; no package verification is claimed by that PR.
- **Next actions:** preserve the queued CoreAudio-host/ACL jobs and poll their exact IDs; do not touch the relevant workflow paths or cancel the older run. Await the MacBook cooperative ownership evidence bundle for interfaces 2, 4 and 5 as specified above. No Mbox hardware was accessed by this ChatGPT pass, no PR was merged, and PR #59 remains the single shared work queue.


### CI runner queue correction — 26 December 2026

- The two decisive jobs in run [`51902937498`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51902937498) were not merely waiting behind another active job: the GitHub jobs API showed both still queued with no runner assigned and the unavailable label `xcode-27-arm64`. The completed sibling job used `macos-15`.
- Independently verified that the repository's successful macOS 27 app build and interface-probe compile jobs were assigned to runner label `xcode-27` (not `xcode-27-arm64`). This establishes the usable label from actual recent runs rather than assumption.
- Corrected the two affected jobs in `.github/workflows/mach-memory-entry-xpc-prototype.yml` from `xcode-27-arm64` to `xcode-27`.
- Implementation commit: [`3d584081c3db15b23837f1bb5194424e976f0392`](https://github.com/Jezzagitnz/mbox2-resurrection/commit/3d584081c3db15b23837f1bb5194424e976f0392). PR #58 now points to this head. The change affects hosted CI runner selection only; it does not alter probe logic, install anything on the user's Mac, or access Mbox hardware.
- Await the new workflow attempt on this head. Do not call either the CoreAudio-host attach or ACL test green until its respective job actually executes and passes. If the new jobs remain queued, inspect their assigned labels/runner state again before changing anything else.

### Companion package verification — build 257

- [Build 257](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51911928907) succeeded from PR #58 source `3d584081c3db15b23837f1bb5194424e976f0392`. Artifact ID `17898011204` was downloaded.
- The app source tree and downloaded app bundle match the installed build #255. No reinstall was needed. This comparison does not establish live audio functionality.
- Read-only DMG inspection confirmed the app and `READ-ME-FIRST.txt` are present. The readme explicitly identifies the package as companion-only. The DMG was detached after inspection.
- [PR #60](https://github.com/Jezzagitnz/mbox2-resurrection/pull/60) now records package evidence. Diagnostics UI coverage and driver acceptance remain unverified. No Mbox operations were performed for this check.

The running companion app’s visible window was checked without invoking device controls. It shows hardware connection, driver status and device diagnostics. Audio configuration controls are labeled preview only. The observed window does not establish a working driver. The UI observation and remaining limits are recorded in PR #60.


### Follow-up CI scheduling isolation — 26 December 2026

- The replacement workflow runs on commit `3d584081c3db15b23837f1bb5194424e976f0392` remained `pending` with **zero jobs created**: push run [`51911924380`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51911924380) and PR run [`51911928869`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51911928869). This is distinct from a queued job with a runner label; no runner assignment can yet be inspected for these two runs.
- Found an older PR workflow run [`51902958529`](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51902958529) still carrying two queued jobs with the old `xcode-27-arm64` label. Its successful `same-user-memory-entry-handoff` sibling completed, but the two queued jobs remain stale. The workflow concurrency group was keyed only by `github.ref` with `cancel-in-progress: false`, so an older run on the same PR ref could hold up a newer PR run. This is a plausible scheduling cause for the PR run's pending state; it does not by itself explain the separate push run.
- Changed the workflow concurrency key to include both `github.ref` and `github.sha`, isolating validation of a new commit from a stale run on an earlier commit. Runner labels remain `xcode-27`; no probe source or hardware behaviour changed.
- Workflow change commit: [`e1f7b6136f7135d7110490eb22be49c9d8c525ce`](https://github.com/Jezzagitnz/mbox2-resurrection/commit/e1f7b6136f7135d7110490eb22be49c9d8c525ce) on PR #58 branch.
- **Next:** verify that the new workflow attempt is created for this commit and that jobs are actually instantiated/assigned. If they appear, inspect runner labels and wait for completion; if they remain pending with no jobs, investigate workflow-level pending/approval or GitHub Actions service state rather than making another runner-label change. Do not mark actual CoreAudio-host attach or restrictive-ACL testing green until those jobs execute and pass.
- No hardware accessed; no USB operation performed; no PR merged.


### Actual CoreAudio-host attach result and ACL follow-up — 26 December 2026

- The new commit e1f7b6136f7135d7110490eb22be49c9d8c525ce produced a complete successful hosted run: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51913710024. All three jobs completed successfully on their assigned runners.
- **Actual CoreAudio-host attachment: PASS at the hosted integration-test layer.** Job 160504639761 loaded the test-only AudioServerPlugIn, and the actual CoreAudio host (PID 1311, UID 202) opened and mapped the engine-created POSIX shm region and wrote through it. The engine observed host_marker=observed; log ends result=PASS. The region in this test was mode 0666. This is the first evidence at the real CoreAudio-host process boundary; it is still a test-only plug-in on a hosted runner, not the production Mbox driver or the user's Mac.
- Same-user XPC / ABI-v2 test also passed in job 160504640191: memory-entry mapping, playback read, capture write, generation match and shared capture-ring visibility all succeeded. Cross-UID mode-0666 ABI-v2 test reports engine-created region, _coreaudiod reopen, capture read and playback visibility: PASS.
- **Restrictive ACL result: NOT PASSED.** Job 160504640051 returned created_mode=0600, acl_set=no, acl_errno=22, coreaudiod_reopen_result=not-run, shared_write_visible=no, result=ACL_NOT_SUPPORTED_OR_DENIED. The job itself was marked successful because the probe incorrectly returned exit status 0 for this negative result. Do not count this as a successful ACL test.
- Apple macOS acl_set_fd(3) documentation says the call sets an extended ACL and can return EINVAL for an invalid ACL/object-type combination; the current evidence does not yet distinguish an invalid ACL from POSIX shm object ACL limitations. The source probe has been changed to validate the ACL object and first try the same ACL on a regular file, then on the POSIX shm descriptor, and to return nonzero if the required test does not pass.
- ACL diagnostic commits: fc87027c91105bc1b6910f517a20ccf1c12cea13 and follow-up 1934392b2c04138bfe414de33aa5ed58aaa8d5b3. New hosted runs are queued; inspect compile/test output before drawing a conclusion.
- Next P1/P0 action: use the new ACL matrix to establish whether the ACL object is valid on a normal file but rejected for POSIX shm. If shm ACLs are unsupported, keep mode-0666 as a test-only proof, not a production security decision; investigate a safer discovery/handle-transfer design or an explicitly accepted bounded exposure model. Do not silently weaken security.
- No physical Mbox hardware was accessed. No PR merged. PR #59 remains the canonical work queue.


### ACL probe hardening and CI deduplication — 26 December 2026

- The ACL probe now distinguishes ACL construction/validation, applying the same extended ACL to a normal temporary file, and applying it to the POSIX shm object. It preserves the actual errno for each operation and returns nonzero when the required restrictive-ACL test fails; the earlier false-green exit behaviour is removed.
- Diagnostic source commits: fc87027c91105bc1b6910f517a20ccf1c12cea13 and 1934392b2c04138bfe414de33aa5ed58aaa8d5b3.
- Workflow commit bbc97080776f58be40830986db8fbc1e9175779f removes the open PR integration branch from the workflow's push trigger; pull_request validation remains enabled. This avoids running the same probe suite twice for every commit while the branch is under PR review. The concurrency key remains isolated by ref and commit.
- Latest PR validation for bbc970807 is queued: probe workflow run 51913938825, protocol tests 51913938804, app build 51913938777, and interface-probe compile 51913938773. The protocol job has since completed successfully; the remaining hosted jobs have queued runners with labels xcode-27 or macos-15 but no runner assignment yet. Do not infer results from queued state.
- The previous full hosted pass at e1f7b6136f7135d7110490eb22be49c9d8c525ce remains valid evidence for actual CoreAudio-host POSIX shm attachment and the existing XPC/ABI-v2 process tests. The ACL subtest remains open until the hardened probe produces its differentiated result.
- Next: obtain the ACL matrix output, then decide whether POSIX shm ACLs are viable on this macOS version or whether the transport needs a different secure handle-discovery mechanism. Keep the actual CoreAudio-host attach test green only at its test-only hosted layer; no production driver or physical Mbox streaming is established.
- No Mbox hardware accessed and no PR merged.

### Companion artifact recheck — build 261

[Run 51913938777](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51913938777) completed successfully for PR #58 head `bbc97080776f58be40830986db8fbc1e9175779f`. The downloaded app bundle compares identical to the installed bundle, and the app source tree is unchanged from the previous build. No reinstall was needed. The protocol workflow also succeeded. No hardware was accessed.


### POSIX shm ACL diagnosis and per-user Mach memory-entry alternative — 26 December 2026

- Hardened ACL run [51913938825](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51913938825), job 160505363172, now gives a decisive differentiated result:
  - engine UID 501; CoreAudio UID 202; mode 0600.
  - ACL construction/validation succeeded.
  - The exact same extended ACL was successfully applied to a regular file.
  - Applying it to the POSIX shared-memory descriptor failed with errno 22 (EINVAL).
  - Cross-UID reopen was correctly not attempted; job exits nonzero.
- Conclusion: the ACL object itself is valid and ordinary filesystem ACLs work; this macOS POSIX shm object does not accept this extended ACL operation. Treat named POSIX shm + per-user ACL as a blocked security route on the tested OS, not as an ACL construction bug. Do not change production permissions to 0666 just to make the prototype pass.
- Implemented a test-only alternative: an unprivileged per-user LaunchAgent owns the engine-side region, creates a Mach memory entry, and offers it through a declared XPC Mach service. The test AudioServerPlugIn lists that service in AudioServerPlugIn_MachServices, connects from the actual sandboxed CoreAudio host, receives the memory-entry send right, maps it, and writes a marker back into the engine-owned region. This avoids reopening a world-readable named POSIX shm object and does not require a privileged LaunchDaemon or kernel extension.
- Added files/changes on PR #58:
  - tools/coreaudio-host-probe/launchagent-memory-entry-service.c
  - tools/coreaudio-host-probe/run-coreaudio-host-launchagent-memory-entry-probe.sh
  - NullAudio test plug-in now attempts the XPC memory-entry attach during non-realtime Initialize and cleans up the mapping on unload.
  - Info.plist declares AudioServerPlugIn_MachServices for org.mbox2resurrection.CoreAudioMemoryEntryProbe.
  - Workflow adds coreaudio-host-launchagent-memory-entry job.
- Relevant commits: f2bff45fecebf82a19d7f84271c705d356c28cbb, 0ac1438faa7383cd84a289d5f23686aca848f523, a9cb5e473570a2bc2a34f0b3a5af95f82358dbbb, 1618c4975f0945e1b9d364ad3ae14cc3d0ef9365, 74c76c0c9c201cadd682efa4cbd3a7df0a6330cc.
- New validation run [51928482343](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928482343) includes the new real-CoreAudio-host/LaunchAgent memory-entry test plus the existing same-user XPC, ACL, and POSIX shm attach tests. It is queued at last check; no outcome claimed yet.
- The app build at run [51913938777](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51913938777) succeeded and uploaded artifact ID 17898633400 (build 261). It is a companion app only; it does not contain an installed driver or prove audio I/O.
- Next decision depends on the new host test: if the CoreAudio host can connect to the per-user LaunchAgent and map the Mach memory entry, this becomes the leading secure no-privileged-helper IPC candidate. Then test lifecycle/reconnect/restart, generation fencing and teardown before integrating with production HAL/USB code. If the host cannot connect, capture exact sandbox/bootstrap error and investigate an approved service discovery arrangement without using a privileged daemon.
- No physical Mbox hardware accessed. No USB ownership test performed. No PR merged.


### Mach-entry probe peer authorization hardening — 26 December 2026

- The LaunchAgent prototype now checks the XPC peer's effective UID before returning a Mach memory-entry send right. It resolves the expected _coreaudiod account and rejects any peer whose EUID does not match; the accepted peer PID/UID is logged. This avoids handing the writable audio region to arbitrary processes in the user's GUI bootstrap namespace.
- Added an untrusted-client test program that connects from the ordinary runner user and expects KERN_NO_ACCESS. The probe script runs this negative test before loading the AudioServerPlugIn; the actual CoreAudio host must then connect and successfully map/write the region.
- Security-related commits: 57e89d3ba9418e7971fc40b4b96ba6e493bc33e6, 7c0a4c6dba25df16aac69ac94bc488e0f8a56706, cb9f9e44bb55ddcd4471ed1946fa0b7e5d625ec0, 3297399188d82d33d4cf5dfbb6da3daae90fd71a.
- Apple documents XPC peer EUID/PID accessors; the peer EUID is captured at connection time. PID alone is not a durable identity, so the prototype authorizes on EUID rather than PID. See Apple XPC peer information documentation: https://developer.apple.com/documentation/xpc/xpc_connection_get_euid
- Current validation run [51928587833](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928587833) includes four jobs: same-user memory-entry handoff, restrictive ACL matrix, CoreAudio-host POSIX shm attach, and the new CoreAudio-host LaunchAgent memory-entry test. All are queued at last check; no result claimed.
- Remaining security work even if the host test passes: verify the exact CoreAudio host process identity and UID on supported macOS releases; consider a stronger code-signing/platform identity requirement if compatible with the ad-hoc development workflow; ensure the service exposes only the intended region and handles host restart/reconnect, stale generation, timeout, and shutdown. Do not use a writable named shm object with mode 0666 as a production substitute.


### Latest probe revision — 26 December 2026

- Finalized the test script so it compiles both the LaunchAgent service and the untrusted-peer client before bootstrapping the service; the client is now actually executed before CoreAudio loads the plug-in. Script commit: 3c99721d7d9bc69bcb635e38dece759cbf9a9ffe.
- Latest validation for that exact PR #58 head is [run 51928603583](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603583). It contains the four expected jobs, including coreaudio-host-launchagent-memory-entry. All jobs remain queued with no runner assignment at the last poll. The protocol-core test for the same head completed successfully (run 51928603549).
- The preceding run on the earlier script commit is also still queued; do not interpret it as a result. Wait for the latest head's run 51928603583, inspect the LaunchAgent job logs, and only then decide whether this no-privileged-daemon IPC route is viable.
- No hardware accessed; no PR merged.

### CI status refresh

For PR #58 commit `3c99721d7d9bc69bcb635e38dece759cbf9a9ffe`, the [app build](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603516) and [protocol tests](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603549) completed successfully. The [XPC workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603583) and [interface probe workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603563) now report failure. Their results remain unverified here. No hardware operations were performed.

### Local audio regression rerun

All 13 standalone audio tests passed again on native arm64, including Swift audio models, PCM conversion and fidelity, level meter, cadence, buffering, ring stress and HAL bridge tests. Synthetic SNR was 142.07 dB. The failed hosted integration workflows were not rerun; their failure status remains unchanged. No hardware was accessed.


### Latest hosted IPC and companion-app results — 27 December 2026 (NZ)

- The latest PR #58 validation run for head `3c99721d7d9bc69bcb635e38dece759cbf9a9ffe`, run [51928603583](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603583), has now completed:
  - `same-user-memory-entry-handoff`: **PASS**. Launchd/XPC Mach memory-entry transfer and cross-process ABI-v2 POSIX shared-memory exercise both passed.
  - `coreaudio-host-posix-shm-attach`: **PASS at test-only hosted integration layer**. Actual CoreAudio host PID 1293, UID 202 opened, mapped and wrote to the engine-created POSIX shm object; `host_marker=observed`, `result=PASS`. The object was mode 0666, so this proves host access only, not a production-safe permission model.
  - `posix-shm-acl-cross-uid`: **FAIL as expected from the differentiated probe**. UID 501 engine, UID 202 coreaudiod; mode 0600; ACL validated; same ACL applied to regular file successfully; POSIX shm ACL set failed with errno 22; cross-UID reopen not run. Result `SHM_ACL_UNSUPPORTED_OR_DENIED`.
  - `coreaudio-host-launchagent-memory-entry`: **FAIL**. The untrusted-client negative test passed first (`untrusted_peer_status=8`, `result=PASS_UNTRUSTED_PEER_REJECTED`). The LaunchAgent then reported listener ready, but rejected the CoreAudio plug-in's XPC peer: PID 1240, EUID 501, while the service expected `_coreaudiod` UID 202. Consequently it did not return the Mach memory entry and the host did not map/write it. This is an identity/authorization mismatch at the service boundary, not evidence that Mach memory-entry mapping itself failed. The logs separately show coreaudiod PID 1303 loading/enumerating the test plug-in, but the service-side peer PID 1240 has not yet been resolved to an executable path. Do not treat the per-user LaunchAgent route as viable yet.
- Interpretation / next steps:
  1. Keep the mode-0666 POSIX shm host-attach result as a useful process-boundary proof only; do not use it as production security design.
  2. Keep POSIX shm + extended ACL blocked on this tested macOS build.
  3. Investigate the actual XPC peer identity for PID 1240 (log `proc_pidpath`, audit token / signing identity and parent where available) and determine whether the CoreAudio plug-in's client-side XPC request is running under the logged UID 501 despite the host process UID 202. Do not simply weaken the service's UID check to accept arbitrary GUI-user clients; define and test a defensible authorization rule first.
  4. If the peer identity can be safely authenticated, rerun the host memory-entry test and verify reconnect, service restart, generation fencing and teardown. Otherwise close this LaunchAgent path under current no-privileged-daemon constraints.
- Companion app build run [51928603516](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603516) completed successfully: build, strict signature/bundle verification and artifact upload passed. Artifact `mbox2-control-local-app-macos`, ID `17904589987`. This is the companion app only, not a driver or proof of audio I/O.
- Protocol core test run [51928603549](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603549) passed. Standalone Apple Silicon host-access probe build/upload run [51928603563](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51928603563) produced its probe artifact; its separate compile job was cancelled, so do not claim that compile as passed.
- These are hosted CI results only. No Mbox hardware was accessed and no test was run on the user's MacBook. PR #58 remains open/unmerged; PR #59 remains the single shared work queue.


### Follow-up research: LaunchAgent XPC peer UID mismatch — 27 December 2026

- Re-read the PR #58 implementation and exact run #165 logs. The test service is bootstrapped in `gui/501` and therefore runs as the logged-in CI user (UID 501). It rejects the connecting XPC peer because the service currently assumes the AudioServerPlugIn client must have EUID `_coreaudiod` (UID 202). The log is explicit: peer PID 1240 / UID 501; expected UID 202.
- This failure occurred on the GitHub-hosted macOS 27.0.1 runner. It is not evidence of a permission setting, Full Disk Access grant, or Work app permission on the user's MacBook. Those local settings cannot affect this hosted run.
- Apple's QA1811 confirms the AudioServerPlugIn host is sandboxed and must declare permitted Mach service names in `AudioServerPlugIn_MachServices`; our probe already declares the service name. The host is allowed to communicate with other processes through this mechanism. Source: https://developer.apple.com/library/archive/qa/qa1811/_index.html
- Apple's current XPC documentation defines `xpc_connection_get_euid` as the remote peer's EUID at connection time, and provides PID, EGID and audit-session ID queries. It also provides OS-enforced peer code-signing / platform-identity requirement APIs. Sources: https://developer.apple.com/documentation/xpc/xpc_connection_get_euid and https://developer.apple.com/documentation/xpc/xpc_connection_set_peer_code_signing_requirement
- Important architecture distinction: modern macOS runs AudioServerPlugIn drivers out of process in `com.apple.audio.Core-Audio-Driver-Service` (or its helper variant), not necessarily inside the `coreaudiod` daemon. The service's hard-coded expectation of UID 202 is therefore an assumption that must be measured, not treated as a universal fact. The hosted run's log shows coreaudiod PID 1303 and XPC peer PID 1240, but does not identify PID 1240's executable or parent. Do not infer its identity from the UID alone.
- Research also found reports that some CoreAudio host configurations use a different bootstrap namespace from a per-user LaunchAgent. That is not the immediate observed failure here because the LaunchAgent did receive the connection and logged the peer; nevertheless, bootstrap visibility and host process identity should be recorded independently on the next probe. Apple QA1811's declared Mach-service key remains required.
- Next experiment (test-only, no weakening of authorization):
  1. Instrument the LaunchAgent to record peer PID, EUID, EGID, ASID, `proc_pidpath`, parent PID and parent executable where available, plus service UID and bootstrap domain.
  2. Instrument the plug-in itself to log its own PID, EUID, EGID, ASID and executable path at the exact point it creates the XPC connection. Record the actual CoreAudio driver host process rather than relying on the `coreaudiod` log label.
  3. Keep the current UID=202 check as the security gate for this diagnostic run; do not accept UID 501 or arbitrary GUI clients merely to make the test green.
  4. If the plug-in really runs as UID 501, determine why and design authentication around a verifiable code identity, preferably OS-enforced XPC peer code-signing requirements or an audit-token-backed Security.framework validation. Test the ad-hoc CI signature limitations separately from production signing constraints. Do not assume a stable Team ID is available under the project's no-paid-Developer-ID constraint.
  5. If the plug-in runs as UID 202 but the service still observes 501, investigate the exact XPC connection/credential semantics and macOS 27 behavior before changing the gate.
  6. Record whether the client and LaunchAgent share a bootstrap namespace; do not treat namespace mismatch as the cause unless a separate probe demonstrates it.
- Security caution: Apple's XPC man-page guidance warns that PID/EUID/EGID connection getters alone are not a robust authorization boundary if a connection endpoint can be passed between processes. Prefer OS-enforced code-signing requirements or an audit-token-backed identity check. Do not rely solely on PID/path strings.
- No local MacBook Work permissions were changed or tested. No Mbox hardware was accessed. This remains a hosted CI architecture probe; the per-user LaunchAgent route is not yet validated.


### Correction to 27 Dec XPC peer-UID interpretation — important log attribution

- Re-inspection of `launchagent-memory-entry-untrusted-client.c` and the exact script order shows that the logged rejection `peer pid=1240 uid=501 expected_coreaudiod_uid=202` is the deliberately launched untrusted test client, not proven to be the AudioServerPlugIn host. The script runs that negative client immediately after starting the LaunchAgent and before installing/restarting CoreAudio with the test plug-in. Its output `untrusted_peer_status=8` and `result=PASS_UNTRUSTED_PEER_REJECTED` correspond to this rejection.
- Therefore the prior note's suggestion that PID 1240 might be the plug-in host is withdrawn. The logs contain no `ENGINE: accepted CoreAudio peer` and no separate identifiable plug-in peer request. The actual host did not complete the handoff; the test failure is currently a failure to observe the host mapping marker, with the precise connection failure point not yet established.
- The strongest next hypothesis is service visibility / bootstrap namespace: the LaunchAgent is bootstrapped into `gui/501`, while the CoreAudio driver host may run in a system-managed bootstrap context under `_coreaudiod` UID 202. A per-user Mach service may not be visible from that host's bootstrap namespace. This is consistent with a community-reported CoreAudio/global-vs-per-user bootstrap issue, but remains a hypothesis, not a proven cause. Since the service received the deliberate untrusted client, its listener and same-user negative check are working; this does not prove the CoreAudio host can see the service.
- The script's failure log predicate only explicitly includes `coreaudiod` and `com.apple.audio.Core-Audio-Driver-Service`; it may miss the actual helper process variant. The plug-in also needs to log its own PID/EUID/EGID/ASID and executable path at XPC creation, and log detailed XPC error/reply state. The service should log its own UID, bootstrap domain, and all peer identities with `proc_pidpath` and parent PID/path. Capture logs for both `com.apple.audio.Core-Audio-Driver-Service` and `com.apple.audio.Core-Audio-Driver-Service.helper` (and any actual observed host name).
- Do not change the UID authorization check based on PID 1240; that peer was the intended negative-test client. Do not broaden the service namespace or permissions blindly. First prove the actual host process identity and bootstrap domain, then test whether the declared `AudioServerPlugIn_MachServices` key permits the per-user service lookup from that context.
- The prior section's claim that the peer UID mismatch itself was the primary failure is superseded by this correction. The local MacBook Work permissions are still unrelated to this hosted CI run.


### XPC host identity instrumentation and Work-session handover — 27 December 2026

**PR #58 instrumentation commits (implementation only; not yet runtime evidence):**
- Plug-in process identity and XPC reply/error instrumentation: c30895ab4c0507b6df9bf22b4bdcb7a3202aaf81.
- LaunchAgent service/peer identity instrumentation: 85666f2441279f03a9101418b87f47c1c87c9fc1, followed by log-line-ending correction d519a5c3356f1949b437f8a2b0815eecf34411b4.
- Broader CoreAudio/driver-helper unified-log capture: d00f2708acb16a6a99d33714dd52a19ae12e5299.
- Current PR #58 head at this update: d519a5c3356f1949b437f8a2b0815eecf34411b4.

The probe now records the plug-in process PID/EUID/EGID, parent PID and executable path immediately before named-service XPC creation; it logs connection event errors, reply object type/status, memory-entry validity and timeout result. The LaunchAgent records its own process identity and the PID/EUID/EGID/ASID/executable path of each peer. On failure, the script captures a wider CoreAudio/driver-helper unified-log window and a process listing. The existing _coreaudiod UID authorization gate is unchanged. This is diagnostic instrumentation, not a fix and not proof that the host can connect.

**Next hosted validation:** verify that PR #58's coreaudio-host-launchagent-memory-entry job runs on the new head and inspect the full job log. Expected decisive evidence is either (a) the real plug-in host's process identity plus a matching service peer identity and successful memory-entry map, or (b) an explicit XPC error/reply outcome proving where the request fails. If the workflow does not start, investigate the PR event/check state; do not assume the code compiled. No run result is claimed yet for these instrumentation commits.

**Instructions for the MacBook Work/Codex session — avoid duplicated work:**
1. Read this PR #59 plan and inspect PR #58 at the current head above before editing. Do not redo the XPC instrumentation or create another competing probe.
2. Check the PR #58 Actions result for the instrumentation head. If it has not run, report that as pending; do not mark the XPC path green.
3. Keep the main physical Mbox blocker moving independently. If the Mbox is connected and the prepared hardware test has not already been recorded, begin with the read-only command: bash tools/run-mbox2-preflight-inventory.sh from the current PR #56/PR #58 integration worktree and save the complete evidence folder. PLUG IN THE MBOX 2 BEFORE CONTINUING. This first step is read-only inventory only.
4. After reviewing that inventory, use the already-prepared Diagnostics cooperative ordinary-open test for interfaces 2, 4 and 5 only if the run sheet's conditions are met. Record each interface result independently, exact IOReturn, AttemptingOpen/WasClosed notifications, seize observation (expected no), and before/after ownership inventory. It uses ordinary options=0; it must not send vendor requests, change configuration/alternate settings, reset the device, start streaming, seize, terminate or bootout usbaudiod.
5. If the Mbox is not connected or the hardware test was already captured, do not repeat it. Continue code review/build work against the latest branch and update this same PR #59 with evidence, blockers and next action.
6. Do not install or alter system components beyond the existing approved run sheet; do not merge any PR. Keep development diagnostics in the app.

**Hardware status for this ChatGPT pass:** no Mbox hardware was accessed. The changes above are repository-only. The Actions result for the instrumentation head has not yet been verified.


### Hosted validation queued on instrumented PR #58 head — 27 December 2026

GitHub has now created the expected PR workflows for head d519a5c3356f1949b437f8a2b0815eecf34411b4:
- Mach memory-entry XPC prototype run 51941383385: same-user memory-entry handoff **PASS**; ACL cross-UID probe **FAIL** (consistent with the earlier errno-22 result; fetch full log before recording any finer interpretation); both actual CoreAudio host jobs remain queued at the last poll: coreaudio-host-launchagent-memory-entry job 160592530833 and coreaudio-host-posix-shm-attach job 160592530956.
- Interface-6 Mac/Linux status-probe workflow run 51941383384: standalone host-access probe build/upload **PASS**; compile job 160592558949 still queued. This does not access Mbox hardware and is not the ownership test.
- Protocol core run 51941383439: **PASS**.
- Companion app build run 51941383548: build job 160592534207 queued.

The crucial XPC-host job has not yet executed, so the new instrumentation has not yet produced runtime identity evidence. Do not infer a failure or success from its queued state. Continue polling the job and inspect its full log when complete. Hosted CI only; no physical Mbox hardware was accessed.


### ACL probe rerun confirms the POSIX-shm ACL boundary — 27 December 2026

The new PR #58 head's ACL job 160592530637 (run 51941383385) completed and reproduced the earlier result exactly: engine UID 501, _coreaudiod UID 202, shared-memory object mode 0600, ACL construction/validation passed, applying the same ACL to a regular file passed, but acl_set_fd on the POSIX shm descriptor failed with errno 22. The cross-UID reopen was correctly not attempted. Result: SHM_ACL_UNSUPPORTED_OR_DENIED. This is stronger repeatability evidence that this tested macOS POSIX shm implementation does not accept the named-user ACL operation; do not keep retrying the same ACL approach or describe it as an available security solution.

The actual AudioServerPlugIn POSIX-shm attach job and the newly instrumented LaunchAgent memory-entry job remain queued at the last poll. The same-user XPC/ABI handoff passed, and protocol core tests passed. No conclusion about real-host Mach XPC or POSIX shm access should be drawn until those two host jobs finish and their logs are inspected.


### Bootstrap-context capture refinement — 27 December 2026

A further source-only refinement was added to PR #58 after reviewing the instrumentation against the handover acceptance criteria:
- LaunchAgent identity logging now includes the parent executable path as well as parent PID.
- The probe script records launchctl's read-only service record for the exact gui/<uid>/<label> LaunchAgent and a bounded read-only system/com.apple.audio.coreaudiod launchd record before starting the untrusted negative client and CoreAudio host test.
- Implementation commits: service identity refinement 9d0cf6464a1e992de796a8c768fd688660a178de; script bootstrap-context capture 561410f0790f10a3f412e8624e525e28c24ba2fd.

This adds evidence about the LaunchAgent's own registration domain and the system CoreAudio job record. It still cannot by itself prove which bootstrap namespace the driver-host process uses; the host's own process path/parent and actual XPC outcome remain decisive. The new commits supersede the earlier PR #58 head d519a5c. Check Actions on the updated head; older queued jobs may be replaced by the newer PR revision. No runtime result is claimed for these two refinement commits, and no hardware was accessed.


### Actual CoreAudio-host POSIX shm attach now passes — 27 December 2026

On the latest instrumented PR #58 head 561410f0790f10a3f412e8624e525e28c24ba2fd, hosted job 160593236207 in run 51941616426 completed successfully. The test-only AudioServerPlugIn was loaded by the real CoreAudio host; the engine-created POSIX shm object was opened, mapped and written by host PID 1249 running as UID 202 (_coreaudiod). Exact evidence: engine_pid=1229, created_mode=0666, host_pid=1249, host_uid=202, host_marker=observed, result=PASS. Audio inventory showed the test Null Audio Device with 2 input/2 output channels; this is the disposable probe device, not an Mbox driver and not evidence of physical Mbox audio.

**Status update:** actual AudioServerPlugIn-host POSIX shm attach is now GREEN for the narrow process/host access proof. It is not green for production IPC/security: the object is mode 0666 (world-readable/writable), and the named-user ACL probe still fails with errno 22 on POSIX shm. Do not use 0666 as the production design. The real-host access proof removes the earlier uncertainty about whether the CoreAudio sandbox can access POSIX shm at all; the remaining gate is safe object discovery/permissions/identity/lifecycle/recovery. Continue evaluating a restrictive alternative that does not require a privileged helper, but do not repeat the same failed ACL approach.

The instrumented per-user LaunchAgent Mach memory-entry host test remains queued at the last poll. It is now a secondary comparison, not the leading IPC path. Its result must still be inspected because it can clarify service visibility and process identity, but POSIX shm has demonstrated actual CoreAudio-host reachability.

No Mbox hardware was accessed. This is a hosted macOS test with a synthetic NullAudio device and a temporary mode-0666 POSIX shm object; it does not validate Mbox USB streaming or end-to-end audio.


### XPC probe compile issue found and corrected — 27 December 2026

The first run of the new instrumented per-user LaunchAgent job (job 160593236567, run 51941616426) reached the service compile step and failed under -Werror because the newly added parent-path logging format string had one missing integer argument. This is a test instrumentation defect, not a runtime XPC or CoreAudio failure. Corrected the argument list in PR #58 commit ed50b29828eeb463abff78906237643f5f02c450. The updated PR head must rerun the LaunchAgent job before any XPC runtime conclusion is recorded. The independent actual CoreAudio POSIX shm host-attach result remains valid. No Mbox hardware was accessed.


### Corrected XPC probe rerun queued — 27 December 2026

The missing format argument in the LaunchAgent identity log was corrected at PR #58 head ed50b29828eeb463abff78906237643f5f02c450. GitHub created a fresh Mach memory-entry XPC workflow run 51941727861; the coreaudio-host-launchagent-memory-entry job is 160593578716 and is queued at the last poll. The POSIX shm host-attach job is also queued for this exact head (160593578930), so the earlier pass at head 561410f remains the current valid POSIX host-access proof, but the full suite has not yet been repeated after the one-line logging fix. No XPC result is available yet for the corrected source.


### XPC probe identity logger invocation corrected — 27 December 2026

The corrected-format rerun then exposed one more instrumentation-only compile issue: the service identity logger was defined but not called, so -Werror rejected it as unused (job 160593578716, run 51941727861). The listener now invokes log_process_identity() immediately after it is resumed, before announcing readiness. Fix commit: 10d89635b3c233eb3698de2e8bed484f6adde281. The next PR #58 head must rerun the LaunchAgent job. No XPC runtime conclusion is available yet. The actual CoreAudio POSIX shm host attach pass at the prior head remains valid; no Mbox hardware was accessed.


### Latest XPC diagnostic rerun — 27 December 2026

The second instrumentation compile defect (unused service identity logger) was fixed at PR #58 head 10d89635b3c233eb3698de2e8bed484f6adde281 by invoking the logger immediately after listener resume. GitHub has created fresh run 51941821084; the LaunchAgent host job is 160593867920. At the last poll the workflow and all four jobs were queued, so this source has not yet been compile-validated. Do not merge or call the XPC path viable until the job compiles and reports the actual plug-in host's connection outcome. The earlier POSIX shm actual-host access result at head 561410f remains green for the narrow 0666 test-only proof; the current head's repeat is also queued.

Work/Codex handover remains unchanged: read this plan first; do not duplicate XPC probe work; prioritize the physical MacBook preflight and cooperative-open evidence if the device is connected and that evidence is not already recorded. No Mbox hardware accessed in this ChatGPT pass.

### CI and source comparison refresh

At PR #58 head `10d89635b3c233eb3698de2e8bed484f6adde281`, the [app build](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51941821063) and [protocol tests](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51941821031) passed. The [XPC workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51941821084) and [interface probe workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51941821085) reported failure. Companion-app source and the inspected offline audio test files are unchanged from the previous head. No hardware was accessed.


### CoreAudio probe factory collision found and corrected — 27 December 2026

Inspection of the full failure log for XPC workflow run 51941821084, job 160593867920, exposed a test-bundle identity defect that invalidates the previous XPC runtime interpretation:
- CoreAudio reported that the test bundle `Mbox2HostProbe.driver` and Apple's `NullAudio.driver` both registered factory UUID `99A15A8B-DA3C-42C3-BD5D-D035A0C2377A`; the test bundle was explicitly reported as **not loaded**.
- The device visible in the audio inventory was Apple's own Null Audio Device, not the test plug-in. The plug-in's XPC attachment code therefore never ran. The LaunchAgent log contained only the intentionally rejected untrusted client (UID 501); it did not contain a CoreAudio peer. The earlier inference that the host could not see the per-user service is not supported by this run. Bootstrap visibility remains untested, not disproven.
- The actual-host POSIX shm job in the same run did load its own probe bundle and again passed the narrow mode-0666 host attach test (host UID 202, marker observed). This remains separate evidence and is unaffected by the XPC bundle collision.

Corrective source commits on PR #58:
- `9645c6c3accd024e42cd4cf29d46705ea8074230`: replaced the copied Apple NullAudio factory UUID in `tools/coreaudio-host-probe/Info.plist` with a unique probe factory UUID, updating both the factory dictionary key and its CFPlugInTypes reference.
- `b6ca1b2c574796f4fa8d0726dee6e48a3c2bba40`: gave the probe's box, device and model UIDs distinct Mbox2HostProbe identifiers so the synthetic test device does not reuse Apple's NullAudio object identities.

GitHub created fresh validation runs for the first fix commit `9645c6c`: XPC run 52008920588, protocol run 52008920561, companion app run 52008920557, and interface probe run 52008920538. They were queued at the last poll. The second identity refinement commit followed and may supersede/restart PR checks; poll the latest head before treating any result as current. The decisive next result is whether the uniquely identified test plug-in loads and logs its own PID/EUID and XPC connection outcome, then whether the LaunchAgent sees the actual CoreAudio host and returns/maps the memory entry.

Do not retain the earlier claim that this XPC failure demonstrated a bootstrap-namespace barrier. The observed failure was the duplicate factory UUID preventing the plug-in from loading. Keep the UID authorization gate unchanged. Do not use privileged services, loosen access controls, or use mode 0666 as a production permission model. No Mbox hardware was accessed.

### Latest hosted build status

At PR #58 head `b6ca1b2c5747`, [protocol tests](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52008929967) passed. The [app workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52008930009) reported failure, while its build job reported cancellation. This does not establish a compile failure. The [XPC](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52008930111) and [interface probe](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52008930000) workflows also reported failure. The app and inspected offline audio source files are unchanged from the previous head. No hardware was accessed.


### Unique CoreAudio probe loads; LaunchAgent XPC handoff still unproven — 27 December 2026

The rerun against PR #58 head `b6ca1b2c574796f4fa8d0726dee6e48a3c2bba40` has now completed. Full logs were inspected, not just the Actions summary.

**What is now established**
- The unique factory UUID correction worked: the audio inventory now contains `Mbox2HostProbeDevice_UID`. This is the synthetic test device from our probe, not Apple's Null Audio Device. The duplicate-factory collision is resolved for this run.
- The actual CoreAudio-host POSIX shm attach test passed again: host PID 1312, UID 202 (`_coreaudiod`), marker observed, `result=PASS`. The test object remains mode 0666 and is only a process-access smoke test, not a production security design.
- The same-user XPC/Mach-memory-entry prototype passed: listener accepted its client, ABI-v2 validation and memory-entry map succeeded, and shared capture/playback data was visible.
- Protocol core tests passed.
- The LaunchAgent XPC test failed. Its service started in `gui/501`, and the deliberate untrusted client was correctly rejected. No actual CoreAudio peer reached the service; there is no `ENGINE: accepted CoreAudio peer` line and no memory-entry marker.
- The job's unified log shows the synthetic device being enumerated, but also CoreAudio warnings that a stream's starting channel number is zero. The log did not expose a usable plug-in-side XPC error or host PID/UID line. Therefore this run does **not** yet prove whether the plug-in's XPC call ran and was unable to resolve the per-user service, or whether the test plug-in initialization path did not reach the call. Bootstrap-namespace visibility remains an open hypothesis, not a finding.
- The log also contains sandbox denials for `avconferenced` reading the installed probe bundle. That is a separate client process and does not establish the CoreAudio host's XPC failure cause.

**Workflow outcomes**
- XPC run 52008930111: LaunchAgent memory-entry job 160806467645 **FAIL**; actual-host POSIX shm job 160806467928 **PASS**; same-user memory-entry job 160806467970 **PASS**; ACL job cancelled.
- Protocol run 52008929967: **PASS**.
- Companion app run 52008930009: build job cancelled; no current build result from this run.
- Interface probe run 52008930000: compile **PASS**; standalone host-access probe job cancelled.
- The cancellations are not build failures and must not be reported as passes.

**Next source/test work**
1. Inspect the CoreAudio probe's stream-property implementation and correct the zero starting-channel metadata in the synthetic probe. Keep this strictly within the CI-only test bundle; do not let NullAudio sample code become production driver architecture by default.
2. Make the plug-in's XPC call observable independently of unified logging (for example, a bounded test-only result channel/file or explicit host-side trace that the CI harness can collect), recording PID/EUID/EGID/ASID and the exact XPC event/reply/timeout. Keep the `_coreaudiod` UID gate unchanged.
3. Distinguish three states in the test result: plug-in not initialized; plug-in initialized but named service lookup/request failed; service received the actual CoreAudio peer but rejected/failed the handoff. Do not label all three as a bootstrap-namespace failure.
4. If the host-side call is confirmed but the per-user service is not reached, then test bootstrap visibility in a controlled, least-privilege way. Do not introduce a LaunchDaemon, privileged helper, broad service namespace or relaxed permissions; those violate project constraints.
5. Keep the POSIX shm host-access result GREEN only for the narrow mode-0666 proof. Continue the separate production-safe discovery/permission/lifecycle design; do not ship mode 0666 or repeat the known-failing POSIX-shm ACL operation.
6. Re-run the companion-app build and full interface-probe workflow on a stable PR #58 head after the current cancellation/supersession churn.

**Work/Codex handover:** PR #59 remains the only shared work queue. The MacBook session should read this update and avoid duplicating the hosted XPC investigation. Its independent priority remains the prepared physical MacBook cooperative ordinary-open test on interfaces 2, 4 and 5, only if the Mbox is connected and the evidence has not already been captured. Before any such hardware test: **PLUG IN THE MBOX 2 BEFORE CONTINUING**. Do not run interface-6 initialization/bulk transfer, vendor requests, configuration changes, reset, streaming, seizure, SIGTERM or launchctl bootout.

**Hardware disclosure:** no physical Mbox hardware was accessed during this ChatGPT pass. All results above are hosted macOS CI using a synthetic AudioServerPlugIn device.


### Durable CoreAudio-host XPC trace added — 27 December 2026

PR #58 implementation commit `79b074e9e9e548a454bc004a25bf61b0594e8094` adds a CI-only durable trace to the synthetic `Mbox2HostProbe.driver` and its LaunchAgent test harness.

- The plug-in writes one append-only record per stage to a harness-precreated `/tmp/mbox2-hostprobe-xpc-trace.log`: AudioServerPlugIn Initialize entry, named-service XPC creation start/null result, connection resumed, XPC event error, dictionary/non-dictionary reply, bounded reply wait outcome, Mach map failure, and successful map.
- Each record captures PID, effective UID/GID, parent PID, and executable path. The harness creates the trace file mode 0666 only for this disposable CI test, prints it before cleanup, and classifies failures as: Initialize not reached; Initialize reached but XPC creation not reached; connection not resumed; or XPC request reached with event/reply/timeout evidence.
- This is test instrumentation only. The mode-0666 trace file is not a production IPC or permission design. No production permissions, UID authorization, LaunchAgent privileges, or service namespace have been relaxed.
- The trace file is pre-created before the CoreAudio bundle is installed/restarted, so the sandboxed host only appends to an existing file. If the host sandbox denies this path, the harness will show an empty trace and unified logs will remain the fallback; this must be evaluated from the run, not assumed.

Fresh PR #58 Actions for this exact head are queued:
- XPC prototype run 52030462923 (critical LaunchAgent host trace job 160875415095; same-user memory entry 160875415029; ACL 160875415073; actual-host POSIX shm 160875415? inspect the workflow job list before recording its exact ID).
- Protocol core tests run 52030462917.
- Interface probe run 52030462932.
- Companion app build run 52030462928.

**Next:** inspect the critical XPC job log first. If the durable trace shows the host reached named-service XPC but no LaunchAgent peer arrives, then and only then isolate service lookup/bootstrap visibility. If it shows Initialize was never reached, investigate plug-in lifecycle/host load. If it shows an event/reply/timeout, use that exact outcome. Keep the existing `_coreaudiod` UID gate unchanged. Also capture the exact CoreAudio warning text and the property selector/query context before changing the synthetic stream's starting-channel implementation.

**Hardware disclosure:** repository/hosted-CI work only; no physical Mbox hardware accessed.


### Durable trace resolves the LaunchAgent XPC failure point — 27 December 2026

The new instrumentation commit `79b074e9e9e548a454bc004a25bf61b0594e8094` has now run in hosted macOS CI. The trace was successfully written by the sandboxed CoreAudio driver host to the pre-created test file; this proves the trace mechanism itself works.

**Decisive host-side evidence (run 52030462923, job 160875415095):**
- AudioServerPlugIn `Initialize` was reached.
- The actual plug-in process was PID 1318, EUID/EGID 202, PPID 1.
- Its executable was `/System/Library/Frameworks/CoreAudio.framework/Versions/A/XPCServices/com.apple.audio.Core-Audio-Driver-Service.helper.xpc/Contents/MacOS/com.apple.audio.Core-Audio-Driver-Service.helper`. This identifies the real host as the separate Core Audio Driver Service helper, not the `coreaudiod` parent process.
- The plug-in reached `xpc_connection_create_mach_service` for `org.mbox2resurrection.CoreAudioMemoryEntryProbe`, and the connection was resumed.
- The XPC event and reply callback both reported `Connection invalid`. The bounded wait was signalled by that error callback; it was not a timeout. The plug-in did not receive a dictionary reply or memory entry.
- The LaunchAgent was running and its listener was ready in `gui/501`; it correctly rejected only the deliberate untrusted test client. It never observed the CoreAudio helper as a peer.
- Therefore the failure is now localized to named-service XPC connection invalidation before a request reaches the LaunchAgent. A per-user/system bootstrap visibility mismatch is the leading explanation: the actual host is a system-managed helper running as UID 202, while the listener is registered in the user's `gui/501` domain. This is strong evidence consistent with a namespace boundary, but the exact launchd lookup error is not directly surfaced by XPC and should still be described as the leading explanation rather than a formally proven kernel/launchd cause.
- This is not a plug-in initialization failure, not a UID rejection by the service, and not a memory-entry map failure. Do not weaken the service UID gate or add a privileged LaunchDaemon to work around it.

**Independent checks on the same head:**
- Actual CoreAudio-host POSIX shm attach job 160875414704: **PASS** (same narrow mode-0666 host-access proof).
- Protocol core tests job 160875415101: **PASS**.
- POSIX shm ACL job 160875415073: **FAIL**, reproducing the unsupported/denied ACL operation; do not repeat this same approach.
- Same-user XPC handoff job 160875415029 was queued at last poll.
- Companion app build job 160875414833 was in progress at last poll.
- Interface probe compile job 160875415287 and standalone host-access job 160875415005 were queued at last poll.

**Stream warning follow-up:** the same host log still reports `Stream starting channel number should not be zero!` and `HALS_UCPlugIn::ObjectGetPropertyData` fails with OSStatus `2003329396` (FourCC `what`, unknown property). The source's starting-channel getter returns 1 and advertises the selector in `HasStreamProperty` and `GetStreamPropertyDataSize`. Do not change the value speculatively. Next add a narrow CI-only trace of stream-property getter calls (object ID, selector FourCC/numeric value, scope/element, requested size, returned status and starting-channel value) to identify which property path CoreAudio actually requests and whether the warning corresponds to the starting-channel getter or a separate unknown selector.

**Architecture implication:** the per-user LaunchAgent Mach-memory-entry route is now a poor candidate under the no-privileged-helper constraint. Keep it as a documented experiment, not the primary production path. The real-host POSIX shm attach remains the demonstrated no-privileged-helper route at the transport-access layer, but its current mode-0666 test setup is not an acceptable production permission boundary. Continue the separate safe-discovery/permission/lifecycle investigation; do not assume that a passing 0666 test is a production solution.

**Work/Codex handover:** read this update before further XPC work. Do not duplicate the host-side trace investigation. The physical MacBook ordinary-open test on interfaces 2, 4 and 5 remains an independent priority if not already captured; obey the existing connection notice and strict read-only/cooperative-open run sheet.

**Hardware disclosure:** no physical Mbox hardware accessed.


### Stream-property query tracing added; full validation restarted — 27 December 2026

PR #58 commit `a1352a3e53adb0104519a305d1dca976307dba18` adds focused CI-only instrumentation to `NullAudio_GetStreamPropertyData`. It records calls for `kAudioStreamPropertyStartingChannel` and any failed stream-property getter, including stream object ID, numeric selector, scope, element, requested buffer size, returned status, and returned starting-channel value. It does not change the synthetic stream's reported value or property behavior.

This is intended to identify the exact property selector behind CoreAudio's `starting channel number should not be zero` warning and the separate `what` (unknown property) status, rather than guessing that the existing value-1 getter is wrong.

New checks for head `a1352a3e53adb0104519a305d1dca976307dba18` are queued:
- XPC prototype run 52030668020: LaunchAgent host job 160876106568; actual-host POSIX shm job 160876106427; same-user memory-entry job 160876106569; ACL job 160876106751.
- Protocol core tests run 52030667925, job 160876105936.
- Interface probe run 52030667902: compile job 160876109590; standalone host-access job 160876109333.
- Companion app build run 52030667974, job 160876106011.

The preceding durable-trace run (head `79b074e9`) produced the first conclusive host identity and XPC error evidence. The latest source change only adds stream-property tracing; it does not alter the XPC test path. Continue to keep the LaunchAgent route classified as a failed experiment with a strong per-user/system namespace explanation, not as a production candidate. POSIX shm remains the leading no-privileged-helper transport candidate only at the host-access proof layer; safe discovery and permissions remain unresolved.

No Mbox hardware accessed.


### New no-privileged-helper IPC candidate: authenticated Unix socket + FD passing — 27 December 2026

The actual CoreAudio helper is confirmed to run as UID 202 and can map a test POSIX shm object, while its named XPC connection to a per-user LaunchAgent fails with `Connection invalid`. A new test-only IPC candidate is worth validating before accepting mode-0666 shared memory or abandoning the no-helper constraint:

1. A normal per-user LaunchAgent listens on a Unix-domain stream socket in a short path under `/tmp`. The socket pathname may need permissive connect mode for the system helper to reach it; that alone is not the security boundary.
2. On accept, the service checks kernel-supplied peer credentials (`getpeereid`, `LOCAL_PEERPID`) and obtains the peer audit token via macOS `LOCAL_PEERTOKEN`.
3. Use Apple's Security code-signing APIs with the audit token (`kSecGuestAttributeAudit` / `SecCodeCopyGuestWithAttributes`) to validate the actual Core Audio Driver Service helper's signing identity. Do not trust a PID or UID alone.
4. Only after authentication, the service passes an already-open POSIX shm file descriptor to the helper with `SCM_RIGHTS`. The object remains mode 0600 and can be unlinked after creation; the receiving helper maps the transferred descriptor without reopening the name or requiring POSIX-shm ACLs.
5. The plug-in writes a test marker and acknowledges it over the socket. This is control-plane setup only; production audio data remains in shared memory and no socket operation enters realtime IO callbacks.

**Evidence supporting feasibility (not yet a working project test):**
- macOS XNU's `sys/un.h` defines `LOCAL_PEERTOKEN` as the peer audit-token socket option, alongside peer credential/PID options: https://www.newosxbook.com/src.php?file=%2Fbsd%2Fsys%2Fun.h&tree=xnu
- Apple's Security API documents `kSecGuestAttributeAudit` as the audit-token guest attribute used with `SecCodeCopyGuestWithAttributes`: https://developer.apple.com/documentation/security/guest-attribute-dictionary-keys
- Apple's `getpeereid` documentation states peer effective UID/GID are kernel-supplied credentials from connect/listen time: https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man3/getpeereid.3.html
- A successful CoreAudio-host connection to an arbitrary filesystem Unix socket is **not** established. The helper sandbox may deny it; a hosted test must decide this before any architecture commitment.

**Next experiment:** add a separate disposable CI-only socket/SCM_RIGHTS probe alongside the existing XPC test. First prove the helper can connect to the LaunchAgent's Unix socket and return authenticated peer credentials/audit token. Then prove mode-0600 shm FD transfer and mapping. If socket connect is denied, stop this path and record the sandbox denial; do not broaden permissions or add a privileged daemon.

This candidate is not production-approved and does not change the primary architecture decision yet. No physical Mbox hardware accessed.


### Unix-domain socket peer-credential reachability probe added — 27 December 2026

PR #58 head now includes a disposable test of an alternative to the failed per-user Mach-service XPC path:
- The ordinary per-user LaunchAgent starts a filesystem Unix-domain socket at `/tmp/mbox2-hostprobe-unix.sock`, mode 0666 for this isolated CI experiment.
- The sandboxed AudioServerPlugIn host attempts to connect and sends a one-byte probe.
- The service retrieves peer EUID/GID with `getpeereid`, PID with `LOCAL_PEERPID`, and the kernel peer audit token with `LOCAL_PEERTOKEN`. It returns `AUTH_OK` only when the peer UID is the expected `_coreaudiod` UID and all credential/token calls succeed.
- The plug-in writes connect/authentication outcomes to the durable trace file. The service removes its socket on shutdown; the test harness removes any leftover path during cleanup.
- This first stage tests only socket reachability and kernel credential/audit-token delivery. It does not yet transfer a shared-memory descriptor or validate the peer's code signature. The next stage, only if this passes, is code-signature validation followed by SCM_RIGHTS transfer of a mode-0600 shared-memory FD.
- The socket's mode 0666 is a temporary connectability test, not a production security boundary. No production IPC permissions or authorization rules have changed.

Implementation commits: `f5f3a586c78c65d8d9e10f71e97684a316a6cadd` (socket listener/client probe) and `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b` (explicit Darwin socket/audit headers and leaner service link).

The first Actions run created for the socket probe is XPC run 52030875396; its critical host job is 160876779666. The protocol core test run 52030875283 passed. Other jobs are queued; inspect the host log before claiming socket reachability. The current branch head is `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b`; verify that the queued workflow checks actually cover this latest head before accepting results.

No Mbox hardware accessed.


### MacBook Work-session tasks — 27 December 2026

These are deliberate, independent tasks for the MacBook Work/Codex session. Read PR #59 and PR #58's latest head before starting. Do not repeat the CI-only XPC trace or Unix-socket implementation already in PR #58.

**Task A — physical cooperative USB ownership evidence (highest-value hardware task; still outstanding unless already recorded elsewhere):**

1. Before any Mbox operation, display: `PLUG IN THE MBOX 2 BEFORE CONTINUING`.
2. Confirm the standard Mbox 2 is connected and identify it by VID `0x0dba`, PID `0x3000`, bcdDevice `0x0138`. If it is not connected, stop without attempting the test.
3. Use the existing companion-app Diagnostics cooperative ordinary-open test. Preserve the existing app and rollback copy. Test interfaces 2, 4 and 5 independently; continue to the next interface if one fails.
4. Collect a fresh read-only IOKit ownership inventory immediately before and after each attempt. Record ordinary open result and exact IOReturn, service-interest notifications (`kIOMessageServiceIsAttemptingOpen`, `kIOMessageServiceWasClosed`), whether any observed request used `kIOServiceSeize` (must be no), and bounded retry result.
5. This test may attempt ordinary interface opens and register notifications, but must not send vendor requests, alter configuration or alternate settings, reset/re-enumerate the device, start audio, seize interfaces, signal/stop/bootout `usbaudiod`, or write firmware.
6. Stop after evidence capture. Commit the raw logs and concise interpretation to a dedicated evidence file and update this PR #59 with the result. Do not claim that a failed open proves all ordinary-access options impossible; correlate it with owner PID and close notifications.

**Task B — independent static review of the new IPC candidate (no hardware required):**

1. Review PR #58 head `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b` and its current Actions run `52030926225`. Do not reimplement the same probe.
2. Check whether the Unix-socket listener's peer credentials and audit-token handling are correct for Darwin ABI/types, and whether all error paths close accepted descriptors and remove stale socket paths.
3. Review the proposed audit-token code identity check against Apple's `SecCodeCopyGuestWithAttributes` plus `SecCodeCheckValidity` APIs. Confirm the exact expected CoreAudio helper identity from the existing trace; do not authorize by UID/PID alone.
4. Prepare (but do not implement until the CI socket-connect test passes) a narrowly scoped `SCM_RIGHTS` transfer of an already-open mode-0600 shared-memory descriptor, including length/generation validation and negative tests. No world-readable shared memory, privileged helper, LaunchDaemon, or weakened sandbox.
5. Report findings and any concrete defects in PR #58 comments or a focused code change, then update this canonical plan. Do not duplicate work if the CI test has already moved on.

**Coordination rule:** ChatGPT's current CI work is the socket reachability experiment and hosted validation. The MacBook session owns the physical cooperative USB evidence and independent code review. If the host socket CI result is still queued, Task B is review-only; do not assume the socket path works. The physical test is not required to begin Task B.

**Current hosted status at handover:** PR #58 head `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b`; protocol-core tests passed; companion-app build passed; interface-probe compile and regression tests passed. Unix-socket/CoreAudio-host job `160876946440`, other XPC jobs, and standalone host-access job `160876950560` remained queued at the last poll. No physical Mbox hardware accessed by this session.


### Static review of first Unix-socket probe — 27 December 2026

Reviewed the current PR #58 socket listener source at `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b`. This is a disposable reachability experiment, not a secure production endpoint. Findings for the next iteration:

- The server obtains `audit_token_t` via `LOCAL_PEERTOKEN` and checks UID/PID/token-call success, but it does **not yet validate the audit token's code identity**. `AUTH_OK` currently means only that the kernel returned the expected UID and peer metadata. It must not authorize descriptor transfer.
- Apple's current Security API supports audit-token process identification using `kSecGuestAttributeAudit` with `SecCodeCopyGuestWithAttributes`, followed by `SecCodeCheckValidity` against a narrowly scoped requirement. Apple's Security source also exposes `SecCodeCreateWithAuditToken`; verify SDK availability/deployment target before choosing it. A PID-only lookup is explicitly inferior because PID reuse creates a race.
- The current listener uses a world-connectable `/tmp` pathname, performs a blocking one-byte `recv`, and has no per-client timeout or explicit maximum concurrent-client policy. Acceptable only for the isolated CI reachability probe. Production should use a private, unpredictable socket path where feasible, bounded poll/read deadlines, strict message framing, and robust descriptor cleanup.
- `LOCAL_PEERTOKEN` is retrieved but not yet compared against the PID/EUID returned by the other kernel interfaces. In the next test, cross-check audit-token PID/UID fields against `LOCAL_PEERPID` and `getpeereid` before asking Security to validate the process.
- The current socket response is a short string and no `SCM_RIGHTS` transfer exists. Keep this separation: first prove connection; then add code identity validation; only then add FD transfer. Never let a mere `AUTH_OK` from the current probe trigger a shared-memory handoff.
- The detached server thread has no orderly shutdown path in the test service; cleanup currently relies on process termination and harness unlink. Fine for the disposable test, but production lifecycle needs explicit shutdown, socket ownership checks, and stale-path handling.

**CI status check:** workflow run `52030926225` is still reported by GitHub as `queued`; all four jobs are queued and logs are not yet available (log endpoint returns BlobNotFound). This is not a test failure or a passing result. The separate interface-probe compile/regression job `160876950245` passed, and companion app build job `160876949472` passed. The standalone host-access job `160876950560` remains queued.

**Next ChatGPT-owned work:** wait for the socket host test to execute; if it passes, implement a separate code-signature-validation stage with positive/negative identity tests before any descriptor transfer. If it fails, capture errno and stop the socket route. Do not broaden sandbox permissions or use a privileged helper.

No physical Mbox hardware accessed.

### Latest app and protocol CI refresh

At PR #58 head `f563c9240528`, the [companion build](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52030926226), [protocol tests](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52030926228) and [interface-probe workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52030926227) reported success. The [XPC workflow](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52030926225) reported failure. The app and inspected standalone audio sources are unchanged from the previous head. No hardware was accessed.


### Hosted IPC reachability result — 27 December 2026

The latest XPC workflow (run `52030926225`, PR #58 head `f563c9240528a23d9a7bf6038e08fbd89f4bfe5b`) has completed. Its results materially change the socket candidate assessment:

- **Unix-domain socket reachability: PASS.** The real AudioServerPlugIn host connected to the ordinary per-user LaunchAgent's filesystem Unix socket. The LaunchAgent logged peer EUID/GID `202/202`, peer PID `1332`, successful `LOCAL_PEERTOKEN` retrieval with a 32-byte token, and `unix_peer_auth_result=AUTH_OK`. This is direct hosted evidence that the CoreAudio helper can reach this socket despite the earlier named Mach-service XPC connection returning `Connection invalid`.
- The host executable was the expected system helper path `/System/Library/Frameworks/CoreAudio.framework/Versions/A/XPCServices/com.apple.audio.Core-Audio-Driver-Service.helper.xpc/Contents/MacOS/com.apple.audio.Core-Audio-Driver-Service.helper`. Its EUID/EGID were 202 and parent PID was 1.
- The XPC portion of the same job still reports failure because the plug-in's separate named Mach-service XPC request does not complete. Do not conflate that XPC failure with the successful Unix-socket connection; the socket test evidence is explicit in the LaunchAgent log.
- The negative socket-client test was rejected: an untrusted same-user client at UID 501 was refused because the expected CoreAudio UID is 202.
- **CoreAudio-host POSIX shm attach: PASS.** Job `160876946313` shows the actual host opened, mapped and wrote the engine-created region; host PID 1241, UID 202, marker observed. This used mode 0666 and proves access only, not safe production permissions.
- **POSIX shm ACL: FAIL / unsupported in this environment.** Job `160876946179` validated the ACL object and successfully applied it to a regular file, but `shmctl`-equivalent POSIX shm ACL application returned `errno=22`; no cross-UID reopen was attempted. Do not pursue POSIX-shm ACL as the privacy boundary.
- **Standalone IOUSBHost access probe build/signing: PASS.** Job `160876950560` built an arm64 macOS 15 executable, verified its ad-hoc signature, and uploaded artifact `17943809259`. This is not a hardware access result.
- The same-user memory-entry job was cancelled in this run; its previous independent passing result remains the only positive evidence for that test. Do not count this cancelled attempt as a new pass.

**Decision:** retain the Unix socket as the leading no-privileged-helper control-plane candidate. The next stage is not FD transfer yet. First implement a separate audit-token identity validation probe:
1. Parse the returned audit token and cross-check its PID/UID against `LOCAL_PEERPID` and `getpeereid`.
2. Resolve the peer from the audit token using the supported Security API for the minimum macOS deployment target (evaluate `SecCodeCopyGuestWithAttributes` with `kSecGuestAttributeAudit`; verify SDK availability for `SecCodeCreateWithAuditToken`).
3. Validate a narrow Apple-signed code requirement and the exact helper identifier/path observed above. Do not authorize by UID/PID alone.
4. Include a positive CoreAudio-helper case and negative same-UID client, wrong-identifier, and malformed-token cases.
5. Only after that passes, add a separate `SCM_RIGHTS` test passing an already-open mode-0600 shared-memory FD, then verify the receiver's mapping and generation/length checks. No world-readable shared memory, no weakened sandbox, no LaunchDaemon or privileged helper.

Keep the socket path disposable until bounded framing/timeouts, private endpoint ownership, orderly shutdown, and robust descriptor cleanup are implemented. No production handoff is authorized by the current `AUTH_OK` string.

**MacBook Work-session coordination:** retain Task A (physical cooperative USB ownership evidence on interfaces 2, 4 and 5) as the highest-value independent hardware task. Task B (independent review of the socket/audit-token code) should now review this completed CI result and check the audit-token field layout / Security API requirements; do not duplicate the reachability probe. No physical Mbox hardware accessed by this ChatGPT/CI work.

### Audit-token code-identity validation probe submitted — 27 December 2026

Following the successful socket reachability result, PR #58 now contains the next isolated validation stage (no descriptor transfer yet):

- The LaunchAgent receives the peer audit token through `LOCAL_PEERTOKEN`.
- It extracts EUID and PID through the public BSM `audit_token_to_au32` routine and requires them to match the independently supplied `getpeereid` and `LOCAL_PEERPID` values.
- It then resolves the process using `SecCodeCopyGuestWithAttributes` with `kSecGuestAttributeAudit` and validates the dynamic code identity with `SecCodeCheckValidity` against `anchor apple and identifier "com.apple.audio.Core-Audio-Driver-Service.helper"`.
- Only a successful code-signature validation can now return `AUTH_OK`; UID/PID/token presence alone returns `AUTH_NO`.
- The test service links the Security and CoreFoundation frameworks. No shared-memory FD is sent and no production code path is changed.

The helper identifier is corroborated by macOS process sample reports identifying the executable as `com.apple.audio.Core-Audio-Driver-Service.helper`. Apple documents `SecCodeCopyGuestWithAttributes`, `kSecGuestAttributeAudit`, and `SecCodeCheckValidity`; Apple's Security implementation also provides `SecCodeCreateWithAuditToken`, but this probe uses the public attribute-dictionary API to keep SDK/deployment compatibility explicit.

Implementation commits on PR #58:
- `12de45e6f681f8adfcb70221024f3c26d477e4eb` — audit-token PID/EUID cross-check and Security identity validation.
- `8e9e5f54dfb4d00360a171c94e69ba2d0e583793` — link Security/CoreFoundation for the validation probe.

CI for this head has been triggered:
- XPC workflow `52038416918` — queued.
- Protocol core tests `52038416923` — pending.
- Companion app build `52038416924` — pending.
- Interface-6 status probe workflow `52038416957` — queued.

**Gate:** do not add `SCM_RIGHTS` or mode-0600 shared-memory descriptor transfer until the CoreAudio positive identity test passes and the negative same-UID client remains rejected. If the exact identifier requirement fails, inspect the actual signing identifier from the audit-token-resolved SecCode object; do not weaken the requirement to Apple-anchor-only or UID-only. Add explicit wrong-identifier/malformed-token negative tests in the next iteration if the initial compile and positive path pass.

No physical Mbox hardware accessed.

## Super-pass handover — 27 December 2026

Current implementation line remains PR #58 (`integration/pcm24-reconciled-2026-12-26`); this section is the only new shared queue/handover. Do not merge PRs or create a parallel roadmap.

### ChatGPT-owned changes in this pass

1. **Audit-token Security API compile correction.** The first identity-validation build exposed missing declarations for Security status constants and `SecRequirementCreateWithString`. Added `Security/SecBase.h` and `Security/SecRequirement.h` to the test service. This is a compile fix only; identity validation has not yet passed on CI.
2. **Corrected the negative-test coverage.** The earlier untrusted client was an XPC client, not a Unix-socket client. It tested the XPC listener's UID rejection and did not prove the socket server rejects a same-UID process with the wrong code identity. Added `launchagent-memory-entry-untrusted-socket-client.c`, run as `_coreaudiod`, so UID matches the expected host UID and the Security code-identity requirement is the deciding check.
3. **Separated the socket pass gate from the failed Mach XPC experiment.** The host harness now waits for `auth_result=AUTH_OK` from the real CoreAudio helper and requires a corresponding `auth_result=AUTH_NO` for the same-UID negative client. It no longer requires the unrelated XPC memory-entry watchdog marker to pass the socket test. Named Mach-service XPC outcome is still printed separately.
4. **Fixed a companion-app diagnostic formatting bug.** The Core Audio stream inventory had three double-escaped Swift interpolation sequences. This meant stream direction/active state and some OSStatus text were emitted literally, and `directionText`/`activeText` were reported unused. Corrected the interpolation so diagnostics display actual values.
5. **Kept the production gate closed.** No `SCM_RIGHTS`, shared-memory FD transfer, privileged helper, LaunchDaemon, dext, seize, firmware operation, or Mbox USB action was introduced.

Implementation commits are on PR #58, latest head `c44eaceb1a1ca06aa7c170f0495d469353230de6`. The relevant sequence includes `d3d1e87` (Security headers), `099fd22` (Swift inventory interpolation), `672f9b9` (same-UID socket negative client), `00bfd0a` (harness integration), `aeeae12` (separate socket pass gate), `7141761` (client source newline correction), and `c44eace` (service log newline correction).

### CI state for latest head

- Mach memory-entry / CoreAudio host workflow: `52038924738` — queued at last check. This contains the real host positive identity test and same-UID wrong-identity negative test.
- Protocol core tests: `52038924742` — in progress at last check. The immediately preceding run on `2fe6be5` passed.
- Companion app build: `52038924927` — queued. It includes the stream-inventory interpolation correction.
- Interface-6 probe compile/package: `52038924777` — queued.
- Earlier audit-token attempt failed at compile because the two Security headers were missing. Do not count that as a runtime identity failure. The header correction is now in the current head; latest host workflow is the validation gate.
- Earlier mode-0600 POSIX-shm ACL attempt returned `errno=22`; do not retry ACL as the access-control solution.

### MacBook Work/Codex tasks while the user is away

Work/Codex must read this PR #59 section and PR #58 latest head before starting. Do not duplicate the ChatGPT-owned hosted CI/authentication work.

**Task A — physical cooperative USB ownership evidence (highest priority; only if the Mbox is physically connected).**
- Before any operation, display `PLUG IN THE MBOX 2 BEFORE CONTINUING`; confirm VID `0x0dba`, PID `0x3000`, bcdDevice `0x0138`; stop if not present or not the standard Mbox 2.
- Preserve the current app and rollback copy. Use the existing Diagnostics cooperative ordinary-open test on interfaces 2, 4 and 5 independently; continue after a failure.
- Capture fresh read-only IOKit ownership inventories immediately before and after each attempt. Record ordinary open result and exact IOReturn; `kIOMessageServiceIsAttemptingOpen` and `kIOMessageServiceWasClosed`; whether any observed open used `kIOServiceSeize` (must be no); and bounded retry outcome.
- No vendor requests, config/alternate changes, reset/re-enumeration, audio start, `usbaudiod` manipulation, force-quit, `launchctl bootout`, seizure, or firmware operation. Stop after evidence capture and commit raw logs plus interpretation to PR #59.
- If the device is absent, do not ask the user or wait indefinitely; do static review tasks below and record the hardware task as blocked by physical availability.

**Task B — independent review of the current socket identity test.**
- Review PR #58 head `c44eace` service and harness. Verify `audit_token_to_au32` field extraction, equality against `getpeereid` and `LOCAL_PEERPID`, `SecCodeCopyGuestWithAttributes(kSecGuestAttributeAudit)`, and the exact Apple code requirement.
- Confirm the new `_coreaudiod` same-UID negative client reaches the socket path and fails at code identity rather than UID. Check that the positive CoreAudio helper returns `AUTH_OK` only after Security validation. Report actual CI evidence; do not weaken the requirement or treat UID/PID as identity.
- Check that the harness's pass gate is socket-specific and the named XPC failure is reported separately. Do not add FD transfer unless the positive and negative cases both pass.

**Task C — non-realtime USB transport-to-ring integration review / implementation.**
- Inspect `Mbox2IOUSBHostIsochronousTransport.swift`, `protocol/include/mbox2/usb_packet_ring_adapter.h`, `packed_s24_capture_pair.h`, `packed_s24_playback_ring.h`, and `pcm_ring_bridge.h`.
- Prepare or implement a small non-realtime worker adapter that maps completed interface-4 and interface-5 two-transaction AdaptiveRead results into the paired packed-S24 capture rings, then drains the common four-channel sample range into ABI-v2 capture; map time-addressed HAL playback frames back into packed-S24 USB OUT payloads before enqueue.
- Preserve the exact Mbox wire format S24_3BE, 2 x 3-byte stereo sample frames per packet geometry, independent capture completion handling, common paired read cursor, generation fencing, and zero-fill/underrun semantics.
- Add deterministic tests using synthetic completions only. No USB open, interface selection, alternate setting, device reset, audio streaming, or hardware is required for this coding task.
- Do not change interface discovery/ownership policy or call the adapter from a CoreAudio realtime callback. Keep transfer completion copying on the existing non-realtime completion queue.
- If the current source does not provide enough information to derive expected sample frames or playback sample times safely, stop at a precise interface design note rather than guessing.

**Task D — companion diagnostics review.**
- Inspect the latest app build warnings after the interpolation fix. Check that stream direction, active state, virtual/physical format and OSStatus values are actually rendered; fix only demonstrable diagnostics defects and add tests where practical.
- Keep Diagnostics in the development DMG. Do not remove debug/diagnostic code while the physical stream and 24-bit capture gates remain red.

### Current truth / user constraints

- The real CoreAudio helper has connected to the per-user Unix socket in the earlier reachability run. The audit-token code-signature check is not yet validated; the latest workflow must prove it.
- POSIX shm mode 0666 proved host access but is not an acceptable privacy boundary. Mode-0600 FD passing over the authenticated socket remains a possible next experiment only after identity validation.
- No actual Mbox hardware was accessed by this pass. Physical interface ownership and end-to-end four-input/two-output 24-bit audio remain unproven.
- Continue to exclude SIP changes, forced ownership/seizure, usbaudiod manipulation, privileged helpers/LaunchDaemons, kernel extensions, DriverKit/dext in the main plan, paid Developer ID assumptions, and firmware writes.

**Physical-test app artifact note:** the latest already-successful companion app package suitable for the cooperative ownership diagnostic is build #270, workflow run `51928603516`, artifact ID `17904589987` (`mbox2-control-local-app-macos`, source head `3c99721d7d9b`). It contains the diagnostics UI/code and is ad-hoc signed. Use it only if no newer successful app artifact is available when Work begins. The newer app build for PR #58 head `c44eace` is queued and must not be treated as available until it completes. The older build is a test companion app only, not a driver installer.
### Super-pass CI refresh — latest PR #58 head

Latest PR #58 head after the socket framing fixes: `035d7d3b8ef337c0b5fa6df17c29360fe18dbdd7`.

- The socket host and negative client now read the complete seven-byte response rather than assuming one `recv` returns the entire stream message.
- The audit-token service log now emits a real newline-delimited record, allowing the harness to reliably match `auth_result=AUTH_OK` and `auth_result=AUTH_NO`.
- Latest-head workflows: Mach/CoreAudio identity test `52039088327` queued; app build `52039088322` queued; protocol tests `52039088317` pending; interface probe `52039088335` queued.
- The immediately preceding protocol run on head `c44eace` passed (`52038924742`). The app build on earlier head `8eb6571` was cancelled when the next commit arrived; it is not a pass or failure. No app build for the corrected stream-inventory interpolation has completed yet.
- The previous interface compile on head `c44eace` passed, but its standalone host-access packaging job had not completed. Latest-head interface workflow is queued.

Do not push further changes to PR #58 while these latest-head jobs are queued unless a concrete defect is found; avoid repeatedly cancelling the Mac runners. The remaining work queue is in the MacBook tasks above and the latest hosted CI gates.
### Final super-pass CI observation

At PR #58 head `035d7d3b8ef337c0b5fa6df17c29360fe18dbdd7`, protocol core tests completed successfully in workflow `52039088317` (job `160903358413`). The other latest-head jobs remain queued: Mach/CoreAudio identity workflow `52039088327` (including job `160903355907`), companion app build `52039088322` (job `160903360128`), and interface probe workflow `52039088335` (compile job `160903360178`, host-access package job `160903360407`). Do not call these queued jobs passes or failures. The app build has not yet confirmed the Swift diagnostic interpolation fix, and the Mach workflow has not yet compiled/exercised the audit-token identity path.

## Super-pass CI refresh — 27 December 2026 (second pass)

PR #58 remains at implementation head `035d7d3b8ef337c0b5fa6df17c29360fe18dbdd7` before the BSM link correction below. The pull-request merge ref tested by Actions was `394f92a1263ac28ea5a3c00e05d5cc469ba473ae`.

### Newly verified hosted results

- **Protocol core tests:** PASS, workflow `52039088317`, job `160903358413`.
- **Companion app:** PASS, workflow `52039088322`, job `160903360128`. The corrected Swift stream-inventory interpolation compiles and the ad-hoc signed app artifact was uploaded: artifact ID `17946783761`, name `mbox2-control-local-app-macos`, source head `035d7d3b8ef337c0b5fa6df17c29360fe18dbdd7`. This includes Diagnostics; it is not a driver installer.
- **Interface probe compile/type-check:** PASS, workflow `52039088335`, job `160903360178`, including IOUSBLib bridge compile, Swift parse/type-check, isochronous transport type-check, and frame-scheduler regression tests.
- **Standalone interface host-access package:** job `160903360407` was cancelled; do not count it as a pass.
- **Mode-0600 POSIX shm ACL experiment:** FAIL as expected, job `160903355522`. Log confirms regular-file ACL set succeeds, but POSIX shm ACL set returns errno 22; CoreAudio reopen was not run. Keep this route abandoned; do not retry the ACL approach.
- **Audit-token/CoreAudio host identity test:** FAIL at link time, job `160903355907`, before runtime. The exact linker error is undefined symbol `_audit_token_to_au32`. This is a missing BSM link dependency, not a failed Security code-identity check and not evidence about the Apple code requirement.
- **Actual CoreAudio-host POSIX shm attach:** the separate job `160903355807` passed on this run, but remains a mode-0666 test-only attach proof and not a production security design.
- **Same-user memory-entry job:** still queued when inspected; no new result claimed.

### ChatGPT-owned correction submitted

On PR #58 branch `integration/pcm24-reconciled-2026-12-26`, commit `2142ea71a92ecdb34f7ecab0e438daf36ab3a04a` adds `-lbsm` to the LaunchAgent service compile command in `tools/coreaudio-host-probe/run-coreaudio-host-launchagent-memory-entry-probe.sh`. This links the public BSM audit-token conversion routine referenced by the service. It is a narrow build-system correction; the identity logic, expected Apple identifier, UID/PID cross-check and negative test are unchanged. Fresh CI must prove it compiles before any runtime conclusion is drawn.

### Immediate next gates

1. Inspect fresh PR #58 CI after commit `2142ea7`: first verify the CoreAudio-host identity job compiles and runs; require real helper `AUTH_OK` and same-UID wrong-identity `AUTH_NO` before considering any descriptor passing.
2. Keep the failed POSIX shm ACL path parked. Do not use mode 0666 as a production permission model. Only after the authenticated socket identity gate passes, separately design and test mode-0600 shared-memory FD transfer with `SCM_RIGHTS`, bounded framing, cleanup and mapping validation.
3. Preserve the successful app artifact `17946783761` for the cooperative diagnostics task if Work needs a known-good build. No Mbox hardware was accessed by these hosted jobs.
4. Continue the MacBook Work tasks already listed above, especially physical cooperative interface 2/4/5 evidence if the Mbox is connected and the non-realtime transport-to-ring adapter review. Do not duplicate the CI identity fix.

No PR was merged. No physical Mbox hardware was accessed. The real 4-in/2-out 24-bit audio gate remains RED / NOT DEMONSTRATED.


### Corrected-head CI started — 27 December 2026

After PR #58 commit `2142ea71a92ecdb34f7ecab0e438daf36ab3a04a` (BSM link correction), fresh PR workflows were observed:

- Protocol core tests `52042392231`, job `160913930275`: **PASS**.
- Actual CoreAudio-host POSIX shm attach `52042392223`, job `160913930387`: **PASS** (still the isolated mode-0666 test-only attach, not a production permissions solution).
- Critical CoreAudio-host audit-token identity job `160913930638`: **QUEUED** at last check; no identity pass/fail claim yet.
- Mode-0600 ACL rerun `160913930650`: **QUEUED**; prior errno 22 result remains the established reason not to pursue this route.
- Same-user memory-entry job `160913930714`: **QUEUED**.
- Companion app build `52042392255`, job `160913930391`: **QUEUED**; previous app build on the prior head already passed and produced artifact `17946783761`.
- Interface probe compile `160913930607` and standalone host-access job `160913930906`, workflow `52042392257`: **QUEUED**.

Do not call queued jobs passes. The next highest-value result remains the corrected audit-token host job; descriptor passing remains gated on positive real-host code identity and same-UID negative rejection.


## Engineering integration audit — 27 December 2026 (large pass)

### Existing work is further along than the roadmap shorthand suggests

A source-level audit of PR #56's consolidated integration branch confirms that the pure C transport adapters and the shared float32 bridge already exist:

- `protocol/include/mbox2/usb_packet_ring_adapter.h` implements bounded two-transaction AdaptiveRead completion ingestion into either packed-S24 capture ring, including generation checks, offset/length validation, whole-request capacity preflight, short-packet zero-fill, per-frame error silence and separate aggregate-transfer failure.
- The same header implements packed playback ring to contiguous S24_3BE USB OUT payload copying, with absolute sample-time lookup and silence for missing frames.
- `protocol/include/mbox2/pcm_ring_bridge.h` implements paired interface-4/interface-5 capture drain to four-channel float32 ABI-v2 transport and the reverse float32 playback to packed-S24 ring bridge.
- `protocol/tests/usb_packet_ring_adapter_tests.c` already covers partial capture, per-frame errors, malformed offsets, all-or-nothing capacity preflight, playback packet geometry, missing-frame silence and stale generations.

These are offline/tested building blocks, not a live engine. The missing integration is not another C adapter: it is a production-owned worker that holds the ring state/slot memory and connects real IOUSBHost completion and submission lifetimes to these helpers.

### Exact Swift-to-worker information gap (do not infer it)

The current `Mbox2IOUSBHostIsochronousTransport.swift` returns `requestID`, aggregate transfer status, per-transaction offset/requested/transferred bytes/status/timestamp and copied payload. It does **not** carry the request's explicit expected sample-frame count for each of the two AdaptiveRead transactions, the engine generation, or the absolute sample-time interval assigned when the request was composed.

The C adapter requires each transaction's `expected_sample_frames`; the paired capture reader also needs the two interface streams to represent a common absolute sample timeline. A completion timestamp is expressly not a safe substitute for that timeline, and transferred byte count is not a safe way to infer expected frames for short packets. Therefore the next implementation must preserve the submit-time request metadata in a request context keyed by transport request ID, then reconstruct the C completion struct from that context plus the returned transaction result. Generation must be checked before any ring write. Interface 4 and 5 must have independent request contexts but be assigned corresponding sample ranges from the same transport clock/cadence scheduler.

Playback likewise needs a known absolute sample-time range and a scheduled first USB frame number before it can safely compose the two transaction payload. The existing frame scheduler and hardware clock anchor can supply a framework, but no production stream-start/clock-lock contract has yet been proven against the Mbox.

### Required integration shape and acceptance tests

1. Add an engine/worker-owned request context for each accepted AdaptiveRead request: generation, interface number (4 or 5), two expected sample-frame counts, absolute first sample time, exact per-frame byte geometry, and request ID. Retain it until completion or a documented failed-enqueue rollback.
2. On the non-realtime completion queue, validate the callback matches the retained request context, construct `Mbox2AdaptiveReadCaptureCompletion`, and call the C adapter for that interface's packed ring. Do not call this from the IOUSBHost completion callback itself or a CoreAudio realtime callback.
3. Once both interface rings have a common ready range, call `Mbox2PackedCapturePairDrainToTransport` to publish four-channel capture. The pair's common read cursor is authoritative; do not consume one interface ahead of the other.
4. For playback, choose the absolute sample-time range from the engine clock contract, read/convert float32 playback into packed S24, then copy the exact packed packet into the scheduled interface-2 OUT request. Keep the first USB frame number explicit.
5. Add synthetic worker-level tests for: mismatched interface completions; out-of-order completion; short packet with preserved expected sample timeline; stale generation after stop/restart; enqueue failure releasing metadata; callback after shutdown; 44.1/48 kHz alternating packet counts; paired capture waiting for the slower interface; playback underflow silence; and no partial publication on invalid metadata.
6. Keep USB access opt-in and gated behind the separate ordinary-interface-ownership proof. No hardware or USB action is part of these synthetic tests.

**Important boundary:** do not implement a speculative Swift-to-C adapter by deriving expected frames from returned byte counts or callback timestamps. If the upstream request scheduler cannot provide stable sample-time assignment, first implement and test that scheduler contract in isolation; do not claim the live transport is wired.

### Current branch/CI observation for this pass

PR #58 implementation head remains `2142ea71a92ecdb34f7ecab0e438daf36ab3a04a`; PR #56 source head remains `6851ecd9854cf4c858170c4ccde16c996f332c19`. Corrected-head protocol tests passed (run `52042392231`); the CoreAudio-host POSIX shm attach and same-user memory-entry test passed (jobs `160913930387` and `160913930714`). At the time of this note the critical audit-token host job `160913930638` was in progress; no result is claimed. Interface probe compile job `160913930607` passed, but standalone host-access job `160913930906` remained queued. Companion app rebuild job `160913930391` remained queued. No hardware accessed.


### Audit-token harness follow-up — 27 December 2026

The corrected-head identity job `160913930638` (run `52042392223`) compiled successfully after adding `-lbsm`, bootstrapped its LaunchAgent, and passed the pre-existing untrusted-XPC-client rejection. It then failed before the new same-UID socket test could execute: `sudo: unable to execute .../tmp.../launchagent-memory-entry-untrusted-socket-client: Permission denied`. The executable was inside the runner's private `mktemp -d` directory, which the `_coreaudiod` account cannot traverse. This is a test-harness staging/permissions issue; it is not a positive or negative code-identity result. The real CoreAudio plug-in was not yet installed/launched in this run, so no `AUTH_OK` claim is possible.

PR #58 correction commit `89ed8227e84c1a84f890483155fde4a737c2af16` now copies only the standalone negative-test binary to a unique `/tmp` file, sets mode 0755, runs it as `_coreaudiod`, and removes it in the harness cleanup. The private build directory remains private; no identity requirement or UID gate was weakened. Fresh workflows triggered on this commit: XPC `52043095615`, protocol `52043095649`, companion app `52043095599`, interface probe `52043095588`; all were queued at observation. Inspect the new XPC job for both the same-UID `AUTH_NO` and real CoreAudio `AUTH_OK` gates. No hardware accessed.


### Same-UID staging correction and ACL negative-test classification — 27 December 2026

The rerun of the Mach workflow on PR #58 commit `89ed8227e84c1a84f890483155fde4a737c2af16` produced two new facts:

- The same-user memory-entry and ABI-v2 POSIX process tests both passed in job `160916213046`: memory entry mapped successfully, playback read and capture write returned success, generation matched, and shared capture-ring writes were visible. This remains a same-user prototype, not the production CoreAudio IPC route.
- The corrected CoreAudio identity job had not yet started at the latest poll. The earlier failure at `sudo -u _coreaudiod` was conclusively a private-temp-directory traversal problem. PR #58 commit `89ed8227` stages the negative client in traversable `/tmp`; fresh validation is pending.

The ACL probe again reproduced the already-known Darwin limitation: regular-file ACL succeeds, POSIX-shm ACL returns `EINVAL (22)`, and the CoreAudio reopen is correctly not attempted. Because this is now a documented expected negative result rather than an unresolved regression, PR #58 commit `c3d0eb3dd64b3dcffefc88b2130982b13c7992af` changes only the probe's exit classification: the exact combination of a valid ACL, successful regular-file ACL, failed POSIX-shm ACL and `EINVAL` is emitted as `EXPECTED_UNSUPPORTED_SHM_ACL` and returns success to CI. Unexpected ACL construction/filesystem failures and other errno values still fail. The underlying access-control route remains parked; this does not make mode 0666 acceptable.

Fresh workflow association for `c3d0eb3` was not yet visible at the immediate post-push poll. Recheck the Mach workflow and confirm the expected-negative label in its log before calling this classification change validated.


## Authenticated shared-memory FD handoff prototype — 27 December 2026

### Security identity gate is now GREEN for the test harness

On PR #58 commit `c3d0eb3dd64b3dcffefc88b2130982b13c7992af`, workflow `52043174557`, critical job `160916465913` completed successfully. Its durable trace records:

- Real host executable: `/System/Library/Frameworks/CoreAudio.framework/Versions/A/XPCServices/com.apple.audio.Core-Audio-Driver-Service.helper.xpc/Contents/MacOS/com.apple.audio.Core-Audio-Driver-Service.helper`, EUID/EGID 202.
- Audit-token values cross-check against `getpeereid` and `LOCAL_PEERPID` for both peers.
- Same-UID negative peer: `code_identity_status=-67050`, `auth_result=AUTH_NO`.
- Genuine CoreAudio helper: `code_identity_status=0`, `auth_result=AUTH_OK`.
- The job ended with: `PASS: CoreAudio host passed audit-token code-identity validation; same-UID wrong-identity client was rejected.`

This is hosted test evidence for the socket peer-authentication boundary. It does not prove production lifecycle, path hardening, reconnect/revocation, or real Mbox audio.

### Next gated experiment now implemented in PR #58

After the positive and negative identity cases passed, the test harness was advanced to a test-only mode-0600 POSIX shared-memory descriptor transfer over the authenticated Unix socket using `SCM_RIGHTS`:

- Service creates a uniquely named POSIX shm object with mode 0600, sizes/maps it, then immediately unlinks the name. Only the open descriptor remains available to the service.
- Only after audit-token + exact Apple code-identity validation does the service send the FD with a bounded `AUTH_FD` response and one `SCM_RIGHTS` descriptor. Untrusted peers receive only `AUTH_NO` and no descriptor.
- The real CoreAudio helper uses `recvmsg`, requires exactly one rights descriptor with no truncation, reads the complete response, checks descriptor size, maps it, validates ABI header/version/generation, then writes its PID/UID and a release-published marker.
- The engine-side watchdog checks the matching generation-tagged marker and records the peer identity. The shared object name is already unlinked, so the helper cannot reopen it by name; this specifically tests descriptor capability handoff across UID 501 → UID 202.
- The existing mode-0666 named-shm test remains a separate workflow; this new FD-handoff build is compiled under `MBOX2_HOST_PROBE_FD_HANDOFF` and does not use the named-shm attach path.
- The same-UID wrong-identity client remains in the harness and is still required to be rejected.

Implementation commits on PR #58:
- `35aeaae` — engine creates a private mode-0600 shared region and sends it only after positive identity validation; engine observes the shared marker.
- `fcd0a57` — CoreAudio plug-in receives one FD with `recvmsg`, validates framing/descriptor/header, maps it and writes the marker.
- `cd23c39` — harness builds both sides in FD-handoff mode and requires the host mapping trace plus engine-observed shared marker.
- `8ea0588` — accepted socket sets `SO_NOSIGPIPE` to avoid an untrusted/disconnecting peer terminating the engine process during a reply.

This remains a disposable CI probe. It does not add a production helper, LaunchDaemon, dext, privileged process, or USB operation. Production use would still require a per-user endpoint with path ownership/race hardening, explicit lifecycle/revocation, bounded retries, versioned ABI and generation fencing, and a decision about how the normal user-space engine is launched and supervised. The current global `/tmp` socket and test LaunchAgent are not production-ready.

### Latest CI state before the new FD-handoff commits

- Identity positive + same-UID negative test: **PASS** (job `160916465913`).
- ACL expected-negative classification: **PASS**, log reports `EXPECTED_UNSUPPORTED_SHM_ACL` with errno 22 (job `160916465640`).
- Actual CoreAudio mode-0666 POSIX shm attach: **PASS** (job `160916465989`).
- Same-user Mach memory-entry + ABI-v2 process test: **PASS** (job `160916466115`).
- Protocol tests: **PASS**, 31/31 (workflow `52043174544`).
- Interface probe compile and app rebuild were still pending at the last check.

The FD-handoff implementation's fresh Actions run had not yet appeared immediately after commit `8ea0588`; inspect it before claiming compile/runtime success. The critical acceptance gate is now stricter: real host must map the received mode-0600 descriptor and the engine must observe the generation-matched shared write, while same-UID wrong identity remains denied. No descriptor may be sent on AUTH_NO. No physical Mbox hardware accessed.


### Large-pass security review — 27 December 2026

PR #58 has advanced beyond the earlier identity-only prototype: the current branch now contains a mode-0600, immediately-unlinked POSIX shared-memory object, sent to the authenticated CoreAudio host with `SCM_RIGHTS`. The plug-in validates the descriptor count, truncation flags, file size, mapping and versioned header, writes a generation-derived marker, and the engine watchdog verifies the matching write. The CI harness requires both the positive real-host identity result and same-UID wrong-identity rejection before accepting the descriptor handoff.

**Important distinction:** the identity-only positive/negative test passed on the preceding revision (job `160916465913`). That does not yet prove the newer FD transfer path. The FD-handoff workflow on the next revision must pass end-to-end before this approach is considered validated. The test service is a temporary CI LaunchAgent and the plug-in is a disposable probe, not production driver IPC.

#### Additional hardening found and applied

The socket listener intentionally has a world-connectable test socket (`/tmp/mbox2-hostprobe-unix.sock`, mode 0666) so that authorization is performed by the audit-token/code-signature check rather than by the socket filesystem mode. During review I found that a local process could connect and send no initial byte; the server's serial accept loop would then block indefinitely in `recv`, preventing the genuine CoreAudio host from connecting. This is an availability flaw even though the peer cannot receive the shared-memory descriptor.

PR #58 commit `1cb41cfe8a29fc7ee0bb69fbe316758ef55dd436` adds a two-second receive and send timeout to every accepted socket, closes the peer if timeout configuration fails, and preserves the existing authentication gates. This is test-probe hardening only; the global /tmp socket remains explicitly unsuitable for production.

#### Current implementation and verification state

- PR #58 latest head: `1cb41cfe8a29fc7ee0bb69fbe316758ef55dd436`.
- Previous revision's identity-only real-host `AUTH_OK` and same-UID untrusted `AUTH_NO` evidence is recorded above; do not treat it as proof of the subsequent descriptor transfer.
- The latest FD-handoff workflow on the prior head was queued when inspected. Fresh workflow association for the timeout-hardening commit was not yet visible at the immediate poll; inspect Actions before claiming a result.
- The current PR metadata reported `mergeable=false`; leave all PRs open and unmerged, and do not attempt to resolve/merge automatically.
- Protocol, app and interface probe workflows should be checked on the latest head. A successful compile is not a runtime FD-handoff pass.
- No physical Mbox hardware was accessed. No USB interface was opened. No user MacBook operation is claimed.

#### Next gates

1. Verify latest-head CI for timeout hardening and the full positive + negative + FD-transfer + host-writeback sequence.
2. If FD handoff passes, review descriptor lifetime, duplicate/extra ancillary descriptors, close-on-exec, stale generation, disconnect cleanup, endpoint path ownership/race protection, listener concurrency and bounded request framing before considering any production IPC.
3. Keep production IPC status ORANGE until a production-owned per-user endpoint and lifecycle are implemented and tested. Do not promote this temporary probe to a driver.
4. Continue the physical cooperative interface 2/4/5 ownership test on the MacBook only when the Mbox is connected, and continue worker/request-context integration without guessing sample-time metadata.
5. Keep the no-seize/no-SIP/no-usbaudiod-manipulation/no-privileged-helper/no-kext/no-mainline-DriverKit/no-firmware-write constraints unchanged.


### FD-handoff source review correction — 27 December 2026

A post-edit source review caught duplicate declarations of `gMbox2HostProbeFD` and `gMbox2HostProbeRegion` in the AudioServerPlugIn probe source. They were introduced while moving the state declarations ahead of the new socket receive function. Removed the duplicate pair in PR #58 commit `78db53fd5129e2e4177a86d81e41dd292e6dbb3b`; one definition remains before the function that uses it. This is a source correction, not a test result. Fresh CI for the corrected PR head was queued: protocol `52043707355`, app `52043707315`, interface probe `52043707337`, Mach/FD handoff `52043707335`. Do not claim the new descriptor handoff works until the latter job logs both host-side `unix-socket-fd-handoff-pass` and engine-side `fd_handoff_host_pid=... result=PASS`, plus the same-UID `AUTH_NO` negative result.


### Final large-pass checkpoint — 27 December 2026

- PR #58 latest head: `78db53fd5129e2e4177a86d81e41dd292e6dbb3b`. No merge performed.
- PR #59 latest plan update: this entry. Keep it as the single Work/Codex handover; no competing roadmap.
- The actual-host audit-token identity proof is GREEN on the preceding harness head: genuine Apple CoreAudio helper `AUTH_OK`; same-UID wrong-code-identity client `AUTH_NO`; both audit-token UID/PID cross-checks passed.
- The new mode-0600 unlinked POSIX-shm + SCM_RIGHTS FD handoff is implemented in the test harness, with strict positive/negative and shared-marker gates. **Not yet proven**: its fresh hosted job remains queued.
- Latest-head protocol suite run `52043707355`: PASS.
- Latest-head interface probe workflow `52043707337`: compile job `160918196925` in progress at last poll; standalone host-access job `160918197324` queued.
- Latest-head app workflow `52043707315`: build job `160918296017` queued.
- Latest-head Mach/FD workflow `52043707335`: all jobs queued at last poll, including critical host FD handoff job `160918194835`.
- The source-level USB worker audit confirms the C adapters and four-channel bridge are already present and covered by tests. The remaining gap is the worker's submit-time sample timeline/generation context and integration with the actual IOUSBHost completion/submission lifetime. Do not infer expected frames from short-packet byte counts or completion timestamps.
- No physical Mbox hardware accessed. The real device ownership and 4-in/2-out 24-bit audio gates remain unproven. No PR merged; no SIP, forced ownership, privileged helper, LaunchDaemon, kernel extension, DriverKit, firmware write or Mbox USB operation introduced.


## Pre-departure integration pass — 27 December 2026

### Repository reconciliation at start of pass

- PR #56 remains the consolidated implementation foundation, open/draft, head `6851ecd9854cf4c858170c4ccde16c996f332c19`.
- PR #58 remains the active PCM/IPC implementation line, open/draft, base `integration/consolidated-driver-2026-12-25`, head updated during this pass. Do not merge.
- PR #59 remains this single shared work queue. Do not merge.
- PR #60 remains the companion-app release evidence checklist, open/draft. Do not merge.
- The MacBook Work/Codex session is offline for the user's absence. Tasks below are deliberately written so it can start immediately after reconnecting; do not assume it has executed anything while offline.

### New implementation delivered in PR #58

Commits on `integration/pcm24-reconciled-2026-12-26`:

- `44cad9faabd015f3417a1d94eaaa51317e1bb409` — added immutable `Mbox2USBRequestTimeline` to `Mbox2USBFrameScheduler.swift`. It records interface number, transport generation, absolute first sample time, first scheduled USB frame, and expected sample-frame counts per transaction. It validates allowed Mbox streaming interfaces (2, 4, 5), nonzero generation/frame, bounded transaction count and frame geometry, and sample-time overflow. Packed S24 byte counts are derived from the expected sample counts.
- `e59c4958e58f5b303595fe2ebbd1f74b7e493987` — added optional timeline retention to `Mbox2IOUSBHostIsochronousTransport` pending requests and completion results. If supplied, the timeline must match the scheduled first USB frame and exact submit-time transaction geometry before enqueue. The completion result returns the original immutable context unchanged.
- `952461ad66f3b921efe79f36815dbff500337523` — added scheduler tests for valid interface-4 capture metadata, byte geometry, absolute sample span, frame mismatch, geometry mismatch, invalid interface, zero generation and sample-range overflow.

**Why this matters:** the transport now has a first-class place to carry the information needed by the worker and ring adapters. A short USB packet cannot silently redefine the expected audio timeline, and completion timestamps are not substituted for the sample clock.

**Not yet complete:** this is a metadata-carrying foundation, not the finished USB-worker-to-ring integration. The transport API keeps the context optional for legacy/diagnostic callers. The production engine worker must supply it for every audio request and reject missing/stale context before touching a ring. The worker must then construct the C completion record using the saved expected frame counts and the actual per-transaction transfer results. Do not claim capture or playback is wired until that path and its synthetic tests pass.

### CI state and interpretation

- Latest previously verified protocol suite: 31/31 passed on PR #58 head `78db53fd5129e2e4177a86d81e41dd292e6dbb3b` (run `52043707355`). The new Swift timeline commits are later than that run.
- On the prior head, the interface probe compile job `160918196925` passed; its standalone host-access build job `160918197324` was queued.
- On the prior head, app build job `160918296017` was queued.
- On the prior head, all four Mach/FD jobs in run `52043707335` were queued, including critical real-CoreAudio FD handoff job `160918194835`.
- No workflow run was yet associated with new head `952461ad66f3b921efe79f36815dbff500337523` at the time of this update. Do not treat the new Swift tests as CI-passed until the latest-head interface workflow runs and its scheduler test step succeeds. Also inspect the actual-host FD-handoff run separately.
- The prior identity-only test did prove genuine CoreAudio helper `AUTH_OK` and same-UID wrong-identity `AUTH_NO`. That is not proof that the newer unlinked mode-0600 FD handoff succeeds.
- The actual-host named POSIX-shm attach passed only in the disposable mode-0666 probe. The mode-0600 POSIX-shm ACL experiment returns Darwin `EINVAL (22)`; that ACL route is parked. Neither result is a production IPC security design.
- No Mbox hardware was accessed during this pass. No PR was merged.

### MacBook Work/Codex queue — execute in this order after reconnect

The MacBook session should first fetch this plan and the latest PR #56/#58 heads. Do not repeat work already represented by commits above.

#### M0 — physical baseline, only when the Mbox is present

1. Start with the existing read-only preflight script and the current app Diagnostics inventory. Before any device operation, show **PLUG IN THE MBOX 2 BEFORE CONTINUING** and verify VID `0x0dba`, PID `0x3000`, bcdDevice `0x0138`.
2. Run the existing read-only CoreAudio/IORegistry inventory first. Preserve the complete raw report. Classify whether CoreAudio has no stream objects or stream objects with unusable formats/channel configuration.
3. If and only if the device is present and baseline captured, run the existing cooperative ordinary-open test separately for interfaces 2, 4 and 5. Use options=0; record exact IOReturn, observer notifications and before/after ownership state. Keep attempts bounded and independent.
4. No seize, no forced owner displacement, no daemon signal/bootout, no reset, no configuration/alternate-setting change, no vendor request, no firmware operation. Stop after evidence capture. If the Mbox is absent, do not wait: continue with M1–M4.

Acceptance: raw logs plus a concise interface-by-interface conclusion committed to the research/evidence area and linked from this plan. A device-level open or interface-6 success is not evidence for streaming interfaces.

#### M1 — finish the new request-timeline worker integration

1. Inspect PR #58's `Mbox2USBRequestTimeline` and transport result additions; do not recreate them.
2. Locate the engine's AdaptiveRead submit path and require a timeline for each interface-4 and interface-5 request: current generation, interface number, absolute first sample time, scheduled first USB frame and expected sample counts for both USB frames.
3. Retain that context keyed by the transport request ID until completion or a documented enqueue-failure rollback. Ensure an accepted request cannot lose its metadata during stop/restart.
4. On the non-realtime engine event/completion queue, validate request ID, generation, interface and transaction count. Build `Mbox2AdaptiveReadCaptureCompletion` from the saved expected frame counts plus returned actual bytes/status. Never infer expected frames from actual byte counts or callback timestamps.
5. Feed interface 4 and 5 into their respective packed-S24 rings; drain only the common paired range through `Mbox2PackedCapturePairDrainToTransport`. Preserve the pair's shared read cursor; never let one interface advance independently.
6. For interface-2 playback, use the engine's explicit absolute sample-time and USB-frame schedule, read/convert float32 to packed S24, and enqueue the exact payload. Do not invent a first frame or a clock anchor.
7. Add worker-level synthetic tests for out-of-order completion, unequal interface completion, short packet with unchanged expected sample span, stale generation after restart, enqueue failure, completion after stop, 44.1/48 kHz cadence, pair waiting for slower interface, playback underflow silence and invalid metadata causing no partial publication.

Acceptance: all synthetic tests pass; source proves no USB or ring wait occurs in HAL realtime callbacks; every production audio request carries a non-optional valid timeline at the worker boundary. If an engine-owned sample cursor or start/clock-lock contract is missing, stop and document the exact missing contract rather than guessing.

#### M2 — complete the IPC decision without promoting a CI probe to production

1. Inspect the latest PR #58 Mach/FD workflow. For the new mode-0600 unlinked shm + `SCM_RIGHTS` experiment, require all of: real CoreAudio host loaded the probe; positive code-identity `AUTH_OK`; same-UID wrong-identity `AUTH_NO`; exactly one descriptor received; host map/header/generation validation; host marker observed by engine; no descriptor on rejection.
2. If the FD test passes, review all descriptor/error paths: extra/truncated ancillary descriptors, FD_CLOEXEC, partial reply framing, peer disconnect, stale generation, duplicate completion, descriptor/mapping cleanup and bounded waits.
3. Keep the test socket/LaunchAgent isolated to CI. The global `/tmp` endpoint, mode-0666 listener and test LaunchAgent are not production components. Do not add a privileged service or weaken the Apple code-identity requirement.
4. Write a production IPC design decision only after identifying a private per-user endpoint/discovery mechanism and a lifecycle that works from the actual CoreAudio host. The failed per-user Mach named-service route remains a reference, not a reason to loosen permissions.

Acceptance: exact logs and a security review recorded; production IPC remains ORANGE until endpoint ownership, launch/supervision, restart/revocation and stale-owner recovery are designed and tested.

#### M3 — companion app and package

1. Recheck latest-head app build/signature/DMG CI. Keep the Diagnostics UI and code in the development DMG.
2. Review Overview/Audio/Preferences as the normal front-facing app; keep experimental USB ownership tests in Diagnostics, visibly separated into read-only and state-changing categories.
3. Do not label preview controls or device visibility as functioning audio. Keep 4-in/2-out and 24-bit capture as explicit acceptance requirements.
4. Update PR #60's evidence table only from a real artifact and workflow result; record source SHA, artifact, architecture, minimum macOS, signature, DMG contents and diagnostic coverage separately from driver acceptance.

Acceptance: reproducible Apple Silicon development DMG with diagnostics included, clear no-driver/no-live-audio caveat until proven, and completed evidence record.

#### M4 — transport lifecycle and teardown

1. Review the existing cancellation/teardown boundary note before editing. `stopAcceptingRequests()` is admission control only; it is not a drain or abort.
2. Do not call abort or destroy the pipe/interface until the isochronous completion/abort/device-removal callback lifetime is established from Apple documentation or a controlled disposable test.
3. Design a single exactly-once request terminalization state machine (normal completion, enqueue failure, abort/removal) with retained request storage until IOUSBHost no longer references it. Never wait while holding the callback's lock.
4. Add synthetic race tests for completion versus stop, duplicate terminalization, enqueue failure and stale generation. If Apple does not guarantee callback delivery/lifetime, leave the code conservative and record the unresolved contract.

Acceptance: no use-after-free path, no leaked pending request on known terminal paths, and no unsupported abort guarantee assumed.

### ChatGPT-side queue while the MacBook is offline

- Poll the existing PR #58 CI runs; inspect logs for the actual-host FD handoff and new Swift scheduler tests. Do not re-run or duplicate hardware work.
- Continue static review of the engine/request-pool and ring-adapter contracts, and only implement pieces with fully specified sample-time/generation semantics.
- Keep PR #59 current as the only shared handover. Do not merge PRs or change hardware constraints.
- Before departure, ensure this queue and the latest commit/run IDs remain in PR #59 so the MacBook session can start with M0–M4 immediately after reconnect.

### Pre-departure pass follow-up — 27 December 2026

A further API refinement was added after the initial timeline commits:

- b38db4e348dbf97e7538dbaa47c274fa9b67b51d adds enqueueAudio(timeline:outboundPayload:completion:) to the IOUSBHost transport. This is the preferred production audio entry point: the immutable timeline is mandatory, and the method derives the scheduled first USB frame and packed-S24 transaction geometry directly from it. The lower-level generic enqueue remains available for legacy/diagnostic callers, but engine audio code should use enqueueAudio.

The protocol suite was rerun after the timeline and enqueue API changes and passed again: workflow 52044603314, job 160921134004, 31/31 tests passed. This protocol suite does not compile the Swift transport; the latest-head Swift validation remains pending.

Latest PR #58 head: b38db4e348dbf97e7538dbaa47c274fa9b67b51d.

Latest-head CI:
- Interface probe workflow 52044603329: compile job 160921137725 and standalone host-access job 160921138044 queued.
- Companion app workflow 52044603335: app build job 160921137982 queued.
- Mach/IPC workflow 52044603300: actual-host POSIX shm 160921134071, ACL negative test 160921134243, same-user memory-entry 160921134341, and real-host authenticated FD handoff 160921134404 all queued.
- Earlier runs on the prior head were cancelled by concurrency after newer commits; they are not failures or passes.
- Latest protocol run is green; the Swift interface compile, app build and IPC runtime tests remain pending.

Static review of the FD service confirms the intended gate order: it cross-checks peer UID/PID against the kernel audit token, validates the exact Apple CoreAudio helper code requirement, and sends the unlinked mode-0600 descriptor only after positive identity validation. The same-UID negative client is separately required to receive AUTH_NO. The /tmp listener and test LaunchAgent are intentionally CI-only and remain unsuitable for production; do not promote them. The critical next evidence is the new head's real-host FD mapping trace plus the engine-observed generation-matched marker.

The MacBook M0–M4 queue above remains the offline handover. No hardware accessed; no PR merged.
### Request-shape and C-adapter correlation clarification — 27 December 2026

Two more source-level refinements were made on PR #58:

- 445019fa0e32f51537e8a1378e8c17d2e739c75b tightens Mbox2USBRequestTimeline validation to the original per-interface request shape: interface 2 playback requires exactly four USB transactions (AsyncWrite); interfaces 4 and 5 capture require exactly two (AdaptiveRead). Each transaction is still bounded to 1–49 packed stereo S24 sample frames.
- 553347a28f6784565481fcf0b2863b4c757fc28d adds tests for the exact interface-2 four-transaction and interface-4 two-transaction rules, including rejection of the wrong count.

**Important worker integration detail from the existing C adapter API:** Mbox2AdaptiveReadCaptureCompletion contains generation, transfer status, payload byte count and exactly two frame records (offset, requested bytes, transferred bytes, expected sample frames and status). It does not contain the IOUSBHost transport request ID, the C AdaptiveRead pool request ID/slot index, or an absolute sample-time field. The engine must therefore keep a correlation record keyed by the IOUSBHost transport request ID that retains the immutable timeline AND the C pool slot index/request ID. These identifiers are separate namespaces and must not be conflated. On completion, use the C pool's own request ID/slot to terminalize its slot, and use the saved timeline's expected frame counts to build the adapter completion. Keep the absolute sample-time/USB-frame context alongside the ring lifecycle; do not derive it from the C completion or callback timestamps.

The latest PR #58 head is now 553347a28f6784565481fcf0b2863b4c757fc28d. The prior b38db4e workflow set was superseded by newer commits before its queued macOS jobs started; those cancelled jobs are not validation. The latest-head workflow association had not appeared at the immediate poll. Recheck Actions before departure and only accept a Swift compile/test result from a run whose head SHA is 553347a28f6784565481fcf0b2863b4c757fc28d or a later reviewed head.

MacBook M1 worker instructions now explicitly include retaining both request-ID namespaces and the C pool slot index. No Mbox hardware accessed; no PR merged.
### Diagnostics wording correction and current CI — 27 December 2026

Static review of the cooperative ordinary-open implementation found one user-facing description that contradicted the actual code. The service independently records each interface 2/4/5 result and continues after an unavailable interface; the confirmation sheet incorrectly said it stopped at the first unavailable interface. PR #58 commit f18cab73e63ac0302182c486d7e082afee32bc32 corrects the confirmation copy to describe independent per-interface attempts. No USB behavior changed.

Latest PR #58 head: f18cab73e63ac0302182c486d7e082afee32bc32.

Latest-head CI observations:
- Protocol workflow 52044856358, job 160921917597: PASS, 31/31 tests, total 0.32 seconds.
- Interface workflow 52044856333: compile job 160921922066 and standalone host-access job 160921921726 queued.
- Mach/IPC workflow 52044856400: real-host authenticated FD handoff job 160921917951, actual-host POSIX shm attach job 160921918172, same-user memory-entry job 160921918114 and ACL expected-negative job 160921917717 queued.
- App build: push workflow 52044852039, build job 160921907810 queued. A matching pull_request app workflow also exists in the current head's run association.

The earlier queued runs were cancelled by concurrency as newer commits arrived. They are superseded, not failures. No latest-head Swift compile, DMG build or FD-handoff result is claimed yet. Keep the branch stable now so these current workflows can finish; do not push another PR #58 commit merely to refresh the queue.

No Mbox hardware accessed; no PR merged.
### Hardware-action separation reminder

The companion app deliberately contains two different ownership experiments: the least-disruptive cooperative ordinary-open test, and a separate no-match configuration handoff followed by a post-handoff ordinary-open probe. Both remain visible in Diagnostics because the project owner asked to explore both possible paths. They are not interchangeable. The MacBook M0 task is limited to the cooperative options=0 ordinary-open test on interfaces 2/4/5 after a read-only baseline. Do not run the no-match SET_CONFIGURATION handoff as part of M0; it terminates/recreates child interface services and requires a separate explicit hardware-test decision. Do not automatically restore configuration or treat it as a safe first-line ownership solution.
### Standalone parent-session probe artifact — 27 December 2026

The latest-head interface workflow's standalone host-access job has completed successfully: run 52044856333, job 160921921726, artifact ID 17950245905 (mbox2-io-usb-host-access-probe-macos-arm64). The binary is an ad-hoc signed arm64 Mach-O and passed codesign verification. Artifact URL: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52044856333/artifacts/17950245905

Source review confirms this probe first prints the read-only direct IOService-plane children of the target Mbox parent, then attempts one ordinary IOUSBHostDevice client open/close with options=0. It does not open interfaces 2/4/5/6, send a USB request, change configuration/alternate setting, reset, capture or seize. It must be run as the normal user, not root, and only with the Mbox connected. It is parent-device access evidence only, not proof of streaming-interface ownership.

MacBook M0 may use this artifact only if the existing evidence set does not already contain an equivalent direct-child registry snapshot and parent-device ordinary-open result. Do not repeat an already captured parent-open test merely to use the new binary. If run, preserve its output alongside the read-only preflight report and continue to the independent interface 2/4/5 cooperative tests only after the baseline is saved.

At the latest poll, the interface compile job 160921922066, app build job 160921907810 and all four Mach/IPC jobs remained queued; the protocol suite is green and the standalone host-access artifact is built. No physical Mbox hardware accessed.
### Interface-direction validation — 27 December 2026

A final transport API safety pass added interface-specific direction checks:
- c34b6163f644ab60196e95a6e4352c3d5ce37844 adds timeline validation: interface 2 is playback OUT; interfaces 4 and 5 are capture IN.
- e2c9ecebc9a71fcfb3d2f1c145fa4b815b7b3efd enforces the timeline/payload-direction match before any IOUSBHost enqueue.
- 081b7b983cae03d79f55fa526d6e2df74aea16bb adds positive and negative tests for both directions.

This prevents a malformed caller from submitting an interface-2 playback timeline with no outbound payload, or supplying an OUT payload for capture interfaces. The new API now validates interface-specific transaction count, packet geometry, generation, scheduled USB frame, absolute sample range and transfer direction. It still does not implement the engine worker's C pool correlation or ring integration.

Latest PR #58 head: 081b7b983cae03d79f55fa526d6e2df74aea16bb. The previous f18cab CI run had passed the standalone parent-session probe build (artifact 17950245905) and protocol suite (31/31), but the newer direction-validation commits supersede the f18cab Swift source. Fresh latest-head Swift/app/IPC validation must be checked before calling those parts green. The standalone artifact remains valid because its source/workflow did not change.

No hardware accessed; no PR merged.
### Worker-integration scope correction — 27 December 2026

Static source inspection confirms the next M1 task is larger than simply connecting an existing worker: at PR #56 head 6851ecd, searches of Mbox2Device.swift, Mbox2USBService.swift and ContentView.swift find no references to Mbox2IOUSBHostIsochronousTransport, enqueueIORequest, enqueueAudio, Mbox2USBRequestTimeline, Mbox2AdaptiveReadCompletionPushCaptureRing or Mbox2PackedCapturePairDrainToTransport. The transport wrapper is currently an unused foundation; the app's USB service is diagnostic/control code, not a running audio engine. No production USB worker is wired into the app.

Therefore M1 must explicitly create the missing non-realtime engine/worker layer rather than assume an existing submit path. The MacBook session should:
1. Define a worker owner/lifecycle object that is separate from the diagnostic USB service and never starts automatically at app launch.
2. Give it an injectable transport interface so request scheduling, completion ordering, generation fencing and ring integration can be tested without opening USB or requiring the Mbox.
3. Define engine-owned request-pool/cadence state and a correlation table from IOUSBHost transport request ID to the C request-pool slot index + C request ID + immutable Mbox2USBRequestTimeline. Do not conflate the transport ID with the C pool ID.
4. Only after a separate user-initiated start and a proven ordinary interface open, create the interface sessions/pipes and use enqueueAudio for every production audio transfer. Keep interfaces 4/5 capture and interface 2 playback distinct.
5. Implement the non-realtime completion worker that creates Mbox2AdaptiveReadCaptureCompletion from the retained expected frame counts and actual transaction results, pushes each capture pair into its own ring, and drains only the common pair range to the ABI-v2 capture FIFO. Implement playback read/convert/packet scheduling on the same worker boundary.
6. Keep a strict no-hardware synthetic test seam. Do not add automatic device opening, no-match handoff, alternate-setting selection or endpoint transfers as part of this first worker implementation.

This scope correction is important: the current project has protocol/transport/IPC foundations and a companion app, but not yet an instantiated audio engine. The worker is a new implementation milestone, not a small glue patch. The required 4-in/2-out topology and genuine packed-S24 capture remain unchanged.
### Latest-head CI checkpoint — 27 December 2026

PR #58 head 081b7b983cae03d79f55fa526d6e2df74aea16bb has fresh validation:
- Protocol core workflow 52045099714, job 160922716248: PASS, 31/31 tests, 0.62 seconds.
- Companion app workflow 52045099744, job 160922715931: Xcode project listing and read-only CoreAudio host/sandbox inspection passed; full Debug app build was still in progress at last poll, signature/DMG/artifact steps pending.
- Interface workflow 52045099666: Swift/Objective-C compile job 160922715273 queued; standalone probe build job 160922716002 queued. The standalone probe artifact from the preceding f18cab head remains valid (source unchanged): artifact 17950245905.
- Mach/IPC workflow 52045099699: ACL negative test 160922712856, same-user memory-entry 160922713040, actual-host FD identity/SCM_RIGHTS test 160922713185 and actual-host POSIX shm attach 160922713221 all queued.

Do not report the app as built until its build, signature verification and artifact upload all complete. Do not report the new Swift timeline API as compiled until interface job 160922715273 passes. Do not report FD handoff as working until the real-host job logs positive AUTH_OK, same-UID AUTH_NO, host-side descriptor map pass and engine-observed generation-matched marker.
### Verified app package supersedes the pending status above — 27 December 2026

The latest app build from source head 081b7b983cae03d79f55fa526d6e2df74aea16bb has now completed successfully: workflow 52045099744, job 160922715931. Xcode build succeeded; strict deep codesign verification succeeded; the DMG was created and uploaded. Artifact ID 17949923548, name mbox2-control-local-app-macos, 2,686,646 bytes. DMG file: mBox2-Control-0.1-build-321.dmg. Artifact URL: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52045099744/artifacts/17949923548

Verified package facts: arm64 build on Xcode 27.1 / xcode-27-arm64; bundle identifier org.mbox2control.app; deployment target macOS 27.0.1; ad-hoc signature valid, not notarised. The DMG includes the companion app and READ-ME-FIRST.txt. Diagnostics remain included. This is not a driver installer and does not enable audio streaming. PR #60 now records this as the newer build-321 evidence.

The latest Swift interface compile and Mach/IPC jobs remain queued as of this checkpoint. Protocol core tests passed 31/31. The standalone parent-session probe artifact 17950245905 also remains available from the preceding source head; its source was unchanged by the later transport changes.

No physical Mbox hardware accessed; no PR merged.
### Latest-head build validation completed — 27 December 2026

PR #58 head 081b7b983cae03d79f55fa526d6e2df74aea16bb now has these verified results:
- Protocol core tests: workflow 52045099714 / job 160922716248 — PASS, 31/31.
- Swift/interface compile: workflow 52045099666 / job 160922715273 — PASS. It parsed the Swift sources, syntax-checked the Objective-C bridge, typechecked Mbox2IOUSBHostIsochronousTransport + Mbox2USBFrameScheduler, built and ran Mbox2USBFrameSchedulerTests (reported “Mbox 2 USB frame scheduler tests passed”), and ran stream-topology tests.
- Standalone parent-session probe build: workflow 52045099666 / job 160922716002 — PASS; latest artifact ID 17950535945, arm64 ad-hoc signed.
- Companion app build: workflow 52045099744 / job 160922715931 — PASS; arm64 app built, strict deep code-signature verification passed, DMG build 321 created and uploaded as artifact ID 17949923548. PR #60 records the complete evidence.
- Mach/IPC workflow 52045099699 remains queued: jobs 160922712856, 160922713040, 160922713185 and 160922713221. The real-host authenticated FD handoff is still unproven until its actual-host job completes and logs the expected positive/negative identity and shared marker results.

This is the strongest software-side checkpoint so far: the new request timeline and direction checks compile and their scheduler tests pass; the companion app and its development DMG build and verify; the parent probe builds. The missing production USB worker remains a distinct, not-yet-implemented milestone. No physical Mbox hardware accessed; no PR merged.
### MacBook read-only Core Audio recheck — 30 December 2026 UTC

With the Mbox connected, a read-only Core Audio query reported Mbox 2 at 48 kHz, with 0 input channels and 0 output channels. Three total Core Audio devices were listed. No audio stream was started and no device settings were changed. This confirms the zero-channel symptom on the current Mac session.

### Authenticated CoreAudio shared-memory handoff — verified green, 30 December 2026

**Important status change:** all four jobs in PR #58 workflow 52045099699 completed successfully on source head 081b7b983cae03d79f55fa526d6e2df74aea16bb.

- Cross-UID POSIX shm ACL job 160922712856: PASS as an expected-negative; the untrusted UID could not observe the shared write (shared_write_visible=no).
- Same-user memory-entry handoff job 160922713040: PASS; the test observed the shared capture ring and completed the independent handoff check.
- Real CoreAudio helper authenticated FD handoff job 160922713185: PASS. The CoreAudio helper's audit token UID/PID matched the socket peer credentials; Security.framework validated the exact com.apple.audio.Core-Audio-Driver-Service.helper code identity; the helper received the unlinked mode-0600 shared-memory descriptor via SCM_RIGHTS, mapped it and wrote the shared marker. The same-UID wrong-code-identity client received AUTH_NO and was rejected. Logs explicitly report PASS_SAME_UID_WRONG_CODE_IDENTITY_REJECTED, fd_handoff_host_pid=1326 ... result=PASS, and the final harness pass.
- Real CoreAudio host POSIX shm attach job 160922713221: PASS; host_marker=observed and the harness confirms the actual CoreAudio host opened, mapped and wrote the engine-created POSIX shm region.

This moves the authenticated shared-memory handoff prototype test from orange to green. It is real-host evidence, not just a synthetic peer test.

**Boundary:** the current /tmp Unix-socket listener and LaunchAgent remain CI-only prototypes, not production-ready endpoint lifecycle/security. Do not ship or promote them. Remaining production work includes a private controlled socket location and lifecycle, production ABI/region ownership, integrating the shared-memory channel with the actual audio worker, lifecycle teardown/reconnect, and end-to-end audio. This test does not prove USB ownership or audio streaming.

MacBook status: the only new physical-Mac evidence currently visible in this PR is a read-only CoreAudio query with the Mbox connected: 48 kHz, 0 input and 0 output channels, three devices total; no stream started and no settings changed. The MacBook session is now online and working through this roadmap. Keep this PR as the single shared queue and avoid duplicate assignments; record new worker/hardware results here as they arrive.

No Mbox USB hardware operation was performed by this CI run; no PR merged.
### MacBook build 321 and offline regression — 30 December 2026 UTC

- Downloaded [companion build 321](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52045099744) from PR #58 source `081b7b983cae03d79f55fa526d6e2df74aea16bb`. Installed the arm64 app and preserved the previous installation locally. The installed bundle matches the downloaded bundle. The updated app window opened successfully.
- Compiled and ran 24 standalone audio tests from that source head on Apple Silicon. All passed: Swift buffer pool, stream lifecycle, topology and frame scheduler; PCM conversion, fidelity, level meter, cadence and buffering; capture/playback ring and stress tests; packed S24, feedback, request-pool and packet-adapter tests; and the HAL audio bridge. Synthetic SNR was 142.07 dB.
- Read-only Core Audio inventory with the connected Mbox 2 reported 48 kHz, **0 input channels and 0 output channels**. No audio stream was started and no device settings were changed.
- USB ownership, system-access and security probes were not run. The app is a companion application; live driver installation and audio I/O remain unverified.


### Non-realtime USB worker contract — 30 December 2026 UTC

A source-grounded worker contract has been added to PR #58 as `research/usb-audio-worker-contract-2026-12-30.md` (commit `4df766e81f9d8291938020ee43dc02a76093e7ef`).

This is complementary static engineering work while the MacBook session performs the target-machine checks. It records the actual current transport API and defines the missing worker boundary without pretending that the worker already exists.

Key implementation constraints now written down:
- Keep the engine worker separate from the companion app's diagnostic `Mbox2USBService`; no automatic USB opening.
- Correlate three distinct identities: IOUSBHost transport request ID, C request-pool slot/request ID, and immutable timeline.
- Handle the fast-completion race where a completion could be dispatched before the submitter has stored the returned transport ID.
- Preserve separate interface-4/interface-5 capture rings and drain only their common contiguous sample range into the four-channel FIFO.
- Keep playback time-addressed and use interface 2's four-transaction OUT geometry.
- Make generation fencing and exactly-once C-slot terminalisation explicit.
- Treat `stopAcceptingRequests()` as admission control only; no pipe/session destruction until outstanding request lifetime is proven drained.
- Build and test the worker against an injectable synthetic transport before connecting real IOUSBHost pipes.

The document deliberately leaves exact C adapter signatures, CoreAudio sample-time to USB-frame anchoring, and Apple abort/removal callback guarantees as open gates pending source review. No guessed APIs or unsafe teardown assumptions were added.

**Next complementary implementation task:** inspect the exact current C request-pool, capture-ring and playback adapter headers/implementations, then build the fake-transport worker and race tests. Do not duplicate the MacBook's pending physical preflight or cooperative ordinary-open tests.

No Mbox hardware was accessed. No USB interface was opened. No PR was merged.


### C request-pool and ring adapter audit — 30 December 2026 UTC

The worker contract was tightened after reading the actual C headers on PR #58. Updated worker research is now at PR #58 commit `4e3b6efa25692610bb4ff84a87a7fa481b94264f` (document `research/usb-audio-worker-contract-2026-12-30.md`).

This resolved several previously open implementation details:

- Capture pool API is confirmed: Acquire → Publish → MarkSubmitted → Complete → Release. It uses 64-bit generation and request ID. There is no capture-pool generation-advance API; safe restart therefore requires draining submitted requests before reinitialisation, unless a separately tested retirement API is added.
- Capture adapter API is confirmed: `Mbox2AdaptiveReadCompletionPushCaptureRing`. The paired rings share one consumer cursor; `Mbox2PackedCapturePairReadyFrames` reports the common contiguous range and `Mbox2PackedCapturePairRead` consumes it into four-channel frames.
- Playback API is confirmed: `Mbox2AsyncWriteComposeBatch` composes four time-addressed packets from the packed playback ring; the async-write pool has Acquire → Publish → MarkSubmitted → Complete → Release plus `Mbox2AsyncWriteRequestPoolAdvanceGeneration`.
- **New generation-width constraint:** playback pool generation is 32-bit, whereas Swift timelines and playback ring generations are 64-bit. Worker must reject values above UINT32_MAX rather than truncate. Capture pool generation is 64-bit.
- Swift worker should not reimplement C packet pacing or ring policies. It should translate the C-composed four packet buffers into the transport payload and create the immutable timeline from the same sample plan; capture completions should be built from the retained timeline and actual transaction results.

The remaining bridge work is now much more concrete: stable Swift/Objective-C ownership of the C pool structs and slot arrays, capture drain-before-reinitialise semantics, playback generation-width enforcement, clock anchoring, and teardown guarantees.

No hardware was accessed. No interface was opened. No PR was merged.


### Latest worker-contract commit CI checkpoint — 30 December 2026 UTC

PR #58 latest head is `4e3b6efa25692610bb4ff84a87a7fa481b94264f`. Its protocol core workflow `52673215599`, job `163009243170`, completed successfully: **31/31 tests passed** (0.63 seconds total). This confirms the existing C protocol/ring/request-pool suite remains green after the documentation-only worker contract and adapter audit.

Latest-head app build, Swift/interface compile and Mach/IPC jobs are still queued at this poll:
- App workflow `52673215501`, job `163009245331`.
- Interface workflow `52673215484`, jobs `163009244248` and `163009244882`.
- Mach/IPC workflow `52673215526`, jobs `163009240436`, `163009240800`, `163009240898`, `163009240910`.

An earlier superseded run on the preceding documentation commit was cancelled by concurrency; it is not a failure. No new Swift source was changed in this pass. Await the latest-head jobs rather than repeatedly pushing to refresh CI.

No Mbox hardware accessed; no PR merged.


### Latest-head CI recheck — 30 December 2026, 19:08 NZ

PR #58 remains open and unmerged at head `4e3b6efa25692610bb4ff84a87a7fa481b94264f`. The latest-head workflows have now finished:

- Protocol core workflow `52673215599`, job `163009243170`: **PASS**, all 31 tests.
- Companion app workflow `52673215501`, job `163009245331`: **PASS**. Xcode toolchain report, read-only CoreAudio host/sandbox inspection, project listing, arm64 app build, strict signature/bundle verification and artifact upload all succeeded.
- Interface workflow `52673215484`: standalone non-root Apple Silicon IOUSBHost probe build/upload **PASS** (job `163009244882`). The Swift/interface compile job `163009244248` was **cancelled**, not failed and not passed. Fresh compile validation of the worker-contract head is still required before any new Swift integration is considered compiled.
- Mach/IPC workflow `52673215526`: same-user memory-entry handoff, real CoreAudio host POSIX-shm attach and authenticated FD handoff jobs all **PASS** (jobs `163009240436`, `163009240800`, `163009240898`). The cross-UID POSIX-shm ACL job `163009240910` was **cancelled**. The earlier completed cross-UID test on head `081b7b9` remains the evidence that an untrusted UID cannot observe the shared write; this latest workflow does not add a fresh ACL result.

The workflow-level "failure" conclusions for the interface and Mach/IPC runs are therefore cancellation artefacts, not evidence that their completed jobs failed. Keep the cancelled compile and ACL checks visibly open; do not mark them green. The app and protocol jobs are green at the current head.

**Implementation implication:** this checkpoint validates the existing app, C protocol suite, standalone parent probe and IPC prototypes. It does not compile a new worker (none has been implemented yet), prove production IPC endpoint lifecycle, resolve physical interfaces 2/4/5 ownership, or demonstrate audio streaming.

PR #59 was checked before this update: it remains open, draft and unmerged, with no new PR #59 comments. No new MacBook physical USB ownership result was visible in the shared plan at this poll. Avoid duplicating the MacBook's pending hardware preflight and cooperative ordinary-open work; check for its published evidence again before assigning those tasks.

No Mbox hardware was accessed in this pass. No USB interface was opened. No PR was merged.


### Worker correlation race — implementation refinement — 30 December 2026

A further source inspection of `Mbox2IOUSBHostIsochronousTransport.swift` resolved the fast-completion race at the API boundary. The transport accepts an injected completion queue and always dispatches client completions asynchronously onto that queue. The worker can therefore inject its own serial event queue, execute submission and correlation publication on that same queue, and have completion events queued behind the submit operation. The completion closure captures a worker-local submission token; after `enqueueAudio` returns, the worker binds the returned transport request ID before the queued completion can execute.

Important pool-order correction: acquire/publish and mark the C slot submitted before enqueue, so an immediate completion cannot arrive while the C slot is still READY. If enqueue throws, use the C pool's failed-transfer completion path and release the submitted slot; do not call the pre-submit Cancel path on a submitted request.

The exact serial-queue protocol and its synthetic acceptance case are now recorded in PR #58 worker contract, commit `12a3b4770ef7439e1752fa18b8ca49b4626387f4`. This is still a design refinement, not a worker implementation or compile result. The next implementation should make the queue identity injectable and test immediate completion, enqueue throw, duplicate completion and out-of-order completion.

No Mbox hardware accessed; no USB interface opened; no PR merged.


## MacBook Work/Codex next execution batch — 30 December 2026, 19:20 NZ

This is the next actionable handover. Please execute these jobs and publish evidence/commits back to this same plan; do not wait for further instructions. First re-read this file and check the latest PR #58 head because this branch may move while work is in progress.

### Job MB-1 — finish current-head CI observation (no code changes)

PR #58 head at this handover is `12a3b4770ef7439e1752fa18b8ca49b4626387f4`. Its current Actions association is:

- Protocol run `52692308064`: completed successfully (job-level 31-test result still to be checked).
- App build run `52692308090`: queued.
- Interface probe/Swift compile run `52692308089`: queued.
- Mach/IPC run `52692308145`: queued.

Wait for these exact-head jobs to finish; record job IDs, conclusions and relevant log excerpts. Do not push a cosmetic commit to refresh/cancel the runners. If a workflow reports failure, distinguish an actual failed step from cancellation or runner setup failure. Check that the Swift/interface compile includes `Mbox2USBFrameSchedulerTests`; check the app bundle signature/DMG artifact; and check each Mach/IPC job separately. This is a CI observation task, not permission to install or run the DMG on the MacBook.

### Job MB-2 — physical cooperative ownership evidence (only if Mbox is already connected)

Perform M0 from the existing queue exactly as written: prominent **PLUG IN THE MBOX 2 BEFORE CONTINUING**, read-only identity and CoreAudio/IORegistry baseline first, then independent ordinary options=0 open attempts for interfaces 2, 4 and 5. Capture full raw logs and exact IOReturn/observer/before-after state. Do not run the separate no-match SET_CONFIGURATION experiment. No seize, daemon manipulation, reset, configuration/alternate-setting change, vendor request or firmware operation. If the Mbox is not connected, skip M0 immediately and report skipped; do not ask the user to reconnect or wait.

### Job MB-3 — implement the synthetic worker skeleton (highest-value coding task; no hardware)

Implement M1 as a new, isolated non-realtime engine/worker layer, separate from `Mbox2USBService`. Use the existing immutable `Mbox2USBRequestTimeline`, `Mbox2IOUSBHostIsochronousTransport`, actual C request-pool/ring APIs and the source-reviewed serial-queue correlation rule. Do not duplicate or rewrite those existing foundations.

Scope the first deliverable so it can compile and run without any Mbox:
- Add an injectable transport protocol/fake transport and a worker-owned serial event queue.
- Model distinct transport request ID, C slot index/C request ID and timeline identity.
- Implement capture request lifecycle and completion validation for interfaces 4/5, including short-packet zero-fill using expected sample-frame counts from the retained timeline, stale generation rejection, out-of-order and unequal completion handling, and common-pair-only drain semantics.
- Implement playback request planning only where the C composer and engine sample-time/USB-frame anchor are fully available. If the engine clock/anchor is not yet established, expose a typed blocked state and stop; do not invent sample time, cadence or first USB frame.
- Enforce the playback C pool's 32-bit generation bound before conversion; never truncate a 64-bit generation.
- Mark C slots submitted before enqueue. If enqueue throws, terminalize using the pool's failed-transfer completion path. Completion closures capture a worker-local token and are dispatched on the same injected serial queue, so the returned transport ID is bound before queued completion processing.
- Add deterministic tests for immediate completion, enqueue throw, duplicate completion, out-of-order completion, stale generation, short capture packet, capture interface pair waiting, and stop with outstanding requests.
- No USB session creation, interface open, pipe copy, endpoint submission or automatic start in this first milestone.

Do not force the worker into the app target if the current project/bridging setup cannot support it safely. First determine the existing C-header import/bridging mechanism and the Xcode target's source inclusion pattern. If a separate package or command-line harness is the cleanest first test seam, use that and document the integration step. Avoid hand-editing a large Xcode project file without verifying its format and build implications.

**Acceptance:** a dedicated synthetic worker test executable passes; source and test logs are committed; the app/interface CI builds compile any files added to the app target; no hardware operation is performed. If a required C bridge or clock contract is missing, report the exact blocker rather than fabricate a partial production path.

### Job MB-4 — teardown/lifetime evidence (source review only)

Review Apple's current IOUSBHost documentation and the existing transport's pending-request retention/removal paths. Produce a concise matrix for normal completion, enqueue throw, stop admission, cancellation/abort, device removal and deinit: who owns transaction storage, what callback is guaranteed (if any), and the exact condition that permits freeing the pipe/session. Do not add abort or destroy calls unless Apple's documented contract proves them safe. Keep unresolved paths retained/conservative and add synthetic state-machine tests where they can be proven without hardware.

### Coordination rules

- MB-1 and MB-4 can proceed independently of MB-3. MB-2 is conditional and must not block software tasks.
- Keep changes in the existing PR #58 implementation branch unless it has moved; if the head changed, inspect the delta first and coordinate by adding separate files/commits, not overwriting another session's work.
- Do not edit the canonical plan from stale content. Fetch the latest version immediately before updating and preserve any newer MacBook evidence.
- Post a concise PR #58 comment with each implementation commit and its test evidence; update this PR #59 plan with exact links/SHAs.
- No PR merges. No relaxed hardware/security constraints.

At this handover, no new MacBook ownership result is visible after the 30 December read-only CoreAudio report (48 kHz, zero input/output channels). Do not interpret that report as an ownership test. No hardware accessed by this ChatGPT pass.


### ChatGPT source-review note for MB-4 — transport ownership paths

I re-read the current `Mbox2IOUSBHostIsochronousTransport.swift` enqueue/completion implementation while preparing the MacBook teardown task. This is a source-only observation, not a claim about undocumented IOUSBHost guarantees:

| Path | Current source behaviour | Remaining lifetime question |
|---|---|---|
| Normal completion | `PendingRequest` retains `NSMutableData` and the allocated transaction list. Callback removes the pending record, copies scalar transaction results, deinitialises/deallocates the transaction list, then dispatches payload copying and client completion to `completionQueue`. | Apple contract must confirm callback means IOUSBHost has stopped referencing the transaction list and data buffer. |
| Enqueue throws | Catch removes the pending record if still present and deinitialises/deallocates the transaction list. If a synchronous completion already removed it, catch does not double-free. | Confirm the throwing enqueue contract guarantees no later callback/reference when no pending record remains. |
| Stop admission | `stopAcceptingRequests()` only sets `acceptsRequests=false` under lock. It does not touch existing pending entries or the pipe. | A separate drain/terminal event is needed before owner may release interface/session. |
| Abort/cancel | No abort/cancel method exists in this transport. | Do not add one until API availability and callback/storage lifetime are documented. |
| Device removal | No explicit removal-interest handler or pending-request terminalisation is present in this class. | Need documented removal behaviour and a safe way to terminalise every pending request without assuming callback delivery. |
| Deinit | No explicit `deinit` or pending-request drain exists. The IOUSBHost callback closure captures `self`; pending state is otherwise held in the transport dictionary. | Establish whether pipe destruction/removal always delivers terminal callbacks and whether callback closure retains the transport until then. |

**Immediate design consequence:** do not implement worker teardown by calling `stopAcceptingRequests()` and dropping the session. The worker needs a retained stopping state with an explicit pending-request count and a terminal event for every accepted request. If Apple does not guarantee a callback on removal/abort, the conservative design must retain the request storage and interface owner until a documented destruction boundary makes release safe. No abort or interface-destroy behaviour has been added.

MB-4 on the MacBook should now focus on Apple's documented guarantees and the actual SDK signatures, not redoing this source inventory. The worker implementation should preserve this conservative ownership model until that research closes the gate.

### Extended offline cadence regression

[Draft PR #61](https://github.com/Jezzagitnz/mbox2-resurrection/pull/61) adds a one-hour 44.1 kHz fractional cadence test. The native arm64 test passed all 3,600,000 intervals with exactly 158,760,000 frames and zero residual phase. This is a synthetic arithmetic test. No hardware was accessed.


## MacBook Work/Codex handover — 30 December 2026, 20:06 NZ

The user has confirmed that the MacBook is connected and will wait for work instructions in this PR. Continue using this PR as the single shared queue. The following app work was completed in the separate local companion-app checkout `~/Documents/Mbox2/mbox2-userspace` during this conversation:

- Added `performFirmwareHandshakePolling()` to `Mbox2Control/Services/Mbox2USBService.swift`. It reproduces the original Mavericks one-byte polling shape: request `C0/85`, value 1, index 1, length 1; at most 31 requests; 300 ms delay between `0x01` replies; ordinary device-interface open/close only.
- Connected the existing manual diagnostic button through `Mbox2Device.swift` and `ContentView.swift`, with background execution and a disabled-while-running state.
- The user reports the local Debug build completed with **BUILD SUCCEEDED**.
- This is compile evidence only. It is not yet a committed implementation in PR #56/#58, not a packaged DMG result, and not evidence of firmware readiness.
- No repeated handshake polling was run and no additional USB request was sent during this implementation/build step.

### Job MB-5 — reconcile and validate the manual handshake diagnostic (MacBook; no automatic hardware test)

1. Inspect the actual local diff in `~/Documents/Mbox2/mbox2-userspace` for the three files above. Confirm the model/UI wiring, background queue, bounded retry loop, ordinary open/close, and error/result reporting. Do not overwrite or reset the user's working tree.
2. Check for concurrency/lifetime issues and verify that the diagnostic cannot run automatically at app launch. Confirm that the app clearly labels this as a manual test and that the displayed result does not claim that a non-`0x01` response proves firmware readiness.
3. Run a fresh Debug build and capture the full build result. If a correction is needed, make the smallest safe edit and report the exact diff.
4. Determine how this local app checkout relates to the current repository/PR lineage. Do not copy files into PR #56/#58 or commit/push anything until the target branch and intended integration are verified. Report the source commit/working-tree state and the safest integration proposal.
5. Prepare a timestamped test record template and a clearly separated manual hardware-test procedure. **Do not click the polling button or send the repeated vendor requests yet.** The user's statement authorises preparation and posting instructions, not execution of this repeated-request hardware test. Wait for explicit project-owner approval before running it.

### Manual hardware test — pending approval

When explicitly authorised, the test must begin with:

**PLUG IN THE MBOX 2 BEFORE CONTINUING**

State that this test opens the device interface using ordinary non-seizing access and sends up to 31 one-byte vendor-specific IN requests (`C0/85`, value 1, index 1, length 1), with 300 ms waits after `0x01` replies. It does not reset the device, change configuration/alternate settings, seize interfaces, stop Apple services, or write firmware. Capture attempt count, each returned IOReturn, transfer count and response byte, plus before/after device and LED observations. Stop immediately on the first error, short transfer, or response other than `0x01`; the 31st `0x01` is a retry-limit result, not success. Do not infer readiness from a response without source-backed semantics.

### Coordination

- Post findings and any test application/build artefact links in this PR's conversation and update this same plan with exact evidence.
- Do not merge PR #59 or any implementation PR.
- Keep the existing MB-1 through MB-4 jobs and their constraints intact. Avoid duplicating the MacBook's current-head CI observation or existing physical preflight.
- No hardware access was performed by the ChatGPT session that made this handover update.


### Cadence CI verification

[PR #61 protocol core run 52700037055](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52700037055) completed successfully for `ced67cf43bcf9b429dbcdc640870815f33c521f0`. No hardware was accessed.


### MB-6 review result — PASS

Reviewed exact head `ced67cf43bcf9b429dbcdc640870815f33c521f0`. The cadence accumulator uses 44,100 × 1,000 / 1,000,000 = 44.1 frames per interval and retains the remainder. 3,600,000 iterations yield 158,760,000 frames and zero phase. A native build of the exact test and header passed. [Hosted run 52700037055](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52700037055), job `163096928192`, built the cadence target and passed 31/31 tests; its log records 0.01 s for the cadence test. Default CMake workflow does not specify Release or NDEBUG. The test uses assert for calls and checks, so NDEBUG builds skip them. Consider always-on checks if Release testing is added. [Review posted on PR #61](https://github.com/Jezzagitnz/mbox2-resurrection/pull/61#issuecomment-8213271574). No implementation edits or hardware operations. MB-1 through MB-5 remain separate.


### MacBook follow-up — live audio inventory and Debug build

- CoreAudio on the MacBook reports three devices. Mbox 2 is present and alive, nominal rate 48,000 Hz, with zero input and zero output streams. The MacBook speakers and microphone each expose a stream. These are read-only property observations. No audio was captured or played. Mbox playback cannot be tested through CoreAudio while it exposes no output stream.
- The local `mbox2-userspace` checkout was clean at `57cff77` on `mbox2-bounded-usbaudiod-handover`, reported eight commits behind its local upstream tracking ref. The handover's uncommitted edits were not present in this checkout. No source files were changed. A fresh unsigned macOS Debug build of this checkout completed with **BUILD SUCCEEDED**. Full log remains locally in `work/mb5-debug-build.log`. The initial restricted build failed starting a Swift macro process; the subsequent build succeeded with the required compiler permissions. This does not establish that the handover's intended changes are included.
- PR #58 app run 52692308090 lists job 163071734683 as cancelled with no steps, so it provides no successful app build evidence. The local build above is separate from that run.
- USB ownership and vendor handshake tests were not run. No claim of streaming readiness or firmware readiness is made. Next audio milestone is exposing an actual Mbox output/input stream before end-to-end audio testing.



## Coordination refresh — 30 December 2026 (evening NZ)

### Open-PR sweep

Checked the repository's complete open-PR listing. The current open PRs are #59, #61, #58, #60, #56, #57, and historical exploratory PRs #42, #41, #40, #39, #37, #36, #35 and #34. **No new MacBook-generated PR appeared in this sweep.** PR #61 remains the only new implementation/test PR since the previous handover; it has been reviewed and its exact-head protocol CI passed. Continue checking the open-PR list on each coordination pass; do not assume a new PR exists from a local MacBook report alone.

### PR #58 current CI recheck

At head `12a3b4770ef7439e1752fa18b8ca49b4626387f4`:
- Protocol core run `52692308064`: success.
- Companion app run `52692308090`: the sole `build-macos-app` job was cancelled; this is not a successful app build.
- Mach/XPC + POSIX SHM run `52692308145`: same-user memory-entry handoff, POSIX SHM ABI-v2 exchange, cross-UID ACL probe, and LaunchAgent memory-entry job passed; CoreAudio-host POSIX-SHM attach job was cancelled.
- Standalone host-access probe run `52692308089`: non-root Apple Silicon IOUSBHost probe build/upload passed; the separate compile job was cancelled.
- The MacBook's fresh local Debug build of its clean but eight-commits-behind checkout remains separate evidence and does not validate the handover edits or PR #58 head.

### MB-7 — implement the first synthetic USB audio worker milestone (MacBook; no hardware)

This follows the existing worker contract in `research/usb-audio-worker-contract-2026-12-30.md`. MB-3 asked for a worker skeleton and deterministic fake-transport tests; this task makes that the next concrete implementation milestone after the contract and adapter audit.

1. Start from the latest PR #58 integration head and verify the current branch/working tree before editing. Do not base work on the stale local app checkout without first reconciling its ancestry and preserving any user edits.
2. Implement a pure Swift worker state machine and injectable fake transport only. Do not create IOUSBHost objects, open interfaces, select alternate settings, copy pipes, submit transfers, or add hardware-start UI.
3. Implement request reservation and correlation so an immediate completion cannot race ahead of transport-ID publication. Keep transport IDs distinct from C request IDs/slot indices; retain the exact immutable timeline.
4. Implement exactly-once terminalisation and deterministic tests for immediate completion, enqueue throw, out-of-order completion, duplicate/unknown completion, stale generation and stop racing with completion. Keep all tests synthetic.
5. Keep lifecycle conservative: stopping rejects new requests but does not release sessions/request storage until every accepted request reaches a documented terminal state. Do not add abort, cancellation, device-removal cleanup or teardown assumptions until Apple's guarantees are documented.
6. Compile/run the relevant Swift tests and report exact commit, commands, logs and CI. If implementation is too large for one PR, make a small reviewable PR with only the synthetic worker and tests; link it here and do not merge it.
7. Do not change the interface 2/4/5 geometry or claim it is hardware-confirmed. Preserve the existing open-interface ownership blocker and the no-hardware boundary.

Acceptance: the synthetic worker tests prove the request-correlation and exactly-once invariants without IOUSBHost construction or Mbox access. No hardware access, USB requests, vendor requests, reset, interface selection or ownership experiment is permitted in MB-7.

### ChatGPT source review note

Reviewed the PR #58 worker contract and its current Swift transport/timeline source. The code provides a useful enqueue API and immutable timeline checks, but there is still no production worker coordinating the C request pools, capture pair, playback ring, or engine lifecycle. The next productive software step is therefore the fake-transport worker described above, not another enumeration or transport-wrapper rewrite. The current transport's stop method is admission control only; it is not a drain or safe teardown guarantee. No hardware was accessed by this review.


## Super-pass research update — 31 December 2026, 18:16 NZ

### Open-PR and MacBook activity check

A fresh complete open-PR listing still shows no new MacBook-generated PR since #61. PR #58 remains at `12a3b4770ef7439e1752fa18b8ca49b4626387f4`; PR #59 remains the canonical queue. The latest PR #58/PR #59 comments are still the 30 December updates; no new MB-7 implementation report or commit has arrived. No duplicate worker PR was found. Continue the next pass from this exact state.

### Apple IOUSBHost lifecycle research — new evidence, not yet a teardown green light

Official Apple documentation was checked:

- [IOUSBHostPipe.abortWithOption:error:](https://developer.apple.com/documentation/iousbhost/iousbhostpipe/abortwithoption:error:) says it aborts pending input/output requests; the synchronous option blocks new requests while aborting.
- [IOUSBHostPipe.abortWithError:](https://developer.apple.com/documentation/iousbhost/iousbhostpipe/abortwitherror:) describes a synchronous abort of pending input/output requests and blocks new ones.
- [IOUSBHostInterestHandler](https://developer.apple.com/documentation/iousbhost/iousbhostinteresthandler) is the callback for underlying service-state changes, including termination.
- [IOUSBHostObject.destroy()](https://developer.apple.com/documentation/iousbhost/iousbhostobject/destroy()) destroys the connection to the kernel object and deregisters service interest.
- [IOUSBHostObject.initWithIOService…](https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice:options:queue:error:interesthandler:) establishes exclusive ownership of the service and accepts an interest handler.

Important limit: the public descriptions found do **not** explicitly state that an isochronous abort synchronously invokes every outstanding completion handler before returning, nor do they define exactly how device termination races with pending isochronous callbacks. Therefore this does not yet justify freeing pending request buffers or entering `drained` after abort returns. It does establish that the wrapper's current no-abort design has not yet evaluated a documented API that may provide a safer stop path.

Source review of the current integration branch confirms:
- `Mbox2IOUSBHostInterfaceSession.init` passes `interestHandler: nil`, so the session currently does not receive the documented termination notifications.
- `Mbox2IOUSBHostIsochronousTransport.stopAcceptingRequests()` only flips admission control; it does not invoke pipe abort.
- The transport retains each transaction list and data buffer until its completion callback; the completion callback removes the pending entry, copies transaction metadata, then dispatches payload copying and the client callback to its completion queue.

### MB-8 — verify documented abort and device-termination lifecycle (MacBook; source/SDK only)

1. Inspect the installed macOS SDK Swift interface and Apple documentation for `IOUSBHostPipe.abortWithOption:error:` / `abortWithError:`, including availability, exact Swift signature, whether the method applies to isochronous requests, and the synchronous option semantics.
2. Inspect the IOUSBHost isochronous completion contract and interest-handler termination message contract. Find explicit evidence for whether abort returns only after callbacks are delivered, whether callbacks can be omitted on device removal, and what object/buffer lifetime Apple requires.
3. If public docs are silent, record the exact uncertainty. Do not infer callback delivery from the word “synchronous”. Do not run a hardware test or introduce abort into the transport.
4. Propose a synthetic state-machine test for abort request → pending completions → drain, and a separate termination-notification race test. Identify how the owner can distinguish “abort accepted” from “all accepted requests terminalised”.
5. Assess adding a non-nil interface interest handler to the session. It may signal termination to the worker, but it must not release buffers or mark requests drained by itself.
6. Report exact SDK version, header/interface paths, source links, and findings in this PR. Keep implementation untouched pending project-owner review.

**Acceptance:** a source-backed lifecycle decision matrix that distinguishes ordinary completion, explicit abort, device termination and destroy; no unsupported claim of safe release. No USB interface opened, no request sent, no hardware access.

### ChatGPT review conclusion

This is a productive follow-on to MB-7: abort and termination handling are the missing lifecycle evidence behind safe worker teardown. It does not replace the synthetic worker milestone, and it does not resolve the separate interface-2/4/5 ownership hurdle. No hardware accessed and no source implementation changed during this pass.


## Super-pass implementation audit — 31 December 2026, evening NZ

### Fresh coordination and CI check

Rechecked the complete open-PR list and PR discussions. The open set is still #61, #60, #59, #58, #57, #56, and the historical #42/#41/#40/#39/#37/#36/#35/#34. There is no new MacBook-generated PR or MB-7/MB-8 completion report. PR #58 remains at `12a3b4770ef7439e1752fa18b8ca49b4626387f4`; PR #59 remains the canonical handover. No merge was performed.

Re-fetched the exact-head PR #58 workflow jobs (not just workflow-level conclusions):

- Protocol core run `52692308064`, job `163071734687`: **PASS** (configure, build, run tests).
- Companion app run `52692308090`, job `163071734683`: **CANCELLED**; no build steps ran. This is not app-build evidence.
- Mach/XPC run `52692308145`: same-user memory-entry + ABI-v2 SHM job `163071735541` **PASS**; cross-UID ACL job `163071735182` **PASS**; authenticated CoreAudio-host memory-entry job `163071735487` **PASS**; CoreAudio-host POSIX-SHM attach job `163071735664` **CANCELLED**.
- Standalone host-access run `52692308089`: non-root Apple Silicon IOUSBHost probe build/upload job `163071734752` **PASS**; separate compile job `163071735349` **CANCELLED**.

The CI result is therefore strong for protocol and the tested Mach/IPC paths, but the app build, CoreAudio-host POSIX-SHM attach and separate interface compile remain unverified on this exact head. A cancelled job is not a test failure, but it is also not a pass.

### Additional C adapter and ring audit

Read the exact PR #58 integration-head implementations of:

- `protocol/include/mbox2/adaptive_read_request_pool.h`
- `protocol/include/mbox2/async_write_request_pool.h`
- `protocol/include/mbox2/packed_s24_capture_pair.h`
- `protocol/include/mbox2/packed_s24_playback_ring.h`
- `protocol/include/mbox2/usb_packet_ring_adapter.h`
- `protocol/tests/usb_packet_ring_adapter_tests.c`
- `protocol/tests/async_write_request_pool_tests.c`

Confirmed implementation details relevant to MB-7:

1. Capture pool transitions are serialized by the worker. A submitted slot cannot be cancelled or released until completion. The capture pool has a 64-bit generation but no generation-advance API; it must be drained before reinitialisation. A wrong-generation completion is rejected without decrementing in-flight state, which is appropriate for a mismatched/unknown completion but means the worker must retain the true submitted generation in its correlation record.
2. Playback pool has a 32-bit generation and an explicit advance-generation operation. Submitted old-generation slots remain reserved; their old-generation completion retires the slot and decrements in-flight. Swift's 64-bit generation must be range-checked before passing it to this pool.
3. The capture pair uses one shared consumer read cursor and independent interface-4/interface-5 producer cursors. PairReady exposes the minimum contiguous fill; PairRead copies both pairs and only then advances the shared cursor. Do not create a second Swift-side common cursor.
4. Capture adapter preflights both transactions and total ring capacity before writing. It preserves the requested sample timeline by zero-filling short/per-frame-failed samples and reports partial completion. The worker must retain exact transaction offsets, requested/transferred byte counts, statuses and expected frame counts from the transport timeline.
5. Playback batch composition is already time-addressed and handles missing samples as silence. The worker should use the existing C composer, concatenate its four exact transaction payloads in order, and validate the combined byte count against the immutable Swift timeline; do not duplicate packet pacing or sample lookup in Swift.
6. Existing adapter tests cover full/short capture, per-frame error, malformed overlapping offsets, no-partial-write on full ring, playback missing sample and stale generation. The worker's explicit acceptance list should additionally exercise unequal interface-4/5 fill levels and prove only the common contiguous range can be drained.

This confirms the C layer is sufficiently specified for a synthetic Swift bridge. It does not reveal a reason to rewrite the C pools or ring adapters. The remaining software gap is the worker and its exact lifetime/correlation bridge, not another foundational ring implementation.

### MB-7 refinement for the MacBook worker task

Please implement against the existing APIs rather than adding parallel algorithms:

- Keep one serial worker event queue as both submit/correlation queue and transport completion queue.
- Store the exact C pool kind, slot index, C request ID, original generation, interface number and immutable timeline in each retained submission record.
- Capture a local submission token in the completion closure. Bind the returned transport ID before the serial queue can process the completion.
- On enqueue throw after MarkSubmitted, terminalise through the pool's failed-transfer Complete path, then Release; never use Cancel for a submitted slot.
- For capture, drain only `min(interface4Available, interface5Available)` via the existing pair API. For playback, reject generation values above `UINT32_MAX`; do not truncate.
- Add a test where one capture pair is ahead of the other, then show the common range advances only after the lagging pair catches up.
- Keep teardown conservative. Do not introduce abort/destroy/removal assumptions from MB-8 until the documented callback/lifetime gate is resolved.

Acceptance remains synthetic-only: fake transport, deterministic tests, no IOUSBHost construction, no interface open, no USB transfer and no Mbox hardware access. The current source review did not change implementation files or execute hardware operations.


### Companion-app release evidence reconciliation — PR #60

Reviewed the current PR #60 release checklist. It correctly separates companion-app packaging from driver acceptance and records that build 321 was an arm64, ad-hoc-signed development DMG containing the app and readme, with diagnostics included. It explicitly does not claim driver installation or live audio streaming.

Important freshness boundary: build 321's source commit is `081b7b983cae03d79f55fa526d6e2df74aea16bb`, not the current PR #58 head `12a3b4770ef7439e1752fa18b8ca49b4626387f4`. The current PR #58 companion-app workflow job is cancelled, so build 321 remains valid historical package evidence but must not be presented as a successful build of the current integration head. A new exact-head app build and DMG artifact are still required before calling the current development package green. The checklist's driver acceptance section remains correctly open: no live four-channel capture, two-channel playback or 24-bit capture proof is recorded.
