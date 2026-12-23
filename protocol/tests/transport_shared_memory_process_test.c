#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"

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
    Mbox2CaptureFrame slots[kCapacity];
    uint64_t child_consumed;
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
    Mbox2AtomicStoreRelease(&shared->transport.generation, 1);

    if (!Mbox2PlaybackRingAtomicsAreLockFree()) {
        return fail("64/32-bit shared atomics are not lock-free",
                    name, fd, shared, -1);
    }

    const pid_t child = fork();
    if (child < 0) {
        return fail("fork failed", name, fd, shared, -1);
    }

    if (child == 0) {
        for (uint64_t expected = 1; expected <= kFrames; ++expected) {
            Mbox2CaptureFrame frame;
            Mbox2CaptureRingResult result;
            do {
                result = Mbox2CaptureRingPop(&shared->transport,
                                             shared->slots, &frame, 1);
                if (result == MBOX2_CAPTURE_RING_EMPTY) {
                    sched_yield();
                }
            } while (result == MBOX2_CAPTURE_RING_EMPTY);

            if (result != MBOX2_CAPTURE_RING_OK ||
                frame.samples[0] != (float)expected ||
                frame.samples[1] != -(float)expected) {
                _exit(2);
            }
        }
        __atomic_store_n(&shared->child_consumed, kFrames, __ATOMIC_RELEASE);
        _exit(0);
    }

    for (uint64_t sequence = 1; sequence <= kFrames; ++sequence) {
        Mbox2CaptureFrame frame = {{(float)sequence, -(float)sequence, 0.0f, 0.0f}};
        Mbox2CaptureRingResult result;
        do {
            result = Mbox2CaptureRingPush(&shared->transport,
                                          shared->slots, &frame, 1);
            if (result == MBOX2_CAPTURE_RING_FULL) {
                sched_yield();
            }
        } while (result == MBOX2_CAPTURE_RING_FULL);

        if (result != MBOX2_CAPTURE_RING_OK) {
            return fail("producer ring operation failed",
                        name, fd, shared, child);
        }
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
