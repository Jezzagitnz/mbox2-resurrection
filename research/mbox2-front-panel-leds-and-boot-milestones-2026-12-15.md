# Front-panel LED meaning — separate from software boot sequence — 15 December 2026

## Manual evidence

The Digidesign Mbox 2 Getting Started Guide (Version 7.3, January 2007) describes the front-panel indicators:

- **USB LED:** indicates that Mbox 2 has received power from its USB connection. The guide says that once this light is on, audio can pass in or out.
- **Mono LED:** lights when the physical Mono switch is engaged; that switch sums the input channels to mono for monitoring and does not affect recording or the main outputs.
- **S/PDIF LED:** indicates that the S/PDIF inputs are being used as the clock source.

Reference: Mbox 2 Getting Started Guide, Chapter 5, “Mbox 2 Front Panel Features”, printed page 31–32:
https://warehousesound.com/r/digidesignMbox2manual.pdf#page=37

## Consequence for the boot investigation

The USB LED is documented as a USB-power indicator, not an audio-stream-activity indicator. The Mono LED is a physical switch-state indicator. Neither should be modelled as a software boot-stage completion flag.

The original audio-driver binary contains no explicit LED-control method or LED-specific vendor request in the scanned control paths. The later isochronous stream-start path therefore must not be assumed to turn on the USB LED; that earlier possibility is withdrawn.

If the device enumerates but the USB LED remains dark, that is a separate hardware/power/firmware-status diagnostic. It should not be treated as proof that the driver needs another vendor command or that audio streaming must be started to light the LED. When hardware access is available, first confirm a direct, adequately powered USB connection and observe the LED without changing USB configuration or issuing speculative requests. Any additional hardware test still requires a separately approved plan.

The Mono LED being lit is consistent with the Mono switch being engaged; it is not evidence that the USB boot sequence has succeeded or failed.

## Software boot milestone remains

The software-side milestone remains:
1. ordinary device discovery and safe access;
2. known configuration/interface setup;
3. firmware polling semantics understood;
4. standard default alt-3 configuration and sample-rate setup;
5. engine registration;
6. actual isochronous streaming start as a separate later event.

The physical USB LED is not a substitute for those software milestones.

## Safety

This is documentation-only. No USB request, reset, re-enumeration, alternate-setting change, interface seizure, `usbaudiod` change, or hardware test was performed or authorised.


## User-observed LED behaviour — corrected 17 December 2026

The user corrected the earlier description. The observed state is:

- **All front-panel buttons disengaged:** the green MIC LED is on, but very dim when the Mbox 2 is connected to the MacBook.
- **DI engaged:** the DI indicator is orange and also very dim.
- **USB LED:** does not illuminate at all when connected to the MacBook. The earlier note saying it illuminates dimly was incorrect and is superseded.
- The user identifies MIC, DI, 48V and MONO indicators as controlled by their corresponding physical front-panel switches. The USB and S/PDIF indicators are understood by the user to be host-related; the manual specifically describes S/PDIF as indicating that S/PDIF is selected as the clock source.

These are observations, not diagnoses. In particular, the dark USB LED does not establish that incomplete software initialisation is the cause. The manual describes USB as a USB-power indicator, but neither the manual nor the static driver scan establishes why it remains dark on this MacBook. Do not infer that a software command should turn it on or that starting audio streams is required to illuminate it.

Keep the physical-switch indicators and USB/S/PDIF indicators as separate observations in future testing. No hardware test or USB operation was performed as part of this note.
