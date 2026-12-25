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
    if (scope == kAudioObjectPropertyScopeInput) return "input";
    if (scope == kAudioObjectPropertyScopeOutput) return "output";
    return "global";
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

    if (size % sizeof(AudioValueRange) != 0) {
        std::printf("  available nominal sample rates: <unexpected property size %u>\n", size);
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

    const size_t headerSize = offsetof(AudioBufferList, mBuffers);
    const size_t bufferSize = sizeof(AudioBuffer);
    if (size < headerSize ||
        list->mNumberBuffers > (size - headerSize) / bufferSize) {
        std::printf("  %s stream configuration: <invalid buffer-list size %u>\n",
                    ScopeName(scope), size);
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
        std::printf("      %s: <unavailable>\n", label);
        return;
    }
    if (size == 0) {
        std::printf("      %s: <none reported>\n", label);
        return;
    }
    if (size % sizeof(AudioStreamRangedDescription) != 0) {
        std::printf("      %s: <unexpected property size %u>\n", label, size);
        return;
    }

    std::vector<AudioStreamRangedDescription> formats(
        size / sizeof(AudioStreamRangedDescription));
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(stream, &address, 0, nullptr, &size,
                                   formats.data()) != noErr) {
        std::printf("      %s: <query failed>\n", label);
        return;
    }

    std::printf("      %s: %zu format(s)\n", label, formats.size());
    for (const auto &entry : formats) {
        const auto &format = entry.mFormat;
        std::printf("        %.0f–%.0f Hz, %u ch, %u bits, format 0x%08x, "
                    "bytes/frame %u, flags 0x%08x\n",
                    entry.mSampleRateRange.mMinimum,
                    entry.mSampleRateRange.mMaximum,
                    format.mChannelsPerFrame, format.mBitsPerChannel,
                    (unsigned)format.mFormatID, format.mBytesPerFrame,
                    (unsigned)format.mFormatFlags);
    }
}

static void PrintStreamIdentity(AudioStreamID stream);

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

    if (size % sizeof(AudioStreamID) != 0) {
        std::printf("  %s streams: <unexpected property size %u>\n", ScopeName(scope), size);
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
        PrintStreamIdentity(streams[i]);
        PrintASBD(streams[i], kAudioStreamPropertyPhysicalFormat, "current physical");
        PrintASBD(streams[i], kAudioStreamPropertyVirtualFormat, "current virtual");
        PrintAvailableFormats(streams[i], kAudioStreamPropertyAvailablePhysicalFormats,
                              "available physical formats");
        PrintAvailableFormats(streams[i], kAudioStreamPropertyAvailableVirtualFormats,
                              "available virtual formats");
    }
}

static void PrintOwnedStreamObjects(AudioObjectID device,
                                      AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress address{kAudioObjectPropertyOwnedObjects,
                                        scope, kAudioObjectPropertyElementMain};
    AudioClassID streamClass = kAudioStreamClassID;
    UInt32 size = 0;
    OSStatus status = AudioObjectGetPropertyDataSize(
        device, &address, sizeof(streamClass), &streamClass, &size);
    std::printf("  %s owned stream objects: ", ScopeName(scope));
    if (status != noErr) {
        std::printf("<error 0x%08x>\n", (unsigned)status);
        return;
    }
    if (size == 0) {
        std::printf("0\n");
        return;
    }
    if (size % sizeof(AudioObjectID) != 0) {
        std::printf("<unexpected byte count %u>\n", size);
        return;
    }

    std::vector<AudioObjectID> objects(size / sizeof(AudioObjectID));
    status = AudioObjectGetPropertyData(
        device, &address, sizeof(streamClass), &streamClass, &size,
        objects.data());
    if (status != noErr) {
        std::printf("<read error 0x%08x>\n", (unsigned)status);
        return;
    }
    std::printf("%zu\n", size / sizeof(AudioObjectID));
    for (const auto object : objects) {
        std::printf("    object %u\n", object);
    }
}

static void PrintStreamIdentity(AudioStreamID stream) {
    AudioClassID classID = 0;
    AudioObjectID owner = 0;
    UInt32 direction = 0;
    UInt32 terminalType = 0;
    UInt32 startingChannel = 0;

    if (GetProperty(stream, kAudioObjectPropertyClass,
                    kAudioObjectPropertyScopeGlobal, classID)) {
        std::printf("      class: 0x%08x\n", (unsigned)classID);
    } else {
        std::printf("      class: <unavailable>\n");
    }
    if (GetProperty(stream, kAudioObjectPropertyOwner,
                    kAudioObjectPropertyScopeGlobal, owner)) {
        std::printf("      owner device: %u\n", owner);
    } else {
        std::printf("      owner device: <unavailable>\n");
    }
    if (GetProperty(stream, kAudioStreamPropertyDirection,
                    kAudioObjectPropertyScopeGlobal, direction)) {
        std::printf("      direction: %s (raw %u)\n",
                    direction == 1 ? "input" : direction == 0 ? "output" : "other",
                    direction);
    } else {
        std::printf("      direction: <unavailable>\n");
    }
    if (GetProperty(stream, kAudioStreamPropertyTerminalType,
                    kAudioObjectPropertyScopeGlobal, terminalType)) {
        std::printf("      terminal type: 0x%08x\n", (unsigned)terminalType);
    } else {
        std::printf("      terminal type: <unavailable>\n");
    }
    if (GetProperty(stream, kAudioStreamPropertyStartingChannel,
                    kAudioObjectPropertyScopeGlobal, startingChannel)) {
        std::printf("      starting channel: %u\n", startingChannel);
    } else {
        std::printf("      starting channel: <unavailable>\n");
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

    if (size % sizeof(AudioDeviceID) != 0) {
        std::fprintf(stderr, "Unexpected Core Audio device-list size: %u bytes.\\n", size);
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

        const bool isDIY = std::strstr(name, "DIY") != nullptr;
        const bool isDigidesign = std::strstr(name, "Digidesign") != nullptr;
        const char *deviceKind = isDIY ? "MBOXDIY VIRTUAL CONTROL DEVICE"
                                      : isDigidesign ? "PHYSICAL DIGIDESIGN DEVICE"
                                                     : "MBOX-LIKE DEVICE";
        std::printf("\n%s: %s (AudioDeviceID %u)\n",
                    deviceKind, name, devices[i]);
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

        PrintStringProperty(devices[i], kAudioDevicePropertyModelUID, "model UID");

        UInt32 alive = 0;
        if (GetProperty(devices[i], kAudioDevicePropertyDeviceIsAlive,
                        kAudioObjectPropertyScopeGlobal, alive)) {
            std::printf("  device alive: %s\n", alive ? "yes" : "no");
        } else {
            std::printf("  device alive: <unavailable>\n");
        }

        UInt32 running = 0;
        if (GetProperty(devices[i], kAudioDevicePropertyDeviceIsRunning,
                        kAudioObjectPropertyScopeGlobal, running)) {
            std::printf("  running somewhere: %s\n", running ? "yes" : "no");
        } else {
            std::printf("  running somewhere: <unavailable>\n");
        }

        PrintAvailableSampleRates(devices[i]);
        PrintOwnedStreamObjects(devices[i], kAudioObjectPropertyScopeGlobal);
        PrintOwnedStreamObjects(devices[i], kAudioObjectPropertyScopeInput);
        PrintOwnedStreamObjects(devices[i], kAudioObjectPropertyScopeOutput);
        PrintStreamConfiguration(devices[i], kAudioObjectPropertyScopeInput);
        PrintStreamConfiguration(devices[i], kAudioObjectPropertyScopeOutput);
        PrintStreams(devices[i], kAudioObjectPropertyScopeGlobal);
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
