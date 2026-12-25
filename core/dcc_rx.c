#include "dcc_rx.h"
#include <string.h>

/* NMRA S-9.1 decoder limits: "1" half 52-64us, "0" half 90-10000us.
 * The windows are slightly wider to absorb capture jitter. */
#define ONE_MIN 48
#define ONE_MAX 70
#define ZERO_MIN 86
#define ZERO_MAX 10000
#define PREAMBLE_MIN 10

enum { PREAMBLE, BYTE, SEPARATOR };

static void restart(dcc_rx_t *rx)
{
    rx->state = PREAMBLE;
    rx->ones = 0;
}

void dcc_rx_init(dcc_rx_t *rx)
{
    memset(rx, 0, sizeof *rx);
    rx->half = -1;
}

static bool take_bit(dcc_rx_t *rx, uint8_t bit)
{
    switch (rx->state) {
    case PREAMBLE:
        if (bit) {
            if (rx->ones < 255) rx->ones++;
        } else if (rx->ones >= PREAMBLE_MIN) {
            rx->state = BYTE;
            rx->nbits = rx->shift = rx->xorsum = rx->pkt.len = 0;
        } else {
            rx->ones = 0;
        }
        return false;
    case BYTE:
        rx->shift = (uint8_t)(rx->shift << 1 | bit);
        if (++rx->nbits == 8) {
            rx->pkt.data[rx->pkt.len++] = rx->shift;
            rx->xorsum ^= rx->shift;
            rx->nbits = 0;
            rx->state = SEPARATOR;
        }
        return false;
    default: /* SEPARATOR: 0 = another byte follows, 1 = end of packet */
        if (bit) {
            restart(rx);
            rx->ones = 1; /* the end bit may count towards the next preamble */
            return rx->pkt.len >= 3 && rx->xorsum == 0;
        }
        if (rx->pkt.len >= DCC_MAX_BYTES) restart(rx);
        else rx->state = BYTE;
        return false;
    }
}

bool dcc_rx_edge(dcc_rx_t *rx, uint32_t us)
{
    int8_t h;
    if (us >= ONE_MIN && us <= ONE_MAX) h = 1;
    else if (us >= ZERO_MIN && us <= ZERO_MAX) h = 0;
    else {
        rx->half = -1;
        restart(rx);
        return false;
    }
    if (rx->half < 0) {
        rx->half = h;
        return false;
    }
    if (rx->half != h) {
        /* Halves disagree: we are paired half a bit out. Slip by one half.
         * That is normal at the end of a preamble, an error anywhere else. */
        rx->half = h;
        if (rx->state != PREAMBLE) restart(rx);
        return false;
    }
    rx->half = -1;
    return take_bit(rx, (uint8_t)h);
}
