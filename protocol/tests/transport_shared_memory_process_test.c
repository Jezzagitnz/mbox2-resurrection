#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"
#include "mbox2/transport_clock.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum { kCapacity = 64, kFrames = 16000 };

typedef struct SharedTestRegion {
    Mbox2TransportRegion transport;
    Mbox2CaptureFrame capture_slots[kCapacity];
    Mbox2PlaybackSlot playback_slots[kCapacity];
    uint64_t child_consumed;
    uint64_t child_error;
    uint64_t playback_ack;
} SharedTestRegion;

static int fail(const char* message, const char* name, int fd,
                SharedTestRegion* shared, pid_t child) {
    if (child > 0) {
        (void)kill(child, SIGKILL);
        (void)waitpid(child, NULL, 0);
    }
    if (shared && shared != MAP_FAILED) {
        (void)munmap(shared, sizeof(*shared));
    }
    if (fd >= 0) {
        (void)close(fd);
    }
    if (name) {
        (void)shm_unlink(name);
    }
    fprintf(stderr, "shared-memory transport test: %s (errno=%d)\n",
            message, errno);
    return 1;
}

int main(void) {
    char name[96];
    (void)snprintf(name, sizeof(name), "/mbox2-transport-%ld", (long)getpid());

    const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        return fail("shm_open failed", name, -1, NULL, -1);
    }
    if (ftruncate(fd, (off_t)sizeof(SharedTestRegion)) != 0) {
        return fail("ftruncate failed", name, fd, NULL, -1);
    }

    SharedTestRegion* shared = mmap(NULL, sizeof(*shared),
                                    PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) {
        return fail("mmap failed", name, fd, NULL, -1);
    }
    memset(shared, 0, sizeof(*shared));
    shared->transport.capture_capacity_frames = kCapacity;
    shared->transport.playback_capacity_frames = kCapacity;
    Mbox2AtomicStoreRelease(&shared->transport.generation, 1);
    if (Mbox2TransportClockPublish(&shared->transport, 1, 0, ~UINT64_C(0)) !=
        MBOX2_TRANSPORT_CLOCK_OK) {
        return fail("initial shared clock publication failed",
                    name, fd, shared, -1);
    }

    if (!Mbox2PlaybackRingAtomicsAreLockFree()) {
        return fail("64/32-bit shared atomics are not lock-free",
                    name, fd, shared, -1);
    }

    const pid_t child = fork();
    if (child < 0) {
        return fail("fork failed", name, fd, shared, -1);
    }

    if (child == 0) {
        /* Re-open by name and map independently; do not rely on fork inheritance. */
        const int child_fd = shm_open(name, O_RDWR, 0);
        if (child_fd < 0) {
            __atomic_store_n(&shared->child_error, 3, __ATOMIC_RELEASE);
            _exit(4);
        }
        struct stat child_stat;
        if (fstat(child_fd, &child_stat) != 0 ||
            child_stat.st_size != (off_t)sizeof(SharedTestRegion)) {
            __atomic_store_n(&shared->child_error, 4, __ATOMIC_RELEASE);
            _exit(5);
        }
        SharedTestRegion* child_mapping = mmap(
            NULL, sizeof(*child_mapping), PROT_READ | PROT_WRITE,
            MAP_SHARED, child_fd, 0);
        if (child_mapping == MAP_FAILED) {
            __atomic_store_n(&shared->child_error, 5, __ATOMIC_RELEASE);
            _exit(6);
        }
        (void)munmap(shared, sizeof(*shared));
        (void)close(fd);
        shared = child_mapping;

        Mbox2TransportClockSnapshot clock_snapshot = {0};
        if (Mbox2TransportClockRead(&shared->transport, &clock_snapshot) !=
                MBOX2_TRANSPORT_CLOCK_OK ||
            clock_snapshot.generation != 1 ||
            clock_snapshot.sample_time != 0 ||
            clock_snapshot.host_time != ~UINT64_C(0)) {
            __atomic_store_n(&shared->child_error, 6, __ATOMIC_RELEASE);
            _exit(7);
        }

        for (uint64_t expected = 1; expected <= kFrames; ++expected) {
            Mbox2CaptureFrame frame;
            Mbox2CaptureRingResult result;
            do {
                result = Mbox2CaptureRingPop(&shared->transport,
                                             shared->capture_slots, &frame, 1);
                if (result == MBOX2_CAPTURE_RING_EMPTY) {
                    sched_yield();
                }
            } while (result == MBOX2_CAPTURE_RING_EMPTY);

            if (result != MBOX2_CAPTURE_RING_OK ||
                frame.samples[0] != (float)expected ||
                frame.samples[1] != -(float)expected) {
                __atomic_store_n(&shared->child_error, 1, __ATOMIC_RELEASE);
                _exit(2);
            }
        }
        __atomic_store_n(&shared->child_consumed, kFrames, __ATOMIC_RELEASE);

        /* Child is now the playback producer; parent is the playback reader. */
        for (uint64_t sample_time = 1; sample_time <= kFrames; ++sample_time) {
            Mbox2PlaybackFrame playback = {
                .sample_time = sample_time,
                .samples = {(float)sample_time / 10.0f,
                            -(float)sample_time / 10.0f}
            };
            const Mbox2PlaybackRingResult write_result =
                Mbox2PlaybackRingWrite(&shared->transport,
                                       shared->playback_slots, &playback, 1);
            if (write_result != MBOX2_PLAYBACK_RING_OK) {
                __atomic_store_n(&shared->child_error, 2, __ATOMIC_RELEASE);
                _exit(3);
            }
            while (__atomic_load_n(&shared->playback_ack, __ATOMIC_ACQUIRE) !=
                   sample_time) {
                sched_yield();
            }
        }
        _exit(0);
    }

    for (uint64_t sequence = 1; sequence <= kFrames; ++sequence) {
        Mbox2CaptureFrame frame = {{(float)sequence, -(float)sequence, 0.0f, 0.0f}};
        Mbox2CaptureRingResult result;
        do {
            result = Mbox2CaptureRingPush(&shared->transport,
                                          shared->capture_slots, &frame, 1);
            if (result == MBOX2_CAPTURE_RING_FULL) {
                if (__atomic_load_n(&shared->child_error, __ATOMIC_ACQUIRE) != 0) {
                    return fail("capture consumer exited unexpectedly",
                                name, fd, shared, child);
                }
                sched_yield();
            }
        } while (result == MBOX2_CAPTURE_RING_FULL);

        if (result != MBOX2_CAPTURE_RING_OK) {
            return fail("producer ring operation failed",
                        name, fd, shared, child);
        }
    }

    /* Read the child's playback stream by absolute sample time. */
    for (uint64_t sample_time = 1; sample_time <= kFrames; ++sample_time) {
        Mbox2PlaybackFrame playback;
        Mbox2PlaybackRingResult result;
        do {
            result = Mbox2PlaybackRingRead(&shared->transport,
                                           shared->playback_slots,
                                           sample_time, 1, &playback);
            if (result == MBOX2_PLAYBACK_RING_MISSING) {
                if (__atomic_load_n(&shared->child_error, __ATOMIC_ACQUIRE) != 0) {
                    return fail("playback producer exited unexpectedly",
                                name, fd, shared, child);
                }
                sched_yield();
            }
        } while (result == MBOX2_PLAYBACK_RING_MISSING);

        if (result != MBOX2_PLAYBACK_RING_OK ||
            playback.sample_time != sample_time ||
            playback.samples[0] != (float)sample_time / 10.0f ||
            playback.samples[1] != -(float)sample_time / 10.0f) {
            return fail("playback cross-process sample verification failed",
                        name, fd, shared, child);
        }
        __atomic_store_n(&shared->playback_ack, sample_time, __ATOMIC_RELEASE);
    }

    int status = 0;
    if (waitpid(child, &status, 0) != child) {
        return fail("waitpid failed", name, fd, shared, -1);
    }
    const uint64_t consumed =
        __atomic_load_n(&shared->child_consumed, __ATOMIC_ACQUIRE);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
        consumed != kFrames) {
        return fail("cross-process sample verification failed",
                    name, fd, shared, -1);
    }

    (void)munmap(shared, sizeof(*shared));
    (void)close(fd);
    (void)shm_unlink(name);
    return 0;
}
