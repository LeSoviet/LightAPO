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
    volatile LONG limiter_gr_bits;
    volatile LONG rms_l_bits;         // linear, about the last 300 ms
    volatile LONG rms_r_bits;
    volatile LONG lufs_short_bits;    // last 3 seconds; -200 = no value
    volatile LONG lufs_average_bits;  // since the last reset
    volatile LONG max_reset;          // the window adds 1 to ask for a reset
    volatile LONG lufs_reset;
};

static const LONG LIGHTEQ_METER_MAGIC = 0x4C455132; // 'LEQ2'
// One file per output, so two outputs playing at once do not mix their numbers.
// Bump the magic when the shared layout changes so old files are reinitialized.
// One ring per endpoint; no persistent write lock or reference count.
static const LONG LIGHTEQ_FLAT_MAGIC = 0x4C454633; // 'LEF3'
static const int LIGHTEQ_FLAT_RING_FRAMES = 240000; // 5 s at 48 kHz
static const DWORD LIGHTEQ_FLAT_HEARTBEAT_MS = 2000;

struct LightEqFlatShared {
    volatile LONG magic;
    volatile LONG active;
    volatile LONG sample_rate;
    volatile LONG channels;
    volatile LONG sequence;
    volatile LONG update_tick;
    volatile LONG recorder_tick; // recorder heartbeat, 0 = not recording
    float samples[LIGHTEQ_FLAT_RING_FRAMES * 2];
};

// The APO captures only while the heartbeat is recent, so a crashed recorder stops it.
inline void leqf_heartbeat(LightEqFlatShared* s)
{
    LONG now = (LONG)GetTickCount();
    InterlockedExchange(&s->recorder_tick, now ? now : 1);
}

inline bool leqf_recording(const LightEqFlatShared* s)
{
    LONG tick = s->recorder_tick;
    return tick != 0 && (DWORD)(GetTickCount() - (DWORD)tick) < LIGHTEQ_FLAT_HEARTBEAT_MS;
}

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
