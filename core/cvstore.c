#include "cvstore.h"
#include <string.h>

/* Page layout in words: magic, sequence, CVs, checksum */
#define MAGIC 0x44434331u
#define CV_WORDS (CV_COUNT / 4)
#define WORDS (CV_WORDS + 3)

static uint32_t mix(uint32_t h, uint32_t w)
{
    return (h ^ w) * 16777619u;
}

static bool valid(const cvstore_t *s, int p)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < WORDS - 1; i++) h = mix(h, s->page[p][i]);
    return s->page[p][0] == MAGIC && s->page[p][WORDS - 1] == h;
}

static bool blank(const cvstore_t *s, int p)
{
    for (unsigned i = 0; i < WORDS; i++)
        if (s->page[p][i] != 0xFFFFFFFFu) return false;
    return true;
}

bool cvstore_load(cvstore_t *s, uint8_t *cv)
{
    bool a = valid(s, 0), b = valid(s, 1);
    s->live = -1;
    s->seq = 0;
    if (!a && !b) return false;
    if (a && b) s->live = (int32_t)(s->page[1][1] - s->page[0][1]) > 0;
    else s->live = b;
    s->seq = s->page[s->live][1];
    for (unsigned i = 0; i < CV_WORDS; i++) {
        uint32_t w = s->page[s->live][2 + i];
        memcpy(cv + 4 * i, &w, 4);
    }
    return true;
}

bool cvstore_save(cvstore_t *s, const uint8_t *cv)
{
    int p = s->live == 0 ? 1 : 0;
    uint32_t h = 2166136261u;
    if (!blank(s, p)) s->erase(p);
    for (unsigned i = 0; i < WORDS - 1; i++) {
        uint32_t w;
        if (i == 0) w = MAGIC;
        else if (i == 1) w = s->seq + 1;
        else memcpy(&w, cv + 4 * (i - 2), 4);
        h = mix(h, w);
        s->program(p, i, w);
    }
    s->program(p, WORDS - 1, h);
    if (!valid(s, p)) return false;
    s->live = p;
    s->seq++;
    return true;
}

void cvstore_prepare(cvstore_t *s)
{
    int p = s->live == 0 ? 1 : 0;
    if (s->live >= 0 && !blank(s, p)) s->erase(p);
}
