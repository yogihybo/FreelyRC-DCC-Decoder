/* Momentum, speed curve and back-EMF speed control. Integer only: the
 * AT32F421 has no FPU. */
#ifndef THROTTLE_H
#define THROTTLE_H
#include "decoder.h"

#define FULL_SCALE 1024 /* duty and normalised back-EMF both run 0..1024 */
#define THROTTLE_PERIOD_MS 10

typedef struct {
    int32_t speed_q8; /* momentum state, speed steps x256, signed by direction */
    int32_t integral;
} throttle_t;

int32_t speed_curve(const uint8_t *cv, uint8_t speed);
/* Call every THROTTLE_PERIOD_MS. bemf is the last reading, 0..FULL_SCALE.
 * Returns signed duty, positive = forward. */
int32_t throttle_update(throttle_t *t, const decoder_t *d, int32_t bemf);
#endif
