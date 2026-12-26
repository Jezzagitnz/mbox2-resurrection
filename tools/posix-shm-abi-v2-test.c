#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"

#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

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

static int initialize_region(Mbox2TransportRegion *region) {
    memset(region, 0, REGION_BYTES);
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
    Mbox2CaptureFrame capture = {
        .samples = {0.125f, -0.25f, 0.5f, -0.75f}
    };
    return Mbox2CaptureRingPush(region, capture_slots, &capture, GENERATION)
        == MBOX2_CAPTURE_RING_OK ? 0 : 1;
}

static int hal_plugin_attach_and_exchange(const char *name) {
    int fd = shm_open(name, O_RDWR, 0);
    if (fd < 0) return 10;

    void *mapping = mmap(NULL, REGION_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mapping == MAP_FAILED) return 11;

    Mbox2TransportRegion *region = (Mbox2TransportRegion *)mapping;
    const bool valid =
        region->magic == MBOX2_TRANSPORT_MAGIC &&
        region->abi_version == MBOX2_TRANSPORT_ABI_VERSION &&
        region->header_bytes == sizeof(Mbox2TransportRegion) &&
        region->region_bytes == REGION_BYTES &&
        Mbox2AtomicLoadAcquire(&region->generation) == GENERATION &&
        region->sample_rate == 48000 &&
        region->active_capture_channels == 4 &&
        region->active_playback_channels == 2 &&
        region->capture_capacity_frames == CAPTURE_CAPACITY &&
        region->playback_capacity_frames == PLAYBACK_CAPACITY &&
        region->capture_ring_offset == CAPTURE_OFFSET &&
        region->playback_ring_offset == PLAYBACK_OFFSET &&
        CAPTURE_OFFSET + CAPTURE_BYTES <= PLAYBACK_OFFSET &&
        PLAYBACK_OFFSET + PLAYBACK_BYTES <= REGION_BYTES;
    if (!valid) {
        munmap(mapping, REGION_BYTES);
        return 12;
    }

    const Mbox2CaptureFrame *capture_slots =
        (const Mbox2CaptureFrame *)((const uint8_t *)region + CAPTURE_OFFSET);
    Mbox2CaptureFrame captured = {0};
    const Mbox2CaptureRingResult capture_result = Mbox2CaptureRingPop(
        region, capture_slots, &captured, GENERATION);
    if (capture_result != MBOX2_CAPTURE_RING_OK ||
        captured.samples[0] != 0.125f ||
        captured.samples[1] != -0.25f ||
        captured.samples[2] != 0.5f ||
        captured.samples[3] != -0.75f) {
        munmap(mapping, REGION_BYTES);
        return 13;
    }

    Mbox2PlaybackSlot *playback_slots =
        (Mbox2PlaybackSlot *)((uint8_t *)region + PLAYBACK_OFFSET);
    Mbox2PlaybackFrame playback = {
        .sample_time = PLAYBACK_SAMPLE_TIME,
        .samples = {0.25f, -0.5f}
    };
    const Mbox2PlaybackRingResult playback_result = Mbox2PlaybackRingWrite(
        region, playback_slots, &playback, GENERATION);
    munmap(mapping, REGION_BYTES);
    return playback_result == MBOX2_PLAYBACK_RING_OK ? 0 : 14;
}

int main(void) {
    char name[64];
    (void)snprintf(name, sizeof(name), "/mbox2_abi_v2_%ld", (long)getpid());

    /* Match the cross-UID mode used by CoreAudio POSIX-shm precedents. */
    const uid_t engine_uid = getenv("SUDO_UID")
        ? (uid_t)strtoul(getenv("SUDO_UID"), NULL, 10) : getuid();
    const gid_t engine_gid = getenv("SUDO_GID")
        ? (gid_t)strtoul(getenv("SUDO_GID"), NULL, 10) : getgid();
    struct passwd *coreaudiod_account = getpwnam("_coreaudiod");
    const bool cross_uid_test = getuid() == 0 && coreaudiod_account != NULL;

    const uid_t original_euid = geteuid();
    const gid_t original_egid = getegid();
    if (cross_uid_test &&
        (setegid(engine_gid) != 0 || seteuid(engine_uid) != 0)) {
        fprintf(stderr, "could not assume engine uid/gid: errno=%d\n", errno);
        return 2;
    }

    /* POSIX shm permissions are fixed at creation; macOS may reject fchmod later. */
    const mode_t previous_umask = umask(0);
    const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0666);
    const int create_errno = errno;
    umask(previous_umask);
    if (fd < 0) {
        if (cross_uid_test) {
            (void)seteuid(original_euid);
            (void)setegid(original_egid);
        }
        fprintf(stderr, "shm_open create failed: errno=%d\n", create_errno);
        return 3;
    }
    const int truncate_result = ftruncate(fd, REGION_BYTES);
    const int truncate_errno = errno;
    if (cross_uid_test) {
        (void)seteuid(original_euid);
        (void)setegid(original_egid);
    }
    if (truncate_result != 0) {
        fprintf(stderr, "ftruncate failed: errno=%d\n", truncate_errno);
        close(fd);
        shm_unlink(name);
        return 4;
    }

    void *mapping = mmap(NULL, REGION_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mapping == MAP_FAILED) {
        fprintf(stderr, "mmap creator failed: errno=%d\n", errno);
        shm_unlink(name);
        return 4;
    }

    Mbox2TransportRegion *region = (Mbox2TransportRegion *)mapping;
    if (initialize_region(region) != 0) {
        fprintf(stderr, "capture ring initialisation failed\n");
        munmap(mapping, REGION_BYTES);
        shm_unlink(name);
        return 5;
    }

    const pid_t child = fork();
    if (child < 0) {
        fprintf(stderr, "fork failed: errno=%d\n", errno);
        munmap(mapping, REGION_BYTES);
        shm_unlink(name);
        return 6;
    }
    if (child == 0) {
        /* Prove a fresh open/map, not just the mapping inherited across fork. */
        munmap(mapping, REGION_BYTES);
        if (cross_uid_test) {
            if (setgid(coreaudiod_account->pw_gid) != 0 ||
                setuid(coreaudiod_account->pw_uid) != 0)
                _exit(20);
        }
        _exit(hal_plugin_attach_and_exchange(name));
    }

    int status = 0;
    if (waitpid(child, &status, 0) != child) {
        fprintf(stderr, "waitpid failed: errno=%d\n", errno);
        munmap(mapping, REGION_BYTES);
        shm_unlink(name);
        return 7;
    }

    Mbox2PlaybackSlot *playback_slots =
        (Mbox2PlaybackSlot *)((uint8_t *)region + PLAYBACK_OFFSET);
    Mbox2PlaybackFrame playback = {0};
    const Mbox2PlaybackRingResult playback_read = Mbox2PlaybackRingRead(
        region, playback_slots, PLAYBACK_SAMPLE_TIME, GENERATION, &playback);
    const bool playback_visible =
        WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
        playback_read == MBOX2_PLAYBACK_RING_OK &&
        playback.sample_time == PLAYBACK_SAMPLE_TIME &&
        playback.samples[0] == 0.25f &&
        playback.samples[1] == -0.5f;

    printf("engine_created_region=yes\n");
    printf("hal_plugin_uid=%s\n", cross_uid_test ? "_coreaudiod" : "same-user");
    printf("hal_plugin_reopen=%s\n",
           WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "yes" : "no");
    printf("hal_plugin_read_capture=%s\n",
           WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "yes" : "no");
    printf("engine_read_playback=%s\n", playback_visible ? "yes" : "no");
    printf("result=%s\n", playback_visible ? "PASS" : "FAIL");

    munmap(mapping, REGION_BYTES);
    shm_unlink(name);
    return playback_visible ? 0 : 1;
}
