#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef MBOX2_HOST_PROBE_SHM_NAME
#define MBOX2_HOST_PROBE_SHM_NAME "/mbox2_host_probe_default"
#endif

#define PROBE_MAGIC UINT64_C(0x4D424F5832484F53)
#define PROBE_MARKER UINT64_C(0x48414C484F535450)

typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t region_bytes;
    uint64_t generation;
    uint64_t plugin_pid;
    uint64_t plugin_uid;
    uint64_t plugin_marker;
} ProbeRegion;

int main(void) {
    const uint64_t generation = ((uint64_t)getpid() << 32) ^ (uint64_t)time(NULL);
    (void)umask(0);
    int fd = shm_open(MBOX2_HOST_PROBE_SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0666);
    if (fd < 0) {
        perror("shm_open");
        return 2;
    }
    if (ftruncate(fd, (off_t)sizeof(ProbeRegion)) != 0) {
        perror("ftruncate");
        close(fd);
        shm_unlink(MBOX2_HOST_PROBE_SHM_NAME);
        return 3;
    }
    ProbeRegion *region = mmap(NULL, sizeof(ProbeRegion), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (region == MAP_FAILED) {
        perror("mmap");
        close(fd);
        shm_unlink(MBOX2_HOST_PROBE_SHM_NAME);
        return 4;
    }
    memset(region, 0, sizeof(*region));
    region->magic = PROBE_MAGIC;
    region->version = 1;
    region->region_bytes = (uint32_t)sizeof(ProbeRegion);
    region->generation = generation;

    struct stat metadata = {0};
    if (fstat(fd, &metadata) != 0) {
        perror("fstat");
        munmap(region, sizeof(*region));
        close(fd);
        shm_unlink(MBOX2_HOST_PROBE_SHM_NAME);
        return 5;
    }
    printf("engine_pid=%d\n", getpid());
    printf("shm_name=%s\n", MBOX2_HOST_PROBE_SHM_NAME);
    printf("created_mode=%04o\n", (unsigned)(metadata.st_mode & 0777));
    printf("generation=%llu\n", (unsigned long long)generation);
    fflush(stdout);

    int passed = 0;
    for (unsigned attempt = 0; attempt < 120; ++attempt) {
        const uint64_t marker = __atomic_load_n(&region->plugin_marker, __ATOMIC_ACQUIRE);
        if (marker == (PROBE_MARKER ^ generation)) {
            printf("host_pid=%llu\n", (unsigned long long)region->plugin_pid);
            printf("host_uid=%llu\n", (unsigned long long)region->plugin_uid);
            printf("host_marker=observed\n");
            printf("result=PASS\n");
            passed = 1;
            break;
        }
        struct timespec delay = {.tv_sec = 0, .tv_nsec = 250000000};
        nanosleep(&delay, NULL);
    }
    if (!passed) {
        printf("host_marker=missing\n");
        printf("result=HOST_ATTACH_TIMEOUT\n");
    }

    munmap(region, sizeof(*region));
    close(fd);
    shm_unlink(MBOX2_HOST_PROBE_SHM_NAME);
    return passed ? 0 : 1;
}
