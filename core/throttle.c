#include "throttle.h"

int32_t speed_curve(const uint8_t *cv, uint8_t speed)
{
    if (speed == 0) return 0;
    int32_t lo = cv[2 - 1];
    int32_t hi = cv[5 - 1] > 1 ? cv[5 - 1] : 255;
    int32_t mid = cv[6 - 1] > 1 ? cv[6 - 1] : (lo + hi) / 2;
    int32_t v; /* 0..255 in Q8 */
    if (speed <= 63) v = lo * 256 + (mid - lo) * 256 * (speed - 1) / 62;
    else v = mid * 256 + (hi - mid) * 256 * (speed - 63) / (SPEED_MAX - 63);
    v = v * FULL_SCALE / (255 * 256);
    return v < 1 ? 1 : v;
}

/* Q8 speed steps per period. S-9.2.2: CV x 0.896s for the whole range. */
static int32_t ramp(uint8_t cv)
{
    if (!cv) return SPEED_MAX * 256;
    int32_t r = (int32_t)SPEED_MAX * 256 * THROTTLE_PERIOD_MS / (cv * 896);
    return r ? r : 1;
}

int32_t throttle_update(throttle_t *t, const decoder_t *d, int32_t bemf)
{
    int32_t before = t->speed_q8;
    int32_t target = d->speed * 256 * (d->forward ? 1 : -1);

    if (d->estop) {
        t->speed_q8 = 0;
    } else {
        /* A direction change ramps down to zero first, then up again */
        bool reversing = (before > 0 && target < 0) || (before < 0 && target > 0);
        int32_t goal = reversing ? 0 : target;
        int32_t mag = before < 0 ? -before : before;
        int32_t gmag = goal < 0 ? -goal : goal;
        if (gmag > mag) {
            mag += ramp(d->cv[3 - 1]);
            if (mag > gmag) mag = gmag;
        } else {
            mag -= ramp(d->cv[4 - 1]);
            if (mag < gmag) mag = gmag;
        }
        t->speed_q8 = (before < 0 || (before == 0 && target < 0)) ? -mag : mag;
    }

    int32_t mag = t->speed_q8 < 0 ? -t->speed_q8 : t->speed_q8;
    int32_t set = speed_curve(d->cv, (uint8_t)((mag + 255) / 256));
    if (set == 0) {
        t->integral = 0;
        return 0;
    }

    /* Gains in 1/256ths. The defaults are guesses: tune on a real motor. */
    int32_t kp = d->cv[CV_KP - 1] * 4, ki = d->cv[CV_KI - 1];
    int32_t err = set - bemf;
    int32_t trial = t->integral + err * ki;
    int32_t duty = set + (err * kp + trial) / 256;
    /* Anti-windup: only integrate while the output is not saturated */
    if ((duty < FULL_SCALE || err < 0) && (duty > 0 || err > 0)) t->integral = trial;
    if (duty > FULL_SCALE) duty = FULL_SCALE;
    if (duty < 0) duty = 0;
    return t->speed_q8 < 0 ? -duty : duty;
}
