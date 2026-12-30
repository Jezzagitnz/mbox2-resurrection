#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>

#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define SERVICE_NAME "org.mbox2resurrection.MachMemoryEntryPrototype"
#define EXPECTED_GENERATION UINT64_C(0x20261226)
#define EXPECTED_PLAYBACK_SAMPLE_TIME UINT64_C(1234)
#define EXPECTED_CAPTURE_CAPACITY UINT32_C(256)
#define EXPECTED_PLAYBACK_CAPACITY UINT32_C(256)
#define ALIGN_UP_64(value) (((value) + UINT32_C(63)) & ~UINT32_C(63))
#define CAPTURE_OFFSET ALIGN_UP_64((uint32_t)sizeof(Mbox2TransportRegion))
#define CAPTURE_BYTES (EXPECTED_CAPTURE_CAPACITY * (uint32_t)sizeof(Mbox2CaptureFrame))
#define PLAYBACK_OFFSET ALIGN_UP_64(CAPTURE_OFFSET + CAPTURE_BYTES)
#define PLAYBACK_BYTES (EXPECTED_PLAYBACK_CAPACITY * (uint32_t)sizeof(Mbox2PlaybackSlot))
#define EXPECTED_REGION_BYTES UINT32_C(12288)

static bool range_is_valid(uint32_t offset, uint64_t length, uint32_t region_bytes) {
    return offset <= region_bytes && length <= (uint64_t)region_bytes - offset;
}

static void send_reply(xpc_connection_t peer, xpc_object_t event,
                       bool ok, kern_return_t map_result,
                       int64_t playback_result, int64_t capture_result,
                       uint64_t generation) {
    xpc_object_t reply = xpc_dictionary_create_reply(event);
    if (!reply) {
        fprintf(stderr, "XPC_SERVICE: request had no reply channel\n");
        return;
    }
    xpc_dictionary_set_bool(reply, "ok", ok);
    xpc_dictionary_set_int64(reply, "map-result", (int64_t)map_result);
    xpc_dictionary_set_int64(reply, "playback-result", playback_result);
    xpc_dictionary_set_int64(reply, "capture-result", capture_result);
    xpc_dictionary_set_uint64(reply, "generation", generation);
    xpc_connection_send_message(peer, reply);
    xpc_release(reply);
}

static void handle_peer(xpc_connection_t peer) {
    fprintf(stderr, "XPC_SERVICE: accepted peer connection\n");
    fflush(stderr);

    xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR) {
            char *description = xpc_copy_description(event);
            fprintf(stderr, "XPC_SERVICE: peer error: %s\n",
                    description ? description : "(unknown)");
            free(description);
            fflush(stderr);
            return;
        }
        if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) return;

        fprintf(stderr, "XPC_SERVICE: received ABI-v2 transport request\n");
        fflush(stderr);

        const uint64_t bytes = xpc_dictionary_get_uint64(event, "region-bytes");
        const uint64_t generation = xpc_dictionary_get_uint64(event, "generation");
        const mach_port_t entry =
            xpc_dictionary_copy_mach_send(event, "memory-entry");

        if (bytes != EXPECTED_REGION_BYTES ||
            generation != EXPECTED_GENERATION ||
            !MACH_PORT_VALID(entry)) {
            if (MACH_PORT_VALID(entry))
                (void)mach_port_deallocate(mach_task_self(), entry);
            send_reply(peer, event, false, KERN_INVALID_ARGUMENT, -1, -1, generation);
            return;
        }

        mach_vm_address_t mapped = 0;
        const kern_return_t map_result = mach_vm_map(
            mach_task_self(), &mapped, (mach_vm_size_t)bytes, 0,
            VM_FLAGS_ANYWHERE, entry, 0, FALSE,
            VM_PROT_READ | VM_PROT_WRITE,
            VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE);

        bool ok = map_result == KERN_SUCCESS;
        int64_t playback_result = -1;
        int64_t capture_result = -1;
        if (ok) {
            Mbox2TransportRegion *region =
                (Mbox2TransportRegion *)(uintptr_t)mapped;

            const bool header_valid =
                region->magic == MBOX2_TRANSPORT_MAGIC &&
                region->abi_version == MBOX2_TRANSPORT_ABI_VERSION &&
                region->header_bytes == sizeof(Mbox2TransportRegion) &&
                region->region_bytes == bytes &&
                Mbox2AtomicLoadAcquire(&region->generation) == generation &&
                region->sample_rate == 48000 &&
                region->active_capture_channels == 4 &&
                region->active_playback_channels == 2 &&
                region->capture_capacity_frames == EXPECTED_CAPTURE_CAPACITY &&
                region->playback_capacity_frames == EXPECTED_PLAYBACK_CAPACITY &&
                region->capture_ring_offset == CAPTURE_OFFSET &&
                region->playback_ring_offset == PLAYBACK_OFFSET &&
                (region->capture_ring_offset % 64) == 0 &&
                (region->playback_ring_offset % 64) == 0 &&
                range_is_valid(region->capture_ring_offset, CAPTURE_BYTES, region->region_bytes) &&
                range_is_valid(region->playback_ring_offset, PLAYBACK_BYTES, region->region_bytes) &&
                region->capture_ring_offset + CAPTURE_BYTES <= region->playback_ring_offset;

            if (!header_valid) {
                ok = false;
            } else {
                const Mbox2PlaybackSlot *playback_slots =
                    (const Mbox2PlaybackSlot *)((const uint8_t *)region +
                                                region->playback_ring_offset);
                Mbox2PlaybackFrame playback_frame = {0};
                playback_result = Mbox2PlaybackRingRead(
                    region, playback_slots, EXPECTED_PLAYBACK_SAMPLE_TIME,
                    generation, &playback_frame);

                const bool playback_valid =
                    playback_result == MBOX2_PLAYBACK_RING_OK &&
                    playback_frame.sample_time == EXPECTED_PLAYBACK_SAMPLE_TIME &&
                    playback_frame.samples[0] == 0.25f &&
                    playback_frame.samples[1] == -0.5f;

                Mbox2CaptureFrame capture_frame = {
                    .samples = {0.125f, -0.25f, 0.5f, -0.75f}
                };
                Mbox2CaptureFrame *capture_slots =
                    (Mbox2CaptureFrame *)((uint8_t *)region +
                                          region->capture_ring_offset);
                capture_result = Mbox2CaptureRingPush(
                    region, capture_slots, &capture_frame, generation);

                ok = playback_valid && capture_result == MBOX2_CAPTURE_RING_OK;
            }

            (void)mach_vm_deallocate(mach_task_self(), mapped, (mach_vm_size_t)bytes);
        }
        (void)mach_port_deallocate(mach_task_self(), entry);

        send_reply(peer, event, ok, map_result, playback_result,
                   capture_result, generation);
        fprintf(stderr,
                "XPC_SERVICE: ABI-v2 validation %s (map=%d playback=%lld capture=%lld)\n",
                ok ? "passed" : "failed", map_result,
                (long long)playback_result, (long long)capture_result);
        fflush(stderr);
    });
    xpc_connection_resume(peer);
}

int main(void) {
    xpc_connection_t listener = xpc_connection_create_mach_service(
        SERVICE_NAME, dispatch_get_main_queue(),
        XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "XPC_SERVICE: could not create Mach-service listener\n");
        return 1;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_CONNECTION)
            handle_peer((xpc_connection_t)event);
    });
    xpc_connection_resume(listener);
    fprintf(stderr, "XPC_SERVICE: listener registered for %s\n", SERVICE_NAME);
    fflush(stderr);
    dispatch_main();
    return 0;
}
