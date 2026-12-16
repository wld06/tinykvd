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

typedef struct {
    uint32_t status;
    DArray data;
} Response;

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

static bool read_u32(const uint8_t **cur, const uint8_t *end ,uint32_t *out) {
    if ((size_t)(end - *cur) < 4) {
        return false;
    }

    memcpy(out, *cur, 4);
    *cur += 4;
    return true;
}

static bool read_str(const uint8_t **cur, const uint8_t *end ,size_t size, DArray *str_out) {
    if ((size_t)(end - *cur) < size) {
        return false;
    }
    if (da_push_many(str_out, *cur, size) != 0) {
        return false;
    }
    *cur += size;
    return true;
}

static int32_t parse_req(const uint8_t *data, size_t size, DArray *out) {
    const uint8_t *end = data + size;
    uint32_t nstr = 0;

    if (!read_u32(&data, end, &nstr)) {
        return -1;
    }

    if (nstr > K_MAX_MSG) {
        return -1; // it hitted max cap
    }

    while (out->len < nstr) {
        uint32_t len = 0;
        if (!read_u32(&data, end, &len)) {
            return -1;
        }

        DArray str = {0};
        if (da_init(&str, 1) != 0) return -1;
        if (da_push(out, &str) != 0) {
            free(str.data);
            return -1;
        }

        if (!read_str(&data, end, len,da_get(out, out->len-1))) {
            return -1;
        }
    }

    if (data != end) {
        return -1;
    }

    return 0;
}

// PLACEHOLDER
typedef struct {
    DArray key;
    DArray data;
} Map;

static DArray g_data;

static bool str_eq_lit(const DArray *s, const char *lit) {
    if (memcmp(s->data, lit, strlen(lit)) == 0 ) {
        return true;
    }

    return false;
}

static bool str_comp(const DArray *s1, const DArray *s2) {
    if (memcmp(s1->data, s2->data, s2->len) == 0 ) {
        return true;
    }

    return false;
}

enum {
    RES_OK = 0,
    RES_ERR = 1,    // error
    RES_NX = 2,     // key not found
};

static Map* map_find(const DArray *inp_arr, size_t idx) {
    //find the value of  the key
    for (size_t i = 0; i < g_data.len; i++) {

        Map *m = da_get(&g_data, i);
        if (str_comp(&m->key, da_get(inp_arr, idx))) {
            return m;
        }
    }

    return NULL;
}

static void do_request(DArray *cmd, Response *out) {

    if (cmd->len == 2 && str_eq_lit(da_get(cmd, 0), "get")) {

        DArray *value = NULL;
        Map *m = NULL;

        m = map_find(cmd, 1);
        if (m == NULL) {
            out->status = RES_NX;
            return;
        }

        value = &m->data;

        out->data.len = 0;
        da_push_many(&out->data, value->data, value->len);
    } else if (cmd->len == 3 && str_eq_lit(da_get(cmd, 0), "set")) {
        Map *m = NULL;

        m = map_find(cmd, 1);
        if (m == NULL) {
            Map local = {0};
            da_init(&local.data, 1);
            da_init(&local.key, 1);

            DArray *str = da_get(cmd, 1);
            da_push_many(&local.key, str->data, str->len);

            da_push(&g_data, &local);

            m = da_get(&g_data, g_data.len -1);
        }

        // swap
        DArray tmp = m->data;
        DArray *cmd_2 = da_get(cmd, 2);
        m->data = *cmd_2;
        *cmd_2 = tmp;
    } else if (cmd->len == 2 && str_eq_lit(da_get(cmd, 0), "del")) {
        Map *m = map_find(cmd, 1);

        if (m != NULL) {
            Map *init = (Map *)g_data.data;
            size_t idx = m - init;

            free(m->data.data);
            free(m->key.data);
            da_erase(&g_data, idx, 1);
        }
    } else {
        out->status = RES_ERR;       // unrecognized command
    }
}

static void make_response(const Response *resp, DArray *out) {
    uint32_t resp_len = 4 + (uint32_t)resp->data.len;

    buf_append(out, (const uint8_t *)&resp_len, 4);
    buf_append(out, (const uint8_t *)&resp->status, 4);
    buf_append(out, resp->data.data, resp->data.len);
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

    //in the original its a vector of strings,
    //so here is a darray with the pointer to a darray of characters (using that as string)
    DArray cmd = {0};
    da_init(&cmd, sizeof(DArray));

    if (parse_req(request, len, &cmd) < 0) {
        conn->want_close = true;

        // free cmd
        for (size_t i = 0; i < cmd.len; i++) {
            DArray *s = da_get(&cmd, i);
            free(s->data);
        }
        free(cmd.data);

        return false; //error
    }

    //generate response (echo)
    Response resp = {0};
    da_init(&resp.data, 1);

    do_request(&cmd, &resp);
    make_response(&resp, &conn->darr_outgoing);
    free(resp.data.data);

    // free cmd
    for (size_t i = 0; i < cmd.len; i++) {
        DArray *s = da_get(&cmd, i);
        free(s->data);
    }
    free(cmd.data);

    //buf_append(&conn->darr_outgoing, (uint8_t *)&len, 4);
    //buf_append(&conn->darr_outgoing, request, len);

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

    da_init(&g_data, sizeof(Map));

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