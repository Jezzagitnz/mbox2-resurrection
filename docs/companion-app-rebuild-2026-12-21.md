# Companion app rebuild — 21 December 2026

## Purpose and scope

The rebuilt `mBox 2 Control` app is the user-facing companion and a controlled diagnostics surface. It is not yet the USB audio engine, CoreAudio HAL plug-in, or a functioning audio driver.

The interface is divided into four areas:

- **Overview:** device identity, read-only registry presence, USB access state, and honest driver/CoreAudio status.
- **Audio:** the intended four-input/two-output layout and 24-bit capture requirement, clearly distinguished from working streams.
- **Preferences:** no preview-only hardware controls. Sample-rate, bit-depth and clock settings appear only as research targets until they can be read and applied.
- **Diagnostics:** explicit engineering tests and their results.

## Ownership experiments

Both agreed ownership paths are included separately in Diagnostics.

### A. Interface-6 one-shot readiness request

- Requires a separately confirmed ordinary open of interface 6.
- Sends exactly one original Mavericks request through the existing interface-6 control pipe: `0xC0 / 0x85`, `wValue=1`, `wIndex=1`, `wLength=1`.
- No polling, reset, configuration change, audio-interface open, seize or capture.
- A reply of `0x01` is the original driver's retry/loading response, not proof of readiness.

### B. No-match configuration handoff

- Requires a separate, prominent confirmation.
- Closes this app's existing USB interface handles.
- Creates an ordinary `IOUSBHostDevice` client with options value zero.
- Sends `SET_CONFIGURATION(1)` using `matchInterfaces=false`.
- Records direct IOUSBHostInterface child snapshots before and after the transition.
- Does not open replacement interfaces or start audio transfers.
- Provides a separate read-only registry refresh so delayed child-interface publication can be checked without repeating SET_CONFIGURATION.
- This is a state-changing handoff, not simultaneous sharing. It terminates the existing configured child interfaces and may interrupt Apple's audio service.

The app does **not** automatically restore normal matching. A separate, separately confirmed operation requests configuration 1 with `matchInterfaces=true`. That asks macOS to match interfaces again; it does not guarantee CoreAudio stream publication.

The no-match test's post-change registry snapshot is immediate. Apple documents that replacement interfaces are not guaranteed to be available immediately after configuration. An empty snapshot is therefore recorded as an observation, not automatically treated as proof that the handoff failed. The Diagnostics screen provides a separate read-only refresh to check for later child publication without sending SET_CONFIGURATION again.

## Other diagnostics

- Read-only IOUSBHost registry presence check; no client open or USB request.
- Ordinary parent-device client open/close with options zero.
- Separate Linux 18-byte boot-status request retained as a protocol comparison, not confused with the Mavericks request.
- Interface-6 pipe-property inspection.
- Copyable diagnostic report.

The old multi-request handshake polling, preview audio controls, and audio-interface 2/4/5 open tests are not exposed in the everyday interface. The app runs no tests automatically.

## Signing, sandbox and account requirements

The app target is configured as an **unsandboxed local utility** using ad-hoc code signing (`CODE_SIGN_IDENTITY = "-"`). The former App Sandbox and USB entitlement configuration has been archived and is no longer applied.

This avoids depending on a paid Apple Developer membership or a privileged helper for the current local development path. It does not weaken SIP, alter Startup Security, use root, or install a kernel/DriverKit extension.

Ad-hoc signing is suitable for local development/build validation; it is not Developer ID signing or notarization. Distribution to other Macs and Gatekeeper handling remain separate release questions. The app should be treated as trusted local software because it is not sandboxed.

## Still not implemented

- A persistent non-seizing USB audio daemon.
- Asynchronous isochronous capture/playback.
- Shared-memory audio transport.
- AudioServerPlugIn / CoreAudio stream publication.
- Verified four-input/two-output full-duplex operation.
- Genuine 24-bit capture and LUNA validation.

The app deliberately reports these as unavailable rather than showing a false ready state.

## Hardware safety

No test runs at launch. Any operation that opens a USB client or sends a USB request requires a deliberate user action and confirmation. The no-match configuration change and normal-matching restoration each have their own confirmation. There is no automatic seize/capture fallback, USB-service termination, firmware writing, EEPROM access, or automatic restoration.

Before either configuration-changing action is run on hardware, the UI instructs the user to connect the Mbox 2 and explains that Apple's audio-interface services may be terminated.
