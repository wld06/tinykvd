//
// Created by walid on 24/12/2026.
//

#ifndef TINYKVD_HASHTABLE_H
#define TINYKVD_HASHTABLE_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define K_MAX_LOAD_FACTOR 8
#define K_REHASHING_WORK 128

struct HNode  {
    struct HNode *next;
    uint64_t hcode; //hash value
} ;

typedef struct {
    struct HNode **tab; //array of slots
    size_t mask; // power of 2 array size, 2^n -1
    size_t size;
} HTab;

// rehashing
typedef struct {
    HTab newer;
    HTab older;
    size_t migrate_pos;
} HMap;

struct HNode *hm_lookup(HMap *hmap, struct HNode *key, bool (*eq)(struct HNode *, struct HNode *));
void hm_insert(HMap *hmap, struct HNode *node);
struct HNode *hm_delete(HMap *hmap, struct HNode *key, bool (*eq)(struct HNode *, struct HNode *));
uint64_t hash_bytes(const uint8_t *data,  size_t len);


#endif //TINYKVD_HASHTABLE_H
