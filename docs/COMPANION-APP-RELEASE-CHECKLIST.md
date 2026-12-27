# Companion app release checklist

Use this checklist for each development package. Keep companion-app packaging and driver acceptance as separate results.

## Package evidence

- [ ] Record the source commit, workflow run URL, artifact name and build date.
- [ ] Record the built app's architecture and minimum macOS version.
- [ ] Confirm the package contains the expected app, DMG and readme. Record the bundle identifier and version.
- [ ] Record the CI signature-verification result and the type of signing used.
- [ ] Check that the development app includes its diagnostics view and clearly separates read-only inventory from state-changing tests.
- [ ] Confirm the DMG readme describes the package as a companion app and links to the current test instructions.
- [ ] Record which checks were actually run and any missing evidence.

## Driver acceptance

- [ ] Identify a separate, installable driver deliverable if one exists.
- [ ] Record installation evidence separately from app launch or DMG creation.
- [ ] Record live four-channel capture and two-channel playback evidence, including 24-bit capture verification.
- [ ] Leave untested items open. A packaged companion app does not establish driver installation or streaming.

## Suggested DMG readme text

> mBox 2 Control is a development companion app for the standard Digidesign Mbox 2. It provides diagnostics and project controls. This package does not install an audio driver or enable playback and capture. See the project test run sheet before using device diagnostics.

## Evidence record

| Field | Result |
| --- | --- |
| Source commit | Pending |
| Workflow run and artifact | Pending |
| Architecture and minimum macOS | Pending |
| Bundle identifier and version | Pending |
| Package contents | Pending |
| Signature-verification result | Pending |
| Diagnostics coverage | Pending |
| Driver installation and streaming | Not demonstrated |

## Package check — build 257

| Field | Observed result |
| --- | --- |
| Source commit | `3d584081c3db15b23837f1bb5194424e976f0392` |
| Workflow | [Run 51911928907](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51911928907), success |
| Artifact | `mbox2-control-local-app-macos`, ID `17898011204` |
| Architecture and minimum macOS | arm64, 27.0.1 |
| Bundle identifier | `org.mbox2control.app` |
| DMG contents | `mBox 2 Control.app` and `READ-ME-FIRST.txt` |
| Readme | States companion app only, no audio driver installation or audio I/O |
| Signature | CI build verification passed |
| Diagnostics coverage | Installed matching app displays hardware connection, driver status and device diagnostics. Audio configuration is labeled preview only. State-changing controls were not exercised. |
| Driver installation and streaming | Not demonstrated |

The DMG was mounted read-only for inspection and detached afterward. The downloaded app bundle matched the installed build #255 bundle in a file comparison, and the app source trees at the two source commits were identical. No replacement was needed. No Mbox operations were performed for this package check.

## Package check — build 321 (27 December 2026)

| Field | Observed result |
| --- | --- |
| Source commit | `081b7b983cae03d79f55fa526d6e2df74aea16bb` (PR #58 head) |
| Workflow | [Run 52045099744](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/52045099744), success |
| Artifact | `mbox2-control-local-app-macos`, ID `17949923548` (2,686,646 bytes) |
| Architecture | arm64, built on `xcode-27-arm64` / Xcode 27.1 |
| Minimum macOS | 27.0.1 (matches the current target MacBook environment) |
| Bundle identifier | `org.mbox2control.app` |
| DMG | `mBox2-Control-0.1-build-321.dmg` |
| Package contents | `mBox 2 Control.app` and `READ-ME-FIRST.txt`; 24 files uploaded in the artifact |
| Signature | `codesign --verify --deep --strict` passed; ad-hoc signed, not notarised |
| Diagnostics coverage | Current Overview / Audio / Preferences / Diagnostics app source included in the build; diagnostics remain available in this development package |
| Driver installation and streaming | Not demonstrated; the DMG is a companion app only and does not install an AudioServerPlugIn or enable Mbox audio I/O |

The Xcode build, strict signature verification, DMG creation and artifact upload all completed successfully. This is a newer package than the previous build-257 evidence above. No Mbox hardware was accessed for this package build.