#include <mach/mach.h>
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdint.h>

#define SERVICE_NAME "org.mbox2resurrection.CoreAudioMemoryEntryProbe"

int main(void) {
    xpc_connection_t connection = xpc_connection_create_mach_service(
        SERVICE_NAME, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), 0);
    if (connection == NULL) {
        fprintf(stderr, "UNTRUSTED_CLIENT: connection creation failed\n");
        return 2;
    }
    xpc_connection_set_event_handler(connection, ^(xpc_object_t event) {
        (void)event;
    });
    xpc_connection_resume(connection);

    xpc_object_t request = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(request, "operation", "map-region");
    xpc_object_t reply = xpc_connection_send_message_with_reply_sync(connection, request);
    xpc_release(request);
    xpc_connection_cancel(connection);
    xpc_release(connection);

    if (reply == NULL || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
        fprintf(stderr, "UNTRUSTED_CLIENT: no dictionary reply\n");
        if (reply) xpc_release(reply);
        return 3;
    }
    const int64_t status = xpc_dictionary_get_int64(reply, "status");
    xpc_release(reply);
    printf("untrusted_peer_status=%lld\n", (long long)status);
    if (status != KERN_NO_ACCESS) {
        fprintf(stderr, "UNTRUSTED_CLIENT: expected KERN_NO_ACCESS\n");
        return 1;
    }
    printf("result=PASS_UNTRUSTED_PEER_REJECTED\n");
    return 0;
}
