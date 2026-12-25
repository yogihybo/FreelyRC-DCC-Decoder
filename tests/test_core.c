/* Host tests: real DCC waveforms go in as edge timings, state comes out. */
#include "../core/cvstore.h"
#include "../core/throttle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static decoder_t d;
static dcc_rx_t rx;
static uint32_t now_us;
static int acks, saves, packets, jitter;

static void ack(void) { acks++; }
static void save(const uint8_t *cv) { (void)cv; saves++; }

static void edge(uint32_t us)
{
    now_us += us;
    if (jitter) us += (uint32_t)(rand() % (2 * jitter + 1)) - (uint32_t)jitter;
    if (dcc_rx_edge(&rx, us)) {
        packets++;
        decoder_packet(&d, &rx.pkt, now_us / 1000);
    }
}
static void bit(int b) { edge(b ? 58 : 100); edge(b ? 58 : 100); }
static void raw(const uint8_t *b, int n, int preamble)
{
    for (int i = 0; i < preamble; i++) bit(1);
    for (int i = 0; i < n; i++) {
        bit(0);
        for (int k = 7; k >= 0; k--) bit(b[i] >> k & 1);
    }
    bit(1);
}
static void send(int n, const uint8_t *b)
{
    uint8_t t[8], x = 0;
    for (int i = 0; i < n; i++) x ^= t[i] = b[i];
    t[n] = x;
    raw(t, n + 1, 14);
}
#define SEND(...) do { const uint8_t b_[] = {__VA_ARGS__}; send(sizeof b_, b_); } while (0)

static void fresh(void)
{
    memset(&d, 0, sizeof d);
    d.ack = ack;
    d.cv_save = save;
    decoder_defaults(d.cv);
    decoder_init(&d);
    dcc_rx_init(&rx);
    acks = saves = packets = jitter = 0;
}

static void test_receiver(void)
{
    fresh(); SEND(3, 0x3F, 0x80 | 51);
    CHECK(packets == 1 && d.speed == 50 && d.forward);

    fresh(); edge(58); SEND(3, 0x3F, 51); /* start half a bit out of phase */
    CHECK(packets == 1 && d.speed == 50 && !d.forward);

    fresh(); { uint8_t b[] = {3, 0x3F, 0xB3, 0x00}; raw(b, 4, 14); } /* bad XOR */
    CHECK(packets == 0);

    fresh(); { uint8_t b[] = {3, 0x3F, 0xB3, 3 ^ 0x3F ^ 0xB3}; raw(b, 4, 8); } /* short preamble */
    CHECK(packets == 0);

    fresh(); edge(20); bit(0); edge(30000); SEND(3, 0x3F, 0xB3); /* glitch, then good */
    CHECK(packets == 1);

    fresh(); jitter = 5;
    for (int i = 0; i < 2000; i++) SEND(3, 0x3F, 0xB3);
    CHECK(packets == 2000);

    fresh(); /* random noise must never move the loco */
    for (int i = 0; i < 2000000; i++) edge((uint32_t)(rand() % 150) + 20);
    CHECK(d.speed == 0);
}

static void test_operations(void)
{
    fresh(); SEND(4, 0x3F, 0xB3); CHECK(d.speed == 0); /* other loco */
    SEND(3, 0x3F, 0x80 | 127); CHECK(d.speed == 126);
    SEND(3, 0x3F, 0x81); CHECK(d.speed == 0 && d.estop);
    SEND(3, 0x3F, 0x82); CHECK(d.speed == 1 && !d.estop);

    SEND(3, 0x7F); CHECK(d.speed == 126 && d.forward);  /* step 28 */
    SEND(3, 0x42); CHECK(d.speed == 5 && !d.forward);   /* step 1 */
    SEND(3, 0x70); CHECK(d.speed == 0 && !d.estop);
    SEND(3, 0x71); CHECK(d.estop);

    SEND(3, 0x91); CHECK(d.functions == 0x03); /* F0 F1 */
    SEND(3, 0xB8); CHECK(d.functions == (0x03 | 1u << 8));
    SEND(3, 0xA1); CHECK(d.functions & 1u << 9);
    SEND(3, 0xDE, 0x80); CHECK(d.functions & 1u << 20);
    SEND(3, 0xDF, 0x80); CHECK(d.functions & 1u << 28);
    SEND(3, 0x80); CHECK(!(d.functions & 0x1F) && (d.functions & 1u << 28));

    SEND(3, 0x3F, 0xB3); SEND(0, 0x71); CHECK(d.speed == 0 && d.estop); /* broadcast stop */
    SEND(3, 0x3F, 0xB3); SEND(0, 0x7F); CHECK(d.speed == 50); /* broadcast go: ignored */
    SEND(0, 0); CHECK(d.speed == 0 && d.functions == 0);

    fresh(); d.cv[28] |= 1; SEND(3, 0x3F, 0xB3); CHECK(!d.forward); /* CV29 reverse */

    fresh(); d.cv[28] |= 0x20; d.cv[16] = 192 + 4; d.cv[17] = 210; /* 1234 */
    SEND(3, 0x3F, 0xB3); CHECK(d.speed == 0);
    SEND(196, 210, 0x3F, 0xB3); CHECK(d.speed == 50);

    fresh(); d.cv[18] = 0x80 | 10; /* consist 10, reversed */
    SEND(3, 0x3F, 0xB3); CHECK(d.speed == 0);
    SEND(10, 0x3F, 0xB3); CHECK(d.speed == 50 && !d.forward);
    SEND(3, 0x90); CHECK(d.functions == 1);

    fresh(); SEND(3, 0x3F, 0xB3);
    decoder_tick(&d, now_us / 1000 + 4000); CHECK(d.speed == 50);
    decoder_tick(&d, now_us / 1000 + 6000); CHECK(d.speed == 0);
}

static void test_programming(void)
{
    fresh(); SEND(3, 0xEC, 2, 20); CHECK(d.cv[2] == 10); /* POM: one is not enough */
    SEND(3, 0xEC, 2, 20); CHECK(d.cv[2] == 20 && saves == 1 && acks == 0);
    SEND(3, 0xE8, 2, 0xF8); SEND(3, 0xE8, 2, 0xF8); CHECK(d.cv[2] == 21); /* set bit 0 */
    SEND(3, 0xEC, 0, 9); SEND(3, 0xEC, 0, 9); CHECK(d.cv[0] == 3); /* not own address */

    fresh(); SEND(0x7C, 0, 9); SEND(0x7C, 0, 9); CHECK(d.cv[0] == 3); /* no reset first */

    fresh(); SEND(0, 0); SEND(0, 0); SEND(0, 0);
    for (int i = 0; i < 5; i++) SEND(0x7C, 0, 42); /* write CV1 = 42 */
    CHECK(d.cv[0] == 42 && acks == 1 && saves == 1);
    SEND(0, 0); for (int i = 0; i < 5; i++) SEND(0x74, 0, 41); CHECK(acks == 1);
    SEND(0, 0); for (int i = 0; i < 5; i++) SEND(0x74, 0, 42); CHECK(acks == 2);

    int v = 0; /* read CV8 the way a command station does: bit by bit */
    for (int k = 0; k < 8; k++) {
        int a = acks;
        SEND(0, 0);
        for (int i = 0; i < 5; i++) SEND(0x78, 7, (uint8_t)(0xE8 | k));
        if (acks > a) v |= 1 << k;
    }
    CHECK(v == 13);
    SEND(0, 0); SEND(0x7C, 0, 0); SEND(0x7C, 0, 0); CHECK(d.cv[0] == 42); /* invalid address */
    SEND(0, 0); SEND(0x7C, 7, 8); SEND(0x7C, 7, 8); CHECK(d.cv[0] == 3);  /* factory reset */
}

static void test_throttle(void)
{
    throttle_t t = {0};
    fresh();
    int32_t last = 0;
    for (int s = 0; s <= SPEED_MAX; s++) {
        int32_t v = speed_curve(d.cv, (uint8_t)s);
        CHECK(v >= last); last = v;
    }
    CHECK(speed_curve(d.cv, 0) == 0 && last == FULL_SCALE);

    /* Crude motor: back-EMF lags towards duty minus load */
    d.speed = 40; d.forward = true;
    int32_t want = speed_curve(d.cv, 40);
    double emf = 0; int32_t duty = 0;
    for (int load = 50; load <= 250; load += 200) {
        for (int i = 0; i < 1500; i++) {
            duty = throttle_update(&t, &d, (int32_t)emf);
            double drive = duty - load; if (drive < 0) drive = 0;
            emf += (drive - emf) * 0.1;
        }
        CHECK(abs((int)emf - want) <= 5); /* holds speed under either load */
    }

    fresh(); memset(&t, 0, sizeof t); d.speed = 126; /* CV3=10 -> about 9s to full */
    int n = 0; while (t.speed_q8 < 126 * 256 && n < 5000) { throttle_update(&t, &d, 0); n++; }
    CHECK(n > 850 && n < 950);
    d.forward = false; duty = throttle_update(&t, &d, 0); CHECK(duty > 0); /* no plug reversal */
    int32_t prev = t.speed_q8; int jump = 0;
    for (int i = 0; i < 3000; i++) {
        throttle_update(&t, &d, 0);
        if (abs(t.speed_q8 - prev) > 256) jump = 1;
        prev = t.speed_q8;
    }
    CHECK(!jump && t.speed_q8 == -126 * 256);
    d.estop = true; CHECK(throttle_update(&t, &d, 500) == 0);
}

/* Simulated flash that loses power after a set number of operations */
static uint32_t flash[2][256];
static int budget, bad_program;
static void f_erase(int p) { if (budget-- > 0) memset(flash[p], 0xFF, sizeof flash[p]); }
static void f_prog(int p, unsigned w, uint32_t v)
{
    if (budget-- <= 0) return;
    if (flash[p][w] != 0xFFFFFFFFu) bad_program++;
    flash[p][w] &= v;
}

static void test_cvstore(void)
{
    cvstore_t s = {{flash[0], flash[1]}, f_erase, f_prog, 0, 0};
    uint8_t a[CV_COUNT], b[CV_COUNT];
    memset(flash, 0xFF, sizeof flash);
    budget = 1 << 30;
    CHECK(!cvstore_load(&s, b));
    decoder_defaults(a);
    for (int i = 0; i < 20; i++) {
        a[2] = (uint8_t)i;
        CHECK(cvstore_save(&s, a));
        if (i & 1) cvstore_prepare(&s);
        CHECK(cvstore_load(&s, b) && !memcmp(a, b, CV_COUNT));
    }
    /* Cut the power at every possible point: old or new CVs, never garbage */
    int bad = 0;
    for (int cut = 0; cut < 75; cut++) {
        uint8_t old[CV_COUNT];
        budget = 1 << 30;
        cvstore_load(&s, old);
        memcpy(a, old, CV_COUNT);
        a[2] = (uint8_t)(old[2] + 1);
        budget = cut;
        cvstore_save(&s, a);
        cvstore_prepare(&s);
        budget = 1 << 30;
        if (!cvstore_load(&s, b) || (memcmp(b, a, CV_COUNT) && memcmp(b, old, CV_COUNT))) bad++;
    }
    CHECK(bad == 0 && bad_program == 0);
}

int main(void)
{
    srand(1);
    test_receiver(); test_operations(); test_programming(); test_throttle(); test_cvstore();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
