/*
 * mboxdiy-hal-play-tone — explicit, short Core Audio output-path check.
 * This program emits a 440 Hz sine at about -26 dBFS for two seconds.
 * It does not communicate with USB directly or change device configuration.
 * Copyright (c) 2026 Mbox 2 Resurrection contributors. GPL-3.0-only.
 */
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdio.h>
#include <unistd.h>

static double phase = 0.0;
static const double step = 2.0 * 3.14159265358979323846 * 440.0 / 48000.0;
static const float amplitude = 0.05f;

static OSStatus render(AudioObjectID device, const AudioTimeStamp *now,
                      const AudioBufferList *input, const AudioTimeStamp *inputTime,
                      AudioBufferList *output, const AudioTimeStamp *outputTime,
                      void *context)
{
    (void)device; (void)now; (void)input; (void)inputTime;
    (void)outputTime; (void)context;
    if (!output) return noErr;
    for (UInt32 b = 0; b < output->mNumberBuffers; b++) {
        AudioBuffer *buffer = &output->mBuffers[b];
        if (!buffer->mData || buffer->mNumberChannels == 0) continue;
        UInt32 channels = buffer->mNumberChannels;
        UInt32 frames = buffer->mDataByteSize / (sizeof(float) * channels);
        float *samples = (float *)buffer->mData;
        for (UInt32 frame = 0; frame < frames; frame++) {
            float sample = amplitude * (float)sin(phase);
            phase += step;
            if (phase >= 2.0 * 3.14159265358979323846)
                phase -= 2.0 * 3.14159265358979323846;
            for (UInt32 channel = 0; channel < channels; channel++)
                samples[frame * channels + channel] = sample;
        }
    }
    return noErr;
}

int main(void)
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
                                   &size, &translation) != noErr ||
        device == kAudioObjectUnknown) {
        puts("MboxDIY HAL device not found.");
        return 2;
    }

    puts("This will output a quiet 440 Hz tone for two seconds.");
    puts("Check that the Mbox is selected as the output and keep headphone/speaker volume low.");
    AudioDeviceIOProcID proc = NULL;
    OSStatus status = AudioDeviceCreateIOProcID(device, render, NULL, &proc);
    if (status != noErr) {
        printf("AudioDeviceCreateIOProcID failed: 0x%08x\n", (unsigned)status);
        return 1;
    }
    status = AudioDeviceStart(device, proc);
    if (status != noErr) {
        printf("AudioDeviceStart failed: 0x%08x\n", (unsigned)status);
        AudioDeviceDestroyIOProcID(device, proc);
        return 1;
    }
    sleep(2);
    AudioDeviceStop(device, proc);
    AudioDeviceDestroyIOProcID(device, proc);
    puts("Output test completed. Hearing the tone confirms the HAL playback path.");
    return 0;
}
