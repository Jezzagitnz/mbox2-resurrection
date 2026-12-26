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
