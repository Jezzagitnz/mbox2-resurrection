#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define UNIX_SOCKET_PATH "/tmp/mbox2-hostprobe-unix.sock"

int main(void) {
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        fprintf(stderr, "UNTRUSTED_SOCKET_CLIENT: socket failed errno=%d\n", errno);
        return 2;
    }

    struct sockaddr_un address;
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strlcpy(address.sun_path, UNIX_SOCKET_PATH, sizeof(address.sun_path));
    address.sun_len = SUN_LEN(&address);
    if (connect(fd, (struct sockaddr *)&address, SUN_LEN(&address)) != 0) {
        fprintf(stderr, "UNTRUSTED_SOCKET_CLIENT: connect failed errno=%d\n", errno);
        close(fd);
        return 3;
    }

    const char hello = 'P';
    const ssize_t sent = send(fd, &hello, sizeof(hello), 0);\n    if (sent != (ssize_t)sizeof(hello)) {
        fprintf(stderr, "UNTRUSTED_SOCKET_CLIENT: send failed errno=%d\n", errno);
        close(fd);
        return 4;
    }

    char reply[16] = {0};
    const ssize_t count = recv(fd, reply, sizeof(reply) - 1, 0);
    close(fd);
    if (count <= 0) {
        fprintf(stderr, "UNTRUSTED_SOCKET_CLIENT: no response errno=%d\n", errno);
        return 5;
    }

    printf("untrusted_socket_reply=%s peer_uid=%u peer_pid=%d\n",
           reply, (unsigned)geteuid(), (int)getpid());
    if (strcmp(reply, "AUTH_NO") != 0) {
        fprintf(stderr, "UNTRUSTED_SOCKET_CLIENT: expected AUTH_NO\n");
        return 1;
    }
    puts("result=PASS_SAME_UID_WRONG_CODE_IDENTITY_REJECTED");
    return 0;
}
