//
// Created by walid on 14/11/2026.
//

#include <assert.h>

#include "../common/dynamic.h"
#include "../common/error.h"
#include "../common/connection.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h>
#include <unistd.h>
#include <poll.h>
#include <fcntl.h>

#define PORT 1234
#define WILDCARD_IP 0

static void fd_set_nb(int fd) {
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
}

static Conn *handle_accept(int fd) {
    //accept
    struct sockaddr_in client_addr = {0};
    socklen_t addrlen = sizeof(client_addr);
    int connfd = accept(fd, (struct sockaddr *)&client_addr, &addrlen);

    if (connfd < 0) {
        return NULL;
    }

    // set new conn to nonblocking mode
    fd_set_nb(connfd);

    Conn *conn = calloc(1, sizeof(Conn));

    if (conn == NULL) {
        close(connfd);
        return NULL;
    }

    int ri1 = da_init(&conn->darr_outgoing, sizeof(uint8_t));
    int ri2 = da_init(&conn->darr_incoming, sizeof(uint8_t));

    if (ri1 != 0 || ri2 != 0) {
        free(conn->darr_outgoing.data);
        free(conn->darr_incoming.data);
        close(connfd);
        free(conn);

        return NULL;
    }

    conn->fd = connfd;
    conn->want_read = true; // read the first request
    return conn;
}

static void buf_append(DArray *buf, const uint8_t *data, size_t len) {
    da_push_many(buf, data, len);
}

static void buf_consume(DArray *buf, size_t n) {
    da_erase(buf, 0, n);
}

//process 1 request if there is enough data
static bool try_one_request(Conn *conn) {
    //try pars e accumulated buffer
    //message header
    if (conn->darr_incoming.len < 4 ) {
        return false; //want read
    }

    uint32_t len = 0; //len of the message
    memcpy(&len, conn->darr_incoming.data, 4);

    if (len > K_MAX_MSG) {
        conn->want_close = true;
        return false; //want close
    }

    //message body

    if (4 + len > conn->darr_incoming.len) {
        return false; //want read | still info that has to come
    }

    const uint8_t *request = da_get(&conn->darr_incoming, 4);

    //process  message
    //generate response (echo)

    buf_append(&conn->darr_outgoing, (uint8_t *)&len, 4);
    buf_append(&conn->darr_outgoing, request, len);

    //remove message from incoming
    buf_consume(&conn->darr_incoming, 4 + len);

    return true;
}

static void handle_write(Conn *conn) {
    assert(conn->darr_outgoing.len > 0);
    ssize_t rv = write(conn->fd, conn->darr_outgoing.data, conn->darr_outgoing.len);

    if (rv < 0 && errno == EAGAIN) {
        return; //actually not ready for write
    }

    if (rv <= 0) {
        conn->want_close = true;
        return;
    }

    buf_consume(&conn->darr_outgoing, (size_t)rv);

    if (conn->darr_outgoing.len == 0) { //nothing more to  say
        conn->want_read = true;
        conn->want_write = false;
    } else {
        conn->want_read = false;
        conn->want_write = true;
    }
}

static void handle_read(Conn *conn) {
    //nonblocking read
    uint8_t buf[64 * 1024];
    ssize_t rv = read(conn->fd, buf, sizeof(buf));

    if (rv <= 0) {
        conn->want_close = true;
        return;
    }

    buf_append(&conn->darr_incoming, buf, (size_t)rv);

    //parse accumulated buffer
    // process parsed messages
    // remove the message from incoming
    while (try_one_request(conn)) {

    }

    // update readiness
    if (conn->darr_outgoing.len > 0) { //has a response
        conn->want_read = false;
        conn->want_write = true;
        handle_write(conn); //socket is likely ready to write
    } else {
        conn->want_read = true;
        conn->want_write = false;
    }
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    //socket option
    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    //bind address
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(WILDCARD_IP);
    int rv = bind(fd, (const struct sockaddr *)&addr, sizeof(addr));
    if (rv) { die("bind()"); }

    fd_set_nb(fd);

    rv = listen(fd, SOMAXCONN);

    if (rv == -1) {
        die("listen()");
    }

    //map of all client connections
    DArray* fd2conn = da_create(sizeof(Conn*));
    DArray* poll_args = da_create(sizeof(struct pollfd));

    while (1) {

        struct pollfd pfd = {.fd = fd, .events = POLLIN, .revents = 0};
        poll_args->len = 0;
        da_push(poll_args, &pfd);

        for (size_t i = 0; i < fd2conn->len; i++) {
            Conn **p = da_get(fd2conn, i);

            if (p == NULL) {
                break; //p is out of bounds of poll_args, normally should not happen
            }

            Conn *conn = *p;

            if (conn == NULL) {
                continue;
            }

            // only ask if there is a POLLERR
            struct pollfd pfd = {conn->fd, POLLERR, 0};

            //flags from the the applications intent
            if (conn->want_read) {
                pfd.events |= POLLIN; //now watches if there is POLLERR OR POLLIN
            }
            if (conn->want_write) {
                pfd.events |= POLLOUT;
            }

            da_push(poll_args, &pfd);
        }

        int rv = poll(poll_args->data, (nfds_t)poll_args->len, -1);

        if (rv < 0 && errno == EINTR) {
            continue; //not an error
        }
        if (rv < 0) {
            die("poll");
        }


        //handle listening socket
        struct pollfd *lsocket = da_get(poll_args, 0);
        if (lsocket->revents) {
            Conn *conn = handle_accept(fd);
            if (conn != NULL) {
                if (fd2conn->len <= (size_t)conn->fd) {
                    da_resize(fd2conn, conn->fd +1, 0);
                }
                da_assign(fd2conn, &conn, conn->fd);
            }
        }

        //handle connection sockets
        for (size_t i = 1; i < poll_args->len; i++) {
            struct pollfd *pfd = da_get(poll_args, i);
            uint32_t ready = pfd->revents;

            Conn **p = da_get(fd2conn, pfd->fd);

            if (p == NULL) {
                continue; //normally should not happen
            }

            Conn *conn = *p;

            if (conn == NULL) {
                continue;
            }

            if (ready & POLLIN) {
                handle_read(conn);
            }
            if (ready & POLLOUT) {
                handle_write(conn);
            }

            if (ready & POLLERR || conn->want_close) {
                close(conn->fd);
                free(conn->darr_incoming.data);
                free(conn->darr_outgoing.data);
                free(conn);

                *p = NULL; //frees fd2conn to not do a use-after-free
            }
        }
    }
}