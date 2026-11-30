# 30 November 2026 — First successful firmware handshake response

## Confirmed hardware result

The original full-size Digidesign Mbox 2 successfully answered the original Mavericks firmware handshake request.

Request:
- bmRequestType: 0xC0
- bRequest: 0x85
- wValue: 0x0001
- wIndex: 0x0001
- wLength: 1
- Direction: USB control IN
- Attempts: one

Observed result:
- Return status: 0 (0x00000000)
- Bytes transferred: 1
- Response: 0x01

This confirms successful communication and the expected handshake response. It does not establish completed firmware initialisation, the all-LEDs-on state, audio streaming, Core Audio operation or LUNA compatibility.

## Safety and implementation

The request was manually triggered using the ordinary device-level USB interface. Ordinary USBDeviceOpen was used, not USBDeviceOpenSeize.

No polling loop, interface seizure, USB reset, alternate-setting change or audio streaming was performed.

The Debug build succeeded.

## Application filename correction

The Xcode target and scheme are Mbox2Control, but the actual application bundle is named:

mBox 2 Control.app

An earlier launch attempt used the incorrect name Mbox2Control.app.

Correct launch command:

open "$HOME/Library/Developer/Xcode/DerivedData/Mbox2Control/Build/Products/Debug/mBox 2 Control.app"

## Next step

Review the original Mavericks FirmwareHandshake(bool) routine's exact retry semantics and exit conditions before implementing a bounded polling diagnostic.

The documented routine waits 300 ms between attempts and allows up to 30 retries after the initial request. Confirm the exact transfer-error and unexpected-response handling before implementing it.

Keep the separate Linux boot-status request distinct:
0xC0 / 0x85, wValue=1, wIndex=0, wLength=18.

Do not combine the two exchanges without evidence.

Obtain explicit approval before sending repeated hardware requests.

## Remaining milestones

1. Complete device initialisation and achieve the expected LED state.
2. Implement and validate Core Audio playback and capture.
3. Validate operation in LUNA.

DriverKit remains parked. SIP and normal macOS security remain unchanged. No Git commit, push or merge was performed during this session.
