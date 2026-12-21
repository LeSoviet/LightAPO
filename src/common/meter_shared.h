#pragma once

#include <windows.h>
#include <string.h>

struct LightEqMeterShared {
    volatile LONG magic;
    volatile LONG active;
    volatile LONG peak_l_bits;
    volatile LONG peak_r_bits;
    volatile LONG max_l_bits;
    volatile LONG max_r_bits;
    volatile LONG clip_tick;
    volatile LONG update_tick;
    volatile LONG serial;
};

static const LONG LIGHTEQ_METER_MAGIC = 0x4C45514D; // 'LEQM'

inline LONG leqm_float_to_bits(float v)
{
    LONG b;
    memcpy(&b, &v, sizeof(b));
    return b;
}

inline float leqm_bits_to_float(LONG b)
{
    float v;
    memcpy(&v, &b, sizeof(v));
    return v;
}
