// Read-only Core Audio backend gate for the standard Digidesign Mbox 2.
// No IOProc creation/start, no device setting changes, no USB access.
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <AudioToolbox/AudioFormat.h>
#include "mbox2_coreaudio_capability.hpp"
#include <cstdio>
#include <cstddef>
#include <vector>

static bool propertySize(AudioObjectID id, AudioObjectPropertySelector sel,
                         AudioObjectPropertyScope scope, UInt32 &size) {
    AudioObjectPropertyAddress a{sel, scope, kAudioObjectPropertyElementMain};
    return AudioObjectGetPropertyDataSize(id, &a, 0, nullptr, &size) == noErr;
}
static bool stringProperty(AudioObjectID id, AudioObjectPropertySelector sel,
                           char *out, size_t cap) {
    AudioObjectPropertyAddress a{sel, kAudioObjectPropertyScopeGlobal,
                                 kAudioObjectPropertyElementMain};
    CFStringRef s = nullptr; UInt32 n = sizeof(s);
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &n, &s) != noErr || !s) return false;
    bool ok = CFStringGetCString(s, out, cap, kCFStringEncodingUTF8);
    CFRelease(s); return ok;
}
static bool transportType(AudioDeviceID id, UInt32 &transport) {
    AudioObjectPropertyAddress a{kAudioDevicePropertyTransportType,
                                 kAudioObjectPropertyScopeGlobal,
                                 kAudioObjectPropertyElementMain};
    UInt32 n = sizeof(transport);
    return AudioObjectGetPropertyData(id, &a, 0, nullptr, &n, &transport) == noErr;
}
static unsigned channels(AudioDeviceID id, AudioObjectPropertyScope scope) {
    UInt32 n = 0;
    if (!propertySize(id, kAudioDevicePropertyStreamConfiguration, scope, n) ||
        n < offsetof(AudioBufferList, mBuffers)) return 0;
    std::vector<unsigned char> mem(n);
    auto *list = reinterpret_cast<AudioBufferList *>(mem.data());
    AudioObjectPropertyAddress a{kAudioDevicePropertyStreamConfiguration, scope,
                                  kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &n, list) != noErr) return 0;
    unsigned total = 0;
    for (UInt32 i=0; i<list->mNumberBuffers; ++i) total += list->mBuffers[i].mNumberChannels;
    return total;
}
struct StreamInfo {
    unsigned count{0};
    unsigned active{0};
    unsigned formats{0};
    bool supports44100{false};
    bool supports48000{false};
};
static StreamInfo streams(AudioDeviceID id, AudioObjectPropertyScope scope) {
    StreamInfo result; UInt32 n = 0;
    if (!propertySize(id, kAudioDevicePropertyStreams, scope, n) || n == 0 ||
        n % sizeof(AudioStreamID) != 0) return result;
    std::vector<AudioStreamID> ids(n / sizeof(AudioStreamID));
    AudioObjectPropertyAddress a{kAudioDevicePropertyStreams, scope,
                                 kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &n, ids.data()) != noErr) return result;
    result.count = static_cast<unsigned>(n / sizeof(AudioStreamID));
    result.supports44100 = result.count > 0;
    result.supports48000 = result.count > 0;
    for (auto stream : ids) {
        bool streamSupports44100 = false;
        bool streamSupports48000 = false;
        UInt32 active = 0, activeSize = sizeof(active);
        AudioObjectPropertyAddress activeAddress{kAudioStreamPropertyIsActive,
            kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(stream, &activeAddress, 0, nullptr,
                                       &activeSize, &active) == noErr && active)
            ++result.active;

        UInt32 bytes = 0;
        if (!propertySize(stream, kAudioStreamPropertyAvailablePhysicalFormats,
                          kAudioObjectPropertyScopeGlobal, bytes) ||
            bytes == 0 || bytes % sizeof(AudioStreamRangedDescription) != 0) {
            result.supports44100 = false;
            result.supports48000 = false;
            continue;
        }
        std::vector<AudioStreamRangedDescription> formats(
            bytes / sizeof(AudioStreamRangedDescription));
        AudioObjectPropertyAddress formatAddress{kAudioStreamPropertyAvailablePhysicalFormats,
            kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(stream, &formatAddress, 0, nullptr,
                                       &bytes, formats.data()) != noErr) {
            result.supports44100 = false;
            result.supports48000 = false;
            continue;
        }
        for (const auto &entry : formats) {
            ++result.formats;
            if (entry.mFormat.mFormatID != kAudioFormatLinearPCM) continue;
            const double low = entry.mSampleRateRange.mMinimum;
            const double high = entry.mSampleRateRange.mMaximum;
            if (low <= 44100.0 && high >= 44100.0) streamSupports44100 = true;
            if (low <= 48000.0 && high >= 48000.0) streamSupports48000 = true;
        }
        result.supports44100 = result.supports44100 && streamSupports44100;
        result.supports48000 = result.supports48000 && streamSupports48000;
    }
    return result;
}
static void printDeviceReadOnlyProperties(AudioDeviceID id) {
    UInt32 alive = 0, size = sizeof(alive);
    AudioObjectPropertyAddress aliveAddress{kAudioDevicePropertyDeviceIsAlive,
        kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &aliveAddress, 0, nullptr, &size, &alive) == noErr)
        std::printf("DEVICE_ALIVE=%s\n", alive ? "YES" : "NO");
    else
        std::puts("DEVICE_ALIVE=UNKNOWN");

    Float64 nominal = 0; size = sizeof(nominal);
    AudioObjectPropertyAddress rateAddress{kAudioDevicePropertyNominalSampleRate,
        kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &rateAddress, 0, nullptr, &size, &nominal) == noErr)
        std::printf("NOMINAL_SAMPLE_RATE=%.0f\n", nominal);
    else
        std::puts("NOMINAL_SAMPLE_RATE=UNAVAILABLE");

    UInt32 frames = 0; size = sizeof(frames);
    AudioObjectPropertyAddress bufferAddress{kAudioDevicePropertyBufferFrameSize,
        kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &bufferAddress, 0, nullptr, &size, &frames) == noErr)
        std::printf("BUFFER_FRAMES=%u\n", frames);
    else
        std::puts("BUFFER_FRAMES=UNAVAILABLE");

    AudioValueRange range{}; size = sizeof(range);
    AudioObjectPropertyAddress rangeAddress{kAudioDevicePropertyBufferFrameSizeRange,
        kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &rangeAddress, 0, nullptr, &size, &range) == noErr)
        std::printf("BUFFER_FRAME_RANGE=%.0f..%.0f\n", range.mMinimum, range.mMaximum);
    else
        std::puts("BUFFER_FRAME_RANGE=UNAVAILABLE");
}
int main() {
    UInt32 bytes = 0;
    if (!propertySize(kAudioObjectSystemObject, kAudioHardwarePropertyDevices,
                      kAudioObjectPropertyScopeGlobal, bytes)) return 2;
    std::vector<AudioDeviceID> ids(bytes / sizeof(AudioDeviceID));
    AudioObjectPropertyAddress a{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
                                 kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr,
                                   &bytes, ids.data()) != noErr) return 2;
    unsigned matched = 0;
    for (auto id : ids) {
        char name[512]{}, uid[1024]{};
        UInt32 transport = 0;
        if (!stringProperty(id, kAudioObjectPropertyName, name, sizeof(name)) ||
            !stringProperty(id, kAudioDevicePropertyDeviceUID, uid, sizeof(uid)) ||
            !transportType(id, transport)) continue;
        const bool isUSB = transport == kAudioDeviceTransportTypeUSB;
        if (!mbox2::coreaudio::isMbox2USBDevice(isUSB, name, uid)) continue;
        ++matched;
        const unsigned inCh = channels(id, kAudioObjectPropertyScopeInput);
        const unsigned outCh = channels(id, kAudioObjectPropertyScopeOutput);
        const auto in = streams(id, kAudioObjectPropertyScopeInput);
        const auto out = streams(id, kAudioObjectPropertyScopeOutput);
        mbox2::coreaudio::CapabilitySnapshot s{true, inCh, outCh, in.count, out.count,
            in.formats, out.formats, in.supports44100, in.supports48000,
            out.supports44100, out.supports48000};
        std::printf("DEVICE=%s\nDEVICE_UID=%s\nAudioDeviceID=%u\nTRANSPORT=USB\n",
                    name, uid, id);
        printDeviceReadOnlyProperties(id);
        std::printf("INPUT_CHANNELS=%u\nOUTPUT_CHANNELS=%u\n", inCh, outCh);
        std::printf("INPUT_STREAMS=%u\nOUTPUT_STREAMS=%u\n", in.count, out.count);
        std::printf("INPUT_ACTIVE_STREAMS=%u\nOUTPUT_ACTIVE_STREAMS=%u\n", in.active, out.active);
        std::printf("INPUT_PHYSICAL_FORMATS=%u\nOUTPUT_PHYSICAL_FORMATS=%u\n",
                    in.formats, out.formats);
        std::printf("INPUT_LINEAR_PCM_44100=%s\nINPUT_LINEAR_PCM_48000=%s\n",
                    in.supports44100 ? "YES" : "NO", in.supports48000 ? "YES" : "NO");
        std::printf("OUTPUT_LINEAR_PCM_44100=%s\nOUTPUT_LINEAR_PCM_48000=%s\n",
                    out.supports44100 ? "YES" : "NO", out.supports48000 ? "YES" : "NO");
        std::printf("BACKEND_VERDICT=%s\n",
                    mbox2::coreaudio::verdictName(mbox2::coreaudio::classify(s)));
    }
    std::printf("MATCHED_DEVICES=%u\n", matched);
    if (matched == 0) std::puts("BACKEND_VERDICT=DEVICE_NOT_FOUND");
    std::puts("IOPROC_CREATED=NO");
    std::puts("IO_STARTED=NO");
    std::puts("USB_ACCESSED=NO");
    return 0;
}
