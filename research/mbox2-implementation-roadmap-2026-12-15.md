# Mbox 2 Resurrection — Master Status, Evidence Ledger and Execution Roadmap

**Status date:** 18 December 2026  
**Target:** Standard Digidesign Mbox 2 only (VID 0x0dba, PID 0x3000, revision 0x0138)  
**Development host:** 14-inch Apple-silicon MacBook Pro (M1 Pro)  
**Known-good reference host:** Intel Mac mini, OS X Mavericks 10.9.5 (build 13F1911)  
**Active research/integration branch:** `mbox2-matt-integration`  
**Related draft PR:** [#31 — consolidate Mbox 2 user-space integration plan](https://github.com/Jezzagitnz/mbox2-resurrection/pull/31)  
**Purpose:** This is the controlling project status and execution plan. It is deliberately explicit about completed work, evidence already collected, unresolved questions, blocked paths, and the exact next actions. Read this before proposing or running commands.

---

## 1. Executive status — where we actually stand

The project has already passed basic USB discovery. That is not the current problem.

The standard Mbox 2 is identified correctly on modern macOS; its configuration descriptor has been captured and parsed; interface 6 has been found and ordinarily opened; standard read-only descriptor requests through that interface have succeeded; and macOS creates the Mbox device entry in Audio MIDI Setup. The remaining problem is not “find the Mbox” or “make it appear in Audio MIDI Setup”.

The work is now split into two connected investigations:

1. **Legacy behaviour reconstruction:** finish tracing the original Mavericks StartupItem/controller and its companion boot kext so that we know which original component performs each boot/configuration operation, and which calls are genuinely part of normal startup.
2. **Modern macOS feasibility:** determine whether the device can be made operational while respecting the agreed constraints, especially Apple's existing ownership of the USB Audio interfaces. Prefer Apple's native USB Audio path if it can publish real streams; do not assume a custom USB audio engine can take over interfaces that Apple already owns.

The next work session should be short, targeted and evidence-led. It must not restart discovery, re-collect descriptors, repeat the old firmware poll, rebuild disassembly files that already exist, or spend time proving facts already documented below.

### Current high-level state

| Area | Status | What that means |
|---|---|---|
| Device identity and USB discovery | **Complete** | Standard Mbox 2 VID/PID/revision are known and have been observed on the M1 Mac. |
| Configuration descriptor | **Complete** | The 646-byte configuration descriptor was captured and parsed in the 19 November research. Do not capture it again as a routine step. |
| Interface 6 discovery and ordinary open | **Complete** | A normal, non-seizing interface-6 session was successfully created and released. |
| Read-only EP0 descriptor access via interface 6 | **Complete** | Device and full configuration descriptors were successfully read. This does not prove vendor-control-request safety. |
| Audio MIDI Setup visibility | **Complete, limited** | The Mbox appears, but visibility alone does not establish usable Core Audio streams. |
| Original Mavericks driver startup path | **Substantially reconstructed** | Configuration 1, interface rematch gates, one-byte handshake routine and engine creation path are known. |
| Original Mbox2CS monitor / DeviceAdded path | **Boot branch reconstructed; normal user-client path remains open** | Vendor/product filtering, Boot-vs-normal branch, `RayUserClientDevice` connection, preference sequence, and the Boot helper → message-3 → companion-kext re-enumeration chain are established. Remaining work is the normal user-client kernel implementation and actual wrapper call sites. |
| Companion boot kext | **Substantially reconstructed** | It advertises `MAudioDriverType=Boot`; message ID 3 is handled by a provider call consistent with USB re-enumeration. The Mbox2CS-to-helper call chain is not yet proven. |
| Modern USB audio-interface ownership | **Known blocker / feasibility gate** | `usbaudiod` has been observed owning interfaces 1–5. Ordinary opens of required audio interfaces returned exclusive access. No seize or eviction is allowed. |
| Modern Core Audio stream publication | **Not yet adequately verified** | Historical inventory showed no active channels/usable stream inventory. A dedicated read-only inventory tool exists but has not been confirmed run on the current Mac. |
| Safe modern Mbox-specific initialisation | **Not established** | One historical ordinary device request returned 0x01; a later bounded poll ended in `kIOReturnNoDevice` with a changed service/session identity. Do not repeat it. |
| Genuine USB isochronous audio | **Not implemented / not validated** | No successful modern Mbox audio transfer has been demonstrated. |
| Shared-memory/HAL integration | **Design and ABI groundwork only** | A versioned transport ABI draft and Matt architecture research exist; no proven hardware stream is connected to it. |
| LUNA | **Not started** | Must wait until genuine Core Audio input/output works. |

**Plain-language conclusion:** We have a strong understanding of how the original driver is structured, but we do not yet have a proven modern initialisation path or working audio. The most important immediate task is to close the remaining static call-graph gaps and then resolve the native Core Audio / USB ownership gate without another speculative hardware request.

---

## 2. Non-negotiable project constraints

These constraints supersede any older experimental notes that suggest otherwise.

- Target only the standard Mbox 2. Do not silently broaden to Mini, Micro or Academic variants.
- Keep SIP enabled and normal macOS security / Startup Security settings.
- The agreed implementation direction is an ordinary user-space USB process plus a Core Audio solution. The DriverKit experiment is parked and inactive.
- No DriverKit or dext route unless the project owner explicitly reopens that decision.
- No kernel extension implementation route.
- No `USBDeviceOpenSeize`, `USBInterfaceOpenSeize`, IOUSBHost capture/seize options, forced interface capture, or seize fallback.
- Do not kill, unload, evict or otherwise manipulate `usbaudiod` to obtain audio-interface access.
- Do not reset or re-enumerate the Mbox as a retry or workaround.
- Do not replay legacy `IOService::registerService` rematching in user space. It is a kernel service-registration operation, not a USB SET_INTERFACE request.
- Do not issue vendor requests, set configuration, change alternate settings, submit isochronous transfers, or otherwise change hardware state merely because a static code path has been discovered. Any proposed hardware action needs a separate description of exact request/arguments, expected response, risk, stop conditions and recovery plan before it is considered.
- The existing Mbox application/UI is retained. It must not become a second USB owner.
- Mbox 2 work remains entirely separate from RAVUNA.
- Do not make source-code changes, alter project configuration or commit implementation changes unless explicitly requested. Research documentation commits are authorised when requested.
- Treat successful CI or synthetic protocol tests as software-only evidence. They do not establish that the M1 Mac builds the project, that the Mbox responds, or that audio works.

### Hardware-operation warning rule

For every future Mbox hardware operation, clearly state the connection requirement and risk before the command. If the operation needs the Mbox connected, prominently state:

**PLUG IN THE MBOX 2 BEFORE CONTINUING.**

Also identify whether the step is read-only or sends USB requests / opens interfaces / changes state. For purely static GitHub or binary analysis, explicitly say the Mbox does not need to be connected.

---

## 3. What has already been done — do not repeat as new work

This section is the anti-repetition ledger. A future session should only revisit an item if a named new question requires it or new evidence contradicts it.

### 3.1 Hardware identity and enumeration — complete

Confirmed target:
- Standard Digidesign Mbox 2.
- VID `0x0dba`, PID `0x3000`, device revision `0x0138` / 1.38.
- USB full-speed, 12 Mbps.
- Configuration 1 observed.
- 500 mA reported.

Modern Mac observations already recorded:
- macOS identifies the Digidesign Mbox 2.
- Audio MIDI Setup lists the device.
- IORegistry showed interfaces 1–5 associated with `usbaudiod`; interface 6 was vendor-specific and had no exclusive owner listed in the captured snapshot.
- The device was visible at 48 kHz, but this was not evidence of usable active channels.

**Do not spend another session on:** rediscovering VID/PID, proving the device enumerates, or proving the Audio MIDI Setup entry exists.

### 3.2 Descriptor and interface-6 work — complete

Already completed:
- Full 646-byte configuration descriptor captured on 19 November and parsed.
- Descriptor audit utility and parser tests added to GitHub.
- Interface 6 identified and ordinarily opened without seize.
- Interface-6 object was destroyed/released cleanly.
- Standard read-only GET_DESCRIPTOR requests through the interface-6 object returned the 18-byte device descriptor and full configuration descriptor.
- Interface 6 endpoint inventory was collected.

Evidence:
- `research/modern-macos-interface-6-endpoint-discovery-2026-11-19.md`
- `research/modern-macos-usb-device-vs-interface-access-boundary-2026-12-16.md`
- `research/apple-native-interface6-control-and-usbaudio-compatibility-audit-2026-12-16.md`
- `tools/mbox2_descriptor_audit.py` and its tests / README.

**Do not:** ask for another descriptor capture, rebuild the parser, or reopen interface 6 just to demonstrate the already-established ordinary-open path.

### 3.3 Original main audio-driver startup — substantially reconstructed

The original Mavericks reference installation is working and must remain the comparison baseline. The original Mbox driver and audio system work on that machine; this is not a request to re-test the old system.

The reconstructed high-level `initHardware()` path is:

1. Set USB configuration 1.
2. Discover the relevant AudioControl interface / read device revision.
3. Rematch interface 0.
4. Rematch interface 6.
5. Run the one-byte firmware polling routine.
6. Proceed to `RayDevice::CreateAudioEngines()` if the preceding gates permit it.

Important corrections already established:
- `UsbRematchInterface(n)` is a legacy kernel service rematch via `IOService::registerService(2)`; it is not a USB alternate-setting request and must not be imitated in a user-space app.
- The original `FirmwareHandshake(false)` request is `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1`, `wIndex=1`, `wLength=1`.
- Response byte `0x01` is a retry/wait condition, not affirmative firmware acceptance.
- The routine retries after roughly 300 ms, up to around 30 retries, and returns void. Its return is not a direct Boolean success gate for `initHardware()`.
- The original path then reaches engine creation; engine registration and later actual stream start are separate stages.
- `RayEngine` vtable slot +0xcf0 is proven to call `CreateAudioInterfaceServices()`.
- The original default mode is Internal clock / AC3 off. The default active stream interfaces are 2, 4 and 5; interface 3 is disabled in this mode. The engine's later configuration includes alternate-setting and sample-rate operations.
- Actual isochronous streaming begins later through the audio-engine start path; it is not the same thing as initial device discovery or engine registration.
- `DigiHandshake::Do()` is a `LatencyProfiler` property-side routine, not an established normal boot stage.
- `UsbResetDevice()` and `UsbReEnumerateDevice()` wrappers have no direct call sites in the confirmed normal startup path. Do not insert them into a guessed boot sequence.
- The “Too many USB underruns, must reset” message belongs to sample-rate resynchronisation; it is not proof of a physical USB reset.
- No explicit driver LED command has been found. The manual describes the USB LED as a USB-power indicator and the Mono LED as the physical Mono-switch indicator. Do not use LED state alone as proof of a particular firmware stage.

Evidence to reuse:
- `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md`
- `research/boot-callgraph-engine-readiness-audit-2026-12-15.md`
- `research/usb-configuration-wrapper-and-init-hardware-gates-2026-12-16.md`
- `research/usb-reset-and-reenumeration-wrapper-callgraph-2026-12-16.md`
- `research/firmware-handshake.md`
- `research/milestone-1-usb-startup-2026-12-07.md`

### 3.4 Linux cross-check — already performed, discrepancy remains

The Linux device-specific Mbox quirk is already reviewed. It describes:
- playback on interface 2, endpoint 0x03, alternate setting 2;
- stereo packed 24-bit `S24_3BE`, 48 kHz;
- capture on interface 4, endpoint 0x85, alternate setting 2;
- interface 6 as MIDI;
- a separate 18-byte boot-status response using the same `C0/85` request-type/request pair but `wIndex=0`, `wLength=18`.

The Linux 18-byte poll and the original Mac one-byte poll are **not interchangeable**:
- Mac: `wIndex=1`, `wLength=1`, `0x01` means retry.
- Linux: `wIndex=0`, `wLength=18`, first-byte status interpretation distinguishes loading and ready.

The Linux quirk's stereo capture mapping does not explain the Mbox's physical four-input capability (two analogue plus two S/PDIF). The original Mac driver's default interfaces 2/4/5 also differ from the Linux quirk's interface 2/4 mapping. This discrepancy is open and must be resolved from original source/descriptors before finalising channel topology.

Evidence:
- `research/standard-mbox2-tusb3200c-firmware-feasibility-2026-12-16.md`
- `research/companion-mbox2-boot-kext-static-investigation-2026-12-16.md`
- `research/mbox2-hardware-protocol-specification-2026-12-15.md`

**Do not repeat:** generic Linux source review or the already-corrected request-parameter-order audit. Only investigate a specific remaining discrepancy.

### 3.5 Modern USB ownership and Apple audio route — known, not solved

Modern observations:
- `usbaudiod` was associated with interfaces 1–5.
- Ordinary attempts to open audio interfaces 2/4/5 encountered exclusive access.
- Interface 6 was the only demonstrated ordinary-open interface.
- Apple creates an Mbox device entry, but historical Core Audio inventory did not show active channels / a usable stream inventory.

The project has already reviewed:
- Apple IOUSBHost app-process interface ownership and device-request APIs.
- EP0 request recipient semantics and the fact that EP0 is device-wide even when the object was obtained through interface 6.
- Apple's USB Audio class driver compatibility and the documented `InhibitAudioClassDriver` / codeless-dext constraint for replacing the class driver with a custom AudioServerPlugIn.
- Why a custom user-space audio engine cannot simply open interfaces that `usbaudiod` already owns.
- Why DriverKit/dext, seize and service eviction are excluded.

**Current preferred order:** first determine whether Apple's existing USB Audio class driver can publish real usable streams once the device is in its correct state. Keep Apple's audio-interface ownership intact. Use interface 6 only for a separately proven, safe control function if one is needed.

If Apple publishes no usable streams and the required interfaces remain owned, the current no-dext/no-seize route may be blocked. State that plainly; do not invent an ownership bypass.

Evidence:
- `research/apple-native-interface6-control-and-usbaudio-compatibility-audit-2026-12-16.md`
- `research/apple-usb-audio-ownership-strategy-2026-12-16.md`
- `research/apple-usb-audio-class-driver-ownership-constraint-2026-12-15.md`
- `research/apple-usb-device-control-vs-interface-ownership-and-coreaudio-backend-2026-12-16.md`
- `research/user-space-second-pass-review-2026-12-17.md`
- `research/iousbhost-isochronous-user-space-api-review-2026-12-17.md`

### 3.6 Previous live control-request result — do not repeat

A prior ordinary device-level `C0/85` one-byte request returned one byte, `0x01`. A later bounded poll ended with `kIOReturnNoDevice`, zero bytes transferred, and a changed USB service/session identity in the subsequent observation.

The cause is not established. It may involve service/session invalidation or another host/device lifecycle event; do not label it as a confirmed device re-enumeration.

This is a **hard stop** for repeating the same request or poll. No further vendor request, retry loop, reset, configuration change or alternate-setting change is authorised by this roadmap. First finish the static legacy call graph and investigate the historical event using read-only logs/snapshots if those exact records are available.

### 3.7 Mbox2CS / StartupItem investigation — latest progress, 18 December

The original Mavericks binary has already been identified and analysed:

- Path: `/Library/StartupItems/Digidesign Mbox 2/Mbox2CS`
- i386 Mach-O, 38,264 bytes.
- SHA-256: `ca440284b5c5acba95e6365e4c97e9f6b5c85e106ae2f809fc7b93d98e59ec87`.
- Saved files on Mavericks already exist:
  - `/tmp/mbox2cs-disassembly.txt`
  - `/tmp/mbox2cs-objc-metadata.txt`

Do not regenerate these full files unless their existence is checked and they are actually missing.

Already established:
- `MaudioUsbDeviceMonitor::Start` registers `_sDeviceAdded` and immediately processes already-present matching services.
- `_sDeviceAdded` filters vendor ID 0x0dba and forwards matching device entries to `ConfigurationService::DeviceAdded:`.
- `DeviceAdded:` accepts product ID 0x3000 (standard) and 0x4000 (Academic), reads the driver type, then branches on the literal `Boot`.
- Boot branch uses an `_isReenumerated` guard and calls `ConfigurationService::ReenumerateDevice:`.
- Normal branch calls `RayUsbUserClient::Connect::` with service class `RayUserClientDevice`, then calls two preference methods.
- `Connect::` performs IOKit matching and opens the first matching service with user-client type 0.
- Mbox2CS wrappers exist for user-client methods including Open, Close, GetProperty, SetProperty, SetData, GetData and SendMessage. Their existence does not prove that the arrival path calls them.
- `RayBootDriver::SendReenumerateMessage` constructs a message with ID 3 and passes it through `IORegistryEntrySetCFProperties`.
- The companion boot kext's `setProperties()` recognises `MessageId == 3` and invokes a provider virtual method consistent with USB re-enumeration.

Still unresolved:
- Exact names for message refs 0x705c, 0x703c, 0x7038 and 0x7060 in `ConfigurationService::ReenumerateDevice:`.
- Exact selector mapping/order for refs 0x7020 and 0x701c in the preference calls.
- Whether the Boot branch actually creates/uses `RayBootDriver` and reaches `SendReenumerateMessage`.
- Which kernel class implements `RayUserClientDevice`, what its provider is, and how its external method dispatch maps to the wrapper selectors.
- Which wrapper methods are actually called later, with exact arguments and order.

Important collection-history correction:
- The complete disassembly and Objective-C metadata files have already been generated on Mavericks.
- The relevant `otool -s __OBJC __message_refs` and C-string table output was already displayed in the 18 December terminal transcript. Some selectors have been mapped; the remaining mapping work is an **analysis task**, not a reason to rerun all binary collection.
- A later command was accidentally run on the MacBook Pro rather than inside the Mavericks SSH session and therefore failed to find the remote binary and `/tmp` files. That failed local command did not invalidate or delete the Mavericks files.
- Another SSH paste ended at the remote prompt without executing the remaining commands. Do not mistake a blank prompt for a completed collection.

New note:
- `research/mbox2cs-startup-monitor-and-deviceadded-callgraph-2026-12-18.md`

---

## 4. Current blockers and decision gates

### Gate 1 — Normal `RayUserClientDevice` path (static; no hardware)

**Status:** The separate Boot branch is now closed by static evidence. `ConfigurationService::ReenumerateDevice:` creates/initialises the `RayBootDriver` helper, invokes its Boolean `ReenumerateDevice` method, and releases it. That method dispatches to `SendReenumerateMessage`, which sends `MessageId = 3` through `IORegistryEntrySetCFProperties`; the companion boot kext handles message 3 with a provider operation consistent with USB re-enumeration. This proves the Boot helper chain, but does not establish firmware upload or normal-mode initialisation. Do not reopen this branch without contradictory evidence.

**Current question:** Which kernel class implements the `RayUserClientDevice` service, and which external methods are actually called from the normal Mbox2CS path?

Required evidence:
1. Trace callers of `RayConfigurableDevice::initWithDeviceEntry:`, `FindConfigurationDriver`, and `GetFirmwareVersion:`.
2. Map actual call sites and arguments for `Open`, `GetProperty`, `SetProperty`, `SetData`, `GetData`, and `SendMessage` in the normal path.
3. Identify the kernel IOKit personality/class that publishes `RayUserClientDevice` and map its external-method dispatch table to the wrapper selectors.
4. Establish whether `RayUserClientDevice` is implemented by one of the original kexts, a separate installed component, or a framework/service.

Exit criterion: a sourced call graph for normal device arrival and a concrete mapping from each used user-client selector to its kernel-side operation. The saved Mbox2CS disassembly and metadata already exist on Mavericks; do not regenerate them.

### Gate 2 — Establish native Core Audio readiness (read-only modern-host evidence)

**Question:** Does Apple's built-in USB Audio class driver expose usable input/output streams and formats for this Mbox on the current macOS host?

Required inventory:
- Core Audio device UID and transport.
- Input/output stream objects and channel counts.
- Available physical and virtual formats.
- Nominal and available sample rates.
- Device/stream active state and hog/ownership information where available.
- Correlated IORegistry interface ownership and service identities.

A read-only utility already exists:
- `tools/mbox2-coreaudio-readonly-inventory.cpp`

Check its current source and documentation before creating another utility. Build/run status on the M1 Mac must be recorded separately from CI.

Exit criterion:
- Either Apple exposes real usable input/output streams and a supported Core Audio path can be evaluated, or the report documents exactly what is missing and why the native route is not currently usable.

### Gate 3 — Explain the prior `kIOReturnNoDevice` / session-identity change (read-only)

Use existing timestamped logs and before/after snapshots if already saved. Do not repeat the control request to reproduce the event.

Questions:
- Did the IORegistry service terminate and get recreated?
- Did only the user-space session/object become stale?
- Was there a hub/port/power-management or host-controller event?
- What do USB, IOUSBHost, AppleUSBAudio and `usbaudiod` logs show at that exact time?

Exit criterion: evidence-backed explanation, or a documented unresolved cause with a precise statement of what evidence is unavailable.

### Gate 4 — Decide whether Mbox-specific control can coexist with Apple's audio driver

**Question:** Can any required Mbox control operation be issued safely while Apple owns the audio interfaces?

The interface-6 object can send device-recipient EP0 requests, but this does not make EP0 private to interface 6. Apple does not document arbitrary vendor-request arbitration with AppleUSBAudio.

Before any future live request:
- Finish the legacy call graph and identify the exact operation actually used.
- Identify the exact request or user-client operation and all arguments.
- Determine whether it is read-only or state-changing.
- Establish whether it is safe while `usbaudiod` is active.
- Define one-attempt behaviour, timeout, response validation, hard stop and recovery.
- Present the proposed hardware operation and risks before execution.

Exit criterion: a reviewed, supportable control path, or an explicit “not safe / not supported under current constraints” decision.

### Gate 5 — Audio transport architecture feasibility

Do not begin by implementing a custom isochronous engine or virtual HAL bridge.

Order:
1. If native Core Audio exposes streams, validate the physical Mbox via public Core Audio APIs first.
2. If native streams are absent, determine whether the reason is device readiness, descriptors/class-driver compatibility, or unsupported topology.
3. Only if ordinary ownership of the necessary interfaces is genuinely available, evaluate app-process IOUSBHost isochronous APIs against IOUSBLib. Do not treat a compile-only API probe as proof of interface ownership or working transfers.
4. If `usbaudiod` owns the required interfaces and no supported no-dext route exists, stop and report the architecture blocked under current constraints.

Exit criterion: a documented backend decision supported by actual host evidence.

---

## 5. Detailed execution roadmap

Work in this order. Do not skip gates or begin downstream implementation before the upstream exit criteria are met.

### Phase 0 — Session preflight and evidence reconciliation

**Purpose:** prevent duplicate work and protect existing local changes.

At the start of every work session:
1. Read this roadmap and the linked evidence notes before proposing commands.
2. Check the active GitHub branch, latest commit, open PRs and relevant review/comments.
3. Confirm which host is being used (M1 Pro MacBook or Mavericks reference).
4. If a command targets Mavericks, include `ssh mavericks` at the beginning of the command block, then wait for the remote `~$` prompt before pasting the remaining commands. Do not paste a multi-line block and assume it ran just because SSH connected.
5. Before any local Git operation, inspect branch, status, worktrees and ahead/behind state. Never reset, force-push, discard or overwrite local work.
6. Search this roadmap and the linked notes for the proposed task. Mark it **already complete**, **partially complete**, **not started**, or **blocked** before issuing commands.
7. Reuse existing files, saved disassembly, descriptor blobs, logs and inventories. Check for existence before regenerating.
8. Prefer one small, purposeful collection command over long command dumps. State exactly what question the command answers and what output is expected.
9. Record each result once in the appropriate research note and update the roadmap status. Do not leave a result only in a chat transcript.

**Exit criterion:** a written session objective containing only genuinely outstanding work, with the evidence to be reused identified.

### Phase 1 — Complete the Mbox2CS static call graph

**No Mbox hardware required. No USB operations.**

1. Reuse `/tmp/mbox2cs-disassembly.txt` and `/tmp/mbox2cs-objc-metadata.txt` on Mavericks.
2. Reuse the 18 December selector/string-table output already captured in the conversation. Do not rerun full `otool -tvV`, `otool -ov`, or `strings` collection unless a specific missing item is identified.
3. Resolve the remaining selector refs in `ConfigurationService::ReenumerateDevice:`: 0x705c, 0x703c, 0x7038 and 0x7060.
4. Resolve refs 0x7020 and 0x701c in `DeviceAdded:` to the two preference methods, including their exact order.
5. Identify the concrete class behind the object returned by the 0x703c call. Use class metadata, initializer and method bodies, not a guess based on a method name.
6. Trace whether that object reaches `RayBootDriver::SendReenumerateMessage`.
7. Resolve the service implementation for `RayUserClientDevice` by searching the original kext metadata, class names and matching personalities already collected.
8. Map user-client external method selectors 0, 1, 2, 3, 4 and 6 to the kernel-side implementation. Then search the Mbox2CS disassembly for actual call sites and argument values.
9. Draw the complete normal and Boot branch call graphs, marking each edge as proven or unresolved.

**Do not:** re-run device enumeration, connect to USB, test the boot message, or invoke the original controller against the device.

**Deliverables:** update `research/mbox2cs-startup-monitor-and-deviceadded-callgraph-2026-12-18.md`; add a small call-graph diagram/table if useful.

**Exit criterion:** Boot and normal arrival paths are fully traced to their kernel-side operation or a clearly documented boundary.

### Phase 2 — Reconcile the three original components

**No Mbox hardware required. Static analysis only.**

Build one ordered lifecycle model showing the responsibilities and hand-offs between:

1. StartupItem / `Mbox2CS`: device notifications, Boot-vs-normal policy, user-client connection and preference handling.
2. `DigidesignMbox2Boot.kext`: Boot registry personality, `MAudioDriverType=Boot`, message-3 handler and provider re-enumeration dispatch.
3. `DigidesignMbox2.kext`: main audio-driver startup, interface rematch gates, firmware polling routine, audio-engine creation and later stream start.

Keep the Boot helper path distinct from the main driver's `FirmwareHandshake`. Do not treat a message-3 re-enumeration helper as proof that normal audio startup resets/re-enumerates the USB device.

Resolve the original Mac / Linux protocol differences from call-site context and original binary evidence. Keep separate protocol stages separate unless the source proves they are the same transaction.

**Deliverable:** one sourced original-startup state diagram, with confirmed, inferred and unknown edges visibly distinguished.

**Exit criterion:** the original sequence is sufficiently understood to decide which legacy behaviours are relevant to modern macOS and which are legacy kernel mechanics that must not be ported.

### Phase 3 — Modern host read-only diagnosis

**No state-changing USB operations.** Some snapshots require the Mbox connected; if so, state that explicitly before giving the collection command. A read-only inventory must not open, seize, reset or reconfigure interfaces.

1. Inspect the existing `tools/mbox2-coreaudio-readonly-inventory.cpp` and its README. Do not write a second inventory tool unless the existing one is demonstrably inadequate.
2. Record whether it has been built or run on the M1 Mac. CI success is not a local build.
3. Capture Core Audio stream/format inventory through public APIs.
4. Capture a timestamped IORegistry ownership snapshot for interfaces 0–6, including service IDs, interface descriptors, matched clients and current associations.
5. If original timestamps/logs for the previous `kIOReturnNoDevice` event are available, inspect only the relevant time window and relevant USB/audio subsystems.
6. Compare the new read-only evidence with the already saved observations; do not recapture the configuration descriptor.
7. State separately: (a) device enumerated, (b) Core Audio device object exists, (c) streams exist, (d) formats exist, (e) I/O can be started. Never collapse these into “the Mbox works”.

**Deliverable:** a modern host state report with Core Audio and IORegistry evidence and a clear native-driver readiness verdict.

**Exit criterion:** the team knows whether Apple's class driver currently publishes real Mbox streams and what, if anything, is preventing it.

### Phase 4 — Decide and document the safe initialisation route

Do not send another request as an exploratory probe.

1. Use Phases 1–3 to identify which original boot/controller operations are truly necessary for normal device readiness.
2. Classify every legacy operation as:
   - reusable through a documented supported modern API;
   - already handled by Apple's USB stack;
   - legacy kernel-only behaviour that must not be ported;
   - unnecessary for the modern path;
   - unknown / insufficient evidence.
3. Specifically assess whether the Mbox-specific control operation can be performed without disrupting AppleUSBAudio or invalidating its interfaces.
4. Do not assume a request sent through an interface-6 object is interface-6-scoped; device-recipient requests use EP0 and are device-wide.
5. If a hardware test is genuinely necessary, prepare a separate test proposal with exact fields, expected response, single-attempt limit, timeout, hard-stop criteria, recovery plan and the required plug-in warning.
6. If the operation cannot be supported safely under the constraints, record the blocker and stop. Do not route around it by using seize, dext, SIP changes, service eviction or USB reset.

**Deliverable:** an approved modern initialisation design, or a documented feasibility stop.

**Exit criterion:** there is a source-backed, safe and bounded route to the next hardware milestone. Discovery of a legacy call is not itself permission to execute it.

### Phase 5 — Milestone 1: correct device initialisation and LED/power state

This milestone begins only after Phase 4 produces a safe test plan.

Objective:
- Establish correct device-specific initialisation on modern macOS.
- Keep Apple's audio interfaces under their existing owner unless a supported alternative has been proven.
- Observe the expected physical device state, including LEDs, but do not assume an LED is a software boot-state indicator.

Before each hardware test:
- Clearly say whether the Mbox must be connected.
- If required, state **PLUG IN THE MBOX 2 BEFORE CONTINUING.**
- Explain whether the command is read-only or sends a USB request / changes state.
- Use only the exact reviewed operation; no exploratory retries or implicit reset/re-enumeration.
- Stop immediately on unexpected response, transfer length, `kIOReturnNoDevice`, exclusive access or service/session identity change.

**Completion criterion:** device-specific initialisation is repeatable and safe, with the expected device state understood. The USB LED's power-indicator role and Mono LED's physical-switch role must not be misrepresented as protocol status.

### Phase 6 — Milestone 2: real two-way audio

Do not begin this phase until Milestone 1 and the backend ownership decision are complete.

Preferred order:
1. If Apple publishes usable native streams, test the physical Mbox through Core Audio first. Do not build a virtual device merely to duplicate an already working physical device.
2. If a custom USB path is still required and ordinary interface ownership is demonstrably available, perform a compile/API review first, then a separately approved minimal transfer test.
3. Use Mbox-specific full-speed scheduling. Do not copy Eleven Rack high-speed microframe assumptions.
4. Resolve the interface discrepancy: original Mac default active interfaces 2/4/5 versus Linux quirk interface 2/4; confirm the descriptor and routing/source-selection semantics.
5. Confirm packed 24-bit wire byte order and endpoint packet geometry from evidence, not assumptions.
6. Determine how the physical four-input capability (two analogue plus two S/PDIF) maps to the actual USB streams. Linux's stereo capture quirk alone does not prove four simultaneous USB capture channels.
7. Implement playback/capture scheduling, transfer pools, cancellation and teardown only after topology and ownership are proven.
8. Measure underruns, overruns, timing and transfer errors. Define hard-stop behaviour for all unexpected results.

**Completion criterion:** genuine, stable simultaneous USB playback and capture, with channel mapping, sample format and supported sample rates verified on the physical device.

### Phase 7 — Milestone 3: shared memory and Core Audio HAL

This phase is downstream of real audio. Do not treat a visible HAL device with no functioning transport as completion.

Use Matt Housley's Eleven Rack project as an architectural reference only:
- Reuse appropriate engine lifecycle, ring-buffer, supervision and AudioServerPlugIn patterns.
- Rework all Mbox-specific USB protocol, interface mapping, full-speed timing, channel topology and formats.
- Retain MIT notices for any Matt-authored material copied or substantially adapted; do not change the repository's overall licence by implication.

Implementation sequence:
1. Confirm the shared-memory ABI against actual Mbox channel topology and sample format.
2. Complete ring lifecycle, versioning, bounds, ownership and concurrency tests.
3. Implement engine supervision and a single USB owner.
4. Implement HAL device/stream/property/timing publication.
5. Verify Core Audio sees the actual supported channels and sample rates.
6. Verify the real-time path does not allocate, block or perform USB operations in the HAL callback.
7. Validate stability with repeated start/stop and multiple Core Audio clients.

**Completion criterion:** Core Audio exposes the verified Mbox device topology and stable two-way audio through the finished engine/HAL path.

### Phase 8 — Milestone 4: existing application integration

Only after the engine and HAL transport are real:
1. Retain the existing Mbox UI and diagnostics.
2. Add a clear engine supervisor/control/status interface.
3. Ensure the app does not independently open USB or compete with the engine.
4. Define clean startup, shutdown, crash recovery and device-disconnect behaviour.
5. Keep Mbox2Control preview work secondary to the driver/audio milestones unless explicitly reprioritised.

**Completion criterion:** the existing application can supervise and report the working engine without becoming a second hardware owner.

### Phase 9 — Milestone 5: DAW and LUNA validation

Only after real Core Audio I/O is complete:
1. Test ordinary playback and recording.
2. Test simultaneous playback and recording.
3. Test multiple Core Audio clients and common sample-rate changes.
4. Test repeated device/app/DAW start and stop.
5. Validate LUNA last.

**Completion criterion:** reliable real-world DAW operation, including LUNA, with no unresolved USB ownership or audio transport faults.

---

## 6. Next session — exact starting point, not a fresh investigation

The next session must begin with **Phase C: identify and trace the normal `RayUserClientDevice` kernel user-client implementation**. Phases A and B of the Mbox2CS Boot-path investigation are now complete from the 18 December selector-reference capture. No Mbox hardware is required. This is read-only analysis of the existing Mavericks evidence and archived installer.

### Already available on Mavericks

- `/Library/StartupItems/Digidesign Mbox 2/Mbox2CS`
- `/tmp/mbox2cs-disassembly.txt`
- `/tmp/mbox2cs-objc-metadata.txt`

### Do not run again

- Full `otool -tvV` disassembly generation.
- Full `otool -ov` metadata generation.
- A broad `strings` dump.
- USB enumeration or descriptor collection.
- Any USB control request, interface open, reset or re-enumeration.

### First analytical tasks

1. Treat the normal-branch selector mappings as complete: `0x7020 = LoadPreferences` and `0x701c = SetPreferences:` were confirmed in the 17 December note. Do not spend time re-running or re-decoding them.
2. **Completed 18 December:** the Boot-branch references `0x703c` and `0x7038` map to `initWithDeviceEntry:` and `ReenumerateDevice`; the method metadata identifies the receiver as `RayBootDriver`. Reference `0x70bc` maps to `SendReenumerateMessage`.
3. **Completed 18 December:** the saved disassembly and metadata prove the call chain from `ConfigurationService::ReenumerateDevice:` through `RayBootDriver::ReenumerateDevice` to `SendReenumerateMessage`, which sends `MessageId = 3` to the companion Boot kext. The lifecycle references `0x705c`/`0x7060` play allocation/release roles; their selector text was not separately decoded.
4. The normal path's service string `RayUserClientDevice` and the separate `RayConfigurableDevice::FindConfigurationDriver` lookup for `IOClass = RayUserClientDevice` are already documented. The remaining question is the owning kernel class/provider and its user-client method implementation—not rediscovering the service string.
5. Update the 18 December Mbox2CS note and this roadmap only with newly proven call edges. If the existing transcript lacks a required raw word, ask for that narrow output only.

### SSH/paste discipline

When a command must run on Mavericks, begin the block with:

```bash
ssh mavericks
```

Wait until the remote `~$` prompt is visible. Only then paste the remote commands. The previous failed attempt happened because commands were pasted during the SSH transition or later ran on the MacBook Pro, where the Mavericks-only binary and `/tmp` files do not exist. A successful SSH login followed by a blank prompt does not mean the commands ran.

The next session should not spend time diagnosing that shell transition again. Confirm the remote prompt once, run the short targeted read-only collection only if needed, and proceed to analysis.

---

## 7. Repository and validation status

As of 18 December 2026:
- The active research branch is `mbox2-matt-integration`.
- Draft PR #31 is open and is the current consolidation/review track.
- The 18 December Mbox2CS call-graph note is committed on this branch; its preference-selector paragraph is being reconciled with the already-confirmed 17 December mapping.
- Descriptor-audit parser tests and the host-independent protocol-core tests have passed GitHub Actions as recorded in PR #31.
- The shared-memory transport ABI has a draft header and layout tests.
- These are repository/CI results only. They are not proof of a local M1 Mac build, live USB access, LED response, audio streaming or LUNA operation.
- The local Mac worktree has previously had unpushed commits and modified files. Before any future local Git operation, inspect status/worktrees/branches and reconcile deliberately. Do not assume GitHub branch state equals local working-tree state.

Relevant PR and research links:
- [Draft PR #31 — user-space integration plan](https://github.com/Jezzagitnz/mbox2-resurrection/pull/31)
- [18 Dec Mbox2CS startup monitor and DeviceAdded call graph](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/mbox2cs-startup-monitor-and-deviceadded-callgraph-2026-12-18.md)
- [Companion boot-kext static investigation](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/companion-mbox2-boot-kext-static-investigation-2026-12-16.md)
- [Original installer package inventory and StartupItem linkage](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/original-installer-package-inventory-and-startup-linkage-2026-12-17.md)
- [USB reset/re-enumeration wrapper call-graph audit](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/usb-reset-and-reenumeration-wrapper-callgraph-2026-12-16.md)
- [Apple-native interface-6 control and USB Audio compatibility audit](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/apple-native-interface6-control-and-usbaudio-compatibility-audit-2026-12-16.md)
- [Apple USB-audio ownership strategy](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/apple-usb-audio-ownership-strategy-2026-12-16.md)
- [Mbox hardware/protocol specification](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/mbox2-hardware-protocol-specification-2026-12-15.md)
- [Matt-to-Mbox integration map](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/matt-to-mbox2-integration-map-2026-12-15.md)
- [Current source / engine readiness audit](https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/mbox2-current-source-engine-readiness-audit-2026-12-15.md)

---

## 8. Session completion checklist

At the end of each session, update this roadmap or the linked evidence note so the next session can start immediately:

- [ ] What exact question was investigated?
- [ ] Which existing notes/files were checked first?
- [ ] Which commands were actually executed, and on which host?
- [ ] Were they read-only, or did they contact/change hardware?
- [ ] What new evidence was obtained?
- [ ] Which previous assumption was confirmed, corrected or rejected?
- [ ] What is now complete, still open, or blocked?
- [ ] What exact next action is required?
- [ ] Was the research committed to GitHub and the commit verified?
- [ ] Did any local working-tree state remain untouched?

**Project success is not enumeration, Audio MIDI Setup visibility, an interface-6 open, a compiling project, or a virtual HAL device with no functioning transport.** Success means safe device initialisation, genuine two-way audio, correct Core Audio channels and formats, and finally reliable DAW/LUNA operation.


## 10. 18 December continuation — Boot branch closed, normal user-client next

The 18 December targeted Mavericks capture closed the previously open Boot-helper call chain. The Mbox2CS message-reference entries identify `initWithDeviceEntry:` (`0x703c`), `ReenumerateDevice` (`0x7038`), and `SendReenumerateMessage` (`0x70bc`). Objective-C metadata maps them to `RayBootDriver` methods at `0x411b`, `0x410a`, and `0x4292`. The helper sends `MessageId = 3`; the companion Boot kext dispatches that message to the USB-device provider's re-enumeration method. This does not establish firmware transfer, LED control, or normal-mode initialisation.

**Next target — Phase C:** locate the kernel class/personality implementing `RayUserClientDevice` in the original installed kexts and the archived installer. Then map the external-method dispatch table against the already known Mbox2CS wrappers and preference exchange. Do not repeat discovery, descriptor reading, interface-6 basics, or the now-closed Boot selector work. No hardware is needed for this static research.


## 11. 18 December late-session checkpoint — Phase C remains next

The user's final read-only Mavericks output reconfirmed the Mbox2CS Objective-C method metadata and complete message-reference table. It added no caller disassembly, so it does not identify which normal-path wrappers are invoked after connection. It confirms these type encodings:

- `SetPreferenceData:` (`0x4bf3`): `i12@0:4^{PreferenceData=CC}8`.
- `GetPreferenceData:` (`0x4c62`): `i12@0:4^{PreferenceData=CC}8`.
- `SetData:::` (`0x4cd1`): `i20@0:4I8^v12L16`.
- `GetData::::::::` (`0x4d35`): `i40@0:4I8^v12^I16L20L24L28L32L36`.

The metadata also identifies `RayConfigurableDevice::FindConfigurationDriver` (`0x497d`) and `GetFirmwareVersion:` (`0x4ae5`). These are tracing targets, not evidence that firmware is transferred or that these methods run during ordinary device arrival.

**Current status:** the Boot helper call chain (Phase A/B) is closed by the 18 December callgraph addendum. Phase C remains the active static task: find the kernel implementation/personality for `RayUserClientDevice`, map its external-method dispatch, and trace actual Mbox2CS callers/arguments for the wrappers and `RayConfigurableDevice` methods. The command output shown in chat was metadata and message-reference data only; it did not contain the caller instructions needed to close that task.

No further terminal work is needed from the user for this checkpoint. No hardware was connected or accessed; no USB operation occurred. The Mbox is not required for the remaining static research.


### 3.8 Remote-only research boundary and collection gap — 18 December

A fresh inventory of the current GitHub tree confirms that the repository contains the original installer DMG and interpreted research notes, but does not contain the expanded package payload, the Mbox2CS executable, or its raw disassembly. The saved Mbox2CS instruction listing and Objective-C metadata remain on the Mavericks reference host only. Consequently, GitHub-only work can audit the research ledger, compare public source, check project constraints, and prepare a precise next extraction; it cannot independently reconstruct new Mbox2CS instruction-level call sites that are not present in the repository.

The existing `tools/collect_original_driver_static.sh` is specifically a collector for the main `DigidesignMbox2.kext` and optional companion `DigidesignMbox2Boot.kext`. It does **not** collect the StartupItem `Mbox2CS` executable or its Objective-C metadata/disassembly. The existing installer DMG can be used as the source archive, but the proprietary extracted payload/raw disassembly should remain private rather than being committed publicly. The Mbox2CS hash has already been recorded in the installer inventory.

The raw 646-byte configuration descriptor is also not in the GitHub tree. Its parsed summary is present, but the descriptor's endpoint synchronization/usage bits and complete AudioControl entity graph cannot be independently re-audited from the repository. This is a separate modern Core Audio compatibility blocker; do not ask for a repeat capture because the original raw file is believed to remain on the development Mac.

**Remote-only work that remains useful:** review the normal user-client call graph notes for internal consistency; identify public source for the Linux quirk and Apple USB Audio constraints; check that the current source and roadmap do not contradict the agreed no-seize/no-reset/no-dext architecture; and prepare a single narrow, read-only Mavericks extraction request for when that host is available. Do not invent new hardware tests to fill a static evidence gap.


## 3.9 Ready-state trigger — Linux source cross-check (18 December 2026)

A primary-source review of the original Linux Mbox 2 support patch (Damien Zammit, merged for Linux 3.8; commit `cb99864d40e46dea9c2aa3eaa97517b776f91024`) sharpens the remaining question.

### What the Linux implementation actually does

- It first checks that the currently enumerated configuration descriptor has `wTotalLength == 646`. This is a boot-stage signature/check, not a firmware payload.
- It then issues an **IN** vendor/device control request: `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1`, `wIndex=0`, `wLength=18`. It waits 500 ms between polls and checks the first returned byte.
- The first byte `0x01` means `MBOX2_BOOT_LOADING`; `0x02` means `MBOX2_BOOT_READY`.
- On ready, Linux rereads the device descriptor, resets the USB configuration, then performs a separate three-request 48 kHz setup sequence. Those later operations occur **after** ready and must not be mistaken for the ready trigger.
- The patch contains no host-to-device firmware image transfer in this boot routine. Its own comment describes the device as loading firmware onboard, while the host waits for initialisation.

### Consequence for the investigation

The best-supported model is now that the firmware is onboard and the host observes a device-side transition from loading to ready. However, the available Linux source does **not** establish what starts or advances that internal loading process. The `C0/85` IN request may be a pure status read or may have a device-specific side effect; source code alone cannot decide that. Do not call it a proven trigger.

This also explains why the 646-byte configuration descriptor matters: Linux uses its total length to recognise the pre-ready/boot-stage descriptor layout before polling. The 646 bytes are not evidence of a 646-byte firmware download.

### Exact unresolved question

Trace the original device-side/driver-side path that makes the boot-stage device progress to `0x02`, and determine whether the transition is automatic after USB power/enumeration, initiated by a specific host request, or caused by a boot-driver lifecycle event. Prioritise the original `RayUserClientDevice` kernel implementation and the original boot-stage request handling. Keep the Mac `C0/85` tuple (`wIndex=1, wLength=1`) distinct from Linux's tuple (`wIndex=0, wLength=18`).

**Safety boundary:** no new USB operation is authorised by this finding. The previous modern-Mac request ended in `kIOReturnNoDevice` and must not be repeated. This section is static research only; the Mbox does not need to be connected.

**Primary references:** Linux Mbox 2 support patch, commit `cb99864d40e46dea9c2aa3eaa97517b776f91024`; current upstream implementation in `sound/usb/quirks.c`. The original patch author explicitly described the work as trial-and-error because no device specifications were available.


## 3.10 Firmware-version and LED-startup cross-check (18 December 2026)

A public community investigation and the official Digidesign v1.43 updater release notes were checked to distinguish the device's installed firmware revision from the boot-ready transition.

### Evidence

- A public report describes a unit initially reporting firmware v1.24. After installing the legacy Pro Tools 7 driver stack, the author reports that the Mbox 2 front-panel lights illuminated; a subsequent firmware-updater utility reported the installed revision and could update it to v1.38. This is an anecdotal report, not a captured USB trace, so it does not identify which driver operation illuminated the LEDs.
- The same report says v1.38 appeared sufficient for Linux support. The user's target has already been observed as USB bcdDevice 0x0138 (displayed as 1.38), so there is no present evidence that this target needs a firmware-version upgrade merely to reach its original working state.
- Digidesign's official v1.43 updater notes describe a specific S/PDIF sample-rate lock issue fix. They do not describe v1.43 as a general boot-readiness fix. Firmware updating is therefore a separate maintenance/feature path, not the leading explanation for the missing ready transition on this 1.38 unit.
- The community report identifies the v1.43 Mac updater bundle as containing a firmware.bin payload. Other commenters report risky or failed DFU attempts; do not treat the suggested third-party flashing workflows as a safe or necessary project step.
- The Mbox 2 Getting Started guide also documents that the USB LED may fail to illuminate after installation and describes host-side reconnect/restart troubleshooting. This is consistent with LED state being an observable initialisation symptom, but does not expose the underlying command.

### Interpretation for this project

The firmware-version evidence lowers the priority of “wrong firmware revision” as the explanation for this specific device: it is already at 1.38, a revision publicly reported as Linux-compatible, and the known-good Mavericks installation operates it. The anecdote that LEDs illuminated after a legacy driver installation is a useful lead that host-side driver initialisation matters, but the report does not isolate the decisive request.

Keep three operations separate in the evidence ledger:

1. **Boot-ready transition:** device reports loading (0x01) then ready (0x02). The trigger remains unknown.
2. **Post-ready audio configuration:** Linux's later descriptor refresh/configuration and 48/24 setup requests; not the ready trigger.
3. **Firmware update/DFU:** changes the installed firmware revision (for example 1.24 to 1.38 or 1.43); not shown to be required for a unit already at 1.38.

**Next static target:** trace the original Mac GetFirmwareVersion: and FindConfigurationDriver implementations and their callers in the saved Mbox2CS disassembly, then correlate with the main kext's FirmwareHandshake and its caller. The key question is whether the Mac driver initiates a device-side boot action before polling, or merely waits for the onboard process to finish. No Mbox connection or hardware operation is required for this static work.

**Sources:** official Digidesign *Mbox 2 Firmware Updater v1.43* release notes (16 December 2006); public vectorsigma/upgrading-mbox2-firmware.md account and comments; Mbox 2 Getting Started Guide LED troubleshooting section.

## 3.11 Independent modern macOS implementations — ready polling and its limits (18 December 2026)

A GitHub search located two additional public macOS implementations for the **standard Mbox 2 USB** (VID 0x0dba, PID 0x3000), in addition to the already reviewed Linux ALSA quirk. These are useful cross-checks because they exercise the original device on modern macOS, but neither establishes the device-side cause of the loading-to-ready transition.

### A. Mbox 2 (DIY) driver — simonwjc/mbox2-macos-driver

Repository: https://github.com/simonwjc/mbox2-macos-driver  
Relevant files: MboxDIY.c, tools/mbox2probe.c, and README.md.

The README explicitly lists both the full-size Mbox 2 and Mbox 2 Mini, says both report USB ID 0dba:3000, recommends firmware 1.38 or newer, and reports that after installation the green USB light comes on within a few seconds. The project reports testing on Catalina/Intel and macOS 26/Apple Silicon M4. Its README describes the following order:

1. Send vendor request 0x85 until the device reports READY.
2. Select audio interface alternate settings and configure 48 kHz.
3. Start streaming.

The actual usb_start() implementation is more precise:

- It finds the IOUSBHostDevice service and calls ordinary device-level USBDeviceOpen().
- It then calls DeviceRequest using bmRequestType=0xC0, bRequest=0x85, wValue=1, wIndex=0, wLength=18.
- It repeats this IN request, up to 12 times with 500 ms sleeps, and considers the device ready when response byte 0 is 0x02.
- Before that ready check completes, this function contains no host-to-device firmware payload or OUT request. The request is device-to-host (IN); the code observes the returned state.
- Only after polling does it call SetConfiguration(1), then attempt to open interfaces 4 and 2 and select streaming alternates.

The standalone tools/mbox2probe.c follows the same order: device open, the same 18-byte IN poll, then SetConfiguration(1), then audio interface setup.

This is important independent confirmation that a modern macOS implementation for the standard Mbox 2 uses the Linux 18-byte status transaction and treats 0x02 as READY. It also shows a working project reporting the USB LED illuminated after its overall startup. It does not show that the IN poll itself causes the transition; no host-to-device boot-start command is visible before it.

### B. Necromancer Audio — StrangeCalibur/necromancer-audio

Repository: https://github.com/StrangeCalibur/necromancer-audio  
Relevant files: src/mbox_native.m, docs/ARCHITECTURE.md, docs/QUALIFICATION.md, and issue #3.

This project also targets the original full-size Mbox 2, but its public beta deliberately accepts firmware 1.43 only. Its native capture path:

1. Reads the device and configuration descriptors and verifies the 646-byte configuration profile.
2. Reads the active configuration.
3. Polls 0xC0/0x85, wValue=1, wIndex=0, wLength=18, stopping on response byte 0x02 and treating 0x01 as loading.
4. Reads the active configuration again.
5. Reconciles/selects configuration 1, then opens interfaces 2 and 4, selects alternate 2, sets and reads back 48 kHz, and opens the isochronous pipes.

The source explicitly sets firmware_write=false; no firmware upload is part of this path. Its capture path uses IOUSBHostObjectInitOptionsDeviceCapture and requires administrator authentication. That exclusive device-capture design is not a candidate for this project under the agreed ordinary-access/no-seize constraints. The project is cited here only for its static request and call-order cross-check.

Issue #3 records a user's standard Mbox 2 reporting revision 1.38 (bcdDevice 0x0138) that the project rejected solely because its current eligibility gate requires revision 1.43. That is a software support gate, not evidence that 1.38 cannot reach the device's boot-ready state. It is consistent with the separate Linux and MboxDIY evidence that 1.38 has been used as a supported revision.

### What this changes — and what it does not

The three host implementations now agree on the same status tuple for the ready-state check:

bmRequestType=0xC0, bRequest=0x85, wValue=1, wIndex=0, wLength=18

They all treat the first response byte as a state value, with 0x01 loading and 0x02 ready. The two modern macOS implementations both perform this check before their post-ready configuration/audio setup. Neither shows a firmware image being sent to the device before readiness.

This materially strengthens the interpretation that 0xC0/0x85 with the 18-byte response is the ready-state query used by working modern host software. It still does not prove whether the request has a side effect inside the device. The public host code cannot reveal the internal firmware transition logic.

The key unresolved question is therefore narrower:

- Does the Mbox transition to ready autonomously after power-on/enumeration, with the host merely polling it?
- Does opening the device or issuing the first 0xC0/0x85 IN request cause an internal boot step?
- Is there a separate boot-loader/device lifecycle event not represented in these host-side sources?

No public source reviewed here contains a preceding host-to-device firmware-load command that explains the transition.

### Project compatibility and safety boundary

Do not copy the complete MboxDIY or Necromancer startup procedure into Mbox 2 Resurrection:

- MboxDIY calls SetConfiguration(1) after the poll and deliberately races usbaudiod to acquire interfaces; its README documents a helper that restarts usbaudiod. Those ownership/configuration actions conflict with this project's explicit constraints.
- Necromancer uses exclusive device capture and requires firmware 1.43; neither is accepted as a project implementation route.
- The fact that these projects use the Linux-style IN status request does not authorise replaying it on the user's device. The previous modern-Mac request ended in kIOReturnNoDevice with a changed service/session identity. No further live USB request, configuration change, interface open, reset, seize, or system-service intervention is authorised by this research.

### Next useful static work

The highest-value missing evidence remains device-side or original-driver-side, not another host-side copy of the poll. When the Mavericks reference is available, continue the already planned read-only extraction of the saved Mbox2CS caller disassembly and the original GetFirmwareVersion: / FindConfigurationDriver implementations. Then identify whether the original normal-mode user-client path performs any operation before FirmwareHandshake(false) that could initiate the device's internal loading. Keep the proprietary executable and raw disassembly private.

**Sources checked:**  
- https://github.com/simonwjc/mbox2-macos-driver (README.md, MboxDIY.c, tools/mbox2probe.c; current main branch, December 2026).  
- https://github.com/StrangeCalibur/necromancer-audio (README.md, src/mbox_native.m, docs/ARCHITECTURE.md, docs/QUALIFICATION.md).  
- https://github.com/StrangeCalibur/necromancer-audio/issues/3 (firmware 1.38 eligibility report).  
- Linux Mbox 2 support patch and current sound/usb/quirks.c, already cited in section 3.9.

## 3.12 Mbox 2 (DIY) driver — implementation and evidence assessment (18 December 2026)

A deeper source review was made of https://github.com/simonwjc/mbox2-macos-driver (MIT, main branch; release v1.1, published 3 December 2026). This is a significant practical reference for the standard full-size Mbox 2, but its README claims, source behavior, hardware qualification evidence, and compatibility with this project's ownership constraints must be kept distinct.

### Scope and claimed results

The repository describes an AudioServerPlugIn/Core Audio driver for Mbox 2 and Mbox 2 Mini (USB 0dba:3000), 2 input + 2 output channels, 24-bit at 48 kHz, reconnect after unplug/replug, and operation from Catalina/Intel through macOS 26/Apple Silicon M4. Its supported-hardware table says the full-size Mbox 2 has two mic/line/DI inputs plus S/PDIF/MIDI, and lists inputs 1 and 2 and playback as tested. It recommends firmware 1.38 or newer, so the project's target bcdDevice 0x0138 meets the stated minimum.

The README explicitly claims that, after installation and plugging in the Mbox, the green USB LED comes on within a few seconds and the device appears as “Mbox 2 (DIY)” in System Settings and audio apps. It also says logs should show “found Mbox 2”, “boot READY”, and “streaming (playback on)”. This is directly relevant to the project's missing USB-light/initialisation milestone.

Evidence strength needs qualification: the repository has four commits, all on 3 December 2026; one v1.1 release with a 40,738-byte installer and three recorded downloads at the time checked; no GitHub issues, no pull requests, no stars/forks, and no public test logs, screenshots of the green LED, recorded audio samples, or independent user qualification reports found. The README is the author's hardware-test assertion, not independent corroboration. The README's matrix does not specify which exact Mac model/OS combination was tested with which exact full-size Mbox unit. The author reports Catalina/Intel and macOS 26/M4 testing, but detailed qualification records are absent.

### Exact startup order in MboxDIY.c

The usb_start() implementation (around lines 486–590) does the following:

1. Finds the standard Mbox USB device using VID 0x0dba / PID 0x3000.
2. Calls ordinary USBDeviceOpen().
3. Polls with an IN vendor/device control request: bmRequestType 0xC0, bRequest 0x85, wValue 1, wIndex 0, wLength 18. It tries up to 12 times, sleeping 500 ms between attempts, and treats response byte 0 == 0x02 as READY.
4. Logs READY or “no READY reply, continuing”.
5. Calls SetConfiguration(1).
6. Attempts ordinary USBInterfaceOpen() on capture interface 4 and playback interface 2.
7. Selects alternate setting 2 on capture interface 4, locates endpoint 0x85, and sets 48 kHz on endpoint addresses 0x85, 0x86 and 0x03.
8. Opens the playback interface's alternate 2 and endpoint 0x03, then starts asynchronous isochronous capture and playback.

**Critical nuance:** READY is not a hard gate. If the poll never returns 0x02, the code logs “no READY reply, continuing” and still proceeds to SetConfiguration(1) and interface setup. Therefore the README's reported green LED and successful streaming do not prove that the status poll itself caused the READY transition, or even that the code required a READY response to reach the later stages. The first clear host-to-device operation after the poll is SetConfiguration(1); subsequent alternate-setting and endpoint-rate requests also occur before streaming. The source does not directly write an LED state or upload firmware.

The poll tuple is the Linux-style 18-byte request (wIndex 0), not the original Mac driver's one-byte request (wIndex 1). This is strong independent support for using the Linux-style tuple as the modern host-side status query in source analysis. It does not settle whether the query is pure observation or has a device-side side effect.

### What is actually implemented

The main source contains both capture and playback paths, despite a stale file-header comment saying “Input only”. Capture uses interface 4 alt 2, endpoint 0x85, stereo packed 24-bit big-endian samples. Playback uses interface 2 alt 2, endpoint 0x03, stereo packed 24-bit samples. The AudioServerPlugIn exposes separate input and output streams, converts between Core Audio float samples and USB 24-bit samples, and uses USB bus-frame timing to align its sample clock. A separate tools/halrec.c records through Core Audio and reports timestamp jumps. These are credible implementation artifacts, but the existence of a test utility is not itself proof that a particular hardware run passed.

The scope is only 2 capture channels + 2 playback channels. It does not implement the full-size Mbox 2's additional two S/PDIF capture channels, S/PDIF output controls, or MIDI. Thus it is a major proof-of-concept for analog stereo duplex, not the complete four-input feature target.

### Modern macOS USB ownership workaround — incompatible as-is

On macOS 14 and later, the repository says Apple's usbaudiod claims the Mbox audio interfaces. The installer therefore installs a root launch daemon helper. The helper watches for the Mbox, checks whether usbaudiod appears beneath the device in IORegistry, and sends SIGTERM to usbaudiod (up to three attempts). launchd restarts it, and MboxDIY attempts to open the audio interfaces as they become free. The README warns that other class-compliant USB audio devices drop out for about one second.

MboxDIY itself uses ordinary USBDeviceOpen and USBInterfaceOpen; it does not use USBDeviceOpenSeize or USBInterfaceOpenSeize. However, its helper deliberately terminates/restarts Apple's usbaudiod to evict its interface ownership. This is still an ownership-eviction strategy and conflicts with this project's explicit no-killing/no-evicting-usbaudiod requirement. The separate diagnostic tool mbox2probe.c does contain a USBInterfaceOpenSeize fallback, but that is not the main AudioServerPlugIn path; it is also not acceptable for this project.

The installer is not notarised. Its postinstall restarts coreaudiod, and the helper is installed as a root LaunchDaemon. Do not install or run it as-is on the project Mac without an explicit review and decision; this note is source research, not an installation recommendation.

### Implication for Mbox 2 Resurrection

This project is not a reason to discard our work. It is a significant new reference that narrows the practical gap:

- It demonstrates a public, modern macOS AudioServerPlugIn implementation targeting the same standard Mbox 2 VID/PID and explicitly recommends the exact firmware revision already on our unit (1.38).
- Its README reports the USB LED lighting and 2-in/2-out audio device becoming available. If independently confirmed on the author's full-size unit, that would establish that the LED/initialisation hurdle can be crossed on modern macOS without a custom kernel extension.
- Its startup sequence shows a concrete candidate path: device open -> Linux-style 18-byte status poll -> configuration 1 -> interface 4/2 alternate 2 -> endpoint 48 kHz setup -> isochronous streams.
- It does not isolate the exact cause of the USB LED turning on because it continues after a failed READY poll, and performs several later configuration steps before streaming.
- Its usbaudiod helper is not compatible with the project's agreed ownership architecture. The transport/clock/HAL code may still be studied, but no service termination, interface seize, or live hardware replay is authorised.

**Assessment:** treat MboxDIY as the strongest practical external reference found so far, and as evidence that the original full-size Mbox 2 can reportedly be used for stereo duplex Core Audio on modern macOS. Treat “green USB LED solved” as a promising author-reported result, not yet an independently verified or causally explained result. Our next useful work should compare its exact startup ordering and transport/HAL implementation with our existing source and constraints, then, when a computer is available, seek confirmation from the author or an independently reproducible test record. Do not repeat any USB hardware operation during this research checkpoint.

**Sources checked:** repository README.md; MboxDIY.c (especially usb_start, capture/playback asynchronous paths, AudioServerPlugIn properties and IO operations); helper/mboxdiy-helper.c; helper LaunchDaemon plist; install.sh; make_installer.sh; tools/mbox2probe.c; tools/halrec.c; GitHub release v1.1 and commit history. Repository and release: https://github.com/simonwjc/mbox2-macos-driver


## 3.13 Complete MboxDIY repository audit and upstream inclusion (18 December 2026)

The entire tracked tree of `simonwjc/mbox2-macos-driver` was reviewed, not only its README. The repository contains 14 tracked files: the 1,165-line `MboxDIY.c` AudioServerPlugIn/USB transport; `Info.plist`; MIT `LICENSE`; README; helper C source and LaunchDaemon plist; install, package-build and uninstall scripts; two diagnostic C tools; `.gitignore`; and two hardware reference images. There are no unit-test directories, CI workflows, committed hardware test logs, WAV samples or independent qualification reports.

The full file-by-file audit, startup/transport analysis, safety review and integration map is recorded in [research/mboxdiy-complete-source-audit-2026-12-18.md](mboxdiy-complete-source-audit-2026-12-18.md).

### Key additional source findings

- The main C file is 1,165 lines and contains both capture and playback despite its stale “Input only” header. It exposes stereo input and output, converts between packed 24-bit USB samples and Float32 HAL buffers, schedules asynchronous isochronous transfers, and tracks clock drift using USB bus frames.
- Its 48 kHz endpoint SET_CUR calls target 0x85, 0x86 and 0x03, but ignore transfer errors and do not read the rates back. Its READY polling helper also discards the transferred-byte count and the loop does not validate IOReturn/length before reading response byte zero.
- The HAL object model is fixed at 2-in/2-out, 48 kHz; the device reports alive even when disconnected; the input/output stream active state is shared; and the detached USB thread has no corresponding stop/join lifecycle.
- `halrec.c` is a useful HAL capture/timestamp diagnostic, but no run results are committed. It checks silence only on channel 1.
- `mbox2probe.c` is capture-only and includes a `USBInterfaceOpenSeize()` fallback; it is not acceptable to run/adapt under our rules.
- The root helper explicitly SIGTERMs `usbaudiod`, with a documented temporary dropout for other class-compliant USB audio devices. It must not enter the active product.
- The installer and uninstaller perform system-wide writes and restart Core Audio; they are references only, not our installer.

### Upstream pin and licence

The complete upstream repository is now pinned as a Git submodule at `third_party/mbox2-macos-driver`, commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4`. This includes the upstream files and images without altering their contents. The submodule retains its own MIT `LICENSE`, copyright (c) 2026 Simon Clayden.

The project's root licence is GPL-3.0. MIT is compatible with GPL-3.0, so no root licence change is required. Preserve the MIT notice for any copied or adapted portions. The root GPL licence continues to cover our project code; it does not erase the separate upstream notice.

### Integration direction

Keep the upstream source pinned and intact as the reference. Selectively adapt the isochronous transfer, 24-bit conversion, ring-buffer, USB-frame clock and HAL property concepts into our separate user-space USB process plus shared-memory/HAL architecture. Do not import the `usbaudiod` killer, seize fallback, or installer/service lifecycle unchanged.

This audit does not prove the USB LED trigger. MboxDIY continues after a failed READY poll; configuration selection, alternate settings, endpoint-rate requests and streaming all follow. The author-reported LED result remains promising but unverified and not causally isolated. No hardware operation was performed.

### Direct comparison with our current source

A source-level comparison of `Mbox2Control` shows that the project has ordinary interface discovery/open and a manual original-Mac handshake probe, but it does not yet implement the audio bring-up/streaming stages found in MboxDIY. In particular, the current service has no `SetConfiguration(1)`, audio alternate-setting selection, endpoint sample-rate SET_CUR, or isochronous streaming implementation. MboxDIY supplies concrete examples of those missing software layers, while also exposing why its helper and direct-in-coreaudiod USB ownership cannot be copied unchanged. The detailed file/API comparison is in the complete audit note.

The current app uses `IOUSBDeviceInterface182` and `IOUSBInterfaceInterface500`; MboxDIY uses `IOUSBDeviceInterface320` and `IOUSBInterfaceInterface300` via `IOUSBHostDevice`. This API/version difference is worth resolving in a software-only bridge design before deciding which pieces to port. No hardware request or configuration change is authorised by this comparison.

## 3.14 MboxDIY build/source validation workstream (18 December 2026)

A build-only validation pack has been added under `tools/mboxdiy-validation/`, with a macOS 26 Apple Silicon GitHub Actions workflow at `.github/workflows/mboxdiy-source-validation.yml`.

The pack contains:
- `validate-mboxdiy.sh`: checks the exact pinned submodule revision, validates the upstream HAL `Info.plist`, compiles the unmodified upstream `MboxDIY.c` against the macOS SDK for arm64, ad-hoc signs and verifies the bundle, and archives the build. It does not install or load the bundle.
- `test-source-claims.py`: offline source-contract tests for the VID/PID, 18-byte Linux-style READY query, READY non-gating behavior, configuration ordering, capture/playback interfaces and alternate settings, 48 kHz endpoint requests, duplex HAL objects, helper ownership workaround, and probe seize fallback.
- `README.md`: exact local commands and the scope/limitations of a PASS.

The CI workflow checks out the pinned submodule, runs the source tests, compiles the plug-in on `macos-26`, and uploads a build-only artifact. The workflow deliberately does not compile or run the root helper, package or install the driver, restart Core Audio, invoke `mbox2probe`, or communicate with USB hardware.

### Hardware validation remains a separate approval gate

The upstream `install.sh` and `make_installer.sh` are not safe test entry points for our project: they install the LaunchDaemon helper, which sends SIGTERM to `usbaudiod`, and restart Core Audio. The separate probe contains `USBInterfaceOpenSeize`. Therefore the validation pack does not run those paths.

A build/source PASS will establish Apple Silicon compilation and source claims only. It cannot validate USB LED illumination, device READY transition, interface ownership, or actual duplex audio. A separate hardware test must be designed and explicitly approved before any plug-in installation/load, Core Audio restart, USB interface open, control request, configuration/alternate-setting change, or stream start. The existing no-repeat restriction on the previous live handshake request remains in force.

The next implementation stage after CI is to produce a no-eviction test build and test plan, then assess whether a constrained HAL load can be attempted without the upstream helper. Do not conflate that with proving the original author's complete macOS 26 setup, which depends on the helper workaround.

### Core Audio verification tools prepared

The validation pack now also builds three test utilities (but never runs them):

- `mboxdiy-hal-inspect`: read-only Core Audio query of the MboxDIY device's alive state, nominal rate and input/output stream/channel topology.
- `mboxdiy-halrec`: builds the upstream MIT-licensed recorder for a later explicit capture/timestamp test.
- `mboxdiy-hal-play-tone`: our own small, explicit 2-second 440 Hz / approximately -26 dBFS playback test. It is only run manually after the user has set a low listening level.

The workflow uploads these alongside the compiled plug-in bundle. This gives the Mac-side test sequence concrete tools to answer: does the device appear in HAL, are both directions advertised, does capture produce samples without timestamp jumps, and can playback be heard?

These utilities do not install/load the HAL plug-in. A separate approval is still required before driver loading or audio capture/playback. In particular, the upstream package/helper is not used.

## 3.15 MboxDIY Apple Silicon build validation — PASS (18 December 2026)

GitHub Actions run [#3 — MboxDIY upstream source validation](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50223654104) completed successfully on a `macos-26` Apple Silicon runner using Xcode 26.6 / macOS 26.5 SDK.

Results:
- Pinned submodule checkout succeeded at `0d34c7b883e0ecb6caa07e8a72902b5866c594e4`.
- All 10 offline source-contract tests passed.
- Upstream `MboxDIY.c` compiled and linked as an arm64 HAL bundle.
- Upstream `Info.plist` passed `plutil -lint`; the HAL factory metadata was readable.
- Ad-hoc code signature verified successfully.
- All three test utilities compiled as arm64 executables: upstream `halrec`, our read-only HAL inspector, and our explicit low-level playback tone test.
- Build artifact uploaded successfully: [mboxdiy-build-only-macos-26-arm64](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50223654104/artifacts/17193568278), SHA-256 `3a6616c2be7ec6095551183d8b7e2af6953cc95f3e3d24c41347cbd73b95f536`. Artifact expires 1 January 2027.

This is a genuine Apple Silicon/current-SDK compilation result, not just a source review. It does **not** prove the HAL bundle can be loaded in the user's Core Audio instance, that USB startup/LED illumination works, or that the device streams audio. No driver was installed/loaded and no hardware was accessed during CI.

### Mac-side validation order once hardware testing is separately approved

1. Run the offline source tests and build script.
2. If a MboxDIY HAL instance is already available through an approved test setup, run `mboxdiy-hal-inspect` to check HAL device presence, alive state, 48 kHz nominal rate, and stereo input/output stream publication.
3. Run `mboxdiy-halrec 5` to check actual capture, sample rate, timestamp continuity and signal activity.
4. Run `mboxdiy-hal-play-tone` at low listening volume to confirm output.
5. Record LED state, log messages, and exact hardware revision independently.

The last four steps require an approved HAL load and/or active audio I/O. Do not install the upstream package or run its helper to achieve this: that path evicts `usbaudiod` and restarts Core Audio. The current build PASS is not permission to perform those operations.


## 3.16 Fail-closed MboxDIY diagnostic implementation — in CI (18 December 2026)

A separate working branch, `mboxdiy-safe-diagnostics`, has been created from
`mbox2-matt-integration`; draft PR
[#34](https://github.com/Jezzagitnz/mbox2-resurrection/pull/34) is open for
review and has not been merged. The pinned upstream submodule and original source
remain unchanged. The derived-source generator is
`tools/mboxdiy-validation/make-safe-variant.py`.

The generated diagnostic source changes the upstream startup policy:

- USB startup is disabled by default at compile time
  (`MBOXDIY_ENABLE_USB=0`). The default bundle does not enumerate, open, poll,
  configure or stream to a USB device.
- If separately enabled for a future approved test, startup makes one READY
  request and requires a successful IOReturn, all 18 bytes transferred, and
  response byte 0 equal to 0x02. No repeated poll loop.
- It removes the configuration reset and all interface-open retry/wait logic.
  Capture interface 4 and playback interface 2 are each attempted once using
  ordinary opens. An ownership conflict is logged and causes immediate
  cleanup/abort; no waiting for or evicting `usbaudiod`.
- It contains no seize fallback, no service termination, and no re-enumeration.
- USB control request logs include the request tuple, requested and transferred
  byte counts, and exact IOReturn. Startup messages identify the failed stage.
- If one interface opens and the other fails, the opened handle is closed and
  released before returning.

The build-only validation script now generates and compiles both the original
upstream bundle and the separate safe diagnostic bundle. The offline test suite
also inspects the generated source for the default-off guard, single READY
request, one-shot interface attempts, and absence of configuration reset,
unbounded wait, seize and service termination.

GitHub Actions run [#22 — MboxDIY fail-closed diagnostic source validation](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50234662169)
completed successfully on macOS 26 Apple Silicon:

- All 15 offline source-contract tests passed, including the generated
  fail-closed variant checks.
- The original upstream HAL bundle and derived safe diagnostic HAL bundle both
  compiled for arm64.
- The derived bundle's ad-hoc signature verified successfully.
- The obsolete usbaudiod registry-wait helper was removed from the derived
  source; the final build log contains no compiler warnings.
- The three existing HAL test utilities also compiled successfully.
- Artifact: [mboxdiy-build-only-macos-26-arm64](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50234662169/artifacts/17198868405),
  SHA-256 `3f71f0df69304264ee1f1647955818f7a5c1beb45e3998d66aed29abe8f8edd3`,
  expires 1 January 2027.

This validates source transformation and arm64 compilation only. Neither
bundle was installed or loaded, and no USB hardware was accessed.

**No hardware operation has been performed or authorised.** The Mbox does not
need to be connected for this source transformation, tests or compilation.
Do not enable `MBOXDIY_ENABLE_USB`, install/load either bundle, run the
diagnostic USB path, or start audio I/O until a separate operation plan is
reviewed and explicitly approved.

### Remaining implementation questions

1. Inspect the generated source/artifact once more for provenance and bundle
   metadata before asking the user to build locally.
2. Assess whether a separate user-space USB process plus shared-memory HAL is
   preferable to the upstream direct-USB-in-coreaudiod design. The present
   diagnostic variant is a guarded reference, not the target architecture.
3. Preserve the full project requirements: 4-channel capture (including
   S/PDIF) and 2-channel playback, 24-bit capture, no SIP changes, no seize,
   no `usbaudiod` eviction, and no DriverKit/dext dependency.


## 3.17 Modern user-space architecture and shared-transport prototype (18 December 2026)

A separate implementation branch, `mbox2-transport-foundation`, now carries the next software-only stage. It does not modify or merge the MboxDIY diagnostic branch.

Added:
- `research/mbox2-modern-user-space-architecture-2026-12-18.md`: separates the future USB engine, Core Audio AudioServerPlugIn and configuration application; records the shared-memory contract; and makes the Apple USB-interface ownership issue an explicit feasibility gate.
- `Mbox2Transport/include/Mbox2SharedTransport.hpp`: fixed-width, versioned in-memory ABI prototype for a four-channel packed-24 capture ring and a sample-time-addressed two-channel packed-24 playback ring.
- `Mbox2Transport/tests/transport_contract_test.cpp`: synthetic tests for ABI validation, capture FIFO ordering/bounds, playback sample-time lookup and overwrite detection.
- `tools/test-mbox2-transport.sh`: compiles and runs the software-only contract test.
- `.github/workflows/mbox2-transport-contract.yml`: macOS 26 CI for the software-only test.

### Descriptor-level channel topology reconciliation

The preserved descriptor parse resolves an important part of the four-input question without another hardware operation:

- Interface 4 alternate settings 2/3 expose endpoint 0x85 IN isochronous, max packet 296 bytes; its Type-I PCM descriptor is two-channel, three-byte subframe, 24-bit.
- Interface 5 alternate settings 2/3 expose endpoint 0x86 IN isochronous, max packet 296 bytes; its Type-I PCM descriptor is likewise two-channel, three-byte subframe, 24-bit.
- Interface 2 alternate settings 2/3 expose endpoint 0x03 OUT isochronous, max packet 296 bytes, plus small 0x83 IN endpoint.
- Interface 3 has a second OUT path (0x04, alt 2/3) and a special alt-6 OUT path (192 bytes); the original normal preference path disables interface 3.
- The original driver's default interface enablement therefore aligns with interface 2 playback plus interfaces 4 and 5 capture. This is strong static/descriptor evidence for 2-out/4-in, with each capture interface carrying a stereo PCM stream.
- MboxDIY's interface-4-only capture explains why its implementation is stereo-in rather than the project's required four-channel capture.
- The purpose of the small IN endpoints 0x83/0x84 and exact mapping of the two capture pairs to analogue versus S/PDIF remain open. Do not label those channels or infer clock lock until the original stream tables and control paths establish it.

This is descriptor/static evidence only. It does not prove simultaneous stream operation, modern macOS ownership feasibility, or actual audio.

### Design constraints carried forward

- The USB engine and HAL plug-in are separate processes/components. The HAL side does not perform USB I/O.
- Capture is a bounded SPSC queue. Playback is indexed by Core Audio sample time; it is not an append-only FIFO.
- The ABI reserves four capture channels and two playback channels, but this is not proof that the Mbox 2 can currently expose four USB capture channels.
- MboxDIY demonstrates stereo capture/playback only. Original-driver static analysis identifies AudioStreaming interfaces 2, 3, 4 and 5 and table-driven alternate settings, but the opaque table fields and physical channel mapping still require reconciliation.
- The existing macOS ownership constraint remains decisive: a separate process cannot bypass Apple's exclusive ownership of interfaces 1–5. No seize or service eviction is permitted. If ordinary interface access is denied, stop and record the blocker.
- The shared ABI is a prototype. Cross-process mapping, memory-ordering review, lifecycle/generation handling, real-time scheduling, and ABI stability still need dedicated validation before use by two live processes.

### Evidence boundary and next tasks

This branch has not opened or communicated with the Mbox, loaded a HAL bundle, installed a process, or started audio I/O. Passing synthetic tests and CI will establish only the software data contract and buildability.

Completed in this stage:
- The macOS 26 transport-contract workflow passed on the initial implementation and again after the descriptor-topology update (run #4, success). The test exercises synthetic memory only.
- The preserved descriptor parse and existing legacy-driver notes were correlated for interfaces 2–5, endpoints 0x03/0x04/0x85/0x86, and the default enabled-interface set. This is static evidence; no new USB operation was performed.

Remaining next tasks:
1. Review the prototype for counter wraparound, process restart/generation handling, multi-process mapping and real-time constraints.
2. Decode the 12 legacy alternate-setting records and trace the small IN endpoints 0x83/0x84 and clock/feedback routing. The existing saved notes leave these semantics open.
3. Build independent USB-engine and HAL skeletons that compile but do not install or load. Do not implement USB streaming until ownership feasibility is resolved.
4. Keep hardware bring-up as a separate, explicitly approved milestone. The existing no-repeat live handshake restriction remains in force.
