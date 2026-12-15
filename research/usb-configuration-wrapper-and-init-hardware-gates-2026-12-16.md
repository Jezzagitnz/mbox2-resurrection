# USB configuration wrapper identities and exact initHardware gates

**Date:** 16 December 2026  
**Target:** Standard Digidesign Mbox 2; original Mavericks 10.9.5 x86_64 driver 10.3.9f4 / 10.3.9.12  
**Binary SHA-256:** `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`  
**Method:** Static disassembly, local symbol/relocation notes, and comparison with Apple's IOUSBDevice virtual-method declarations. No hardware operation was performed.

## 1. The remaining UsbSetConfiguration provider slots are now identified

The wrapper at `0x5118` calls provider vtable slots in this order:

| Slot offset | Call arguments after provider receiver | Best-supported identity |
|---|---|---|
| `+0x5d0` | Mbox device client, options 0, arg 0 | `IOUSBDevice::handleOpen(forClient, options, arg)` |
| `+0x8c0` | Mbox device client, configuration, Boolean | `IOUSBDevice::SetConfiguration(forClient, configValue, startInterfaceMatching)` |
| `+0x5e0` | null client | `IOUSBDevice::handleIsOpen(forClient)` |
| `+0x5d8` | Mbox device client, options 0 | `IOUSBDevice::handleClose(forClient, options)` |

The open/check/close mapping is supported by both the exact argument shapes in the wrapper and the contiguous declaration order of `handleIsOpen`, `handleOpen`, and `handleClose` in Apple's IOUSBDevice header. In the wrapper, `handleOpen` is called with the Mbox device object as client and zero options/null argument. After SetConfiguration, `handleIsOpen` is called with a null client; if it reports open, `handleClose` is called for the Mbox device object.

This resolves the previously provisional identities of slots `+0x5d0`, `+0x5e0`, and `+0x5d8` to a high-confidence mapping. The `SetConfiguration` identity at `+0x8c0` remains supported by its exact four-argument signature.

The legacy wrapper therefore behaves as an explicit provider open → SetConfiguration → open-state check → conditional close sequence. The initial open failure returns `0xe00002cd`; a missing provider returns `0xe00002c0`; otherwise the wrapper preserves the SetConfiguration IOReturn.

## 2. Exact rematch/error gates in initHardware

A closer reading of the saved instructions around `0x4f62–0x4fc3` makes the branch conditions more precise than the earlier prose summary.

1. The device calls its `UsbRematchInterface(0)` virtual method and saves the IOReturn.
2. If interface 0 rematching fails (non-zero IOReturn), it still calls `FirmwareHandshake(false)`, then returns `false`. It does **not** attempt interface 6 and does **not** create the audio engine.
3. If interface 0 rematching succeeds (zero), it calls `UsbRematchInterface(6)`, saves that IOReturn, and then calls `FirmwareHandshake(false)`.
4. If interface 6 rematching fails (non-zero), it returns `false` without creating the audio engine.
5. Only if both rematch calls return zero does it call the device's `CreateAudioEngines()` virtual method.
6. The final Boolean return is the inverse of the returned IOReturn: zero/success from `CreateAudioEngines()` produces `true`; non-zero produces `false`.

This corrects an ambiguity in earlier summaries: the firmware poll is called even on the interface-0-rematch failure branch. It is not, by itself, a gate that determines whether `initHardware()` succeeds. The actual gates are the rematch results and then the engine-creation result. The poll's own return type is void and its response does not feed into this Boolean decision.

## 3. What this says about boot failure diagnosis

The static control flow separates three failure classes:

- **Interface 0 rematch failure:** handshake is still attempted; interface 6 and engine creation are skipped; `initHardware()` returns false.
- **Interface 6 rematch failure:** handshake is attempted; engine creation is skipped; `initHardware()` returns false.
- **Engine creation failure:** both rematches succeeded and the firmware polling routine returned; engine creation itself returns a non-zero IOReturn and `initHardware()` returns false.

A modern implementation should preserve this distinction in its own diagnostic state machine rather than reporting every startup failure as a firmware-handshake failure.

## 4. Safety and implementation consequence

These are legacy call-graph findings, not an instruction to replay the sequence on current macOS. In particular, the old SetConfiguration wrapper changes USB configuration state and can replace interface service objects. The modern project must continue to avoid configuration changes, interface rematching, reset/re-enumeration, seizure, or further USB requests without a separately reviewed plan and the user's explicit approval.

No USB request, interface open, configuration change, reset, re-enumeration, alternate-setting change, seizure, or system-service manipulation was performed.

## Sources

- Apple IOUSBDevice header: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBDevice.h
- Apple IOUSBDevice SetConfiguration API: https://developer.apple.com/documentation/kernel/iousbdevice/1811340-setconfiguration
- Existing project notes: `research/usb-set-configuration-legacy-provider-semantics-2026-12-15.md`; `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md`; `research/firmware-handshake.md`.

Public note contains interpreted findings only; no proprietary driver binary or raw disassembly is included.
