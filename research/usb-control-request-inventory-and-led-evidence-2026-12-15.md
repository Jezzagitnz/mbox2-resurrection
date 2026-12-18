# Original Mbox 2 USB control-request inventory and LED evidence — 15 December 2026

## Executive finding

The static inventory of the original audio kext's device/interface control-request call sites found:

1. One device-level `IOUSBDevice::DeviceRequest` path, used by `FirmwareHandshake()`.
2. Interface-level `IOUSBInterface::DeviceRequest` paths used for endpoint sample-rate `SET_CUR` and `GET_CUR` operations.
3. No symbol or string explicitly identifying an LED/light/mono control, and no separate LED-specific vendor control request in the inspected audio-driver request paths.

This does not prove that the physical LEDs cannot change. Their state may be a firmware side effect of configuration or streaming. Static analysis cannot establish which operation changes them.

## Device-level firmware request

The two call instructions in the retry loop at `0x5010` and `0x5044` use the device provider vtable slot `+0x938`, matching the `IOUSBDevice::DeviceRequest` signature.

Request fields:

- `bmRequestType=0xc0`
- `bRequest=0x85`
- `wValue=boolean argument + 1` (startup call passes false, so value 1)
- `wIndex=1`
- `wLength=1`
- one-byte input response
- null completion pointer; synchronous request

The loop sleeps 300 ms and retries when the transfer succeeds and the response byte is `0x01`, up to the original bounded count. Any transfer error or other response byte exits the loop. The method returns void and does not itself establish that firmware accepted or completed initialisation.

No other device-level `DeviceRequest` call site was found in the scanned binary.

## Interface-level sample-rate requests

The underlying `IOUSBInterface::DeviceRequest` calls use interface-provider vtable slot `+0x8e8`.

### Endpoint SET_CUR

`MaudioShDrRayUsbInterface::SetSampleRate()` constructs:

- `bmRequestType=0x22`
- `bRequest=0x01`
- `wValue=0x0100`
- `wIndex` = selected endpoint's `bEndpointAddress`, read from its pipe descriptor
- `wLength=3`
- data = three little-endian bytes of the sample rate (48 kHz: `80 BB 00`)
- null completion pointer; synchronous request

### Endpoint GET_CUR

`GetSampleRateFromInterface()` constructs the corresponding current-rate query:

- `bmRequestType=0xa2`
- `bRequest=0x81`
- `wValue=0x0100`
- `wIndex` = endpoint address
- `wLength=3`

These are standard USB Audio Class endpoint sampling-frequency requests, not vendor LED commands.

Other occurrences of vtable slot `+0x8e8` in the binary are calls through the driver's own wrapper vtables (for example, internal format/buffer methods), not USB control transfers. The inventory distinguishes the receiver object at each call site.

## LED search result and hardware-manual distinction

The symbol/string inventory contained no explicit `LED`, `Light`, or `Mono` control method/string. Within the inspected original audio-driver control-request paths, no separate LED command was identified.

The Digidesign Mbox 2 Getting Started Guide describes the USB LED as indicating that the unit has received power from its USB connection. It describes the Mono LED as lighting when the physical Mono switch is engaged. Therefore:
- the USB LED is not documented as a streaming-activity indicator;
- the Mono LED is a physical switch-state indicator, not a driver boot-state indicator;
- the earlier possibility that the USB LED might only light at `StartStreams()` is withdrawn.

See `research/mbox2-front-panel-leds-and-boot-milestones-2026-12-15.md`.

The software state changes remain configuration, firmware polling, alternate selection, pipe acquisition, endpoint sample-rate SET_CUR, format/buffer finalisation, engine registration, and later isochronous stream start. None has been proven to control the physical USB LED.

## Test planning consequence

When a hardware test is eventually approved and ordinary interface ownership is available, record the USB/mono LED state separately after each already-understood stage. Do not send speculative vendor requests or reset/re-enumeration commands to try to force an LED transition.

This note records static analysis only. No USB request, interface change, reset, re-enumeration, interface seizure, `usbaudiod` change, or hardware test was performed or authorised.


## Addendum — default sample-rate targets resolved

The engine's normal sample-rate dispatch is now traced end-to-end in `research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md`. `RayEngine::SetSampleRate()` iterates active streams; each stream iterates active interface services and calls `SetSampleRate()`. For the standard default alt-3 configuration, the endpoint SET_CUR requests target data endpoints `0x03`, `0x85`, and `0x86`. The AsyncWrite wrapper on interface 2 separately passes external-rate information to its feedback helper for endpoint `0x83`; it does not issue the data-pipe SET_CUR to that feedback endpoint. No explicit LED request was found in the scanned control paths.

## User-observed LED state correction — 17 December 2026

The user's definitive observation on the MacBook is recorded in `research/mbox2-front-panel-leds-and-boot-milestones-2026-12-15.md`:

- With all front-panel buttons disengaged, the green MIC LED is on but very dim.
- With DI engaged, the DI indicator is orange and very dim.
- The USB LED is completely off (not dim).

Do not conflate the dim MIC/DI indicators with the dark USB indicator. These observations do not identify a cause and do not establish that software initialisation controls LED state. The manual's USB-power description and the static absence of an explicit LED request are clues only; neither establishes why the USB LED is off on this particular setup. No hardware test or USB operation was performed.
