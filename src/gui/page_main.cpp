#define NOMINMAX
#include "app.h"
#include "audio_recorder.h"

#include <algorithm>

// Main page: top bar, equalizer, recorder and mixer at the left, output meter at the right.

static const int kLeft = 12, kTop = 60, kMasterW = 176;

static void top_bar(Ui& ui)
{
    Control preset = make_button("preset", "Preset: " + g_profile + (g_unsaved ? " (unsaved)" : ""), 12, 12, 208, 36, open_presets, Look::Field);
    preset.label = g_profile + (g_unsaved ? " *" : "");
    preset.on = true; // bold
    preset.tip = "Choose a preset";
    ui.put(preset);
    Control save = make_button("save", "Save preset", 228, 12, 62, 36, save_preset);
    save.label = "Save";
    save.enabled = g_unsaved;
    save.tip = "Save the changes to this preset";
    ui.put(save);
    Control revert = make_button("revert", "Revert changes", 298, 12, 70, 36, revert_preset);
    revert.label = "Revert";
    revert.enabled = g_unsaved;
    revert.tip = "Go back to the saved preset";
    ui.put(revert);

    mode_selector(ui, (g_client_w - 326) / 2, 12);

    Control settings = make_button("settings", "Settings", g_client_w - 212, 12, 104, 36, [] { show_page(PAGE_GENERAL); });
    settings.icon = Icon::Sliders;
    ui.put(settings);
    Control on = make_button("eq", "Equalizer", g_client_w - 100, 12, 88, 36, toggle_eq, Look::Lamp);
    on.label = g_cfg.enabled ? "On" : "Off";
    on.on = g_cfg.enabled;
    on.icon = Icon::Power;
    on.tip = "Turn all processing on or off";
    ui.put(on);
}

// ---- Recorder ----

double level_fraction(double linear)
{
    return linear > 0.0 ? std::max(0.0, 1.0 + std::log10(linear) / 3.0) : 0.0;
}

int recorder_top()
{
    return g_client_h - 12 - (g_mixer_open ? kMixerOpenH : kMixerClosedH) - 8 - kRecorderH;
}

static void recorder(Ui& ui, int y)
{
    ui.card(kLeft, y, main_column_w(), kRecorderH);
    const int r = kLeft + main_column_w(); // the levels stay at the right
    const bool recording = recorder_is_recording(), paused = recorder_is_paused();
    const int mid = y + 42;

    Control rec = make_button("record", recording ? "Stop recording" : "Record", 28, mid - 24, 48, 48, toggle_recording, Look::Round);
    rec.icon = Icon::Record;
    rec.on = recording;
    rec.tip = rec.name;
    ui.put(rec);
    Control pause = make_button("pause", paused ? "Resume recording" : "Pause recording", 84, mid - 24, 48, 48, toggle_recording_pause, Look::Round);
    pause.icon = paused ? Icon::Play : Icon::Pause;
    pause.enabled = recording;
    pause.tip = paused ? "Resume" : "Pause";
    ui.put(pause);
    Control stop = make_button("stop", "Stop and save the recording", 140, mid - 24, 48, 48, toggle_recording, Look::Round);
    stop.icon = Icon::Stop;
    stop.enabled = recording;
    stop.tip = "Stop and save";
    ui.put(stop);

    const int s = (int)(recording ? recorder_elapsed_seconds() : 0.0);
    const std::string time = format_text("%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    const char* state = !recording ? "Ready" : paused ? "Paused" : "Recording";
    ui.text(time, 205, mid - 24, 140, 30, 24, true, g_theme.text);
    ui.text(state, 205, mid + 7, 140, 16, 12, false, g_theme.text2);
    ui.put(make_control(Look::Text, "record-time", std::string(state) + ", " + time, 205, mid - 24, 140, 47));

    const bool uses_mic = g_rec_source != RECORDER_SOURCE_STEREO, uses_pc = g_rec_source != RECORDER_SOURCE_MIC;
    const bool both = uses_mic && uses_pc;
    Control level = make_button("auto-level", "Auto level", r - 441, mid - 20, 82, 40, [] { set_rec_auto_level(!g_rec_auto_level); }, Look::Toggle);
    level.on = g_rec_auto_level && both;
    level.enabled = both;
    level.tip = both ? "Keeps your voice above the PC audio" : "Needs Both as the source. Choose it in Settings, Recording.";
    ui.put(level);

    Control pc = make_value(Look::Knob, "record-pc", "Recorded PC audio level (dB)", r - 343, y + 9, 64, 66, g_rec_pc_db, -24.0, 24.0, 0.5,
                            [](double v) { set_rec_gain(false, v); });
    pc.label = "PC audio";
    pc.label2 = signed_db(g_rec_pc_db) + " dB";
    pc.bipolar = true;
    pc.def = 0.0;
    pc.dim = !uses_pc || level.on;
    pc.tip = !uses_pc ? "The PC audio is not being recorded" : level.on ? "Moving it turns Auto level off" : "Level of the PC audio in the recording";
    ui.put(pc);

    Control mic = make_value(Look::Fader, "record-mic", "Recorded microphone level (dB)", r - 269, y + 10, 32, 64, g_rec_mic_db, -24.0, 24.0, 0.5,
                             [](double v) { set_rec_gain(true, v); });
    mic.def = 0.0;
    mic.dim = !uses_mic || level.on;
    mic.tip = !uses_mic ? "The microphone is not being recorded" : level.on ? "Moving it turns Auto level off" : "Level of the microphone in the recording";
    ui.put(mic);
    ui.bar(r - 233, y + 10, 8, 64, level_fraction(g_rec_mic_level), g_theme.green);
    ui.text(signed_db(g_rec_mic_db) + " dB", r - 217, mid - 15, 54, 16, 12, true, g_theme.text);
    ui.text("Mic", r - 217, mid + 1, 54, 14, 11, false, g_theme.text2);

    ui.bar(r - 159, y + 10, 12, 64, level_fraction(g_rec_level[0]), g_theme.green);
    ui.bar(r - 143, y + 10, 12, 64, level_fraction(g_rec_level[1]), g_theme.green);
    ui.put(make_button("recordings", "Recordings", r - 115, mid - 20, 99, 40, open_recordings));
}

// ---- Output meter ----

static std::string meter_db(double linear)
{
    const double db = linear > 0.0 ? 20.0 * std::log10(linear) : -100.0;
    return db < -60.0 ? "-inf" : format_text("%.1f", db);
}

static std::string lufs_text(double lufs)
{
    return lufs < -70.0 ? "--" : format_text("%.1f", lufs);
}

static void master(Ui& ui)
{
    const int x = g_client_w - kMasterW, more = g_client_h - kBaseH; // the level uses all the extra height
    ui.card(x - 12, kTop, kMasterW, g_client_h - 12 - kTop);
    ui.text("Master", x, 72, 100, 20, 14, true, g_theme.text);
    for (int row = 0; row < 2; row++) {
        const float* v = row ? g_out.max : g_out.peak;
        const int y = 97 + row * 20;
        ui.text(row ? "Max" : "Live", x, y, 40, 16, 12, false, g_theme.text2);
        for (int ch = 0; ch < 2; ch++)
            ui.text(meter_db(v[ch]), ch ? x + 102 : x + 46, y, 50, 16, 12, row == 1, row && v[ch] >= 1.0f ? g_theme.red : g_theme.text, DT_RIGHT);
    }

    // The volume of Windows and the level share one scale of positions, like the master of a mixer.
    const int top = 151, travel = 308 + more;
    Control vol = make_value(Look::Fader, "volume", "Windows volume (%)", x + 1, top - 6, 24, travel + 12,
                             std::max(0.0, std::round(g_out.volume * 100.0)), 0.0, 100.0, 1.0, [](double v) { set_volume(v / 100.0); });
    vol.enabled = g_out.volume >= 0.0f;
    vol.tip = "Windows volume";
    ui.put(vol);
    for (int ch = 0; ch < 2; ch++) {
        const int l = x + 32 + ch * 40, w = 34;
        if (!ui.shows(l, top, l + w, top + travel))
            continue;
        fill_round(ui.dc, l - 1.0f, top - 1.0f, l + w + 1.0f, top + travel + 1.0f, 0, g_theme.disp, &g_theme.mark);
        const auto y_at = [&](double linear) { return top + travel * (1.0f - (float)std::min(1.0, level_fraction(linear))); };
        const float base = (float)(top + travel), peak = y_at(g_out.peak[ch]), rms = std::max(peak, y_at(g_out.rms[ch]));
        if (peak < base)
            fill_round(ui.dc, (float)l, peak, (float)l + w, base, 0, g_out.peak[ch] >= 1.0f ? g_theme.red : g_theme.peak);
        if (rms < base)
            fill_round(ui.dc, (float)l, rms, (float)l + w, base, 0, g_theme.green);
        if (g_out.max[ch] > 0.001f) {
            const float y = y_at(g_out.max[ch]);
            fill_round(ui.dc, (float)l, y, (float)l + w, y + 2, 0, g_out.max[ch] >= 1.0f ? g_theme.red : g_theme.disp_text);
        }
    }
    for (int db : { 0, -6, -12, -18, -24, -36, -48, -60 }) {
        const int y = top + (int)std::lround(-db / 60.0 * travel);
        ui.text(format_text("%d", db), x + 118, y - 8, 34, 16, 11, false, g_theme.text2, DT_RIGHT);
        if (ui.dc)
            fill_round(ui.dc, x + 108.0f, (float)y, x + 116.0f, y + 1.0f, 0, g_theme.mark);
    }
    ui.put(make_control(Look::Text, "meter", "Highest output level: left " + meter_db(g_out.max[0]) + " dB, right " +
                        meter_db(g_out.max[1]) + " dB", x + 32, top, 74, travel));
    Control clear = make_button("clear-max", "Clear the highest level", x, 95, 152, 42, reset_max, Look::Plain);
    clear.tip = "Click to clear the maximum";
    ui.put(clear);

    const int y = top + travel + 16;
    ui.text(g_out.volume < 0.0f ? "" : format_text("%.0f%%", g_out.volume * 100.0), x, y, 40, 16, 12, true, g_theme.text);
    if (ui.shows(x + 60, y, x + 152, y + 16)) {
        fill_round(ui.dc, x + 68.0f, y + 4.0f, x + 76.0f, y + 12.0f, 0, g_theme.green);
        fill_round(ui.dc, x + 112.0f, y + 4.0f, x + 120.0f, y + 12.0f, 0, g_theme.peak, &g_theme.mark);
        ui.text("RMS", x + 80, y, 30, 16, 11, false, g_theme.text2);
        ui.text("Peak", x + 124, y, 30, 16, 11, false, g_theme.text2);
    }

    ui.display(x, y + 24, 152, 60);
    ui.text(lufs_text(g_out.lufs_average), x + 10, y + 30, 90, 28, 20, true, g_theme.disp_text);
    ui.text("LUFS", x + 92, y + 36, 50, 16, 11, false, g_theme.disp_text2, DT_RIGHT);
    ui.text("Last 3 s", x + 10, y + 61, 60, 16, 11, false, g_theme.disp_text2);
    ui.text(lufs_text(g_out.lufs_short), x + 72, y + 61, 70, 16, 11, false, g_theme.disp_text, DT_RIGHT);
    Control lufs = make_button("loudness", "Average loudness " + lufs_text(g_out.lufs_average) + " LUFS, last 3 seconds " +
                               lufs_text(g_out.lufs_short) + ". Press to start again.", x, y + 24, 152, 60, reset_loudness, Look::Plain);
    lufs.tip = "Average loudness. Click to start again.";
    ui.put(lufs);

    Control pre = make_value(Look::Knob, "preamp", "Preamp (dB)", x + 1, y + 126, 64, 66, g_cfg.preamp_db, kPreampMin, kPreampMax, 0.25,
                             [](double v) { g_cfg.preamp_db = v; eq_changed(); });
    pre.label = "Preamp";
    pre.label2 = signed_db(g_cfg.preamp_db) + " dB";
    pre.bipolar = true;
    pre.def = 0.0;
    pre.tip = "Level before the equalizer";
    ui.put(pre);
    Control clip = make_button("auto-clip", "Auto clip", x + 79, y + 140, 73, 40, toggle_auto_clip, Look::Toggle);
    clip.on = auto_clip() && !g_cfg.limiter_enabled;
    clip.enabled = !g_cfg.limiter_enabled;
    clip.tip = g_cfg.limiter_enabled ? "Limiter is already on" : "Lowers the preamp when the sound clips";
    ui.put(clip);
}

void main_page(Ui& ui)
{
    top_bar(ui);
    equalizer(ui, kTop, recorder_top() - 8 - kTop);
    recorder(ui, recorder_top());
    mixer_panel(ui, recorder_top() + kRecorderH + 8, g_mixer_open);
    master(ui);
}
