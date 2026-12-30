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
#include <string.h>

#define SERVICE_NAME "org.mbox2resurrection.MachMemoryEntryPrototype"
#define GENERATION UINT64_C(0x20261226)
#define PLAYBACK_SAMPLE_TIME UINT64_C(1234)
#define CAPTURE_CAPACITY UINT32_C(256)
#define PLAYBACK_CAPACITY UINT32_C(256)
#define ALIGN_UP_64(value) (((value) + UINT32_C(63)) & ~UINT32_C(63))
#define CAPTURE_OFFSET ALIGN_UP_64((uint32_t)sizeof(Mbox2TransportRegion))
#define CAPTURE_BYTES (CAPTURE_CAPACITY * (uint32_t)sizeof(Mbox2CaptureFrame))
#define PLAYBACK_OFFSET ALIGN_UP_64(CAPTURE_OFFSET + CAPTURE_BYTES)
#define PLAYBACK_BYTES (PLAYBACK_CAPACITY * (uint32_t)sizeof(Mbox2PlaybackSlot))
#define REGION_BYTES UINT32_C(12288)

static dispatch_semaphore_t reply_semaphore;
static bool reply_received;
static bool reply_ok;
static bool reply_error;
static int64_t reply_map_result;
static int64_t reply_playback_result;
static int64_t reply_capture_result;
static uint64_t reply_generation;

static void handle_reply(xpc_object_t event) {
    if (xpc_get_type(event) == XPC_TYPE_ERROR) {
        reply_error = true;
        dispatch_semaphore_signal(reply_semaphore);
        return;
    }
    if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
        reply_error = true;
        dispatch_semaphore_signal(reply_semaphore);
        return;
    }
    reply_received = true;
    reply_ok = xpc_dictionary_get_bool(event, "ok");
    reply_map_result = xpc_dictionary_get_int64(event, "map-result");
    reply_playback_result = xpc_dictionary_get_int64(event, "playback-result");
    reply_capture_result = xpc_dictionary_get_int64(event, "capture-result");
    reply_generation = xpc_dictionary_get_uint64(event, "generation");
    dispatch_semaphore_signal(reply_semaphore);
}

int main(void) {
    mach_vm_address_t address = 0;
    kern_return_t kr = mach_vm_allocate(
        mach_task_self(), &address, REGION_BYTES, VM_FLAGS_ANYWHERE);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "mach_vm_allocate: %d\n", kr);
        return 2;
    }

    memset((void *)(uintptr_t)address, 0, REGION_BYTES);
    Mbox2TransportRegion *region = (Mbox2TransportRegion *)(uintptr_t)address;
    region->magic = MBOX2_TRANSPORT_MAGIC;
    region->abi_version = MBOX2_TRANSPORT_ABI_VERSION;
    region->header_bytes = (uint16_t)sizeof(Mbox2TransportRegion);
    region->region_bytes = REGION_BYTES;
    Mbox2AtomicStoreRelease(&region->generation, GENERATION);
    region->sample_rate = 48000;
    region->active_capture_channels = 4;
    region->active_playback_channels = 2;
    region->capture_capacity_frames = CAPTURE_CAPACITY;
    region->playback_capacity_frames = PLAYBACK_CAPACITY;
    region->capture_ring_offset = CAPTURE_OFFSET;
    region->playback_ring_offset = PLAYBACK_OFFSET;

    Mbox2CaptureFrame *capture_slots =
        (Mbox2CaptureFrame *)((uint8_t *)region + CAPTURE_OFFSET);
    Mbox2PlaybackSlot *playback_slots =
        (Mbox2PlaybackSlot *)((uint8_t *)region + PLAYBACK_OFFSET);

    Mbox2PlaybackFrame playback_frame = {
        .sample_time = PLAYBACK_SAMPLE_TIME,
        .samples = {0.25f, -0.5f}
    };
    const Mbox2PlaybackRingResult playback_write = Mbox2PlaybackRingWrite(
        region, playback_slots, &playback_frame, GENERATION);
    if (playback_write != MBOX2_PLAYBACK_RING_OK) {
        fprintf(stderr, "Initial playback-ring write failed: %d\n", playback_write);
        mach_vm_deallocate(mach_task_self(), address, REGION_BYTES);
        return 3;
    }

    memory_object_size_t entry_size = REGION_BYTES;
    mach_port_t memory_entry = MACH_PORT_NULL;
    kr = mach_make_memory_entry_64(
        mach_task_self(), &entry_size, (memory_object_offset_t)address,
        VM_PROT_READ | VM_PROT_WRITE, &memory_entry, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "mach_make_memory_entry_64: %d\n", kr);
        mach_vm_deallocate(mach_task_self(), address, REGION_BYTES);
        return 4;
    }

    reply_semaphore = dispatch_semaphore_create(0);
    xpc_connection_t connection = xpc_connection_create_mach_service(
        SERVICE_NAME, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), 0);
    if (!connection) {
        fprintf(stderr, "xpc_connection_create_mach_service failed\n");
        mach_port_deallocate(mach_task_self(), memory_entry);
        mach_vm_deallocate(mach_task_self(), address, REGION_BYTES);
        return 5;
    }
    xpc_connection_set_event_handler(connection, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR) {
            char *description = xpc_copy_description(event);
            if (description) {
                fprintf(stderr, "XPC connection error: %s\n", description);
                free(description);
            }
        }
    });
    xpc_connection_resume(connection);

    xpc_object_t message = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(message, "region-bytes", REGION_BYTES);
    xpc_dictionary_set_uint64(message, "generation", GENERATION);
    xpc_dictionary_set_mach_send(message, "memory-entry", memory_entry);
    xpc_connection_send_message_with_reply(
        connection, message,
        dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0),
        ^(xpc_object_t reply) { handle_reply(reply); });
    xpc_release(message);

    const long wait_result = dispatch_semaphore_wait(
        reply_semaphore,
        dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));

    Mbox2CaptureFrame captured = {0};
    const Mbox2CaptureRingResult capture_read = Mbox2CaptureRingPop(
        region, capture_slots, &captured, GENERATION);
    const bool capture_visible =
        capture_read == MBOX2_CAPTURE_RING_OK &&
        captured.samples[0] == 0.125f &&
        captured.samples[1] == -0.25f &&
        captured.samples[2] == 0.5f &&
        captured.samples[3] == -0.75f;

    const bool passed = wait_result == 0 && reply_received && reply_ok &&
        reply_map_result == KERN_SUCCESS &&
        reply_playback_result == MBOX2_PLAYBACK_RING_OK &&
        reply_capture_result == MBOX2_CAPTURE_RING_OK &&
        reply_generation == GENERATION && capture_visible;

    printf("reply_received=%s\n", reply_received ? "yes" : "no");
    printf("reply_error=%s\n", reply_error ? "yes" : "no");
    printf("service_map_result=%lld\n", (long long)reply_map_result);
    printf("service_playback_read=%lld\n", (long long)reply_playback_result);
    printf("service_capture_write=%lld\n", (long long)reply_capture_result);
    printf("generation_match=%s\n",
           reply_generation == GENERATION ? "yes" : "no");
    printf("shared_capture_ring_visible=%s\n",
           capture_visible ? "yes" : "no");
    printf("result=%s\n", passed ? "PASS" : "FAIL");

    xpc_connection_cancel(connection);
    xpc_release(connection);
    mach_port_deallocate(mach_task_self(), memory_entry);
    mach_vm_deallocate(mach_task_self(), address, REGION_BYTES);
    return passed ? 0 : 1;
}
