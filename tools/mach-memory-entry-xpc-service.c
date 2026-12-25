#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <xpc/xpc.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define REGION_BYTES 4096u
#define REQUEST_MAGIC UINT64_C(0x4d424f58324d454d)
#define RESPONSE_MAGIC UINT64_C(0x5843504d454d4f4b)

static void handle_peer(xpc_connection_t peer) {
    xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR) {
            return;
        }
        if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
            return;
        }

        const uint64_t bytes = xpc_dictionary_get_uint64(event, "region-bytes");
        const uint64_t generation = xpc_dictionary_get_uint64(event, "generation");
        const mach_port_t entry =
            xpc_dictionary_copy_mach_send(event, "memory-entry");

        if (bytes != REGION_BYTES || generation == 0 ||
            !MACH_PORT_VALID(entry)) {
            if (MACH_PORT_VALID(entry)) {
                (void)mach_port_deallocate(mach_task_self(), entry);
            }
            xpc_object_t reply = xpc_dictionary_create_reply(event);
            if (reply) {
                xpc_dictionary_set_bool(reply, "ok", false);
                xpc_connection_send_message(peer, reply);
                xpc_release(reply);
            }
            return;
        }

        mach_vm_address_t mapped = 0;
        const kern_return_t map_result = mach_vm_map(
            mach_task_self(),
            &mapped,
            (mach_vm_size_t)bytes,
            0,
            VM_FLAGS_ANYWHERE,
            entry,
            0,
            FALSE,
            VM_PROT_READ | VM_PROT_WRITE,
            VM_PROT_READ | VM_PROT_WRITE,
            VM_INHERIT_NONE
        );

        bool ok = map_result == KERN_SUCCESS;
        if (ok) {
            volatile uint64_t *words = (volatile uint64_t *)(uintptr_t)mapped;
            ok = words[0] == REQUEST_MAGIC && words[1] == generation;
            if (ok) {
                words[2] = RESPONSE_MAGIC;
                words[3] = generation ^ UINT64_C(0xa5a5a5a5a5a5a5a5);
            }
            (void)mach_vm_deallocate(mach_task_self(), mapped, (mach_vm_size_t)bytes);
        }
        (void)mach_port_deallocate(mach_task_self(), entry);

        xpc_object_t reply = xpc_dictionary_create_reply(event);
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_dictionary_set_int64(reply, "map-result", (int64_t)map_result);
            xpc_dictionary_set_uint64(reply, "generation", generation);
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
        }
    });
    xpc_connection_resume(peer);
}

int main(void) {
    xpc_main(handle_peer);
    return 0;
}
