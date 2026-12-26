#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pwd.h>
#include <unistd.h>
#include <stdlib.h>
#include <libproc.h>

#define SERVICE_NAME "org.mbox2resurrection.CoreAudioMemoryEntryProbe"
#define REGION_BYTES 4096u
#define MAGIC UINT64_C(0x4D424F584D454D45)
#define HOST_MARKER UINT64_C(0x484F53544D415050)

typedef struct {
    uint64_t magic;
    uint64_t generation;
    uint64_t host_pid;
    uint64_t host_uid;
    uint64_t marker;
} ProbeRegion;

static mach_vm_address_t g_region_address = 0;
static mach_port_t g_memory_entry = MACH_PORT_NULL;
static dispatch_source_t g_watchdog = NULL;

static void log_process_identity(void) {
    char executable[PROC_PIDPATHINFO_MAXSIZE] = {0};
    char parent_executable[PROC_PIDPATHINFO_MAXSIZE] = {0};
    const pid_t pid = getpid();
    const pid_t parent_pid = getppid();
    const int path_result = proc_pidpath(pid, executable, sizeof(executable));
    const int parent_path_result = proc_pidpath(parent_pid, parent_executable,
                                                 sizeof(parent_executable));
    fprintf(stderr,
            "ENGINE: service_identity pid=%d uid=%u gid=%u ppid=%d path_result=%d path=%s parent_path_result=%d parent_path=%s USER=%s HOME=%s XPC_SERVICE_NAME=%s\n",
            pid, (unsigned)geteuid(), (unsigned)getegid(), parent_pid, path_result,
            path_result > 0 ? executable : "<unavailable>", parent_path_result,
            parent_path_result > 0 ? parent_executable : "<unavailable>",
            getenv("USER") ? getenv("USER") : "<unset>",
            getenv("HOME") ? getenv("HOME") : "<unset>",
            getenv("XPC_SERVICE_NAME") ? getenv("XPC_SERVICE_NAME") : "<unset>");
    fflush(stderr);
}

static void handle_peer(xpc_connection_t peer) {
    xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR) return;
        if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) return;

        const char *operation = xpc_dictionary_get_string(event, "operation");
        if (operation == NULL || strcmp(operation, "map-region") != 0) return;

        struct passwd *coreaudiod_account = getpwnam("_coreaudiod");
        const uid_t expected_uid = coreaudiod_account ? coreaudiod_account->pw_uid : (uid_t)-1;
        const uid_t peer_uid = xpc_connection_get_euid(peer);
        const pid_t peer_pid = xpc_connection_get_pid(peer);
        const gid_t peer_gid = xpc_connection_get_egid(peer);
        const int peer_asid = (int)xpc_connection_get_asid(peer);
        char peer_path[PROC_PIDPATHINFO_MAXSIZE] = {0};
        const int peer_path_result = proc_pidpath(peer_pid, peer_path, sizeof(peer_path));
        fprintf(stderr,
                "ENGINE: peer_identity pid=%d uid=%u gid=%u asid=%d path_result=%d path=%s\n",
                peer_pid, (unsigned)peer_uid, (unsigned)peer_gid, peer_asid,
                peer_path_result, peer_path_result > 0 ? peer_path : "<unavailable>");
        fflush(stderr);
        if (expected_uid == (uid_t)-1 || peer_uid != expected_uid) {
            fprintf(stderr, "ENGINE: rejected peer pid=%d uid=%u expected_coreaudiod_uid=%u\n",
                    peer_pid, (unsigned)peer_uid, (unsigned)expected_uid);
            fflush(stderr);
            xpc_object_t denied = xpc_dictionary_create_reply(event);
            if (denied) {
                xpc_dictionary_set_int64(denied, "status", KERN_NO_ACCESS);
                xpc_connection_send_message(peer, denied);
                xpc_release(denied);
            }
            return;
        }
        fprintf(stderr, "ENGINE: accepted CoreAudio peer pid=%d uid=%u\n",
                peer_pid, (unsigned)peer_uid);
        fflush(stderr);

        if (g_region_address == 0) {
            kern_return_t kr = mach_vm_allocate(
                mach_task_self(), &g_region_address, REGION_BYTES, VM_FLAGS_ANYWHERE);
            if (kr != KERN_SUCCESS) {
                xpc_object_t reply = xpc_dictionary_create_reply(event);
                if (reply) {
                    xpc_dictionary_set_int64(reply, "status", kr);
                    xpc_connection_send_message(peer, reply);
                    xpc_release(reply);
                }
                return;
            }
            memset((void *)(uintptr_t)g_region_address, 0, REGION_BYTES);
            ProbeRegion *region = (ProbeRegion *)(uintptr_t)g_region_address;
            region->magic = MAGIC;
            region->generation = UINT64_C(0x20261226);
            memory_object_size_t size = REGION_BYTES;
            kr = mach_make_memory_entry_64(
                mach_task_self(), &size, (memory_object_offset_t)g_region_address,
                VM_PROT_READ | VM_PROT_WRITE, &g_memory_entry, MACH_PORT_NULL);
            if (kr != KERN_SUCCESS) {
                mach_vm_deallocate(mach_task_self(), g_region_address, REGION_BYTES);
                g_region_address = 0;
                xpc_object_t reply = xpc_dictionary_create_reply(event);
                if (reply) {
                    xpc_dictionary_set_int64(reply, "status", kr);
                    xpc_connection_send_message(peer, reply);
                    xpc_release(reply);
                }
                return;
            }
        }

        xpc_object_t reply = xpc_dictionary_create_reply(event);
        if (reply == NULL) return;
        xpc_dictionary_set_int64(reply, "status", KERN_SUCCESS);
        xpc_dictionary_set_uint64(reply, "region-bytes", REGION_BYTES);
        xpc_dictionary_set_mach_send(reply, "memory-entry", g_memory_entry);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
    });
    xpc_connection_resume(peer);
}

int main(void) {
    xpc_connection_t listener = xpc_connection_create_mach_service(
        SERVICE_NAME, dispatch_get_main_queue(), XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (listener == NULL) {
        fprintf(stderr, "ENGINE: unable to register LaunchAgent Mach service\n");
        return 1;
    }
    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_CONNECTION)
            handle_peer((xpc_connection_t)event);
    });
    xpc_connection_resume(listener);
    log_process_identity();
    fprintf(stderr, "ENGINE: LaunchAgent listener ready (%s)\n", SERVICE_NAME);
    fflush(stderr);

    g_watchdog = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
                                         dispatch_get_main_queue());
    dispatch_source_set_timer(g_watchdog, dispatch_time(DISPATCH_TIME_NOW, 0),
                              100 * NSEC_PER_MSEC, 10 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(g_watchdog, ^{
        if (g_region_address == 0) return;
        ProbeRegion *region = (ProbeRegion *)(uintptr_t)g_region_address;
        if (__atomic_load_n(&region->marker, __ATOMIC_ACQUIRE) == HOST_MARKER) {
            fprintf(stderr, "ENGINE: host_pid=%llu host_uid=%llu marker=observed result=PASS\n",
                    (unsigned long long)region->host_pid,
                    (unsigned long long)region->host_uid);
            fflush(stderr);
            dispatch_source_cancel(g_watchdog);
            g_watchdog = NULL;
        }
    });
    dispatch_resume(g_watchdog);
    dispatch_main();
    return 0;
}
