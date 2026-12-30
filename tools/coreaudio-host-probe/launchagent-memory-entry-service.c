#include <mach/mach.h>
#include <Security/SecBase.h>
#include <Security/SecCode.h>
#include <Security/SecRequirement.h>
#include <bsm/libbsm.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_vm.h>
#include <errno.h>
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pwd.h>
#include <unistd.h>
#include <stdlib.h>
#include <libproc.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <fcntl.h>
#include <mach/mach.h>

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

#define FD_REGION_MAGIC UINT64_C(0x4D424F5832484F53)
#define FD_REGION_MARKER UINT64_C(0x48414C484F535450)
typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t region_bytes;
    uint64_t generation;
    uint64_t plugin_pid;
    uint64_t plugin_uid;
    uint64_t plugin_marker;
} FDProbeRegion;
static int g_fd_handoff_fd = -1;
static FDProbeRegion *g_fd_handoff_region = NULL;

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



#define EXPECTED_COREAUDIO_IDENTIFIER "com.apple.audio.Core-Audio-Driver-Service.helper"

static OSStatus validate_coreaudio_audit_token(const audit_token_t *token) {
    if (token == NULL) return errSecParam;
    CFDataRef token_data = CFDataCreate(kCFAllocatorDefault,
                                        (const UInt8 *)token,
                                        (CFIndex)sizeof(*token));
    if (token_data == NULL) return errSecAllocate;

    const void *keys[] = { kSecGuestAttributeAudit };
    const void *values[] = { token_data };
    CFDictionaryRef attributes = CFDictionaryCreate(
        kCFAllocatorDefault, keys, values, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(token_data);
    if (attributes == NULL) return errSecAllocate;

    SecCodeRef guest = NULL;
    OSStatus status = SecCodeCopyGuestWithAttributes(
        NULL, attributes, kSecCSDefaultFlags, &guest);
    CFRelease(attributes);
    if (status != errSecSuccess) return status;

    SecRequirementRef requirement = NULL;
    status = SecRequirementCreateWithString(
        CFSTR("anchor apple and identifier \"com.apple.audio.Core-Audio-Driver-Service.helper\""),
        kSecCSDefaultFlags, &requirement);
    if (status == errSecSuccess) {
        status = SecCodeCheckValidity(guest, kSecCSDefaultFlags, requirement);
    }
    if (requirement != NULL) CFRelease(requirement);
    CFRelease(guest);
    return status;
}

#define UNIX_SOCKET_PATH "/tmp/mbox2-hostprobe-unix.sock"

#if defined(MBOX2_HOST_PROBE_FD_HANDOFF)
static int create_fd_handoff_region(void) {
    char name[96];
    (void)snprintf(name, sizeof(name), "/mbox2_fd_handoff_%ld_%08x",
                   (long)getpid(), arc4random());
    const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) return -1;
    (void)shm_unlink(name);
    if (ftruncate(fd, REGION_BYTES) != 0) { close(fd); return -1; }
    void *mapping = mmap(NULL, REGION_BYTES, PROT_READ | PROT_WRITE,
                         MAP_SHARED, fd, 0);
    if (mapping == MAP_FAILED) { close(fd); return -1; }
    g_fd_handoff_fd = fd;
    g_fd_handoff_region = (FDProbeRegion *)mapping;
    memset(g_fd_handoff_region, 0, REGION_BYTES);
    g_fd_handoff_region->magic = FD_REGION_MAGIC;
    g_fd_handoff_region->version = 1;
    g_fd_handoff_region->region_bytes = (uint32_t)sizeof(FDProbeRegion);
    g_fd_handoff_region->generation = UINT64_C(0x20261227);
    (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
    fprintf(stderr, "ENGINE: fd_handoff_region_ready mode=0600 bytes=%u generation=%llu name_unlinked=yes\n",
            REGION_BYTES, (unsigned long long)g_fd_handoff_region->generation);
    fflush(stderr);
    return 0;
}

static int send_authenticated_fd(int peer_fd) {
    if (g_fd_handoff_fd < 0 || g_fd_handoff_region == NULL) return -1;
    const char response[] = "AUTH_FD";
    struct iovec iov = { .iov_base = (void *)response,
                         .iov_len = sizeof(response) - 1 };
    char control[CMSG_SPACE(sizeof(int))];
    memset(control, 0, sizeof(control));
    struct msghdr message;
    memset(&message, 0, sizeof(message));
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof(control);
    struct cmsghdr *header = CMSG_FIRSTHDR(&message);
    header->cmsg_level = SOL_SOCKET;
    header->cmsg_type = SCM_RIGHTS;
    header->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(header), &g_fd_handoff_fd, sizeof(int));
    const ssize_t sent = sendmsg(peer_fd, &message, 0);
    if (sent <= 0) return -1;
    size_t offset = (size_t)sent;
    while (offset < sizeof(response) - 1) {
        const ssize_t count = send(peer_fd, response + offset,
                                   sizeof(response) - 1 - offset, 0);
        if (count <= 0) return -1;
        offset += (size_t)count;
    }
    return 0;
}
#endif

static void *unix_socket_server(void *unused) {
    (void)unused;
    const int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        fprintf(stderr, "ENGINE: unix_socket_create_failed errno=%d\n", errno);
        fflush(stderr);
        return NULL;
    }
    struct sockaddr_un address;
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strlcpy(address.sun_path, UNIX_SOCKET_PATH, sizeof(address.sun_path));
    address.sun_len = SUN_LEN(&address);
    (void)unlink(UNIX_SOCKET_PATH);
    if (bind(server_fd, (struct sockaddr *)&address, SUN_LEN(&address)) != 0 ||
        chmod(UNIX_SOCKET_PATH, 0666) != 0 || listen(server_fd, 4) != 0) {
        fprintf(stderr, "ENGINE: unix_socket_setup_failed errno=%d\n", errno);
        fflush(stderr);
        close(server_fd);
        (void)unlink(UNIX_SOCKET_PATH);
        return NULL;
    }
    fprintf(stderr, "ENGINE: UNIX_SOCKET_READY path=%s mode=0666\n", UNIX_SOCKET_PATH);
    fflush(stderr);
    struct passwd *account = getpwnam("_coreaudiod");
    const uid_t expected_uid = account ? account->pw_uid : (uid_t)-1;
    for (;;) {
        const int peer_fd = accept(server_fd, NULL, NULL);
        if (peer_fd < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "ENGINE: unix_socket_accept_failed errno=%d\n", errno);
            fflush(stderr);
            break;
        }
        int no_sigpipe = 1;
        (void)setsockopt(peer_fd, SOL_SOCKET, SO_NOSIGPIPE,
                         &no_sigpipe, sizeof(no_sigpipe));
        // The listener is intentionally reachable by any local process so
        // that the audit-token identity gate, not filesystem mode, is the
        // authorization boundary. Never let an unauthenticated peer occupy
        // the serial accept loop indefinitely by connecting without a hello.
        const struct timeval peer_timeout = { .tv_sec = 2, .tv_usec = 0 };
        if (setsockopt(peer_fd, SOL_SOCKET, SO_RCVTIMEO,
                       &peer_timeout, sizeof(peer_timeout)) != 0 ||
            setsockopt(peer_fd, SOL_SOCKET, SO_SNDTIMEO,
                       &peer_timeout, sizeof(peer_timeout)) != 0) {
            fprintf(stderr, "ENGINE: unix_peer_timeout_setup_failed errno=%d\n", errno);
            fflush(stderr);
            close(peer_fd);
            continue;
        }
        char hello = 0;
        const ssize_t hello_bytes = recv(peer_fd, &hello, sizeof(hello), 0);
        uid_t peer_uid = (uid_t)-1;
        gid_t peer_gid = (gid_t)-1;
        const int credential_result = getpeereid(peer_fd, &peer_uid, &peer_gid);
        pid_t peer_pid = -1;
        socklen_t pid_bytes = sizeof(peer_pid);
        const int pid_result = getsockopt(peer_fd, SOL_LOCAL, LOCAL_PEERPID, &peer_pid, &pid_bytes);
        audit_token_t peer_token;
        memset(&peer_token, 0, sizeof(peer_token));
        socklen_t token_bytes = sizeof(peer_token);
        const int token_result = getsockopt(peer_fd, SOL_LOCAL, LOCAL_PEERTOKEN, &peer_token, &token_bytes);
        fprintf(stderr,
                "ENGINE: unix_peer hello=%d hello_bytes=%ld credential_result=%d uid=%u gid=%u pid_result=%d pid=%d token_result=%d token_bytes=%u expected_uid=%u\n",
                (int)(unsigned char)hello, (long)hello_bytes, credential_result,
                (unsigned)peer_uid, (unsigned)peer_gid, pid_result, (int)peer_pid,
                token_result, (unsigned)token_bytes, (unsigned)expected_uid);
        fflush(stderr);
        uid_t token_euid = (uid_t)-1;
        pid_t token_pid = -1;
        if (token_result == 0 && token_bytes == sizeof(peer_token)) {
            audit_token_to_au32(peer_token, NULL, &token_euid, NULL,
                                NULL, NULL, &token_pid, NULL, NULL);
        }
        const int token_identity_matches =
            token_euid == peer_uid && token_pid == peer_pid;
        OSStatus code_status = errSecParam;
        if (hello_bytes == 1 && hello == 'P' && credential_result == 0 &&
            peer_uid == expected_uid && pid_result == 0 && token_result == 0 &&
            token_bytes == sizeof(peer_token) && token_identity_matches) {
            code_status = validate_coreaudio_audit_token(&peer_token);
        }
        const char *reply = (code_status == errSecSuccess) ? "AUTH_OK" : "AUTH_NO";
#if defined(MBOX2_HOST_PROBE_FD_HANDOFF)
        int fd_send_result = 0;
        if (code_status == errSecSuccess) {
            fd_send_result = send_authenticated_fd(peer_fd);
            reply = fd_send_result == 0 ? "AUTH_FD" : "AUTH_FD_SEND_FAILED";
        } else {
            (void)send(peer_fd, "AUTH_NO", 7, 0);
        }
        fprintf(stderr,
                "ENGINE: unix_peer_token_crosscheck=%s token_uid=%u token_pid=%d code_identity_status=%d identifier=%s auth_result=%s fd_send_result=%d\n",
                token_identity_matches ? "PASS" : "FAIL", (unsigned)token_euid,
                (int)token_pid, (int)code_status, EXPECTED_COREAUDIO_IDENTIFIER,
                reply, fd_send_result);
#else
        (void)send(peer_fd, reply, strlen(reply), 0);
        fprintf(stderr,
                "ENGINE: unix_peer_token_crosscheck=%s token_uid=%u token_pid=%d code_identity_status=%d identifier=%s auth_result=%s\n",
                token_identity_matches ? "PASS" : "FAIL", (unsigned)token_euid,
                (int)token_pid, (int)code_status, EXPECTED_COREAUDIO_IDENTIFIER, reply);
#endif
        fflush(stderr);
        close(peer_fd);
    }
    close(server_fd);
    (void)unlink(UNIX_SOCKET_PATH);
    return NULL;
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
#if defined(MBOX2_HOST_PROBE_FD_HANDOFF)
    if (create_fd_handoff_region() != 0) {
        fprintf(stderr, "ENGINE: fd_handoff_region_create_failed errno=%d\n", errno);
        fflush(stderr);
        return 1;
    }
#endif

    pthread_t unix_thread;
    if (pthread_create(&unix_thread, NULL, unix_socket_server, NULL) == 0) {
        (void)pthread_detach(unix_thread);
    } else {
        fprintf(stderr, "ENGINE: unix_socket_thread_create_failed\n");
        fflush(stderr);
    }

    g_watchdog = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
                                         dispatch_get_main_queue());
    dispatch_source_set_timer(g_watchdog, dispatch_time(DISPATCH_TIME_NOW, 0),
                              100 * NSEC_PER_MSEC, 10 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(g_watchdog, ^{
#if defined(MBOX2_HOST_PROBE_FD_HANDOFF)
        if (g_fd_handoff_region != NULL &&
            __atomic_load_n(&g_fd_handoff_region->plugin_marker, __ATOMIC_ACQUIRE) ==
                (FD_REGION_MARKER ^ g_fd_handoff_region->generation)) {
            fprintf(stderr,
                    "ENGINE: fd_handoff_host_pid=%llu host_uid=%llu generation=%llu result=PASS\n",
                    (unsigned long long)g_fd_handoff_region->plugin_pid,
                    (unsigned long long)g_fd_handoff_region->plugin_uid,
                    (unsigned long long)g_fd_handoff_region->generation);
            fflush(stderr);
            dispatch_source_cancel(g_watchdog);
            g_watchdog = NULL;
            return;
        }
#endif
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
