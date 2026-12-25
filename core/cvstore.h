/* Power-fail-safe CV storage across two flash pages. A new copy is written and
 * verified before the old one is erased. */
#ifndef CVSTORE_H
#define CVSTORE_H
#include "decoder.h"

typedef struct {
    const volatile uint32_t *page[2];
    void (*erase)(int page);
    void (*program)(int page, unsigned word, uint32_t value);
    int live; /* page holding the current copy, -1 = none */
    uint32_t seq;
} cvstore_t;

/* Loads the newest valid copy. Returns false (cv untouched) if there is none. */
bool cvstore_load(cvstore_t *s, uint8_t *cv);
bool cvstore_save(cvstore_t *s, const uint8_t *cv);
/* Erase the stale page ahead of time so that the next save is quick.
 * Call only when a CPU stall of some tens of ms is harmless. */
void cvstore_prepare(cvstore_t *s);
#endif
