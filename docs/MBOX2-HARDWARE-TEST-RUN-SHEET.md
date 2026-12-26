# Mbox 2 hardware test — later-session run sheet

This is the prepared, low-disruption test for the target MacBook. It separates a read-only baseline from the one explicit ordinary USB interface-open experiment.

## Before starting

**PLUG IN THE MBOX 2 BEFORE CONTINUING.**

Use the normal logged-in MacBook account. Do not run Terminal or the app as root. Close other audio applications if convenient, but do not stop or unload any Apple service. Do not run the no-match configuration handoff, firmware tests, or any reset operation as part of this pass.

Target: standard Digidesign Mbox 2, VID `0x0dba`, PID `0x3000`, configuration 1.

Use PR #56's implementation branch `integration/consolidated-driver-2026-12-25`, current head `b33f00347cf2fc08687e9c3c4a9db42aa11379a6`. Make sure the local repository contains the read-only preflight script and updated app source. Check `git status` before updating; do not reset or discard any local Work/Codex changes to get onto this commit.

## Stage 1 — capture the read-only baseline

From the repository root, run:

```sh
bash tools/run-mbox2-preflight-inventory.sh
```

The script compiles and runs the existing read-only IORegistry ownership inventory and the existing read-only CoreAudio stream inventory. It creates a timestamped folder under:

```
~/Documents/Mbox2/hardware-evidence/
```

It records:
- macOS version, architecture, repository commit and working-tree state;
- `UsbExclusiveOwner` observations for interfaces 2, 4, 5 and 6;
- physical and any Mbox-like CoreAudio devices, stream objects, channel configuration, formats, sample rates and hog PID;
- SHA-256 hashes for the main evidence files.

**Stage 1 safety:** property reads only. It does not open the USB device or interfaces, send USB requests, change configuration/alternate settings, reset the Mbox, start an IOProc, or start audio.

Do not proceed to Stage 2 if Stage 1 reports that the Mbox is not found. Save the output anyway.

## Stage 2 — cooperative ordinary-open test in Mbox 2 Control

Use the current Mbox 2 Control app build containing the **Diagnostics → Cooperative ordinary-open request** action.

The current Apple Silicon development app has been built and signature-verified on the Xcode 27 / macOS 27.0.1 runner. Download the ZIP artifact **mbox2-control-local-app-macos** from [successful build run 51897676783](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51897676783). It contains `mBox2-Control-0.1-build-235.dmg` and the `.app` bundle. The artifact is retained for 14 days. This is an ad-hoc signed companion-app build only; it is not a driver installer and does not enable audio I/O.

1. Open the Actions run link, download the `mbox2-control-local-app-macos` artifact ZIP and extract it.
2. Open `mBox2-Control-0.1-build-235.dmg`; launch `mBox 2 Control.app` from the mounted image or copy it to Applications.
3. This is only the companion app. Do not run any driver installer or other USB diagnostic from the app during this pass.
4. If macOS refuses to open the ad-hoc build, stop and record the exact warning. Do not change Gatekeeper, SIP or other system security settings to get past it.

1. Confirm the app reports the standard Mbox 2 as detected.
2. Open Diagnostics and locate **Cooperative ordinary-open request**.
3. Read the on-screen warning, then run **Test cooperative ordinary open** once.
4. Let it finish; do not click another USB diagnostic while it is running.
5. Copy the complete result text for interfaces 2, 4 and 5, including each interface's detailed message. Save it beside the Stage 1 evidence as `cooperative-ordinary-open.txt` (or paste it back into the development conversation).

The app probes interfaces **2, 4 and 5 independently**, in that order. A failure on one interface does not prevent the other two from being tested. For each interface it uses ordinary `IOUSBHostInterface` initialisation with options=0. If the initial open fails, it waits up to one second for `kIOMessageServiceWasClosed` and retries once only if that notification arrives. Successful handles are destroyed after a bounded observation window; then the next interface is tested.

**Stage 2 action and limits:**
- It does make ordinary USB interface-open attempts. This is not a read-only test.
- It does not use seize/capture, terminate `usbaudiod`, change USB configuration or alternate settings, obtain endpoint pipes, send USB transfers/requests, reset the device, or start audio.
- The open-attempt notification is advisory. A `WasClosed` notification is evidence that the service closed during the bounded window; IOKit does not identify the closing process in that callback.
- An unavailable interface is recorded and the test proceeds to the next interface. Do not follow with a seize, no-match handoff, daemon action, or repeated retry.

## How to interpret the result

| Result | Meaning |
|---|---|
| Interface opens immediately | Ordinary access was available at that moment; not proof of stable streaming access. |
| Initial open fails, `WasClosed` observed, one retry succeeds | Strong evidence of a voluntary close during the ordinary-open window; strongest positive result for the cooperative path. |
| Initial open fails, no `WasClosed` | No cooperative release was observed in the bounded window. This does not prove every macOS owner/version behaves identically. |
| `WasClosed` observed but retry fails | A close occurred, but access was still unavailable; investigate the exact return code and ownership snapshot. |
| Attempting-open reports seize bit from another client | Another client requested a seize-style open; our diagnostic itself still used options=0. Record it; do not imitate it. |

A successful interface open still does not prove alternate-setting selection, pipe creation, endpoint access, CoreAudio stream publication, or audio capture/playback. Those are separate later gates.

## Evidence to send back

Please provide:
- the full path of the timestamped Stage 1 evidence folder, or the contents of the two inventory text files;
- the complete Stage 2 per-interface result text;
- whether Audio MIDI Setup still shows the physical Mbox before and after Stage 2;
- whether any other audio device/app was active during the test.

Do not send only a summary such as “it worked”; the exact return codes and notification observations are the important evidence.

## Explicitly out of scope

Do not run:
- no-match configuration handoff / `SET_CONFIGURATION`;
- normal-matching restore;
- interface-6 firmware or Linux boot-status requests;
- device-level or interface-level seize;
- `usbaudiod` termination, launchctl bootout, SIP changes, privileged helpers, DriverKit or kernel extensions;
- any firmware, EEPROM, reset, or vendor-specific request.

This run is designed to answer the next two P0 questions with the least disruption: what CoreAudio currently publishes, and whether ordinary interface ownership is voluntarily released in response to the documented notification.
