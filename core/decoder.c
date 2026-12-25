#include "decoder.h"
#include <string.h>

#define CV(n) (d->cv[(n) - 1])
#define SERVICE_WINDOW_MS 40

void decoder_defaults(uint8_t *cv)
{
    memset(cv, 0, CV_COUNT);
    cv[1 - 1] = 3;    /* short address */
    cv[2 - 1] = 4;    /* start speed */
    cv[3 - 1] = 10;   /* acceleration */
    cv[4 - 1] = 8;    /* deceleration */
    cv[5 - 1] = 0;    /* top speed, 0 = full */
    cv[6 - 1] = 0;    /* mid speed, 0 = linear */
    cv[7 - 1] = 1;    /* version (read only) */
    cv[8 - 1] = 13;   /* manufacturer: DIY / public domain (read only) */
    cv[11 - 1] = 5;   /* stop after this many seconds without a packet */
    cv[17 - 1] = 192; /* long address */
    cv[18 - 1] = 128;
    cv[29 - 1] = 2;   /* 28/128 steps, short address */
    cv[CV_EMF_DELAY - 1] = 40;
    cv[CV_EMF_SCALE - 1] = 0;
    cv[CV_KP - 1] = 96;
    cv[CV_KI - 1] = 40;
    cv[CV_TRIP - 1] = 100;
}

void decoder_init(decoder_t *d)
{
    d->speed = 0;
    d->forward = true;
    d->estop = false;
    d->functions = 0;
    d->service_armed = d->service_done = false;
    d->last_ms = 0;
    d->prev.len = 0;
}

static bool same(const dcc_packet_t *a, const dcc_packet_t *b)
{
    return a->len == b->len && memcmp(a->data, b->data, a->len) == 0;
}

/* Returns true if the write was accepted. */
static bool cv_write(decoder_t *d, unsigned n, uint8_t v)
{
    if (n < 1 || n > CV_COUNT || n == 7) return false;
    if (n == 8) {
        if (v != 8) return false;
        decoder_defaults(d->cv);
        d->cv_save(d->cv);
        return true;
    }
    if (n == 1 && (v < 1 || v > 127)) return false;
    if (n == 17 && (v < 192 || v > 231)) return false;
    if (CV(n) != v) { /* avoid needless flash wear */
        CV(n) = v;
        d->cv_save(d->cv);
    }
    return true;
}

/* op: 1 verify byte, 2 bit manipulation, 3 write byte. True = acknowledge. */
static bool cv_access(decoder_t *d, uint8_t op, unsigned n, uint8_t v)
{
    if (n < 1 || n > CV_COUNT) return false;
    if (op == 1) return CV(n) == v;
    if (op == 3) return cv_write(d, n, v);
    if (op == 2 && (v & 0xE0) == 0xE0) {
        uint8_t mask = (uint8_t)(1u << (v & 7));
        bool bit = v & 8;
        if (v & 0x10) return cv_write(d, n, bit ? CV(n) | mask : CV(n) & (uint8_t)~mask);
        return !!(CV(n) & mask) == bit;
    }
    return false;
}

static void set_speed(decoder_t *d, uint8_t speed, bool estop, bool forward, bool flip)
{
    if (CV(29) & 1) forward = !forward;
    if (flip) forward = !forward;
    d->speed = speed;
    d->estop = estop;
    d->forward = forward;
}

static void speed_128(decoder_t *d, uint8_t b, bool flip)
{
    uint8_t s = b & 0x7F;
    set_speed(d, s > 1 ? s - 1 : 0, s == 1, b & 0x80, flip);
}

static void speed_28(decoder_t *d, uint8_t b, bool flip)
{
    uint8_t s = b & 0x0F, step, out = 0;
    if (s > 1) {
        if (CV(29) & 2) { /* 28 steps: C is the least significant bit */
            step = (uint8_t)((s << 1 | (b >> 4 & 1)) - 3); /* 1..28 */
            out = (uint8_t)((step * SPEED_MAX + 14) / 28);
        } else { /* 14 steps: C is the headlight */
            step = s - 1; /* 1..14 */
            out = (uint8_t)(step * SPEED_MAX / 14);
        }
    }
    if (!(CV(29) & 2)) d->functions = (d->functions & ~1u) | (b >> 4 & 1);
    set_speed(d, out, s == 1, b & 0x20, flip);
}

static void set_functions(decoder_t *d, uint32_t mask, uint32_t bits)
{
    d->functions = (d->functions & ~mask) | (bits & mask);
}

static void instruction(decoder_t *d, const dcc_packet_t *p, uint8_t i, bool consist)
{
    uint8_t n = (uint8_t)(p->len - 1 - i); /* instruction bytes, without XOR */
    const uint8_t *b = &p->data[i];
    bool in_consist = CV(19) & 0x7F;
    bool speed_ok = consist || !in_consist;
    bool flip = consist && (CV(19) & 0x80);
    if (n < 1) return;

    if (b[0] == 0x3F && n == 2) {
        if (speed_ok) speed_128(d, b[1], flip);
    } else if ((b[0] & 0xC0) == 0x40 && n == 1) {
        if (speed_ok) speed_28(d, b[0], flip);
    } else if (consist) {
        /* functions and CVs are taken from the loco's own address only */
    } else if ((b[0] & 0xE0) == 0x80 && n == 1) {
        uint32_t f = (uint32_t)(b[0] & 0x0F) << 1 | (b[0] >> 4 & 1);
        set_functions(d, (CV(29) & 2) ? 0x1F : 0x1E, f);
    } else if ((b[0] & 0xF0) == 0xB0 && n == 1) {
        set_functions(d, 0xFu << 5, (uint32_t)b[0] << 5);
    } else if ((b[0] & 0xF0) == 0xA0 && n == 1) {
        set_functions(d, 0xFu << 9, (uint32_t)b[0] << 9);
    } else if (b[0] == 0xDE && n == 2) {
        set_functions(d, 0xFFu << 13, (uint32_t)b[1] << 13);
    } else if (b[0] == 0xDF && n == 2) {
        set_functions(d, 0xFFu << 21, (uint32_t)b[1] << 21);
    } else if ((b[0] & 0xF0) == 0xE0 && n == 3) {
        /* Programming on the main: needs two identical packets in a row */
        if (same(p, &d->prev)) {
            uint8_t op = b[0] >> 2 & 3;
            unsigned cv = ((b[0] & 3u) << 8 | b[1]) + 1u;
            bool own_addr = cv == 1 || cv == 17 || cv == 18;
            if (op != 1 && !own_addr) cv_access(d, op, cv, b[2]);
            d->prev.len = 0;
        } else {
            d->prev = *p;
        }
        return;
    }
    d->prev.len = 0;
}

void decoder_packet(decoder_t *d, const dcc_packet_t *p, uint32_t now)
{
    const uint8_t *b = p->data;

    if (b[0] == 0xFF) return; /* idle */

    if (p->len == 3 && b[0] == 0 && b[1] == 0) { /* reset */
        d->speed = 0;
        d->estop = true;
        d->functions = 0;
        d->service_armed = true;
        d->service_done = false;
        d->service_ms = d->last_ms = now;
        d->prev.len = 0;
        return;
    }

    if (d->service_armed && now - d->service_ms <= SERVICE_WINDOW_MS
        && p->len == 4 && (b[0] & 0xF0) == 0x70) {
        /* Direct-mode CV access: act once, on the second identical packet */
        d->service_ms = now;
        if (!same(p, &d->prev)) {
            d->prev = *p;
            d->service_done = false;
        } else if (!d->service_done) {
            d->service_done = true;
            if (cv_access(d, b[0] >> 2 & 3, ((b[0] & 3u) << 8 | b[1]) + 1u, b[2]))
                d->ack();
        }
        return;
    }
    d->service_armed = false;

    if (b[0] == 0) { /* broadcast: only speed commands, and only to stop */
        d->last_ms = now;
        if (p->len == 3 && (b[1] & 0xC0) == 0x40 && (b[1] & 0x0F) <= 1) {
            d->speed = 0;
            d->estop = b[1] & 1;
        }
        return;
    }

    bool use_long = CV(29) & 0x20;
    uint8_t consist = CV(19) & 0x7F;
    if (consist && b[0] == consist) {
        d->last_ms = now;
        instruction(d, p, 1, true);
    } else if (b[0] >= 192 && b[0] <= 231) {
        if (use_long && b[0] == CV(17) && b[1] == CV(18)) {
            d->last_ms = now;
            instruction(d, p, 2, false);
        }
    } else if (b[0] < 128 && !use_long && b[0] == CV(1)) {
        d->last_ms = now;
        instruction(d, p, 1, false);
    }
}

void decoder_tick(decoder_t *d, uint32_t now)
{
    if (CV(11) && now - d->last_ms > CV(11) * 1000u) d->speed = 0;
}
