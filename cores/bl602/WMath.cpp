/*
 * WMath.cpp - Arduino math helper functions (map, random).
 *
 * randomSeed(0) seeds the PRNG using the BL602 hardware TRNG (hosal_rng).
 *
 * Ported/adapted under Apache-2.0 from XEMOWO/AiWB2-BL602-Arduino-Core.
 */
#include "Arduino.h"

#include <stdlib.h>
#include <math.h>

extern "C" {
#include <hosal_rng.h>
}

long map(long x, long in_min, long in_max, long out_min, long out_max)
{
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

void randomSeed(unsigned long seed)
{
    if (seed == 0) {
        uint32_t r = 0;
        hosal_rng_init();
        hosal_random_num_read(&r, sizeof(r));
        seed = (unsigned long)r;
    }
    srand((unsigned int)seed);
}

long random(long howbig)
{
    if (howbig <= 0) {
        return 0;
    }
    return (long)(rand() % (unsigned long)howbig);
}

long random(long howsmall, long howbig)
{
    if (howsmall >= howbig) {
        return howsmall;
    }
    long diff = howbig - howsmall;
    return howsmall + random(diff);
}
