//
// Created by walid on 14/11/2026.
//

#include "../common/dynamic.h"
#include "../common/error.h"
#include "../common/connection.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#define SERV_PORT 1234

static int32_t send_req(int fd, const DArray *cmd) {
    uint32_t len = 4;
    for (size_t i = 0; i < cmd->len; i++) {
        char *s = *(char **)da_get(cmd, i);
        len += 4 + strlen(s);
    }
    if (len > K_MAX_MSG) {
        return -1;
    }

    // length of msg
    char wbuf[4 + K_MAX_MSG];
    memcpy(&wbuf[0], &len, 4);

    //nsrt
    uint32_t n = cmd->len;
    memcpy(&wbuf[4], &n, 4);

    size_t cur = 8;
    for (size_t i = 0; i < cmd->len; i++) {
        char *d = *(char **)da_get(cmd, i);
        size_t dlen = strlen(d);
        uint32_t p = (uint32_t)dlen;
        memcpy(&wbuf[cur], &p, 4);
        memcpy(&wbuf[cur + 4], d, dlen);
        cur += 4 + dlen;
    }
    return write_all(fd, wbuf, 4 + len);
}

static int32_t read_res(int fd) {
    // 4 bytes header
    char rbuf[4 + K_MAX_MSG];
    errno = 0;
    int32_t err = read_full(fd, rbuf, 4);
    if (err) {
        msg(errno == 0 ? "EOF" : "read() error");
        return err;
    }

    uint32_t len = 0;
    memcpy(&len, rbuf, 4);
    if (len > K_MAX_MSG) {
        msg("too long");
        return -1;
    }

    //reply body
    err = read_full(fd, &rbuf[4], len);
    if (err) {
        msg("read() error");
        return err;
    }

    uint32_t rescode = 0;
    if (len < 4) {
        msg("bad response");
        return -1;
    }

    memcpy(&rescode, &rbuf[4], 4);
    printf("server says: [%u] %.*s\n", rescode, len - 4, &rbuf[8]);
    return 0;
}

int main(int argc, char **argv) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        die("socket()");
    }

    struct sockaddr_in serv_addr = {};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(SERV_PORT);
    serv_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); //127.0.0.1
    int rv = connect(fd, (const struct sockaddr *)&serv_addr, sizeof(serv_addr));
    if (rv) {
        die("connect");
    }

    DArray *cmd = da_create(sizeof(char *));
    for (int i = 1; i < argc; i++) {
        da_push(cmd, &argv[i]);
    }
    int32_t err = send_req(fd, cmd);

    da_destroy(cmd);

    if (err) {
        close(fd);
        die("send request");
        return 0;
    }
    err = read_res(fd);
    if (err) {
        close(fd);
        die("read request");
        return 0;
    }

    close(fd);
    return 0;

}
