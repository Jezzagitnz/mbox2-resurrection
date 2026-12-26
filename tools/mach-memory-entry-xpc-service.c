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
        if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) {
            fprintf(stderr, "XPC_SERVICE: ignored non-dictionary peer event\n");
            fflush(stderr);
            return;
        }

        fprintf(stderr, "XPC_SERVICE: received memory-entry request\n");
        fflush(stderr);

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
            fprintf(stderr, "XPC_SERVICE: sent reply (ok=%s, mach_vm_map=%d)\n",
                    ok ? "yes" : "no", map_result);
        } else {
            fprintf(stderr, "XPC_SERVICE: request had no reply channel\n");
        }
        fflush(stderr);
    });
    xpc_connection_resume(peer);
}

int main(void) {
    /*
     * This executable is a launchd MachServices job, not an app-bundled
     * XPCService. Register an explicit Mach-service listener. xpc_main()
     * is the entry point for the latter service model and left the launchd
     * job running without delivering peer connections in our test setup.
     */
    xpc_connection_t listener = xpc_connection_create_mach_service(
        SERVICE_NAME,
        dispatch_get_main_queue(),
        XPC_CONNECTION_MACH_SERVICE_LISTENER
    );
    if (!listener) {
        fprintf(stderr, "XPC_SERVICE: could not create Mach-service listener\n");
        return 1;
    }

    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_CONNECTION) {
            handle_peer((xpc_connection_t)event);
            return;
        }
        if (xpc_get_type(event) == XPC_TYPE_ERROR) {
            char *description = xpc_copy_description(event);
            fprintf(stderr, "XPC_SERVICE: listener error: %s\n",
                    description ? description : "(unknown)");
            free(description);
            fflush(stderr);
        }
    });
    xpc_connection_resume(listener);
    fprintf(stderr, "XPC_SERVICE: listener registered for %s\n", SERVICE_NAME);
    fflush(stderr);
    dispatch_main();
    return 0;
}
