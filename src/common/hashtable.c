//
// Created by walid on 24/12/2026.
//

#include "hashtable.h"

#include <assert.h>
#include <stdlib.h>

static void h_inittab(HTab *htab, size_t n) {
    assert(n > 0 && ((n - 1) & n) == 0); // n must be power of 2
    htab->tab = (struct HNode **)calloc(n, sizeof(struct HNode *));
    htab->mask = n - 1;
    htab->size = 0;
}

static void h_inserttab(HTab *htab, struct HNode *node) {
    size_t pos = node->hcode & htab->mask;
    struct HNode *next = htab->tab[pos];
    node->next = next;
    htab->tab[pos] = node;
    htab->size++;
}

static struct HNode **h_lookup(HTab *htab, struct HNode *key, bool (*eq)(struct HNode *, struct HNode *)) {
    if (!htab->tab) {
        return NULL;
    }

    size_t pos = key->hcode & htab->mask;
    struct HNode **from = &htab->tab[pos];
    for (struct HNode *cur; (cur = *from) != NULL; from = &cur->next) {
        if (cur->hcode == key->hcode && eq(cur, key)) {
            return from;
        }
    }

    return NULL;
}

static struct HNode *h_detach(HTab *htab, struct HNode **from) {
    struct HNode *node = *from;
    *from = node->next;
    htab->size--;
    return node;
}

//
// REHASHING
//

static void hm_trigger_rehashing(HMap *hmap) {
    hmap->older =  hmap->newer;
    h_inittab(&hmap->newer, (hmap->newer.mask + 1) * 2);
    hmap->migrate_pos = 0;
}

static void hm_help_rehashing(HMap *hmap) {
    size_t nwork = 0;
    while (nwork < K_REHASHING_WORK && hmap->older.size > 0) {
        //find non-empty slot
        struct HNode **from = &hmap->older.tab[hmap->migrate_pos];
        if (!*from) {
            hmap->migrate_pos++;
            continue; // empty
        }

        h_inserttab(&hmap->newer, h_detach(&hmap->older, from));
        nwork++;
    }

    if (hmap->older.size == 0 && hmap->older.tab) {
        free(hmap->older.tab);
        hmap->older = (HTab){0};
    }
}

struct HNode *hm_lookup(HMap *hmap, struct HNode *key, bool (*eq)(struct HNode *, struct HNode *)) {
    hm_help_rehashing(hmap);

    struct HNode **from = h_lookup(&hmap->newer, key, eq);

    if (!from) {
        from = h_lookup(&hmap->older, key, eq);
    }

    return from ? *from : NULL;
}

void hm_insert(HMap *hmap, struct HNode *node) {
    if (!hmap->newer.tab) {
        h_inittab(&hmap->newer, 4);
    }

    h_inserttab(&hmap->newer, node);
    if (!hmap->older.tab) {
        size_t shreshold = (hmap->newer.mask + 1) * K_MAX_LOAD_FACTOR;
        if (hmap->newer.size >= shreshold) {
            hm_trigger_rehashing(hmap);
        }
    }
    hm_help_rehashing(hmap);
}

struct HNode *hm_delete(HMap *hmap, struct HNode *key, bool (*eq)(struct HNode *, struct HNode *)) {
    hm_help_rehashing(hmap);

    struct HNode **from = h_lookup(&hmap->newer, key, eq);
    if (from) {
        return h_detach(&hmap->newer, from);
    }

    from = h_lookup(&hmap->older, key, eq);
    if (from) {
        return h_detach(&hmap->older, from);
    }

    return NULL;
}

uint64_t hash_bytes(const uint8_t *data,  size_t len) {
    // FNV implementation

    uint64_t h = 0xcbf29ce484222325ULL; // offset basis

    for (size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}