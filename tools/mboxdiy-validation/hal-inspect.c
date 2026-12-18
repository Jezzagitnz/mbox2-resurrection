/*
 * mboxdiy-hal-inspect — read-only Core Audio inspection of the MboxDIY HAL device.
 * This program queries Core Audio properties only; it does not start audio I/O.
 * Copyright (c) 2026 Mbox 2 Resurrection contributors. GPL-3.0-only.
 */
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>

static int get_property(AudioObjectID object, AudioObjectPropertySelector selector,
                        AudioObjectPropertyScope scope, void *data, UInt32 *size)
{
    AudioObjectPropertyAddress address = {
        selector, scope, kAudioObjectPropertyElementMain
    };
    return AudioObjectGetPropertyData(object, &address, 0, NULL, size, data) == noErr;
}

static AudioObjectID find_device(void)
{
    CFStringRef uid = CFSTR("MboxDIY_Device_UID");
    AudioObjectID device = kAudioObjectUnknown;
    AudioValueTranslation translation = { &uid, sizeof(uid), &device, sizeof(device) };
    AudioObjectPropertyAddress address = {
        kAudioHardwarePropertyDeviceForUID,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 size = sizeof(translation);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, NULL,
                                   &size, &translation) != noErr)
        return kAudioObjectUnknown;
    return device;
}

static void inspect_scope(AudioObjectID device, AudioObjectPropertyScope scope,
                          const char *label, UInt32 *totalChannels)
{
    AudioObjectPropertyAddress address = {
        kAudioDevicePropertyStreams, scope, kAudioObjectPropertyElementMain
    };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(device, &address, 0, NULL, &size) != noErr) {
        printf("%s streams: property unavailable\n", label);
        return;
    }
    UInt32 count = size / sizeof(AudioStreamID);
    AudioStreamID *streams = count ? calloc(count, sizeof(*streams)) : NULL;
    if (count && AudioObjectGetPropertyData(device, &address, 0, NULL,
                                            &size, streams) != noErr) {
        printf("%s streams: query failed\n", label);
        free(streams);
        return;
    }
    printf("%s streams: %u\n", label, count);
    for (UInt32 i = 0; i < count; i++) {
        AudioStreamBasicDescription format = {0};
        UInt32 formatSize = sizeof(format);
        if (get_property(streams[i], kAudioStreamPropertyPhysicalFormat,
                         kAudioObjectPropertyScopeGlobal, &format, &formatSize)) {
            printf("  stream %u: %.0f Hz, %u channels, format 0x%08x, flags 0x%08x\n",
                   streams[i], format.mSampleRate, format.mChannelsPerFrame,
                   (unsigned)format.mFormatID, (unsigned)format.mFormatFlags);
            *totalChannels += format.mChannelsPerFrame;
        } else {
            printf("  stream %u: physical format unavailable\n", streams[i]);
        }
    }
    free(streams);
}

int main(void)
{
    AudioObjectID device = find_device();
    if (device == kAudioObjectUnknown) {
        puts("MboxDIY HAL device not found. This is an inspection-only result.");
        return 2;
    }

    printf("MboxDIY HAL device ID: %u\n", device);
    UInt32 alive = 0, size = sizeof(alive);
    if (get_property(device, kAudioDevicePropertyDeviceIsAlive,
                     kAudioObjectPropertyScopeGlobal, &alive, &size))
        printf("Alive: %s\n", alive ? "yes" : "no");
    else
        puts("Alive: property unavailable");

    Float64 rate = 0;
    size = sizeof(rate);
    if (get_property(device, kAudioDevicePropertyNominalSampleRate,
                     kAudioObjectPropertyScopeGlobal, &rate, &size))
        printf("Nominal rate: %.0f Hz\n", rate);

    UInt32 inputChannels = 0, outputChannels = 0;
    inspect_scope(device, kAudioDevicePropertyScopeInput, "Input", &inputChannels);
    inspect_scope(device, kAudioDevicePropertyScopeOutput, "Output", &outputChannels);
    printf("Advertised channels: %u input / %u output\n",
           inputChannels, outputChannels);

    if (inputChannels != 2 || outputChannels != 2 || rate != 48000.0) {
        puts("RESULT: advertised topology/rate differs from MboxDIY README claim.");
        return 1;
    }
    puts("RESULT: Core Audio advertises stereo input + stereo output at 48 kHz.");
    puts("NOTE: property inspection does not prove that audio data is flowing.");
    return 0;
}
