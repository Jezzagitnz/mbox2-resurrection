// Read-only Core Audio backend gate for the standard Digidesign Mbox 2.
// No IOProc creation/start, no device setting changes, no USB access.
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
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
struct StreamInfo { unsigned count{0}; unsigned formats{0}; };
static StreamInfo streams(AudioDeviceID id, AudioObjectPropertyScope scope) {
    StreamInfo result; UInt32 n = 0;
    if (!propertySize(id, kAudioDevicePropertyStreams, scope, n) || n == 0) return result;
    std::vector<AudioStreamID> ids(n / sizeof(AudioStreamID));
    AudioObjectPropertyAddress a{kAudioDevicePropertyStreams, scope,
                                 kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &n, ids.data()) != noErr) return result;
    result.count = static_cast<unsigned>(n / sizeof(AudioStreamID));
    for (auto stream : ids) {
        UInt32 bytes = 0;
        if (propertySize(stream, kAudioStreamPropertyAvailablePhysicalFormats,
                         kAudioObjectPropertyScopeGlobal, bytes))
            result.formats += static_cast<unsigned>(bytes / sizeof(AudioStreamRangedDescription));
    }
    return result;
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
                                               in.formats, out.formats};
        std::printf("DEVICE=%s\nDEVICE_UID=%s\nAudioDeviceID=%u\nTRANSPORT=USB\n",
                    name, uid, id);
        std::printf("INPUT_CHANNELS=%u\nOUTPUT_CHANNELS=%u\n", inCh, outCh);
        std::printf("INPUT_STREAMS=%u\nOUTPUT_STREAMS=%u\n", in.count, out.count);
        std::printf("INPUT_PHYSICAL_FORMATS=%u\nOUTPUT_PHYSICAL_FORMATS=%u\n",
                    in.formats, out.formats);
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
