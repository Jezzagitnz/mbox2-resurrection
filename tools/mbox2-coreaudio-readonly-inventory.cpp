// Mbox 2 Core Audio inventory — read-only diagnostic
// Copyright (c) Mbox 2 Resurrection contributors.
// This program only queries Core Audio object properties. It does NOT:
// - create or start an IOProc;
// - start/stop an AudioDevice;
// - change sample rates, formats, buffer sizes, or default devices;
// - open USB interfaces or send USB requests.

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static bool GetPropertySize(AudioObjectID object,
                            AudioObjectPropertySelector selector,
                            AudioObjectPropertyScope scope,
                            UInt32 &size) {
    AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
    return AudioObjectGetPropertyDataSize(object, &address, 0, nullptr, &size) == noErr;
}

template <typename T>
static bool GetProperty(AudioObjectID object,
                        AudioObjectPropertySelector selector,
                        AudioObjectPropertyScope scope,
                        T &value) {
    AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
    UInt32 size = sizeof(T);
    return AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) == noErr
        && size >= sizeof(T);
}

static bool GetCFString(AudioObjectID object,
                        AudioObjectPropertySelector selector,
                        CFStringRef &value) {
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    UInt32 size = sizeof(value);
    value = nullptr;
    return AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) == noErr
        && value != nullptr;
}

static const char *ScopeName(AudioObjectPropertyScope scope) {
    return scope == kAudioObjectPropertyScopeInput ? "input" : "output";
}

static void PrintStringProperty(AudioObjectID object,
                                AudioObjectPropertySelector selector,
                                const char *label) {
    CFStringRef value = nullptr;
    if (!GetCFString(object, selector, value)) {
        std::printf("  %s: <unavailable>\n", label);
        return;
    }
    char buffer[1024] = {};
    bool ok = CFStringGetCString(value, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    std::printf("  %s: %s\n", label, ok ? buffer : "<conversion failed>");
    CFRelease(value);
}

static void PrintAvailableSampleRates(AudioObjectID device) {
    UInt32 size = 0;
    if (!GetPropertySize(device, kAudioDevicePropertyAvailableNominalSampleRates,
                         kAudioObjectPropertyScopeGlobal, size)) {
        std::printf("  available nominal sample rates: <unavailable>\n");
        return;
    }
    if (size == 0) {
        std::printf("  available nominal sample rates: <none reported>\n");
        return;
    }

    std::vector<AudioValueRange> ranges(size / sizeof(AudioValueRange));
    AudioObjectPropertyAddress address{kAudioDevicePropertyAvailableNominalSampleRates,
                                        kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size,
                                   ranges.data()) != noErr) {
        std::printf("  available nominal sample rates: <query failed>\n");
        return;
    }

    std::printf("  available nominal sample-rate ranges:");
    for (const auto &range : ranges) {
        std::printf(" %.0f–%.0f", range.mMinimum, range.mMaximum);
    }
    std::printf(" Hz\n");
}

static void PrintStreamConfiguration(AudioObjectID device,
                                     AudioObjectPropertyScope scope) {
    UInt32 size = 0;
    if (!GetPropertySize(device, kAudioDevicePropertyStreamConfiguration, scope, size)
        || size < offsetof(AudioBufferList, mBuffers)) {
        std::printf("  %s stream configuration: <unavailable>\n", ScopeName(scope));
        return;
    }

    std::vector<unsigned char> storage(size);
    auto *list = reinterpret_cast<AudioBufferList *>(storage.data());
    AudioObjectPropertyAddress address{kAudioDevicePropertyStreamConfiguration,
                                        scope, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, list) != noErr) {
        std::printf("  %s stream configuration: <query failed>\n", ScopeName(scope));
        return;
    }

    UInt32 channels = 0;
    for (UInt32 i = 0; i < list->mNumberBuffers; ++i) {
        channels += list->mBuffers[i].mNumberChannels;
    }
    std::printf("  %s stream configuration: %u buffers, %u total channels\n",
                ScopeName(scope), list->mNumberBuffers, channels);
    for (UInt32 i = 0; i < list->mNumberBuffers; ++i) {
        std::printf("    buffer %u: %u channels\n", i, list->mBuffers[i].mNumberChannels);
    }
}

static void PrintASBD(AudioStreamID stream,
                      AudioObjectPropertySelector selector,
                      const char *label) {
    AudioStreamBasicDescription format{};
    if (!GetProperty(stream, selector, kAudioObjectPropertyScopeGlobal, format)) {
        std::printf("      %s: <unavailable>\n", label);
        return;
    }
    std::printf("      %s: %.0f Hz, %u ch, %u bits, format 0x%08x, bytes/packet %u\n",
                label, format.mSampleRate, format.mChannelsPerFrame,
                format.mBitsPerChannel, (unsigned)format.mFormatID,
                format.mBytesPerPacket);
}

static void PrintAvailableFormats(AudioStreamID stream,
                                    AudioObjectPropertySelector selector,
                                    const char *label) {
    UInt32 size = 0;
    if (!GetPropertySize(stream, selector, kAudioObjectPropertyScopeGlobal, size)) {
        std::printf("      %s: <unavailable>\\n", label);
        return;
    }
    if (size == 0) {
        std::printf("      %s: <none reported>\\n", label);
        return;
    }
    if (size % sizeof(AudioStreamRangedDescription) != 0) {
        std::printf("      %s: <unexpected property size %u>\\n", label, size);
        return;
    }

    std::vector<AudioStreamRangedDescription> formats(
        size / sizeof(AudioStreamRangedDescription));
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(stream, &address, 0, nullptr, &size,
                                   formats.data()) != noErr) {
        std::printf("      %s: <query failed>\\n", label);
        return;
    }

    std::printf("      %s: %zu format(s)\\n", label, formats.size());
    for (const auto &entry : formats) {
        const auto &format = entry.mFormat;
        std::printf("        %.0f–%.0f Hz, %u ch, %u bits, format 0x%08x, "
                    "bytes/frame %u, flags 0x%08x\\n",
                    entry.mSampleRateRange.mMinimum,
                    entry.mSampleRateRange.mMaximum,
                    format.mChannelsPerFrame, format.mBitsPerChannel,
                    (unsigned)format.mFormatID, format.mBytesPerFrame,
                    (unsigned)format.mFormatFlags);
    }
}

static void PrintStreams(AudioObjectID device, AudioObjectPropertyScope scope) {
    UInt32 size = 0;
    if (!GetPropertySize(device, kAudioDevicePropertyStreams, scope, size)) {
        std::printf("  %s streams: <unavailable>\n", ScopeName(scope));
        return;
    }
    if (size == 0) {
        std::printf("  %s streams: 0\n", ScopeName(scope));
        return;
    }

    std::vector<AudioStreamID> streams(size / sizeof(AudioStreamID));
    AudioObjectPropertyAddress address{kAudioDevicePropertyStreams,
                                        scope, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size,
                                   streams.data()) != noErr) {
        std::printf("  %s streams: <query failed>\n", ScopeName(scope));
        return;
    }

    const size_t count = size / sizeof(AudioStreamID);
    std::printf("  %s streams: %zu\n", ScopeName(scope), count);
    for (size_t i = 0; i < count; ++i) {
        UInt32 active = 0;
        const bool hasActive = GetProperty(streams[i], kAudioStreamPropertyIsActive,
                                           kAudioObjectPropertyScopeGlobal, active);
        std::printf("    stream %zu (object %u), active: %s\n", i,
                    streams[i], hasActive ? (active ? "yes" : "no") : "unknown");
        PrintASBD(streams[i], kAudioStreamPropertyPhysicalFormat, "current physical");
        PrintASBD(streams[i], kAudioStreamPropertyVirtualFormat, "current virtual");
        PrintAvailableFormats(streams[i], kAudioStreamPropertyAvailablePhysicalFormats,
                              "available physical formats");
        PrintAvailableFormats(streams[i], kAudioStreamPropertyAvailableVirtualFormats,
                              "available virtual formats");
    }
}

static bool IsMboxName(const char *name) {
    return std::strstr(name, "Mbox") != nullptr ||
           std::strstr(name, "Digidesign") != nullptr ||
           std::strstr(name, "Avid") != nullptr;
}

int main() {
    UInt32 size = 0;
    if (!GetPropertySize(kAudioObjectSystemObject, kAudioHardwarePropertyDevices,
                         kAudioObjectPropertyScopeGlobal, size)) {
        std::fprintf(stderr, "Could not query Core Audio device list.\n");
        return 1;
    }

    std::vector<AudioDeviceID> devices(size / sizeof(AudioDeviceID));
    AudioObjectPropertyAddress address{kAudioHardwarePropertyDevices,
                                        kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr,
                                   &size, devices.data()) != noErr) {
        std::fprintf(stderr, "Could not read Core Audio device list.\n");
        return 1;
    }

    const size_t count = size / sizeof(AudioDeviceID);
    std::printf("Core Audio read-only inventory — %zu devices found\n", count);
    std::printf("No IOProc is created or started; no device settings are changed.\n");

    for (size_t i = 0; i < count; ++i) {
        char name[1024] = {};
        CFStringRef cfName = nullptr;
        if (GetCFString(devices[i], kAudioObjectPropertyName, cfName)) {
            CFStringGetCString(cfName, name, sizeof(name), kCFStringEncodingUTF8);
            CFRelease(cfName);
        } else {
            std::strncpy(name, "<unnamed>", sizeof(name) - 1);
        }

        if (!IsMboxName(name)) continue;

        std::printf("\nMBOX-LIKE DEVICE: %s (AudioDeviceID %u)\n", name, devices[i]);
        PrintStringProperty(devices[i], kAudioDevicePropertyDeviceUID, "UID");

        UInt32 transport = 0;
        if (GetProperty(devices[i], kAudioDevicePropertyTransportType,
                        kAudioObjectPropertyScopeGlobal, transport)) {
            std::printf("  transport type: 0x%08x\n", (unsigned)transport);
        } else {
            std::printf("  transport type: <unavailable>\n");
        }

        Float64 nominalRate = 0;
        if (GetProperty(devices[i], kAudioDevicePropertyNominalSampleRate,
                        kAudioObjectPropertyScopeGlobal, nominalRate)) {
            std::printf("  nominal sample rate: %.0f Hz\n", nominalRate);
        } else {
            std::printf("  nominal sample rate: <unavailable>\n");
        }

        PrintAvailableSampleRates(devices[i]);
        PrintStreamConfiguration(devices[i], kAudioObjectPropertyScopeInput);
        PrintStreamConfiguration(devices[i], kAudioObjectPropertyScopeOutput);
        PrintStreams(devices[i], kAudioObjectPropertyScopeInput);
        PrintStreams(devices[i], kAudioObjectPropertyScopeOutput);

        UInt32 hogPID = 0;
        if (GetProperty(devices[i], kAudioDevicePropertyHogMode,
                        kAudioObjectPropertyScopeGlobal, hogPID)) {
            std::printf("  Core Audio hog-mode PID: %d\n", (int32_t)hogPID);
        }
    }

    return 0;
}
