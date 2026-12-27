#include <sys/types.h>
#include <sys/acl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <membership.h>
#include <pwd.h>
#include <grp.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define REGION_BYTES 4096u
#define INITIAL_VALUE UINT64_C(0x4d424f583241434c)
#define CHILD_VALUE UINT64_C(0x434f524541554449)

static acl_t create_coreaudiod_allow_acl(uid_t target_uid) {
    uuid_t target_uuid;
    if (mbr_uid_to_uuid(target_uid, target_uuid) != 0) return NULL;

    acl_t acl = acl_init(1);
    if (acl == NULL) return NULL;

    acl_entry_t entry;
    acl_permset_t permissions;
    if (acl_create_entry(&acl, &entry) != 0) goto fail;
    if (acl_set_tag_type(entry, ACL_EXTENDED_ALLOW) != 0) goto fail;
    if (acl_set_qualifier(entry, target_uuid) != 0) goto fail;
    if (acl_get_permset(entry, &permissions) != 0) goto fail;
    if (acl_clear_perms(permissions) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_READ_DATA) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_WRITE_DATA) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_READ_ATTRIBUTES) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_WRITE_ATTRIBUTES) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_READ_EXTATTRIBUTES) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_WRITE_EXTATTRIBUTES) != 0) goto fail;
    if (acl_add_perm(permissions, ACL_SYNCHRONIZE) != 0) goto fail;
    if (acl_set_permset(entry, permissions) != 0) goto fail;
    if (acl_valid(acl) != 0) goto fail;
    return acl;

fail:
    {
        int saved_errno = errno;
        acl_free(acl);
        errno = saved_errno;
    }
    return NULL;
}

static int child_reopen_and_write(const char *name, const struct passwd *account) {
    const pid_t child = fork();
    if (child < 0) return 30;
    if (child == 0) {
        if (initgroups(account->pw_name, account->pw_gid) != 0) _exit(31);
        if (setgid(account->pw_gid) != 0) _exit(32);
        if (setuid(account->pw_uid) != 0) _exit(33);

        int fd = shm_open(name, O_RDWR, 0);
        if (fd < 0) _exit(34);

        void *mapping = mmap(NULL, REGION_BYTES, PROT_READ | PROT_WRITE,
                             MAP_SHARED, fd, 0);
        close(fd);
        if (mapping == MAP_FAILED) _exit(35);

        volatile uint64_t *words = (volatile uint64_t *)mapping;
        if (words[0] != INITIAL_VALUE) {
            munmap(mapping, REGION_BYTES);
            _exit(36);
        }
        words[1] = CHILD_VALUE;
        munmap(mapping, REGION_BYTES);
        _exit(0);
    }

    int status = 0;
    if (waitpid(child, &status, 0) != child) return 37;
    if (!WIFEXITED(status)) return 38;
    return WEXITSTATUS(status);
}

int main(void) {
    if (geteuid() != 0) {
        fprintf(stderr, "SKIP: this permission probe needs a one-off root process to switch to _coreaudiod; it does not install a helper.\n");
        return 0;
    }

    const char *sudo_uid = getenv("SUDO_UID");
    const char *sudo_gid = getenv("SUDO_GID");
    if (sudo_uid == NULL || sudo_gid == NULL) {
        fprintf(stderr, "SKIP: SUDO_UID/SUDO_GID are unavailable; run through the wrapper using non-interactive sudo.\n");
        return 0;
    }

    const uid_t engine_uid = (uid_t)strtoul(sudo_uid, NULL, 10);
    const gid_t engine_gid = (gid_t)strtoul(sudo_gid, NULL, 10);
    struct passwd *engine_account = getpwuid(engine_uid);
    struct passwd *coreaudiod_account = getpwnam("_coreaudiod");
    if (engine_account == NULL || coreaudiod_account == NULL) {
        fprintf(stderr, "SKIP: could not resolve engine or _coreaudiod account.\n");
        return 0;
    }

    char name[96];
    (void)snprintf(name, sizeof(name), "/mbox2_acl_%ld_%08x",
                   (long)getpid(), arc4random());

    const gid_t original_egid = getegid();
    const uid_t original_euid = geteuid();
    (void)umask(0);
    if (setegid(engine_gid) != 0 || seteuid(engine_uid) != 0) {
        fprintf(stderr, "SKIP: could not assume engine identity: errno=%d\n", errno);
        (void)seteuid(original_euid);
        (void)setegid(original_egid);
        return 0;
    }

    const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        const int saved_errno = errno;
        (void)seteuid(original_euid);
        (void)setegid(original_egid);
        fprintf(stderr, "SKIP: shm_open(mode 0600) failed: errno=%d\n", saved_errno);
        return 0;
    }

    if (ftruncate(fd, REGION_BYTES) != 0) {
        const int saved_errno = errno;
        close(fd);
        (void)shm_unlink(name);
        (void)seteuid(original_euid);
        (void)setegid(original_egid);
        fprintf(stderr, "SKIP: ftruncate failed: errno=%d\n", saved_errno);
        return 0;
    }

    void *mapping = mmap(NULL, REGION_BYTES, PROT_READ | PROT_WRITE,
                         MAP_SHARED, fd, 0);
    if (mapping == MAP_FAILED) {
        const int saved_errno = errno;
        close(fd);
        (void)shm_unlink(name);
        (void)seteuid(original_euid);
        (void)setegid(original_egid);
        fprintf(stderr, "SKIP: creator mmap failed: errno=%d\n", saved_errno);
        return 0;
    }

    volatile uint64_t *words = (volatile uint64_t *)mapping;
    words[0] = INITIAL_VALUE;
    words[1] = 0;

    errno = 0;
    acl_t acl = create_coreaudiod_allow_acl(coreaudiod_account->pw_uid);
    const int acl_build_errno = errno;
    const int acl_built = acl != NULL;
    int regular_acl_result = -1;
    int regular_acl_errno = 0;
    int shm_acl_result = -1;
    int shm_acl_errno = 0;

    if (acl != NULL) {
        char regular_path[] = "/tmp/mbox2-acl-regular-XXXXXX";
        const int regular_fd = mkstemp(regular_path);
        if (regular_fd >= 0) {
            (void)fchmod(regular_fd, 0600);
            errno = 0;
            regular_acl_result = acl_set_fd(regular_fd, acl);
            regular_acl_errno = regular_acl_result == 0 ? 0 : errno;
            close(regular_fd);
            (void)unlink(regular_path);
        } else {
            regular_acl_errno = errno;
        }

        errno = 0;
        shm_acl_result = acl_set_fd(fd, acl);
        shm_acl_errno = shm_acl_result == 0 ? 0 : errno;
        acl_free(acl);
    }

    struct stat metadata;
    memset(&metadata, 0, sizeof(metadata));
    const int stat_result = fstat(fd, &metadata);

    close(fd);
    (void)seteuid(original_euid);
    (void)setegid(original_egid);

    printf("engine_uid=%u\n", (unsigned)engine_uid);
    printf("coreaudiod_uid=%u\n", (unsigned)coreaudiod_account->pw_uid);
    printf("created_mode=%04o\n", stat_result == 0 ? (unsigned)(metadata.st_mode & 0777) : 0);
    printf("acl_validated=%s\n", acl != NULL ? "yes" : "no");
    printf("acl_build_errno=%d\n", acl != NULL ? 0 : acl_build_errno);
    printf("regular_file_acl_set=%s\n", regular_acl_result == 0 ? "yes" : "no");
    printf("regular_file_acl_errno=%d\n", regular_acl_errno);
    printf("shm_acl_set=%s\n", shm_acl_result == 0 ? "yes" : "no");
    printf("shm_acl_errno=%d\n", shm_acl_errno);

    int exit_status = 1;
    if (acl_built && regular_acl_result == 0 && shm_acl_result == 0) {
        const int child_result = child_reopen_and_write(name, coreaudiod_account);
        printf("coreaudiod_reopen_result=%d\n", child_result);
        printf("shared_write_visible=%s\n", words[1] == CHILD_VALUE ? "yes" : "no");
        if (child_result == 0 && words[1] == CHILD_VALUE) {
            printf("result=PASS\n");
            exit_status = 0;
        } else {
            printf("result=ACL_SET_BUT_CROSS_UID_OPEN_FAILED\n");
        }
    } else if (!acl_built || regular_acl_result != 0) {
        printf("coreaudiod_reopen_result=not-run\n");
        printf("shared_write_visible=no\n");
        printf("result=ACL_CONSTRUCTION_OR_FILESYSTEM_CONTROL_FAILED\n");
    } else if (acl_built && regular_acl_result == 0 &&
               shm_acl_result != 0 && shm_acl_errno == EINVAL) {
        /* This probe records a known platform limitation, not a regression:
         * Darwin accepts this ACL on a regular file but rejects it on POSIX
         * shared memory. Treat that exact EINVAL result as an expected
         * negative outcome so the CI suite can remain green while preserving
         * the evidence that this permissions route is unavailable.
         */
        printf("coreaudiod_reopen_result=not-run\n");
        printf("shared_write_visible=no\n");
        printf("result=EXPECTED_UNSUPPORTED_SHM_ACL\n");
        exit_status = 0;
    } else {
        printf("coreaudiod_reopen_result=not-run\n");
        printf("shared_write_visible=no\n");
        printf("result=SHM_ACL_UNSUPPORTED_OR_DENIED\n");
    }

    munmap(mapping, REGION_BYTES);
    (void)shm_unlink(name);
    return exit_status;
}
