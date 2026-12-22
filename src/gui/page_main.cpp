#define NOMINMAX
#include "app.h"
#include "audio_recorder.h"

#include <algorithm>

// Main page: top bar, equalizer, recorder and mixer at the left, output meter at the right.

static const int kLeft = 12, kLeftW = 912, kTop = 60;
static const int kEqH = 520;
static const int kStripH = 74;   // controls under the curve
static const int kMasterX = 932, kMasterW = 176;

static std::string signed_db(double db, int decimals = 1)
{
    if (decimals == 1 && std::fabs(db * 10.0 - std::round(db * 10.0)) > 0.01)
        decimals = 2; // quarters of a dB
    const std::string s = format_text("%+.*f", decimals, db);
    return s.find_first_of("123456789") == std::string::npos ? format_text("%.*f", decimals, 0.0) : s;
}

static std::string hz_text(double f)
{
    return f >= 1000.0 ? format_text("%.3gk", f / 1000.0) : format_text("%.3g", f);
}

static std::string hz_unit(double f)
{
    return f >= 1000.0 ? format_text("%.3g kHz", f / 1000.0) : format_text("%.0f Hz", f);
}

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

    Control settings = make_button("settings", "Settings", 908, 12, 104, 36, [] { show_page(PAGE_GENERAL); });
    settings.icon = Icon::Sliders;
    ui.put(settings);
    Control on = make_button("eq", "Equalizer", 1020, 12, 88, 36, toggle_eq, Look::Lamp);
    on.label = g_cfg.enabled ? "On" : "Off";
    on.on = g_cfg.enabled;
    on.icon = Icon::Power;
    on.tip = "Turn all processing on or off";
    ui.put(on);
}

// ---- Equalizer ----

static Control bass_gain_knob(int x, int y)
{
    Control c = make_value(Look::Knob, "bass-gain", "Bass gain (dB)", x, y, 64, 66, g_cfg.lowshelf_gain_db,
                           kBassGainMin, kBassGainMax, 0.25, [](double v) { g_cfg.lowshelf_gain_db = v; eq_changed(); });
    c.label = "Bass";
    c.label2 = signed_db(c.value) + " dB";
    c.bipolar = true;
    c.def = 0.0;
    c.tip = "Raises or lowers the bass";
    return c;
}

static Control bass_freq_knob(int x, int y)
{
    Control c = make_value(Look::Knob, "bass-freq", "Bass frequency (Hz)", x, y, 64, 66, g_cfg.lowshelf_fc,
                           kBassFreqMin, kBassFreqMax, 1.0, [](double v) { g_cfg.lowshelf_fc = v; eq_changed(); });
    c.label = "Below";
    c.label2 = format_text("%.0f Hz", c.value);
    c.log = true;
    c.def = 70.0;
    c.tip = "The bass control works below this frequency";
    return c;
}

static void original_page(Ui& ui, int l, int t, int w, int h)
{
    const int count = (int)g_cfg.bands.size();
    const int top = t + 34, bottom = t + h - 34;
    if (ui.shows(l, t, l + w, t + h)) {
        for (int db : { 30, 15, 0, -15, -30 }) {
            const int y = top + (int)std::lround((30 - db) / 60.0 * (bottom - top));
            ui.text(format_text(db > 0 ? "+%d" : "%d", db), l + 4, y - 8, 30, 16, 11, false, g_theme.disp_text2, DT_RIGHT);
            fill_round(ui.dc, l + 42.0f, (float)y, l + w - 4.0f, y + 1.0f, 0, db ? g_theme.grid : g_theme.disp_text2);
        }
    }
    const double column = count ? 868.0 / count : 0.0;
    for (int i = 0; i < count; i++) {
        const EqBand& band = g_cfg.bands[i];
        const int x0 = l + 42 + (int)std::lround(i * column), x1 = l + 42 + (int)std::lround((i + 1) * column);
        Control c = make_value(Look::Band, format_text("band-%.0f", band.freq), hz_unit(band.freq) + " (dB)", x0, top - 24, x1 - x0,
                               bottom - top + 46, band.gain, kBandMin, kBandMax, 0.5,
                               [i](double v) { if (i < (int)g_cfg.bands.size()) { g_cfg.bands[i].gain = v; eq_changed(); } });
        c.label = hz_text(band.freq);
        c.label2 = signed_db(band.gain, std::fabs(band.gain - std::round(band.gain)) < 0.05 ? 0 : 1);
        c.group = 1;
        c.def = 0.0;
        ui.put(c);
    }

    const int y = t + h + 4;
    ui.put(bass_gain_knob(l + 16, y));
    ui.put(bass_freq_knob(l + 96, y));
    int x = l + 176;
    for (int hz : { 45, 70, 100, 150 }) {
        Control c = make_button(format_text("bass-%d", hz), format_text("Bass below %d Hz", hz), x, y + 13, 72, 40,
                                [hz] { g_cfg.lowshelf_fc = hz; eq_changed(); }, Look::Toggle);
        c.label = format_text("%d Hz", hz);
        c.on = std::fabs(g_cfg.lowshelf_fc - hz) < 0.5;
        ui.put(c);
        x += 80;
    }
    Control flat = make_button("flat", "Flat", l + w - 71, y + 13, 55, 40, [] {
        for (EqBand& b : g_cfg.bands)
            b.gain = 0.0;
        g_cfg.lowshelf_gain_db = 0.0;
        eq_changed();
    });
    flat.tip = "Sets every band and the bass to 0 dB";
    ui.put(flat);
}

static void equalizer(Ui& ui, int height)
{
    const int curve_h = height - kStripH;
    ui.card(kLeft, kTop, kLeftW, height);
    if (ui.shows(kLeft, kTop, kLeft + kLeftW, kTop + curve_h)) {
        // The display follows the round corners of the card at the top only.
        const int saved = SaveDC(ui.dc);
        IntersectClipRect(ui.dc, 0, 0, px((float)kClientW), px((float)(kTop + 1 + curve_h)));
        fill_panel(ui.dc, kLeft + 1.0f, kTop + 1.0f, kLeft + kLeftW - 1.0f, kTop + curve_h + 12.0f,
                   std::max(0.0f, g_theme.radius - 1.0f), g_theme.disp, g_theme.disp2, nullptr, Relief::None);
        RestoreDC(ui.dc, saved);
    }
    ui.separator(kLeft + 1, kTop + 1 + curve_h, kLeftW - 2);
    original_page(ui, kLeft + 1, kTop + 1, kLeftW - 2, curve_h);
}

// ---- Recorder ----

static double level_fraction(double linear) // -60 dB to 0 dB
{
    return linear > 0.0 ? std::max(0.0, 1.0 + std::log10(linear) / 3.0) : 0.0;
}

int recorder_top()
{
    return kTop + kEqH + 8;
}

static void recorder(Ui& ui, int y)
{
    ui.card(kLeft, y, kLeftW, 84);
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
    Control level = make_button("auto-level", "Auto level", 483, mid - 20, 82, 40, [] { set_rec_auto_level(!g_rec_auto_level); }, Look::Toggle);
    level.on = g_rec_auto_level && both;
    level.enabled = both;
    level.tip = both ? "Keeps your voice above the PC audio" : "Needs Both as the source. Choose it in Settings, Recording.";
    ui.put(level);

    Control pc = make_value(Look::Knob, "record-pc", "Recorded PC audio level (dB)", 581, y + 9, 64, 66, g_rec_pc_db, -24.0, 24.0, 0.5,
                            [](double v) { set_rec_gain(false, v); });
    pc.label = "PC audio";
    pc.label2 = signed_db(g_rec_pc_db) + " dB";
    pc.bipolar = true;
    pc.def = 0.0;
    pc.dim = !uses_pc || level.on;
    pc.tip = !uses_pc ? "The PC audio is not being recorded" : level.on ? "Moving it turns Auto level off" : "Level of the PC audio in the recording";
    ui.put(pc);

    Control mic = make_value(Look::Fader, "record-mic", "Recorded microphone level (dB)", 655, y + 10, 32, 64, g_rec_mic_db, -24.0, 24.0, 0.5,
                             [](double v) { set_rec_gain(true, v); });
    mic.def = 0.0;
    mic.dim = !uses_mic || level.on;
    mic.tip = !uses_mic ? "The microphone is not being recorded" : level.on ? "Moving it turns Auto level off" : "Level of the microphone in the recording";
    ui.put(mic);
    ui.bar(691, y + 10, 8, 64, level_fraction(g_rec_mic_level), g_theme.green);
    ui.text(signed_db(g_rec_mic_db) + " dB", 707, mid - 15, 54, 16, 12, true, g_theme.text);
    ui.text("Mic", 707, mid + 1, 54, 14, 11, false, g_theme.text2);

    ui.bar(765, y + 10, 12, 64, level_fraction(g_rec_level[0]), g_theme.green);
    ui.bar(781, y + 10, 12, 64, level_fraction(g_rec_level[1]), g_theme.green);
    ui.put(make_button("recordings", "Recordings", 809, mid - 20, 99, 40, open_recordings));
}

// ---- Mixer ----

static void mixer_header(Ui& ui, int y)
{
    ui.card(kLeft, y, kLeftW, 36);
    Control c = make_button("mixer", "Mixer", kLeft + 1, y + 1, kLeftW - 2, 34, toggle_mixer, Look::Header);
    c.label2 = g_cfg.limiter_enabled ? "limiter on" : "";
    ui.put(c);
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
    const int x = kMasterX + 12;
    ui.card(kMasterX, kTop, kMasterW, kClientH - 12 - kTop);
    ui.text("Master", x, 72, 100, 20, 14, true, g_theme.text);
    for (int row = 0; row < 2; row++) {
        const float* v = row ? g_out.max : g_out.peak;
        const int y = 97 + row * 20;
        ui.text(row ? "Max" : "Live", x, y, 40, 16, 12, false, g_theme.text2);
        for (int ch = 0; ch < 2; ch++)
            ui.text(meter_db(v[ch]), ch ? 1046 : 990, y, 50, 16, 12, row == 1, row && v[ch] >= 1.0f ? g_theme.red : g_theme.text, DT_RIGHT);
    }

    // The volume of Windows and the level share one scale of positions, like the master of a mixer.
    const int top = 151, travel = 308;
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
        ui.text(format_text("%d", db), 1062, y - 8, 34, 16, 11, false, g_theme.text2, DT_RIGHT);
        if (ui.dc)
            fill_round(ui.dc, 1052.0f, (float)y, 1060.0f, y + 1.0f, 0, g_theme.mark);
    }
    ui.put(make_control(Look::Text, "meter", "Highest output level: left " + meter_db(g_out.max[0]) + " dB, right " +
                        meter_db(g_out.max[1]) + " dB", x + 32, top, 74, travel));
    Control clear = make_button("clear-max", "Clear the highest level", x, 95, 152, 42, reset_max, Look::Plain);
    clear.tip = "Click to clear the maximum";
    ui.put(clear);

    ui.text(g_out.volume < 0.0f ? "" : format_text("%.0f%%", g_out.volume * 100.0), x, 475, 40, 16, 12, true, g_theme.text);
    if (ui.shows(x + 60, 475, x + 152, 491)) {
        fill_round(ui.dc, 1012, 479, 1020, 487, 0, g_theme.green);
        fill_round(ui.dc, 1056, 479, 1064, 487, 0, g_theme.peak, &g_theme.mark);
        ui.text("RMS", 1024, 475, 30, 16, 11, false, g_theme.text2);
        ui.text("Peak", 1068, 475, 30, 16, 11, false, g_theme.text2);
    }

    ui.display(x, 499, 152, 60);
    ui.text(lufs_text(g_out.lufs_average), x + 10, 505, 90, 28, 20, true, g_theme.disp_text);
    ui.text("LUFS", x + 92, 511, 50, 16, 11, false, g_theme.disp_text2, DT_RIGHT);
    ui.text("Last 3 s", x + 10, 536, 60, 16, 11, false, g_theme.disp_text2);
    ui.text(lufs_text(g_out.lufs_short), x + 72, 536, 70, 16, 11, false, g_theme.disp_text, DT_RIGHT);
    Control lufs = make_button("loudness", "Average loudness " + lufs_text(g_out.lufs_average) + " LUFS, last 3 seconds " +
                               lufs_text(g_out.lufs_short) + ". Press to start again.", x, 499, 152, 60, reset_loudness, Look::Plain);
    lufs.tip = "Average loudness. Click to start again.";
    ui.put(lufs);

    Control pre = make_value(Look::Knob, "preamp", "Preamp (dB)", x + 1, 601, 64, 66, g_cfg.preamp_db, kPreampMin, kPreampMax, 0.25,
                             [](double v) { g_cfg.preamp_db = v; eq_changed(); });
    pre.label = "Preamp";
    pre.label2 = signed_db(g_cfg.preamp_db) + " dB";
    pre.bipolar = true;
    pre.def = 0.0;
    pre.tip = "Level before the equalizer";
    ui.put(pre);
    Control clip = make_button("auto-clip", "Auto clip", x + 79, 615, 73, 40, toggle_auto_clip, Look::Toggle);
    clip.on = auto_clip() && !g_cfg.limiter_enabled;
    clip.enabled = !g_cfg.limiter_enabled;
    clip.tip = g_cfg.limiter_enabled ? "Limiter is already on" : "Lowers the preamp when the sound clips";
    ui.put(clip);
}

void main_page(Ui& ui)
{
    top_bar(ui);
    equalizer(ui, kEqH);
    recorder(ui, recorder_top());
    mixer_header(ui, recorder_top() + 84 + 8);
    master(ui);
}
