# Apple USB Audio 273.4.1 source comparison against standard Mbox 2

**Date:** 19 December 2026  
**Target:** Digidesign Mbox 2, VID 0x0DBA / PID 0x3000 / bcdDevice 0x0138  
**Method:** Static comparison of the preserved Mbox 2 configuration descriptor with Apple's published AppleUSBAudio 273.4.1 source. No device access, USB requests, interface opens, resets or configuration changes.

## Executive findings

The published Apple driver source provides several useful compatibility checks:

1. **Packed 24-bit PCM is supported by this Apple driver.** It reads the Type-I descriptor's bit resolution and subframe size separately, then publishes signed integer PCM with the corresponding sample width. The Mbox 2's 3-byte subframe / 24-bit resolution is not inherently unsupported.
2. **A continuous UAC1 sample-rate range is supported.** Apple's format-publication path handles the two-endpoint range representation (minimum and maximum) as a range, rather than requiring a discrete list of rates. The Mbox 2's 8–48 kHz continuous declaration is therefore not inherently incompatible with this code.
3. **The playback endpoint-control asymmetry does not block format discovery or device registration in this source.** Apple consults the UAC1 class-specific endpoint descriptor before sending Sampling Frequency Control. If the bit is absent, it skips SET_CUR. During stream preparation, it explicitly treats failure of that optional request as non-fatal.
4. **The Mbox 2's explicit-feedback descriptor appears compatible with the feedback handling in this source.** For an asynchronous output endpoint, Apple follows the associated endpoint address, reads its refresh interval and uses a three-byte feedback payload at full speed. The Mbox 2 declares endpoint 0x83, bRefresh=2 and a 3-byte payload.
5. The most consequential remaining unknown is not the static format declaration. It is whether the real device remains present and reaches a stable state while Apple's class driver is constructing and activating its stream interfaces.

This is source-level compatibility evidence from a 2010-era Apple driver. It is not proof that the current macOS usbaudiod implementation follows exactly the same code path.

## Apple device-initialisation path

In AppleUSBAudioDevice.cpp, protectedInitHardware():
- obtains the full configuration descriptor and constructs an AUAConfigurationDictionary;
- rejects a configuration dictionary that cannot be built;
- checks that the configuration contains AudioStreaming interfaces;
- builds the AudioControl terminal connection graph;
- rejects a null or empty connection graph;
- obtains the stream interfaces controlled by the selected AudioControl interface;
- rejects a control interface with zero controlled streams.

The Mbox 2's saved descriptor has a coherent AudioControl header, four associated streaming interfaces and valid terminal links for the three streams in the original default profile. This reduces the likelihood of the simplest graph/collection failure, but does not prove the Apple parser will accept every detail of the complete descriptor.

## Format publication: 24-bit and continuous rates

In AppleUSBAudioStream.cpp, addAvailableFormats():
- reads the sample-rate information for each alternate setting;
- reads the PCM format, channel count, bit resolution and subframe size;
- converts subframe size to the sample width in bits;
- publishes PCM as signed integer Linear PCM.

For the Mbox 2 alt-3 descriptors:
- channels = 2;
- subframe size = 3 bytes;
- bit resolution = 24;
- width = 24 bits;
- sample rate range = 8,000–48,000 Hz.

The source handles a two-value rate array as a lower-to-upper continuous range when there is no discrete rate list. This matches the UAC1 bSamFreqType=0 representation in the Mbox 2 descriptor. The code therefore provides affirmative evidence that neither packed 24-bit PCM nor the continuous 8–48 kHz declaration is automatically disqualifying.

## Endpoint sample-rate control: confirmed behaviour

In AppleUSBAudioDictionary.cpp, the UAC1 AudioStreaming endpoint-general descriptor is parsed and its bmAttributes Sampling Frequency Control bit is stored as hasSampleFreqControl.

In AppleUSBAudioStream.cpp, both the controlled-format-change path and prepareUSBStream() check asEndpointHasSampleFreqControl() before calling setSampleRateControl().

The request itself is a class-specific endpoint SET_CUR for the Sampling Frequency Control selector, addressed to the data endpoint. Crucially, prepareUSBStream() discards the result of this request and comments that it is not a real problem if it does not work.

Applied to the Mbox 2:
- playback endpoint 0x03 has class-specific endpoint bmAttributes=0x00: Apple skips its sample-rate SET_CUR;
- capture endpoints 0x85 and 0x86 have bmAttributes=0x01: Apple attempts SET_CUR on those endpoints;
- a failed request is explicitly non-fatal in this published implementation.

**Interpretation:** the asymmetry could still matter if Mbox firmware requires a playback rate request before audio can actually flow. But it does not explain a failure to discover/publish the playback format in this source. It is not a good primary explanation for the whole CoreAudio device disappearing.

The original Digidesign driver appears to send rate requests to all three endpoints despite the playback descriptor not advertising the control. That is a real behavioural difference between the legacy vendor driver and Apple's class driver, but it should be treated as a possible stream-start difference, not as a proven device-enumeration blocker.

## Asynchronous playback feedback

Apple's checkForFeedbackEndpoint():
- obtains the data endpoint's synchronization type;
- for asynchronous data endpoints, reads the associated synchronization endpoint address;
- reads the feedback endpoint refresh interval and maximum packet size;
- uses a 3-byte feedback payload for full-speed devices.

The Mbox 2 playback endpoint 0x03 is asynchronous and points to 0x83. Endpoint 0x83 is three bytes and declares bRefresh=2. This is consistent with the fields this Apple implementation consumes.

The earlier concern that the UAC1 feedback endpoint's bmAttributes=0x01 should instead carry the later feedback-usage encoding was incorrect. Do not apply UAC2 endpoint-usage semantics to this UAC1 descriptor.

## What this comparison changes

The static UAC1 descriptor now looks more compatible with Apple's published driver than the initial endpoint-control asymmetry suggested:

- terminal graph: coherent on the saved default profile;
- 24-bit packed PCM: supported by the published format path;
- continuous 8–48 kHz: supported as a min/max range;
- asynchronous playback feedback: descriptor fields align with the driver's handling;
- playback endpoint Sampling Frequency Control: omitted by Apple when not advertised, with request failure treated as non-fatal.

This shifts priority toward the runtime boundary:
1. Does the USB device service remain present continuously?
2. Does the AudioControl interface's Apple driver instance remain started?
3. Does the configuration dictionary successfully build on the live descriptor?
4. Are the three expected stream interfaces created and registered?
5. If streams are registered, does stream preparation fail when alternate settings are selected or pipes acquired?
6. Does the device disappear or re-enumerate during any of these steps?

A read-only monitor correlating USB service arrival/removal with CoreAudio device and stream-property changes is therefore a higher-value next diagnostic than another static endpoint-rate speculation.

## Scope and limitations

- AppleUSBAudio 273.4.1 is published source from an older macOS generation. Current macOS uses a different USB audio service implementation; this is a reference model, not a guarantee of current internals.
- The saved descriptor analysis concerns the standard Mbox 2 default alt-3 profile and does not prove that the physical unit is in its expected operational/firmware state.
- No hardware test has been performed as part of this report.
- No USB request, interface open, seize, reset, reconfiguration, firmware upload or service termination is recommended by this report.

## References

- AppleUSBAudio 273.4.1 source: https://github.com/nickdowell/AppleUSBAudio-273.4.1
  - AppleUSBAudioDevice.cpp: configuration dictionary, connection graph and controlled-stream checks.
  - AppleUSBAudioStream.cpp: available-format publication, conditional endpoint rate control, stream preparation and feedback endpoint handling.
  - AppleUSBAudioDictionary.cpp: UAC1 endpoint-general parsing and sampling-frequency-control flag.
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- USB Audio Device Class 1.0: https://www.usb.org/sites/default/files/audio10.pdf
- Mbox 2 saved descriptor audit: research/static-uac1-descriptor-audit-2026-12-19.md
- Mbox 2 original descriptor: research/usb/mbox2_configuration_descriptor.bin (on driverkit-foundation)


## Startup-sequence comparison: the likely missing layer

The Apple class-driver source comparison needs to be read alongside the original Digidesign startup trace.

The original Mavericks Mbox 2 path is device-specific:
1. Set configuration 1 through the Digidesign USB wrapper.
2. Rematch interface 0.
3. Rematch interface 6.
4. Run the one-byte vendor request handshake (0xC0 / 0x85, wIndex=1, wLength=1), retrying while the response is 0x01.
5. Only after that path, call the concrete RayDevice audio-engine creation method.

The Linux Mbox quirk is a separate but related device-specific sequence: it polls the same request type/code with wIndex=0 and an 18-byte status response, then rereads the device descriptor, resets configuration and performs its Mbox-specific audio setup. The two request shapes must not be conflated.

By contrast, the published AppleUSBAudio 273.4.1 path builds its configuration dictionary, terminal graph, stream list and audio engines from the class descriptors. No Mbox-specific vendor handshake or firmware-ready poll appears in that generic class-driver path.

**This is now a more consequential compatibility gap than the playback endpoint control bit.** A generic class driver can understand the Mbox's advertised formats and endpoints while still lacking the vendor-specific startup step that the original driver performs before creating audio engines. If the physical unit requires that step to reach its operational audio state, descriptor correctness alone will not make it stream.

This remains a hypothesis, not a proven diagnosis:
- the original one-byte handshake's full semantics are unresolved;
- the Linux 18-byte status exchange is not interchangeable with it;
- the saved descriptor does not reveal the live firmware state;
- the modern CoreAudio device's brief appearance/disappearance has not yet been correlated with USB service termination.

The next useful work is therefore to distinguish **descriptor parsing** from **device readiness** in the live lifecycle. A read-only USB/CoreAudio event monitor should record whether the USB service itself terminates, whether the product/revision/session identity changes, and whether CoreAudio adds/removes its device and streams. Do not repeat the handshake or Linux poll until the event sequence is understood and a separate operation is explicitly approved.

Related Mbox 2 evidence:
- research/firmware-handshake.md
- research/milestone-1-usb-startup-2026-12-07.md
- research/linux-boot-firmware-version-and-tusb3200-crosscheck-2026-12-16.md
