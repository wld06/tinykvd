//
// Created by walid on 22/11/2026.
//

#ifndef TINYKVD_DYNAMIC_H
#define TINYKVD_DYNAMIC_H

# include  <stddef.h>

typedef struct {
    void * data;
    size_t elem_size;
    size_t len;
    size_t cap;
} DArray;

int da_init(DArray *darr, size_t elem_size);
DArray* da_create(size_t elem_size);
void da_destroy(DArray *darr);
int da_push(DArray *darr, const void *elem);
int da_push_many(DArray *darr, const void *elems, size_t len);
void *da_get(const DArray *darr, size_t idx);
int da_assign(DArray *darr, const void *elem, size_t idx);
int da_pop(DArray *darr);
int da_erase(DArray *darr, size_t idx, size_t len);
int da_resize(DArray *darr, size_t new_len, const void* fill);
void da_swap(DArray *a, DArray *b);
#endif //TINYKVD_DYNAMIC_H
