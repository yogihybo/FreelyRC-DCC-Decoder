/* DCC receiver: edge intervals in, checked packets out. No hardware access. */
#ifndef DCC_RX_H
#define DCC_RX_H
#include <stdbool.h>
#include <stdint.h>

#define DCC_MAX_BYTES 7 /* includes the XOR byte */

typedef struct {
    uint8_t len; /* includes the XOR byte */
    uint8_t data[DCC_MAX_BYTES];
} dcc_packet_t;

typedef struct {
    int8_t half; /* pending half-bit: -1 none, else 0 or 1 */
    uint8_t state;
    uint8_t ones;
    uint8_t nbits;
    uint8_t shift;
    uint8_t xorsum;
    dcc_packet_t pkt;
} dcc_rx_t;

void dcc_rx_init(dcc_rx_t *rx);
/* Feed the time between two consecutive edges (either polarity).
 * Returns true when rx->pkt holds a complete packet with a good checksum. */
bool dcc_rx_edge(dcc_rx_t *rx, uint32_t us);
#endif
