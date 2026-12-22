#define NOMINMAX
#include "spectrum.h"
#include "audio_devices.h"
#include "audio_recorder.h"
#include "config_format.h"
#include "meter_shared.h"
#include "spectrum_logic.h"

#include <windows.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static HANDLE g_map = nullptr;
static LightEqFlatShared* g_flat = nullptr;
static LONG g_sequence = 0;
static ULONGLONG g_moved = 0, g_updated = 0, g_retry = 0;
static SpectrumLevels g_levels;

static void close_file()
{
    if (g_flat)
        UnmapViewOfFile(g_flat);
    if (g_map)
        CloseHandle(g_map);
    if (g_file != INVALID_HANDLE_VALUE)
        CloseHandle(g_file);
    g_flat = nullptr;
    g_map = nullptr;
    g_file = INVALID_HANDLE_VALUE;
}

static bool open_file()
{
    const std::wstring guid = default_output_guid();
    const std::wstring path = guid.empty() ? lighteq_flat_path() : lighteq_flat_path_for_endpoint(guid.c_str());
    g_file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER size = {};
    if (g_file != INVALID_HANDLE_VALUE && GetFileSizeEx(g_file, &size) && size.QuadPart >= (LONGLONG)sizeof(LightEqFlatShared))
        g_map = CreateFileMappingW(g_file, nullptr, PAGE_READWRITE, 0, sizeof(LightEqFlatShared), nullptr);
    if (g_map)
        g_flat = (LightEqFlatShared*)MapViewOfFile(g_map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(LightEqFlatShared));
    if (!g_flat || g_flat->magic != LIGHTEQ_FLAT_MAGIC) {
        close_file();
        return false;
    }
    g_sequence = g_flat->sequence;
    return true;
}

bool spectrum_update()
{
    const ULONGLONG now = GetTickCount64();
    const double seconds = (now - g_updated) / 1000.0;
    g_updated = now;
    if (!g_flat && now >= g_retry && !open_file())
        g_retry = now + 1000;
    const bool was_empty = g_levels.empty();
    if (g_flat) {
        leqf_heartbeat(g_flat);
        const LONG sequence = g_flat->sequence, rate = g_flat->sample_rate;
        MemoryBarrier();
        if (sequence != g_sequence && rate >= 8000 && rate <= 192000) {
            g_sequence = sequence;
            g_moved = now;
            const int count = SpectrumLevels::frames(rate);
            static std::vector<float> sound;
            sound.resize((size_t)count * 2);
            const UINT32 start = (UINT32)sequence + LIGHTEQ_FLAT_RING_FRAMES - count;
            for (int i = 0; i < count; i++) {
                const UINT32 at = (start + i) % LIGHTEQ_FLAT_RING_FRAMES;
                sound[i * 2] = g_flat->samples[at * 2];
                sound[i * 2 + 1] = g_flat->samples[at * 2 + 1];
            }
            g_levels.update(sound.data(), rate, seconds);
            return true;
        }
        if (now - g_moved < 100)
            return false; // Windows hands over the sound in blocks
    }
    g_levels.fall(seconds);
    return !was_empty;
}

void spectrum_stop()
{
    if (!g_flat && g_levels.empty())
        return;
    if (g_flat && !recorder_is_recording()) { // the recorder uses the same file
        InterlockedExchange(&g_flat->recorder_tick, 0);
        memset(g_flat->samples, 0, sizeof(g_flat->samples));
    }
    close_file();
    g_levels = SpectrumLevels();
    g_retry = 0;
}

const std::vector<float>& spectrum_db()
{
    static const std::vector<float> none;
    return g_levels.empty() ? none : g_levels.db();
}
