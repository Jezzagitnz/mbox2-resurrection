# Companion DigidesignMbox2Boot.kext — static investigation target

**Research date:** 16 December 2026
**Reference system:** OS X Mavericks 10.9.5, build 13F1911
**Evidence source:** Earlier read-only terminal inventory from the user's Mavericks reference installation, preserved in project conversation records.
**Scope:** Inventory and static analysis planning only. No kext was loaded, unloaded, modified or executed in this work.

## 1. Two separate kernel extensions are present

The Mavericks installation contains both:

| Bundle | Bundle identifier | Version | Binary size | SHA-256 |
|---|---|---:|---:|---|
| DigidesignMbox2.kext | com.digidesign.mbox2.driver | 10.3.9f4 | 434,424 bytes | 7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d |
| DigidesignMbox2Boot.kext | com.digidesign.mbox2.boot.driver | 10.3.5f211 | 62,160 bytes | ac9d81dd9fb403fe9598f1acff9c7b55d19660a1a077aed33e10035daaf908a2 |

Recorded paths:
- /System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2
- /System/Library/Extensions/DigidesignMbox2Boot.kext/Contents/MacOS/DigidesignMbox2Boot

The main driver binary has already been extensively symbolised and disassembled. The companion DigidesignMbox2Boot binary is separately installed and has a distinct bundle identifier and version.

## 2. What is and is not established

**Established by the earlier terminal inventory:**
- The companion boot kext exists on the known-working Mavericks system.
- It is a separate bundle from the main Mbox 2 driver.
- Its recorded version, size and SHA-256 are listed above.

**Not established yet:**
- Whether this kext handles USB boot-time enumeration, firmware loading, recovery, device matching, or some other function.
- Whether it is required for normal standard Mbox 2 startup or is only used for a particular device mode or Pro Tools configuration.
- Its personality matching rules, dependencies, class names, USB request sequences, and relationship to the main kext.
- Whether its code is relevant to the firmware-version-dependent Linux 18-byte status request.

Do not infer its function from the word “Boot” in its bundle name.

## 3. Why it is a high-value next target

The current main-driver analysis has reconstructed the standard device's startup path through interface rematching, the one-byte Mavericks handshake, and audio-engine creation. Separately, public reports and TI documentation now suggest that the USB controller has an EEPROM-loaded application image and a DFU update path.

A second, separately versioned Digidesign boot kext could contain useful evidence about one of those earlier stages. It may also be unrelated; static inspection is required before drawing any connection.

## 4. Next static-only analysis sequence

When the binary is available in the working research environment, inspect it in this order:
1. Read its Info.plist: bundle metadata, IOKit personalities, matching dictionaries, dependencies, and executable architecture.
2. Record file, lipo -info, nm -arch, and strings output; preserve the exact hash before analysis.
3. Identify classes, symbols, USB identifiers, request strings, firmware filenames, and references to the main bundle.
4. Disassemble the startup/matching entry points and map calls to the relevant IOKit USB APIs.
5. Compare its request fields and state handling with the already documented Mavericks one-byte handshake and Linux 18-byte boot-status request.
6. Only after the call graph is established, decide whether it belongs in the main boot-sequence model.

Do not load this kext on modern macOS, attempt to install it, or perform any device operation as part of this analysis.

## 5. Project decision

Keep the two binaries separate in the research record. The main kext remains the source for the established initHardware / FirmwareHandshake / CreateAudioEngines findings. The companion boot kext is a newly identified static-analysis target, not yet part of the proven startup sequence.

No change to the agreed architecture: user-space USB process + Core Audio HAL AudioServerPlugIn + shared-memory audio transport remains the primary implementation path. DriverKit remains parked.