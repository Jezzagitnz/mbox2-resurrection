# Ownership investigation pass — interface 6 control path and decision gates

Date: 2026-12-25

## Executive result

The strongest additional no-seize path remains the already-available interface 6 session. The original Digidesign startup sequence places a vendor-specific readiness handshake before audio-engine creation. Static analysis identifies that request as a device-recipient, endpoint-zero IN request:

- bmRequestType 0xC0
- bRequest 0x85
- wValue 0x0001
- wIndex 0x0001
- wLength 1

The request is not an isochronous transfer and does not target streaming interfaces 2, 4 or 5. The existing evidence says interface 6 can be ordinarily opened while Apple owns the audio interfaces. Apple documents endpoint-zero device requests on IOUSBHostInterface, so interface 6 may provide a non-displacing context for the readiness request.

This is a materially different hypothesis from trying to open interfaces already held by usbaudiod. It could allow the Mbox to complete its vendor readiness transition while Apple's audio driver retains its own interface sessions. If Apple's subsequent class-driver initialization then exposes valid streams, the project might avoid displacing usbaudiod entirely.

**This is not yet a proven workaround.** No request was sent in this pass. A device-recipient vendor request is state-changing even if it is one byte and does not touch the streaming endpoints. It requires a separately approved, tightly bounded hardware test.

## Ownership hypotheses ranked by disruption

### 1. Complete readiness through interface 6 without disturbing Apple audio ownership

This is the preferred next hardware experiment because it does not seek interfaces 2/4/5 and does not alter configuration or alternate settings.

Test only after a read-only baseline:
1. Confirm target VID/PID, configuration 1, firmware revision, interface 6 service and current ownership of interfaces 1–5.
2. Open only interface 6 through the existing ordinary, non-seize IOUSBLib path.
3. Issue exactly one 0xC0/0x85 request with the values above, using the interface object's endpoint-zero request method.
4. Record IOReturn, transferred byte count, response byte, interface/service lifecycle, CoreAudio stream publication and LED observations.
5. Close interface 6 normally.
6. Observe without automatically retrying, resetting, re-enumerating, changing configuration, selecting alternate settings, or opening streaming interfaces.

If the API path does not support the device-recipient request from the interface object on the target OS, stop and record that result. Do not silently switch to a device-wide open.

**Positive result:** the expected readiness response is received and Apple's existing service subsequently publishes the expected streams while it retains the interfaces. This would be a major ownership workaround: Apple's driver remains the transport owner, so the app's architecture would need to adapt to a native CoreAudio backend rather than direct USB streaming.

**Partial result:** readiness response succeeds but streams remain absent. This validates only the control path; investigate Apple's class-driver re-probe and UAC1 clock/Terminal Link interpretation separately. Do not infer that the interface ownership problem has been solved.

**Negative result:** request rejected, unsupported by the interface session, or no readiness response. Preserve evidence and return to the two existing ownership routes.

### 2. Cooperative ordinary open

Keep the existing notification-driven, bounded ordinary-open test. An AttemptingOpen notification is not a release request; only an independently emitted WasClosed followed by a successful ordinary retry is useful evidence. Do not seize and do not repeatedly poll.

### 3. No-match configuration handoff

Keep the existing explicit, separately confirmed fallback. Its proof must include normal ordinary open/close of interfaces 2, 4 and 5 after the handoff, stability after a settling interval, and successful restoration of normal matching. A missing IORegistry child alone is not proof of ownership release.

## Routes not to implement under current project rules

### Endpoint Security IOKit-open authorization

Apple's Endpoint Security IOKit-open event may be able to deny the interface-level user-client open before usbaudiod acquires it. However, the entitlement is restricted and requires Apple approval and user consent. It is not a way to revoke an existing session. This is not a practical default route for the current individual-project constraints and should not be implemented without a separate explicit decision.

### InhibitAudioClassDriver codeless dext

Apple documents InhibitAudioClassDriver through a codeless DriverKit extension. It may be the cleanest direct-device way to prevent Apple USB Audio matching, but it is still a dext/system extension with signing, activation and consent implications. It conflicts with the explicit no-DriverKit/no-dext constraint. Keep it documented as an excluded fallback, not an implementation task.

### USB host-to-gadget bridge

The user has already rejected the external bridge direction because it undermines laptop portability. Do not revive it as the next solution.

## Important architecture fork

There are now two viable high-level strategies, and the interface-6 readiness test distinguishes them:

- **Native Apple transport strategy:** use interface 6 only to complete readiness; let Apple retain streaming interfaces; then determine whether the native CoreAudio device can expose the required 4-in/2-out topology. This is the lowest-ownership-risk route if Apple's class driver can be made to publish streams.
- **Project-owned USB transport strategy:** if Apple's driver still cannot publish valid streams, continue the cooperative-open and no-match tests to establish ordinary access for the project's own engine. The HAL and engine remain separate, with no USB in the real-time callback.

Do not commit to one permanently until the readiness result and stream-publication observation are available.

## HAL implementation consequence

The actual AudioServerPlugIn shell can be developed with a deterministic fake transport, but production installation remains subject to the Apple USB Audio matching gate. Apple TN3190 explicitly says an AudioServerPlugIn that replaces the Apple USB Audio class driver requires the documented class-driver inhibition mechanism. That mechanism is a dext and conflicts with current constraints. Therefore:

- Build/test the plug-in object model and callbacks as a host-independent development milestone.
- Do not claim that a production-installed HAL can own the USB device under current constraints until either native Apple transport is viable or an explicitly permitted class-driver matching solution exists.
- Do not add a dext, DriverKit extension, Endpoint Security system extension, privileged helper, SIP change, or forced owner termination by implication.

## Decision after next hardware session

1. Run the read-only baseline.
2. Test the single interface-6 readiness request only with explicit approval.
3. If Apple's streams appear and remain stable, investigate native CoreAudio capability and four-channel exposure before further ownership work.
4. If they do not, run cooperative ordinary open.
5. Only then consider the no-match configuration handoff.
6. Save all raw results and classify each result as success, partial, negative, or inconclusive.

No hardware was accessed and no USB request, configuration change, reset, alternate-setting change, firmware write or EEPROM operation was performed while preparing this pass.
