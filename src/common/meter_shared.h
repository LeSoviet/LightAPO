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
// Bump the magic when the shared layout changes so old files are reinitialized.
static const LONG LIGHTEQ_FLAT_MAGIC = 0x4C454652; // 'LEQF' v2
static const int LIGHTEQ_FLAT_RING_FRAMES = 240000; // 5 s at 48 kHz
static const DWORD LIGHTEQ_FLAT_HEARTBEAT_MS = 2000;

struct LightEqFlatShared {
    volatile LONG magic;
    volatile LONG active;
    volatile LONG sample_rate;
    volatile LONG channels;
    volatile LONG sequence;
    volatile LONG update_tick;
    volatile LONG write_lock;
    volatile LONG ref_count;
    // Last time the recorder touched the tap; 0 when nobody is recording.
    volatile LONG reader_tick;
    float samples[LIGHTEQ_FLAT_RING_FRAMES * 2];
};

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
