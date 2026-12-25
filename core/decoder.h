/* DCC multifunction decoder logic: addressing, speed, functions, CVs. */
#ifndef DECODER_H
#define DECODER_H
#include "dcc_rx.h"

#define CV_COUNT 256 /* CV1..CV256, cv[n-1] */
#define SPEED_MAX 126

/* Manufacturer-specific CVs */
#define CV_EMF_DELAY 112 /* motor-off time before sampling back-EMF, x10us */
#define CV_EMF_SCALE 113 /* back-EMF ADC counts /16 at full speed, 0 = auto */
#define CV_KP 114        /* speed control gains */
#define CV_KI 115
#define CV_TRIP 116      /* overcurrent trip, ADC counts, 0 = off */

typedef struct {
    /* Supplied by the hardware layer */
    void (*cv_save)(const uint8_t *cv); /* cv[] changed: persist it */
    void (*ack)(void);                  /* service mode: 6ms, >=60mA pulse */

    uint8_t cv[CV_COUNT];
    uint8_t speed; /* requested, 0..SPEED_MAX */
    bool forward;
    bool estop; /* stop now, ignoring momentum */
    uint32_t functions; /* bit n = Fn */

    bool service_armed;
    uint32_t service_ms;
    bool service_done;
    uint32_t last_ms;
    dcc_packet_t prev; /* last CV packet, for the send-twice rule */
} decoder_t;

void decoder_defaults(uint8_t *cv);
void decoder_init(decoder_t *d);
void decoder_packet(decoder_t *d, const dcc_packet_t *p, uint32_t now_ms);
/* Call regularly: handles CV11 loss-of-signal stop. */
void decoder_tick(decoder_t *d, uint32_t now_ms);
#endif
