#pragma once

#include <array>
#include <cstdint>

namespace mbox2::startup {

// Static facts recovered from the original standard Mbox 2 driver's
// kStreamInterface table. Direction values match IOAudioStreamDirection:
// output = 0, input = 1. The type field is retained as evidence metadata.
enum class StreamDirection : std::uint8_t {
    output = 0,
    input = 1,
};

struct StreamInterface {
    std::uint8_t interfaceNumber;
    StreamDirection direction;
    std::uint8_t type;
};

inline constexpr std::array<StreamInterface, 4> kStreamInterfaces{{
    {2, StreamDirection::output, 0},
    {3, StreamDirection::output, 1},
    {4, StreamDirection::input, 3},
    {5, StreamDirection::input, 2},
}};

enum class UsbDirection : std::uint8_t {
    out,
    in,
};

enum class InterfaceOpenResult : std::uint8_t {
    opened,
    exclusiveAccess,
    otherFailure,
};

enum class InterfaceOpenDecision : std::uint8_t {
    proceed,
    stopOwnershipConflict,
    stopOtherError,
};

// The USB adapter maps kIOReturnExclusiveAccess to exclusiveAccess.
// There is deliberately no seize/retry outcome in this policy.
constexpr InterfaceOpenDecision decideInterfaceOpen(InterfaceOpenResult result) noexcept {
    switch (result) {
        case InterfaceOpenResult::opened:
            return InterfaceOpenDecision::proceed;
        case InterfaceOpenResult::exclusiveAccess:
            return InterfaceOpenDecision::stopOwnershipConflict;
        case InterfaceOpenResult::otherFailure:
            return InterfaceOpenDecision::stopOtherError;
    }
    return InterfaceOpenDecision::stopOtherError;
}

enum class IsochronousSynchronizationType : std::uint8_t {
    none = 0,
    asynchronous = 1,
    adaptive = 2,
    synchronous = 3,
};

enum class IsochronousUsageType : std::uint8_t {
    data = 0,
    feedback = 1,
    implicitFeedbackData = 2,
    reserved = 3,
};

struct IsochronousEndpoint {
    std::uint8_t interfaceNumber;
    std::uint8_t alternateSetting;
    std::uint8_t address;
    UsbDirection direction;
    std::uint16_t maxPacketBytes;
    IsochronousSynchronizationType synchronizationType;
    IsochronousUsageType usageType;
    std::uint8_t interval;
    std::uint8_t refresh;
    std::uint8_t synchronizationAddress;
    // This is the endpoint's role in the original driver's topology. For
    // 0x83 it is established by endpoint 0x03's bSynchAddress link; its own
    // raw bmAttributes usage bits are still recorded as data (zero).
    bool feedback;
};

// The original kAltInfo record's InterfaceType selects the concrete class.
// CreateAudioInterface passes EndianType into InitStruct; the original
// conversion helpers select BE for zero and LE for one.
enum class SampleEndianType : std::uint8_t {
    bigEndian = 0,
    littleEndian = 1,
};

enum class TransferImplementation : std::uint8_t {
    adaptiveRead = 3,
    adaptiveWrite = 4,
    asyncRead = 5,
    asyncWrite = 6,
};

struct DefaultAlt3Interface {
    std::uint8_t interfaceNumber;
    std::uint8_t alternateSetting;
    TransferImplementation implementation;
    SampleEndianType endianType;
};

// Decoded original kAltInfo facts for the enabled standard Internal-clock
// profile: interface 2 is AsyncWrite; interfaces 4 and 5 are AdaptiveRead.
inline constexpr std::array<DefaultAlt3Interface, 3> kDefaultAlt3Interfaces{{
    {2, 3, TransferImplementation::asyncWrite, SampleEndianType::bigEndian},
    {4, 3, TransferImplementation::adaptiveRead, SampleEndianType::bigEndian},
    {5, 3, TransferImplementation::adaptiveRead, SampleEndianType::bigEndian},
}};

enum class CapturePairSource : std::uint8_t {
    analog,
    spdif,
};

struct DefaultAlt3CapturePair {
    std::uint8_t interfaceNumber;
    std::uint8_t firstCoreAudioChannel; // One-based channel number.
    std::uint8_t channelCount;
    CapturePairSource source;
};

/* The original engine appends interface 4 before interface 5. The Mbox 2
 * Getting Started Guide labels the first stereo input path Analog 1–2 and
 * the second S/PDIF L–R 3–4. Together these establish the default channel map.
 */
inline constexpr std::array<DefaultAlt3CapturePair, 2> kDefaultAlt3CapturePairs{{
    {4, 1, 2, CapturePairSource::analog},
    {5, 3, 2, CapturePairSource::spdif},
}};

// The PCM format descriptor advertises Type I, two channels per endpoint,
// three-byte subframes, 24-bit resolution and a continuous 8–48 kHz range.
// This is descriptor capability metadata, not proof every rate is operational.
struct AdvertisedPcmFormat {
    std::uint8_t channelsPerEndpoint;
    std::uint8_t subframeBytes;
    std::uint8_t bitResolution;
    std::uint32_t minimumSampleRate;
    std::uint32_t maximumSampleRate;
};

inline constexpr AdvertisedPcmFormat kDefaultAlt3AdvertisedPcmFormat{
    2, 3, 24, 8'000, 48'000
};

inline constexpr std::uint16_t kDefaultAlt3BytesPerSampleFrame =
    kDefaultAlt3AdvertisedPcmFormat.channelsPerEndpoint *
    kDefaultAlt3AdvertisedPcmFormat.subframeBytes;

inline constexpr std::uint8_t kAdaptiveReadFramesPerFrameList = 2;

struct AdaptiveCaptureTransferProfile {
    std::uint8_t framesPerFrameList;
    std::uint16_t endpointMaximumPacketBytes;
    std::uint16_t bytesPerSampleFrame;
};

inline constexpr AdaptiveCaptureTransferProfile kDefaultAlt3CaptureTransfer{
    kAdaptiveReadFramesPerFrameList, 296, kDefaultAlt3BytesPerSampleFrame
};

// Mirrors the original AdaptiveRead buffer sizing: one USB frame carries
// floor(rate/1000) sample frames; a fractional rate needs room for one extra.
constexpr std::uint16_t Mbox2CaptureBytesPerUsbFrame(
    std::uint32_t sampleRate,
    std::uint16_t bytesPerSampleFrame) {
    return static_cast<std::uint16_t>(
        (sampleRate / 1'000) * bytesPerSampleFrame);
}

constexpr std::uint16_t Mbox2CaptureMaximumBytesPerUsbFrame(
    std::uint32_t sampleRate,
    std::uint16_t bytesPerSampleFrame) {
    const auto nominal =
        Mbox2CaptureBytesPerUsbFrame(sampleRate, bytesPerSampleFrame);
    return static_cast<std::uint16_t>(
        nominal + ((sampleRate % 1'000) ? bytesPerSampleFrame : 0));
}

// Parsed from the captured 646-byte configuration descriptor. The playback
// data endpoint links to 0x83 via bSynchAddress. The descriptor's own usage
// bits for 0x83 are retained literally rather than rewritten as "feedback".
inline constexpr std::array<IsochronousEndpoint, 4> kDefaultAlt3Endpoints{{
    {2, 3, 0x03, UsbDirection::out, 296,
     IsochronousSynchronizationType::asynchronous, IsochronousUsageType::data,
     1, 1, 0x83, false},
    {2, 3, 0x83, UsbDirection::in, 3,
     IsochronousSynchronizationType::none, IsochronousUsageType::data,
     1, 2, 0x00, true},
    {4, 3, 0x85, UsbDirection::in, 296,
     IsochronousSynchronizationType::synchronous, IsochronousUsageType::data,
     1, 0, 0x00, false},
    {5, 3, 0x86, UsbDirection::in, 296,
     IsochronousSynchronizationType::synchronous, IsochronousUsageType::data,
     1, 0, 0x00, false},
}};

inline constexpr std::array<std::uint8_t, 3> kDefaultAlt3DataEndpointAddresses{{
    0x03, 0x85, 0x86,
}};

inline constexpr std::uint8_t kDefaultAlt3FeedbackEndpointAddress = 0x83;

// USB Audio Class 1.0 full-speed explicit feedback profile. bRefresh=2
// means the feedback value is refreshed every 4 ms; the original driver
// nevertheless polls the three-byte endpoint once per 1 ms USB frame.
// The wire value is little-endian 10.14 samples per USB frame. The original
// ProcessFeedbackData shifts it left two bits to a 10.16 scheduler value.
struct ExplicitFeedbackProfile {
    std::uint8_t interfaceNumber;
    std::uint8_t endpointAddress;
    std::uint8_t payloadBytes;
    std::uint8_t refreshExponent;
    std::uint8_t refreshIntervalMilliseconds;
    std::uint8_t pollIntervalMilliseconds;
    std::uint8_t requestSlots;
    std::uint8_t integerBits;
    std::uint8_t fractionalBits;
    std::uint8_t schedulerFractionalBits;
    SampleEndianType wireEndian;
    std::uint32_t nominal10_14Value;
    std::uint32_t nominal10_16Value;
};

inline constexpr ExplicitFeedbackProfile kDefaultAlt3Feedback{
    2, 0x83, 3, 2, 4, 1, 25, 10, 14, 16,
    SampleEndianType::littleEndian, 0x000C0000, 0x00300000
};

/* AsyncFeedback::Start computes 0x100 / GetFeedbackFrequency(). The getter
 * reads the endpoint bRefresh value (2 here), yielding 128 observations.
 * This is separate from the 25-entry isochronous feedback request pool.
 */
inline constexpr std::uint16_t kDefaultAlt3FeedbackStabilityWindowCallbacks =
    static_cast<std::uint16_t>(
        0x100 / kDefaultAlt3Feedback.refreshExponent);

inline constexpr std::uint8_t kAsyncWriteFramesPerFrameList = 4;

// Original AsyncWrite::FinalizeBuffers rounds the 296-byte endpoint
// maximum down to a whole S24 stereo sample frame: 294 bytes per USB frame.
// It allocates 100 four-frame buffers (1176 bytes each) and 400 frame records.
constexpr std::uint16_t Mbox2AlignPacketToSampleFrame(
    std::uint16_t endpointMaximumPacketBytes,
    std::uint16_t bytesPerSampleFrame) {
    return bytesPerSampleFrame == 0
        ? 0
        : static_cast<std::uint16_t>(
              endpointMaximumPacketBytes -
              (endpointMaximumPacketBytes % bytesPerSampleFrame));
}

inline constexpr std::uint16_t kDefaultAlt3AlignedPlaybackPacketBytes =
    Mbox2AlignPacketToSampleFrame(
        kDefaultAlt3Endpoints[0].maxPacketBytes,
        kDefaultAlt3BytesPerSampleFrame);
inline constexpr std::uint16_t kAsyncWriteRequestCount = 100;
inline constexpr std::uint16_t kAsyncWriteFrameListCount =
    kAsyncWriteRequestCount * kAsyncWriteFramesPerFrameList;
inline constexpr std::uint16_t kAsyncWriteBufferBytesPerRequest =
    kDefaultAlt3AlignedPlaybackPacketBytes *
    kAsyncWriteFramesPerFrameList;

inline constexpr std::uint32_t kDefaultSampleRate = 48'000;
inline constexpr std::uint8_t kDefaultClockSource = 0; // Internal
inline constexpr std::uint8_t kSpdifClockSource = 1;
inline constexpr std::uint8_t kDefaultInterfaceMask = 0x34; // interfaces 2, 4, 5

struct Preferences {
    std::uint8_t clockSource{kDefaultClockSource};
    bool outputAc3{false};
};

struct AlternateSelection {
    std::uint16_t value;
    // The decoded kAltInfo table contains 0, 2 and 3 for interfaces 2-5.
    // The AC3 branch returns 6, but that path is not represented in the
    // currently decoded table and must remain explicitly unresolved.
    bool knownInDecodedAltInfo;
};

constexpr AlternateSelection selectAlternateSetting(
    const Preferences& preferences) noexcept {
    if (preferences.outputAc3) {
        return {6, false};
    }
    return {
        preferences.clockSource == kSpdifClockSource ? std::uint16_t{2}
                                                     : std::uint16_t{3},
        true,
    };
}

// The original kAltInfo table contains 12 records: interfaces 2-5 at
// alternate settings 0, 2 and 3. Interface 3 alt 6 exists in the USB
// descriptor, but GetAlternateSettingInfo() cannot resolve it from this table.
constexpr bool hasAlternateSettingInDriverTable(
    std::uint8_t interfaceNumber,
    std::uint16_t alternateSetting) noexcept {
    return interfaceNumber >= 2 && interfaceNumber <= 5 &&
           (alternateSetting == 0 || alternateSetting == 2 || alternateSetting == 3);
}

constexpr bool interfaceEnabled(
    std::uint8_t interfaceNumber,
    const Preferences& preferences) noexcept {
    if (preferences.outputAc3) {
        return interfaceNumber == 3;
    }
    if (interfaceNumber >= 8) {
        return false;
    }
    return (kDefaultInterfaceMask & (std::uint8_t{1} << interfaceNumber)) != 0;
}

// Mirrors RayEngine::GetInitialFormat's channel-count calculation.
// Standard device type 0 keeps both input interfaces (four input channels).
// Nonzero device types subtract one input interface. The original method
// falls back to one stereo pair when the count is zero.
constexpr std::uint8_t initialChannelCount(
    StreamDirection direction,
    std::uint8_t deviceType,
    const Preferences& preferences) noexcept {
    std::uint8_t enabledInterfaces = 0;
    for (const auto& entry : kStreamInterfaces) {
        if (entry.direction == direction &&
            interfaceEnabled(entry.interfaceNumber, preferences)) {
            ++enabledInterfaces;
        }
    }

    if (direction == StreamDirection::input &&
        deviceType != 0 &&
        enabledInterfaces != 0) {
        --enabledInterfaces;
    }

    if (enabledInterfaces == 0) {
        enabledInterfaces = 1;
    }
    return static_cast<std::uint8_t>(enabledInterfaces * 2);
}

// Success-path model for RayEngine::initHardware after the device-level
// initHardware/FirmwareHandshake path has returned and RayEngine exists.
//
// This records host-reported completion only. It does not open USB interfaces,
// issue SetAlternateInterface/DeviceRequest calls, start isochronous transfers,
// or infer that the device LEDs have changed. The later streaming start is a
// separate event after engine registration.
enum class EngineStage : std::uint8_t {
    awaitingInterfaceServices,
    awaitingStreams,
    awaitingEnginePause,
    awaitingConfigurationChangeBegin,
    awaitingAlternateSelection,
    awaitingAlternateResetToZero,
    awaitingSelectedAlternate,
    awaitingPrimaryInterfaceSelection,
    awaitingSampleRate,
    awaitingStreamFormats,
    awaitingBufferFinalization,
    awaitingStreamsEnabled,
    awaitingControls,
    awaitingConfigurationChangeComplete,
    awaitingEngineResume,
    awaitingEngineRegistration,
    readyForStreaming,
    streaming,
    failed,
};

enum class EngineEvent : std::uint8_t {
    interfaceServicesCreated,
    streamsCreated,
    enginePaused,
    configurationChangeBegan,
    alternateSettingSelected,
    alternateSettingsResetToZero,
    selectedAlternateApplied,
    primaryInterfaceSelected,
    sampleRateSet,
    streamFormatsApplied,
    buffersFinalized,
    streamsEnabledConfigured,
    controlsCreated,
    configurationChangeCompleted,
    engineResumed,
    engineRegistered,
    streamingStarted,
    operationFailed,
};

struct EngineSequence {
    EngineStage stage{EngineStage::awaitingInterfaceServices};

    constexpr bool terminal() const noexcept {
        return stage == EngineStage::streaming || stage == EngineStage::failed;
    }

    constexpr bool advance(EngineEvent event) noexcept {
        if (terminal()) {
            return false;
        }

        if (event == EngineEvent::operationFailed) {
            stage = EngineStage::failed;
            return true;
        }

        switch (stage) {
            case EngineStage::awaitingInterfaceServices:
                if (event != EngineEvent::interfaceServicesCreated) return false;
                stage = EngineStage::awaitingStreams;
                return true;
            case EngineStage::awaitingStreams:
                if (event != EngineEvent::streamsCreated) return false;
                stage = EngineStage::awaitingEnginePause;
                return true;
            case EngineStage::awaitingEnginePause:
                if (event != EngineEvent::enginePaused) return false;
                stage = EngineStage::awaitingConfigurationChangeBegin;
                return true;
            case EngineStage::awaitingConfigurationChangeBegin:
                if (event != EngineEvent::configurationChangeBegan) return false;
                stage = EngineStage::awaitingAlternateSelection;
                return true;
            case EngineStage::awaitingAlternateSelection:
                if (event != EngineEvent::alternateSettingSelected) return false;
                stage = EngineStage::awaitingAlternateResetToZero;
                return true;
            case EngineStage::awaitingAlternateResetToZero:
                if (event != EngineEvent::alternateSettingsResetToZero) return false;
                stage = EngineStage::awaitingSelectedAlternate;
                return true;
            case EngineStage::awaitingSelectedAlternate:
                if (event != EngineEvent::selectedAlternateApplied) return false;
                stage = EngineStage::awaitingPrimaryInterfaceSelection;
                return true;
            case EngineStage::awaitingPrimaryInterfaceSelection:
                if (event != EngineEvent::primaryInterfaceSelected) return false;
                stage = EngineStage::awaitingSampleRate;
                return true;
            case EngineStage::awaitingSampleRate:
                if (event != EngineEvent::sampleRateSet) return false;
                stage = EngineStage::awaitingStreamFormats;
                return true;
            case EngineStage::awaitingStreamFormats:
                if (event != EngineEvent::streamFormatsApplied) return false;
                stage = EngineStage::awaitingBufferFinalization;
                return true;
            case EngineStage::awaitingBufferFinalization:
                if (event != EngineEvent::buffersFinalized) return false;
                stage = EngineStage::awaitingStreamsEnabled;
                return true;
            case EngineStage::awaitingStreamsEnabled:
                if (event != EngineEvent::streamsEnabledConfigured) return false;
                stage = EngineStage::awaitingControls;
                return true;
            case EngineStage::awaitingControls:
                if (event != EngineEvent::controlsCreated) return false;
                stage = EngineStage::awaitingConfigurationChangeComplete;
                return true;
            case EngineStage::awaitingConfigurationChangeComplete:
                if (event != EngineEvent::configurationChangeCompleted) return false;
                stage = EngineStage::awaitingEngineResume;
                return true;
            case EngineStage::awaitingEngineResume:
                if (event != EngineEvent::engineResumed) return false;
                stage = EngineStage::awaitingEngineRegistration;
                return true;
            case EngineStage::awaitingEngineRegistration:
                if (event != EngineEvent::engineRegistered) return false;
                stage = EngineStage::readyForStreaming;
                return true;
            case EngineStage::readyForStreaming:
                if (event != EngineEvent::streamingStarted) return false;
                stage = EngineStage::streaming;
                return true;
            case EngineStage::streaming:
            case EngineStage::failed:
                return false;
        }
        return false;
    }
};

} // namespace mbox2::startup
