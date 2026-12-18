#include "mbox2/engine_boot_sequence.hpp"

#include <cassert>

using namespace mbox2::startup;

int main() {
    const Preferences defaults{};

    // The original init path zeroes the two PreferenceData bytes:
    // clock source 0 = Internal, AC3 output disabled.
    const auto defaultAlternate = selectAlternateSetting(defaults);
    assert(defaultAlternate.value == 3);
    assert(defaultAlternate.knownInDecodedAltInfo);
    assert(kDefaultSampleRate == 48'000);

    const Preferences spdif{1, false};
    const auto spdifAlternate = selectAlternateSetting(spdif);
    assert(spdifAlternate.value == 2);
    assert(spdifAlternate.knownInDecodedAltInfo);

    const Preferences ac3{0, true};
    const auto ac3Alternate = selectAlternateSetting(ac3);
    assert(ac3Alternate.value == 6);
    assert(!ac3Alternate.knownInDecodedAltInfo);
    assert(hasAlternateSettingInDriverTable(3, 3));
    assert(hasAlternateSettingInDriverTable(4, 2));
    assert(!hasAlternateSettingInDriverTable(3, 6));

    // Standard Mbox 2 default topology: output interface 2, input interfaces
    // 4 and 5. Interface 3 is the alternate output path and is disabled.
    assert(interfaceEnabled(2, defaults));
    assert(!interfaceEnabled(3, defaults));
    assert(interfaceEnabled(4, defaults));
    assert(interfaceEnabled(5, defaults));
    assert(!interfaceEnabled(6, defaults));
    assert(initialChannelCount(StreamDirection::output, 0, defaults) == 2);
    assert(initialChannelCount(StreamDirection::input, 0, defaults) == 4);

    // Nonzero device variants lose one input interface in GetInitialFormat.
    assert(initialChannelCount(StreamDirection::input, 1, defaults) == 2);

    // Parsed descriptor facts for the standard default alt-3 configuration.
    assert(kDefaultAlt3Endpoints.size() == 4);
    assert(kDefaultAlt3Endpoints[0].interfaceNumber == 2);
    assert(kDefaultAlt3Endpoints[0].address == 0x03);
    assert(kDefaultAlt3Endpoints[0].direction == UsbDirection::out);
    assert(kDefaultAlt3Endpoints[0].maxPacketBytes == 296);
    assert(kDefaultAlt3Endpoints[0].synchronizationType ==
           IsochronousSynchronizationType::asynchronous);
    assert(kDefaultAlt3Endpoints[0].usageType == IsochronousUsageType::data);
    assert(kDefaultAlt3Endpoints[0].interval == 1);
    assert(kDefaultAlt3Endpoints[0].refresh == 1);
    assert(kDefaultAlt3Endpoints[0].synchronizationAddress == 0x83);
    assert(!kDefaultAlt3Endpoints[0].feedback);
    assert(kDefaultAlt3Endpoints[1].interfaceNumber == 2);
    assert(kDefaultAlt3Endpoints[1].address == 0x83);
    assert(kDefaultAlt3Endpoints[1].direction == UsbDirection::in);
    assert(kDefaultAlt3Endpoints[1].maxPacketBytes == 3);
    assert(kDefaultAlt3Endpoints[1].synchronizationType ==
           IsochronousSynchronizationType::none);
    assert(kDefaultAlt3Endpoints[1].usageType == IsochronousUsageType::data);
    assert(kDefaultAlt3Endpoints[1].refresh == 2);
    assert(kDefaultAlt3Endpoints[1].synchronizationAddress == 0);
    assert(kDefaultAlt3Endpoints[1].feedback);
    assert(kDefaultAlt3Endpoints[2].synchronizationType ==
           IsochronousSynchronizationType::synchronous);
    assert(kDefaultAlt3Endpoints[3].synchronizationType ==
           IsochronousSynchronizationType::synchronous);
    assert(kDefaultAlt3AdvertisedPcmFormat.channelsPerEndpoint == 2);
    assert(kDefaultAlt3AdvertisedPcmFormat.subframeBytes == 3);
    assert(kDefaultAlt3AdvertisedPcmFormat.bitResolution == 24);
    assert(kDefaultAlt3AdvertisedPcmFormat.minimumSampleRate == 8'000);
    assert(kDefaultAlt3AdvertisedPcmFormat.maximumSampleRate == 48'000);
    assert(kDefaultAlt3BytesPerSampleFrame == 6);
    assert(kAdaptiveReadFramesPerFrameList == 2);
    assert(kDefaultAlt3CaptureTransfer.endpointMaximumPacketBytes == 296);
    assert(kDefaultAlt3CaptureTransfer.bytesPerSampleFrame == 6);
    assert(Mbox2CaptureBytesPerUsbFrame(48'000, 6) == 288);
    assert(Mbox2CaptureMaximumBytesPerUsbFrame(48'000, 6) == 288);
    assert(Mbox2CaptureBytesPerUsbFrame(44'100, 6) == 264);
    assert(Mbox2CaptureMaximumBytesPerUsbFrame(44'100, 6) == 270);
    assert(Mbox2CaptureMaximumBytesPerUsbFrame(
               48'000, 6) <=
           kDefaultAlt3CaptureTransfer.endpointMaximumPacketBytes);
    assert(Mbox2CaptureMaximumBytesPerUsbFrame(
               44'100, 6) <=
           kDefaultAlt3CaptureTransfer.endpointMaximumPacketBytes);
    assert(kDefaultAlt3Interfaces.size() == 3);
    assert(kDefaultAlt3Interfaces[0].interfaceNumber == 2);
    assert(kDefaultAlt3Interfaces[0].implementation ==
           TransferImplementation::asyncWrite);
    assert(kDefaultAlt3Interfaces[0].endianType == SampleEndianType::bigEndian);
    assert(kDefaultAlt3Interfaces[1].endianType == SampleEndianType::bigEndian);
    assert(kDefaultAlt3Interfaces[2].endianType == SampleEndianType::bigEndian);
    assert(kDefaultAlt3CapturePairs[0].interfaceNumber == 4);
    assert(kDefaultAlt3CapturePairs[0].firstCoreAudioChannel == 1);
    assert(kDefaultAlt3CapturePairs[0].channelCount == 2);
    assert(kDefaultAlt3CapturePairs[0].source == CapturePairSource::analog);
    assert(kDefaultAlt3CapturePairs[1].interfaceNumber == 5);
    assert(kDefaultAlt3CapturePairs[1].firstCoreAudioChannel == 3);
    assert(kDefaultAlt3CapturePairs[1].channelCount == 2);
    assert(kDefaultAlt3CapturePairs[1].source == CapturePairSource::spdif);
    assert(kDefaultAlt3Interfaces[1].interfaceNumber == 4);
    assert(kDefaultAlt3Interfaces[1].implementation ==
           TransferImplementation::adaptiveRead);
    assert(kDefaultAlt3Interfaces[2].interfaceNumber == 5);
    assert(kDefaultAlt3Interfaces[2].implementation ==
           TransferImplementation::adaptiveRead);
    assert(kDefaultAlt3DataEndpointAddresses[0] == 0x03);
    assert(kDefaultAlt3DataEndpointAddresses[1] == 0x85);
    assert(kDefaultAlt3DataEndpointAddresses[2] == 0x86);
    assert(kDefaultAlt3FeedbackEndpointAddress == 0x83);
    assert(kDefaultAlt3Feedback.interfaceNumber == 2);
    assert(kDefaultAlt3Feedback.endpointAddress == 0x83);
    assert(kDefaultAlt3Feedback.payloadBytes == 3);
    assert(kDefaultAlt3Feedback.refreshExponent == 2);
    assert(kDefaultAlt3Feedback.refreshIntervalMilliseconds == 4);
    assert(kDefaultAlt3Feedback.pollIntervalMilliseconds == 1);
    assert(kDefaultAlt3Feedback.requestSlots == 25);
    assert(kDefaultAlt3FeedbackStabilityWindowCallbacks == 128);
    assert(kDefaultAlt3Feedback.refreshIntervalMilliseconds == 4);
    assert(kDefaultAlt3Feedback.pollIntervalMilliseconds == 1);
    assert(kDefaultAlt3Feedback.requestSlots == 25);
    assert(kDefaultAlt3Feedback.integerBits == 10);
    assert(kDefaultAlt3Feedback.fractionalBits == 14);
    assert(kDefaultAlt3Feedback.schedulerFractionalBits == 16);
    assert(kDefaultAlt3Feedback.wireEndian == SampleEndianType::littleEndian);
    assert(kDefaultAlt3Feedback.nominal10_14Value == 0x000C0000);
    assert(kDefaultAlt3Feedback.nominal10_16Value == 0x00300000);
    assert(kAsyncWriteFramesPerFrameList == 4);
    assert(kDefaultAlt3AlignedPlaybackPacketBytes == 294);
    assert(kAsyncWriteRequestCount == 100);
    assert(kAsyncWriteFrameListCount == 400);
    assert(kAsyncWriteBufferBytesPerRequest == 1176);
    assert(kDefaultAlt3Endpoints[2].interfaceNumber == 4);
    assert(kDefaultAlt3Endpoints[2].address == 0x85);
    assert(kDefaultAlt3Endpoints[3].interfaceNumber == 5);
    assert(kDefaultAlt3Endpoints[3].address == 0x86);

    // Ordinary interface access is the only permitted policy. Exclusive
    // ownership is a hard stop; there is no seize or forced-capture fallback.
    assert(decideInterfaceOpen(InterfaceOpenResult::opened) ==
           InterfaceOpenDecision::proceed);
    assert(decideInterfaceOpen(InterfaceOpenResult::exclusiveAccess) ==
           InterfaceOpenDecision::stopOwnershipConflict);
    assert(decideInterfaceOpen(InterfaceOpenResult::otherFailure) ==
           InterfaceOpenDecision::stopOtherError);

    // AC3 mode selects only interface 3. Its alt-6 metadata remains unresolved.
    assert(!interfaceEnabled(2, ac3));
    assert(interfaceEnabled(3, ac3));
    assert(!interfaceEnabled(4, ac3));
    assert(!interfaceEnabled(5, ac3));

    EngineSequence sequence{};
    assert(sequence.stage == EngineStage::awaitingInterfaceServices);
    assert(!sequence.terminal());

    // Out-of-order engine progress is rejected without changing state.
    assert(!sequence.advance(EngineEvent::sampleRateSet));
    assert(sequence.stage == EngineStage::awaitingInterfaceServices);

    assert(sequence.advance(EngineEvent::interfaceServicesCreated));
    assert(sequence.advance(EngineEvent::streamsCreated));
    assert(sequence.advance(EngineEvent::enginePaused));
    assert(sequence.advance(EngineEvent::configurationChangeBegan));
    assert(sequence.advance(EngineEvent::alternateSettingSelected));
    assert(sequence.advance(EngineEvent::alternateSettingsResetToZero));
    assert(sequence.advance(EngineEvent::selectedAlternateApplied));
    assert(sequence.advance(EngineEvent::primaryInterfaceSelected));
    assert(sequence.advance(EngineEvent::sampleRateSet));
    assert(sequence.advance(EngineEvent::streamFormatsApplied));
    assert(sequence.advance(EngineEvent::buffersFinalized));
    assert(sequence.advance(EngineEvent::streamsEnabledConfigured));
    assert(sequence.advance(EngineEvent::controlsCreated));
    assert(sequence.advance(EngineEvent::configurationChangeCompleted));
    assert(sequence.advance(EngineEvent::engineResumed));
    assert(sequence.advance(EngineEvent::engineRegistered));

    // Engine registration is not streaming. The separate start event is
    // required before the model reports that transfers have begun.
    assert(sequence.stage == EngineStage::readyForStreaming);
    assert(!sequence.terminal());
    assert(!sequence.advance(EngineEvent::sampleRateSet));
    assert(sequence.stage == EngineStage::readyForStreaming);
    assert(sequence.advance(EngineEvent::streamingStarted));
    assert(sequence.stage == EngineStage::streaming);
    assert(sequence.terminal());
    assert(!sequence.advance(EngineEvent::operationFailed));

    EngineSequence failed{};
    assert(failed.advance(EngineEvent::operationFailed));
    assert(failed.stage == EngineStage::failed);
    assert(failed.terminal());
    assert(!failed.advance(EngineEvent::interfaceServicesCreated));

    return 0;
}
