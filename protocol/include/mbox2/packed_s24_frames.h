#pragma once

#include <stdint.h>

#define MBOX2_PACKED_S24_BYTES_PER_SAMPLE 3
#define MBOX2_PACKED_S24_CHANNELS_PER_STEREO_FRAME 2
#define MBOX2_PACKED_S24_CHANNELS_PER_QUAD_FRAME 4
#define MBOX2_PACKED_S24_STEREO_FRAME_BYTES 6
#define MBOX2_PACKED_S24_QUAD_FRAME_BYTES 12

typedef struct Mbox2PackedS24StereoFrame {
    uint8_t bytes[MBOX2_PACKED_S24_STEREO_FRAME_BYTES];
} Mbox2PackedS24StereoFrame;

/* Interface 4 analogue pair first, interface 5 S/PDIF pair second. */
typedef struct Mbox2PackedS24QuadFrame {
    uint8_t bytes[MBOX2_PACKED_S24_QUAD_FRAME_BYTES];
} Mbox2PackedS24QuadFrame;
