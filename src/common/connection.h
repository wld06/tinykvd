//
// Created by walid on 26/11/2026.
//

#ifndef TINYKVD_CONNECTION_H
#define TINYKVD_CONNECTION_H
#define K_MAX_MSG 4096

#include <stdbool.h>
#include "dynamic.h"
#include <stdint.h>


typedef struct {
    int fd;

    // application intention
    bool want_read;
    bool want_write;
    bool want_close;

    //buffer
    DArray darr_incoming;
    DArray darr_outgoing;
} Conn;

int32_t read_full(int fd, char *buf, size_t n);
int32_t write_all(int fd, const char *buf, size_t n);

#endif //TINYKVD_CONNECTION_H