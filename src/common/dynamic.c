//
// Created by walid on 22/11/2026.
//
#include "dynamic.h"
#include <stdlib.h>
#include <string.h>

#define DA_INITIAL_CAP 8

int da_init(DArray *darr, size_t elem_size) {
    if (darr == NULL) return -1;
    if (elem_size == 0) return -1;

    darr->elem_size = elem_size;
    darr->len = 0;
    darr->cap = DA_INITIAL_CAP;
    darr->data = malloc(darr->elem_size * darr->cap);


    if (darr->data == NULL) {
        return -1;
    }

    return 0;
}

DArray* da_create(size_t elem_size) {
    DArray *darr;
    darr = malloc(sizeof(DArray));
    if (darr == NULL) {
        return NULL;
    }

    int r = da_init(darr, elem_size);
    if (r != 0) {
        free(darr);
        return NULL;
    }

    return darr;
}

void da_destroy(DArray *darr) {

    if (darr == NULL) return;

    free(darr->data);
    free(darr);
}

int da_push(DArray *darr, const void *elem) {

    if (darr == NULL) return -1;
    if (elem == NULL) return -1;

    if (darr->len >= darr->cap) {
        void * tmp = realloc(darr->data, darr->cap * darr->elem_size * 2);

        if (tmp == NULL) {
            return -1;
        }

        darr->data = tmp;
        darr->cap *= 2;
    }

    void *dest = (char *)darr->data + darr->len * darr->elem_size;
    memcpy(dest, elem, darr->elem_size);

    darr->len++;
    return 0;
}

int da_push_many(DArray *darr, const void *elems, size_t len) {
    if (darr == NULL) return -1;
    if (elems == NULL) return -1;

    size_t needed = darr->len + len;

    if (needed >= darr->cap) {
        size_t new_cap = darr->cap * 2;
        while (new_cap < needed) {
            new_cap *= 2;
        }

        void * tmp = realloc(darr->data, new_cap * darr->elem_size);

        if (tmp == NULL) {
            return -1;
        }

        darr->data = tmp;
        darr->cap = new_cap;
    }

    void *dest = (char *)darr->data + darr->len * darr->elem_size;
    memcpy(dest, elems, len * darr->elem_size);

    darr->len += len;

    return 0;
}

void *da_get(const DArray *darr, size_t idx) {
    if (darr == NULL) return NULL;
    if (idx >= darr->len) return NULL;

    return (char *)darr->data + idx * darr->elem_size;
}

int da_assign(DArray *darr, const void *elem, size_t idx) {
    if (darr == NULL) return -1;
    if (elem == NULL) return -1;
    if (idx >= darr->len) return -1;

    void *dest = (char *)darr->data + idx * darr->elem_size;
    memcpy(dest, elem, darr->elem_size);

    return 0;
}

int da_erase(DArray *darr, size_t dest_idx, size_t len) {
    if (darr == NULL) return -1;
    if (dest_idx >= darr->len) return -1;

    size_t src_idx = dest_idx + len;
    if (src_idx > darr->len || len == 0) return -1;

    if (src_idx < darr->len){
        memmove(da_get(darr, dest_idx), //to
        da_get(darr, src_idx), //from
        (darr->len - src_idx)  * darr->elem_size); //how many elem left after (since dest_idx)
    }

    darr->len -= len;
    return 0;
}

int da_pop(DArray *darr) {
    if (darr == NULL) return -1;
    if (darr->len == 0) return -1;

    // no need to clear the bytes, anything at index >= len is considered free
    darr->len--;

    return 0;
}

int da_resize(DArray *darr, size_t new_len, const void* fill) {
    if (darr == NULL) return -1;

    if (new_len > darr->cap) {
        void* tmp = realloc(darr->data, new_len * darr->elem_size);
        if (tmp == NULL) {
            return -1;
        }
        darr->data = tmp;
        darr->cap = new_len;
    }

    if (fill != NULL) {
        for (size_t i = darr->len; i < new_len; i++) {
            void *dest = (char *)darr->data + i * darr->elem_size;
            memcpy(dest, fill, darr->elem_size);
        }
    } else {
        if (new_len > darr->len) {
            void *dest = (char *)darr->data + darr->len * darr->elem_size;
            memset(dest, 0, (new_len - darr->len) * darr->elem_size);
        }
    }

    darr->len = new_len;
    return 0;
}

void da_swap(DArray *a, DArray *b) {
    DArray tmp = *a;
    *a = *b;
    *b = tmp;
}