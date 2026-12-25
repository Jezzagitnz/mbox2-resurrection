#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <xpc/xpc.h>

#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define REGION_BYTES 4096u
#define REQUEST_MAGIC UINT64_C(0x4d424f58324d454d)
#define RESPONSE_MAGIC UINT64_C(0x5843504d454d4f4b)
#define SERVICE_NAME "org.mbox2resurrection.MachMemoryEntryPrototype"

static dispatch_semaphore_t reply_semaphore;
static bool reply_received;
static bool reply_ok;
static bool reply_error;
static int64_t reply_map_result;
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
    reply_generation = xpc_dictionary_get_uint64(event, "generation");
    dispatch_semaphore_signal(reply_semaphore);
}

int main(void) {
    const uint64_t generation = UINT64_C(0x20261225);
    mach_vm_address_t region = 0;
    kern_return_t kr = mach_vm_allocate(
        mach_task_self(), &region, REGION_BYTES, VM_FLAGS_ANYWHERE);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "mach_vm_allocate: %d\n", kr);
        return 2;
    }

    volatile uint64_t *words = (volatile uint64_t *)(uintptr_t)region;
    words[0] = REQUEST_MAGIC;
    words[1] = generation;
    words[2] = 0;
    words[3] = 0;

    memory_object_size_t entry_size = REGION_BYTES;
    mach_port_t memory_entry = MACH_PORT_NULL;
    kr = mach_make_memory_entry_64(
        mach_task_self(),
        &entry_size,
        (memory_object_offset_t)region,
        VM_PROT_READ | VM_PROT_WRITE,
        &memory_entry,
        MACH_PORT_NULL
    );
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "mach_make_memory_entry_64: %d\n", kr);
        (void)mach_vm_deallocate(mach_task_self(), region, REGION_BYTES);
        return 3;
    }

    reply_semaphore = dispatch_semaphore_create(0);
    xpc_connection_t connection = xpc_connection_create_mach_service(
        SERVICE_NAME, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), 0);
    if (!connection) {
        fprintf(stderr, "xpc_connection_create_mach_service failed\n");
        mach_port_deallocate(mach_task_self(), memory_entry);
        mach_vm_deallocate(mach_task_self(), region, REGION_BYTES);
        return 4;
    }

    xpc_connection_set_event_handler(connection, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR) {
            char *description = xpc_copy_description(event);
            if (description) {
                fprintf(stderr, "XPC connection error: %s\\n", description);
                free(description);
            }
        }
    });
    xpc_connection_resume(connection);

    xpc_object_t message = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(message, "region-bytes", REGION_BYTES);
    xpc_dictionary_set_uint64(message, "generation", generation);
    xpc_dictionary_set_mach_send(message, "memory-entry", memory_entry);
    xpc_connection_send_message_with_reply(
        connection, message, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0),
        ^(xpc_object_t reply) { handle_reply(reply); });
    xpc_release(message);

    const long wait_result = dispatch_semaphore_wait(
        reply_semaphore,
        dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)
    );

    const bool shared_write =
        words[2] == RESPONSE_MAGIC &&
        words[3] == (generation ^ UINT64_C(0xa5a5a5a5a5a5a5a5));
    const bool passed = wait_result == 0 && reply_received && reply_ok &&
        reply_map_result == KERN_SUCCESS &&
        reply_generation == generation && shared_write;

    printf("reply_received=%s\n", reply_received ? "yes" : "no");
    printf("reply_error=%s\\n", reply_error ? "yes" : "no");
    printf("service_map_result=%lld\n", (long long)reply_map_result);
    printf("generation_match=%s\n",
           reply_generation == generation ? "yes" : "no");
    printf("shared_write_visible=%s\n", shared_write ? "yes" : "no");
    printf("result=%s\n", passed ? "PASS" : "FAIL");

    xpc_connection_cancel(connection);
    xpc_release(connection);
    mach_port_deallocate(mach_task_self(), memory_entry);
    mach_vm_deallocate(mach_task_self(), region, REGION_BYTES);
    return passed ? 0 : 1;
}
