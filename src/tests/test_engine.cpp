#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "apo_engine.h"
#include "config_format.h"

int main(int argc, char** argv)
{
    const wchar_t* cfg_path = (argc > 1) ? L"C:\\ProgramData\\LightEQ\\config.txt" : lighteq_config_path();
    LightEqConfig cfg = default_lighteq_config();
    if (argc > 1) {
        wchar_t wpath[MAX_PATH] = {};
        MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, wpath, MAX_PATH);
        if (!load_lighteq_config(wpath, &cfg)) {
            fprintf(stderr, "failed to load %s\n", argv[1]);
            return 1;
        }
    } else {
        load_lighteq_config(cfg_path, &cfg);
    }

    const double sr = 48000.0;
    const unsigned frames = 96000;
    const int channels = 2;
    std::vector<float> in(frames * channels);
    unsigned state = 123456789u;
    for (unsigned i = 0; i < frames * channels; i++) {
        state = state * 1664525u + 1013904223u;
        double noise = ((state >> 8) & 0xFFFF) / 65536.0 * 2.0 - 1.0;
        double t = (double)(i / channels) / sr;
        double tone = 0.15 * std::sin(2.0 * 3.14159265358979323846 * (40.0 + 4000.0 * t) * t);
        in[i] = (float)(0.05 * noise + tone * 0.25);
    }

    EqEngine eng;
    if (!eng.init(cfg, sr, channels)) {
        fprintf(stderr, "engine init failed\n");
        return 1;
    }
    std::vector<float> out(frames * channels);
    eng.process(out.data(), in.data(), frames);

    FILE* f = fopen("test_in.raw", "wb");
    if (f) { fwrite(in.data(), sizeof(float), in.size(), f); fclose(f); }
    f = fopen("test_out.raw", "wb");
    if (f) { fwrite(out.data(), sizeof(float), out.size(), f); fclose(f); }

    printf("inited: channels=%d preamp=%.4f ls_fc=%.3f ls_gain=%.3f bands=%zu\n",
           eng.channel_count(), cfg.preamp_db, cfg.lowshelf_fc, cfg.lowshelf_gain_db, cfg.bands.size());
    return 0;
}
