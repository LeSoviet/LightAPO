#define NOMINMAX
#include "app.h"
#include "app_identity.h"
#include "eq_modes.h"
#include "spectrum.h"
#include "spectrum_logic.h"

#include <algorithm>

// The equalizer card: the 31 faders of Original, or the curve of Simple and Advanced.

static const int kLeft = 12;
static const int kStripH = 74;   // controls under the curve
static const int kBass = -1;     // the Bass point is not in the list of bands
static const EqShape kShapes[] = { EqShape::Bell, EqShape::LowShelf, EqShape::HighShelf, EqShape::LowCut, EqShape::HighCut, EqShape::Notch };

static int g_selected[3] = { kBass, kBass, kBass }; // one for each mode
static int g_range = 0;                             // chosen in Advanced: 6, 15 or 30 dB; 0: not read yet

std::string signed_db(double db, int decimals)
{
    if (decimals == 1 && std::fabs(db * 10.0 - std::round(db * 10.0)) > 0.01)
        decimals = 2; // quarters of a dB
    const std::string s = format_text("%+.*f", decimals, db);
    return s.find_first_of("123456789") == std::string::npos ? format_text("%.*f", decimals, 0.0) : s;
}

std::string hz_text(double f)
{
    return f >= 1000.0 ? format_text("%.3gk", f / 1000.0) : format_text("%.0f", f);
}

std::string hz_unit(double f)
{
    return f >= 1000.0 ? format_text("%.3g kHz", f / 1000.0) : format_text("%.0f Hz", f);
}

// ---- Modes ----

int simple_bands()
{
    const int own = (int)g_cfg.simple.size();
    if (own)
        return own;
    DWORD count = 6, size = sizeof(count);
    RegGetValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"SimpleBands", RRF_RT_REG_DWORD, nullptr, &count, &size);
    return count == 4 || count == 8 ? (int)count : 6;
}

void set_simple_bands(int count)
{
    const int lost = eq_simple_loss(g_cfg.simple, count);
    if (lost > 0 && !ask("Bands", format_text(lost == 1 ? "%d band will be removed from this preset." : "%d bands will be removed from this preset.", lost),
                         "Remove", "Keep them"))
        return;
    const DWORD value = (DWORD)count; // for presets that have not used Simple yet
    RegSetKeyValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"SimpleBands", REG_DWORD, &value, sizeof(value));
    if (!g_cfg.simple.empty() && (int)g_cfg.simple.size() != count) {
        eq_simple_resize(&g_cfg.simple, count);
        g_selected[EQ_SIMPLE] = kBass;
        eq_changed();
    }
    repaint();
}

static void set_mode(int mode)
{
    if (g_cfg.mode == mode)
        return;
    g_cfg.mode = mode;
    if (mode == EQ_SIMPLE && g_cfg.simple.empty())
        g_cfg.simple = eq_simple_defaults(simple_bands());
    eq_changed();
}

void mode_selector(Ui& ui, int l, int t)
{
    ui.option_frame(l, t, 326, 36);
    struct Item { int mode; const char* key; const char* name; const char* tip; };
    static const Item items[] = {
        { EQ_SIMPLE, "mode-simple", "Simple", "A few points on a curve" },
        { EQ_ADVANCED, "mode-advanced", "Advanced", "Up to 24 bands with their own shape" },
        { EQ_ORIGINAL, "mode-original", "Original", "31 fixed bands" },
    };
    for (int i = 0; i < 3; i++) {
        const int mode = items[i].mode;
        Control c = make_button(items[i].key, std::string(items[i].name) + " mode", l + 3 + i * 108, t + 4, 104, 28, [mode] { set_mode(mode); }, Look::Option);
        c.label = items[i].name;
        c.on = g_cfg.mode == mode;
        c.tip = std::string(items[i].tip) + ". Each mode keeps its own bands.";
        ui.put(c);
    }
}

// ---- Original ----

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
    const double column = count ? (w - 42.0) / count : 0.0;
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
    Control gain = make_value(Look::Knob, "bass-gain", "Bass gain (dB)", l + 16, y, 64, 66, g_cfg.lowshelf_gain_db,
                              kBassGainMin, kBassGainMax, 0.25, [](double v) { g_cfg.lowshelf_gain_db = v; eq_changed(); });
    gain.label = "Bass";
    gain.label2 = signed_db(gain.value) + " dB";
    gain.bipolar = true;
    gain.def = 0.0;
    gain.tip = "Raises or lowers the bass";
    ui.put(gain);
    Control freq = make_value(Look::Knob, "bass-freq", "Bass frequency (Hz)", l + 96, y, 64, 66, g_cfg.lowshelf_fc,
                              kBassFreqMin, kBassFreqMax, 1.0, [](double v) { g_cfg.lowshelf_fc = v; eq_changed(); });
    freq.label = "Below";
    freq.label2 = format_text("%.0f Hz", freq.value);
    freq.log = true;
    freq.def = 70.0;
    freq.tip = "The bass control works below this frequency";
    ui.put(freq);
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

// ---- Points of Simple and Advanced ----

static int band_count()
{
    return (int)eq_points(g_cfg).size();
}

static int selected()
{
    int& s = g_selected[g_cfg.mode];
    s = std::min(s, band_count() - 1); // another preset can have fewer bands
    return s;
}

static void choose(int index)
{
    g_selected[g_cfg.mode] = std::max(kBass, std::min(band_count() - 1, index));
    repaint();
}

static EqPoint read_point(int index)
{
    return index == kBass ? EqPoint{ EqShape::LowShelf, g_cfg.lowshelf_fc, g_cfg.lowshelf_gain_db, 0.71, true } : eq_points(g_cfg)[index];
}

static void change_point(int index, const std::function<void(EqPoint&)>& change)
{
    if (index >= band_count())
        return;
    EqPoint p = read_point(index);
    change(p);
    if (index == kBass) {
        g_cfg.lowshelf_fc = std::max(kBassFreqMin, std::min(kBassFreqMax, p.freq));
        g_cfg.lowshelf_gain_db = std::max(kBassGainMin, std::min(kBassGainMax, p.gain));
    } else {
        eq_points(g_cfg)[index] = p;
        eq_clamp_points(&eq_points(g_cfg), kEqAdvancedMax);
    }
    eq_changed();
}

static void add_band(double freq, double gain)
{
    std::vector<EqPoint>& points = g_cfg.advanced;
    if ((int)points.size() >= kEqAdvancedMax) {
        set_status(format_text("%d bands is the most", kEqAdvancedMax).c_str());
        return;
    }
    points.push_back({ EqShape::Bell, std::round(freq), std::round(gain * 10.0) / 10.0, 1.0, true });
    eq_clamp_points(&points, kEqAdvancedMax);
    g_selected[EQ_ADVANCED] = (int)points.size() - 1;
    eq_changed();
}

static void delete_band(int index)
{
    if (index < 0 || index >= (int)g_cfg.advanced.size())
        return;
    g_cfg.advanced.erase(g_cfg.advanced.begin() + index);
    eq_changed();
}

static void change_shape(int index, int l, int b)
{
    std::vector<std::string> names;
    int now = -1;
    for (EqShape s : kShapes) {
        if (s == read_point(index).shape)
            now = (int)names.size();
        names.push_back(eq_shape_name(s));
    }
    const int pick = popup_menu(l, b, names, now);
    if (pick >= 0 && pick != now)
        change_point(index, [pick](EqPoint& p) { p.shape = kShapes[pick]; });
}

static void point_menu(int index, int l, int b)
{
    const bool on = read_point(index).on;
    switch (popup_menu(l, b, { on ? "Turn off" : "Turn on", "Change shape...", "Delete" }, -1)) {
    case 0: change_point(index, [](EqPoint& p) { p.on = !p.on; }); break;
    case 1: change_shape(index, l, b); break;
    case 2: delete_band(index); break;
    }
}

static void narrow(int index, int steps)
{
    if (index != kBass)
        change_point(index, [steps](EqPoint& p) { p.q = std::round(p.q * std::pow(1.1, steps) * 100.0) / 100.0; });
}

// ---- Curve ----

static int chosen_range()
{
    if (!g_range) {
        DWORD db = 15, size = sizeof(db);
        RegGetValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"AdvancedRange", RRF_RT_REG_DWORD, nullptr, &db, &size);
        g_range = db == 6 || db == 30 ? (int)db : 15;
    }
    return g_range;
}

static void choose_range(int db)
{
    g_range = db;
    const DWORD value = (DWORD)db;
    RegSetKeyValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"AdvancedRange", REG_DWORD, &value, sizeof(value));
    repaint();
}

// Decibels at the top edge. Grows when a band does not fit.
static int shown_range()
{
    double most = std::fabs(g_cfg.lowshelf_gain_db);
    for (const EqPoint& p : eq_points(g_cfg))
        most = std::max(most, std::fabs(p.gain));
    const int wanted = g_cfg.mode == EQ_ADVANCED ? chosen_range() : 15;
    return most > 15.0 ? 30 : most > 6.0 ? std::max(15, wanted) : wanted;
}

struct CurveArea {
    int l, t, w, h;
    int range;
    double middle() const { return t + (h - 22) / 2.0; }
    double half() const { return (h - 22) / 2.0 - 14.0; }
    double x(double freq) const { return l + std::log10(freq / 20.0) / 3.0 * w; }
    double y(double db) const { return middle() - db / range * half(); }
    double freq(double px_x) const { return std::max(kEqFreqMin, std::min(kEqFreqMax, 20.0 * std::pow(10.0, 3.0 * (px_x - l) / w))); }
    double db(double px_y) const { return std::max(-1.0, std::min(1.0, (middle() - px_y) / half())) * range; }
};

// The total response every 2 pixels. Kept, because the spectrum paints many times a second.
static const std::vector<double>& response(const CurveArea& a)
{
    static std::vector<double> kept, key;
    std::vector<double> now = { (double)a.w, g_cfg.lowshelf_fc, g_cfg.lowshelf_gain_db };
    for (const EqPoint& p : eq_points(g_cfg))
        for (double v : { (double)p.shape, p.freq, p.gain, p.q, p.on ? 1.0 : 0.0 })
            now.push_back(v);
    if (now != key || kept.empty()) {
        key = now;
        kept.clear();
        for (int x = 0; x <= a.w; x += 2)
            kept.push_back(eq_response_db(g_cfg, a.freq(a.l + x)));
    }
    return kept;
}

// What comes out of the equalizer: the sound that goes in plus the curve.
static void draw_spectrum(HDC dc, const CurveArea& a, const std::vector<double>& curve)
{
    const std::vector<float>& level = spectrum_db();
    if (level.empty())
        return;
    const float bottom = (float)(a.t + a.h - 22);
    std::vector<float> shape = { (float)a.l, bottom };
    for (int i = 0; i < SpectrumLevels::kPoints; i++) {
        const double part = i / (SpectrumLevels::kPoints - 1.0);
        double db = level[i] + 3.0 * std::log2(SpectrumLevels::freq(i) / 1000.0); // music falls 3 dB per octave
        if (g_cfg.enabled)
            db += curve[(size_t)std::lround(part * (curve.size() - 1))] + g_cfg.preamp_db;
        shape.push_back((float)(a.l + part * a.w));
        shape.push_back((float)(a.t + std::max(0.0, std::min(1.0, -db / 80.0)) * (a.h - 22)));
    }
    shape.push_back((float)(a.l + a.w));
    shape.push_back(bottom);
    fill_area(dc, shape, g_theme.disp_text2, 64);
}

static void draw_curve_area(Ui& ui, const CurveArea& a, int chosen)
{
    if (!ui.shows(a.l, a.t, a.l + a.w, a.t + a.h))
        return;
    const int bottom = a.t + a.h;
    for (int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
        fill_round(ui.dc, (float)std::round(a.x(f)), (float)a.t, (float)std::round(a.x(f)) + 1, bottom - 22.0f, 0, g_theme.grid);
    const int step = a.range == 6 ? 2 : a.range == 15 ? 6 : 12;
    for (int i = -2; i <= 2; i++) {
        const float y = (float)std::round(a.y(i * step));
        fill_round(ui.dc, (float)a.l, y, (float)(a.l + a.w), y + 1, 0, i ? g_theme.grid : g_theme.disp_text2);
    }

    const int saved = SaveDC(ui.dc);
    IntersectClipRect(ui.dc, px((float)a.l), px((float)a.t), px((float)(a.l + a.w)), px(bottom - 22.0f));
    const std::vector<double>& total = response(a);
    if (g_cfg.mode == EQ_ADVANCED)
        draw_spectrum(ui.dc, a, total);
    std::vector<float> line, own;
    const EqPoint p = read_point(chosen);
    own = { (float)a.l, (float)a.y(0.0) };
    for (int x = 0; x <= a.w; x += 2) {
        const double f = a.freq(a.l + x);
        const auto place = [&](double db) { return (float)std::max(a.t - 50.0, std::min(bottom + 50.0, a.y(db))); };
        line.push_back((float)(a.l + x));
        line.push_back(place(total[x / 2]));
        own.push_back((float)(a.l + x));
        own.push_back(place(chosen == kBass ? eq_bass_db(p.freq, p.gain, f) : eq_point_db(p, f)));
    }
    own.push_back((float)(a.l + a.w));
    own.push_back((float)a.y(0.0));
    fill_area(ui.dc, own, g_theme.curve, 51);
    draw_curve(ui.dc, line, 2.5f, g_cfg.enabled ? g_theme.curve : g_theme.disp_text2);
    RestoreDC(ui.dc, saved);

    for (int i = -2; i <= 2; i++)
        ui.text(format_text(i > 0 ? "+%d" : "%d", i * step), a.l + a.w - 38, (int)std::round(a.y(i * step)) - 16, 32, 16, 11, false, g_theme.disp_text2, DT_RIGHT);
    for (int f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }) {
        const int x = (int)std::round(a.x(f));
        const bool first = f == 20, last = f == 20000;
        ui.text(hz_text(f), first ? x + 8 : last ? x - 48 : x - 20, bottom - 20, 40, 16, 11, false, g_theme.disp_text2, first ? DT_LEFT : last ? DT_RIGHT : DT_CENTER);
    }
}

static std::string point_name(int index)
{
    return index == kBass ? "Bass" : format_text("Band %d", index + 1);
}

static void put_node(Ui& ui, const CurveArea& a, int index, bool chosen)
{
    const EqPoint p = read_point(index);
    const bool gain = eq_shape_has_gain(p.shape);
    const int w = index == kBass ? 44 : 24;
    const int x = std::max(a.l + 2, std::min(a.l + a.w - w - 2, (int)std::lround(a.x(p.freq)) - w / 2));
    const int y = (int)std::lround(a.y(p.gain)) - 12;
    const std::string name = point_name(index) + ", " + (index == kBass ? "" : std::string(eq_shape_name(p.shape)) + ", ") + hz_unit(p.freq);
    const std::string key = index == kBass ? "node-bass" : format_text("node-%d", index + 1);
    const auto set_freq = [index](double v) { change_point(index, [v](EqPoint& q) { q.freq = v; }); };
    Control c = gain ? make_value(Look::Node, key, name + ", gain (dB)", x, y, w, 24, p.gain, index == kBass ? kBassGainMin : kBandMin,
                                  index == kBass ? kBassGainMax : kBandMax, 0.5, [index](double v) { change_point(index, [v](EqPoint& q) { q.gain = v; }); })
                     : make_value(Look::Node, key, name + ", frequency (Hz)", x, y, w, 24, p.freq, kEqFreqMin, kEqFreqMax, 1.0, set_freq);
    c.fine = gain ? 0.1 : 1.0;
    c.log = !gain;
    c.label = index == kBass ? "Bass" : std::to_string(index + 1);
    c.on = chosen;
    c.dim = !p.on || !g_cfg.enabled;
    if (gain)
        c.def = 0.0;
    c.press = [index] { choose(index); };
    c.drag = [a, index, gain](double to_x, double to_y) {
        change_point(index, [&](EqPoint& q) {
            q.freq = std::round(a.freq(to_x));
            if (gain)
                q.gain = std::round(a.db(to_y) * 10.0) / 10.0;
        });
    };
    c.wheel = [index](int steps) { narrow(index, steps); };
    c.side = [index](int steps) { change_point(index, [steps](EqPoint& q) {
        const double f = std::round(q.freq * std::pow(1.03, steps));
        q.freq = f == std::round(q.freq) ? f + steps : f;
    }); };
    if (g_cfg.mode == EQ_ADVANCED && index != kBass) {
        c.remove = [index] { delete_band(index); };
        c.menu = [index, x, y] { choose(index); point_menu(index, x, y + 24); };
    }
    ui.put(c);

    if (chosen && ui.shows(x - 60, a.t, x + w + 60, a.t + a.h)) {
        const std::string text = gain ? hz_unit(p.freq) + "  " + signed_db(p.gain) + " dB" : std::string(eq_shape_name(p.shape)) + "  " + hz_unit(p.freq);
        const int bw = std::max(132, text_width(text, ui_font(12, true)) + 24);
        const int bx = std::max(a.l + 8, std::min(a.l + a.w - bw - 8, x + w / 2 - bw / 2));
        const int by = y - 34 >= a.t + 4 ? y - 34 : y + 34;
        fill_round(ui.dc, (float)bx, (float)by, (float)(bx + bw), by + 24.0f, (float)std::min(4, g_theme.radius_in), g_theme.disp, &g_theme.curve);
        ui.text(text, bx, by, bw, 24, 12, true, g_theme.disp_text, DT_CENTER);
    }
}

// Frequency, gain and width of the chosen point.
static void point_knobs(Ui& ui, int index, int x, int y)
{
    const EqPoint p = read_point(index);
    const std::string name = point_name(index);
    const bool bass = index == kBass, gain = eq_shape_has_gain(p.shape);
    Control freq = make_value(Look::Knob, "point-freq", name + " frequency (Hz)", x, y, 64, 66, p.freq, bass ? kBassFreqMin : kEqFreqMin,
                              bass ? kBassFreqMax : kEqFreqMax, 1.0, [index](double v) { change_point(index, [v](EqPoint& q) { q.freq = v; }); });
    freq.label = "Frequency";
    freq.label2 = hz_unit(p.freq);
    freq.log = true;
    freq.dim = !p.on;
    ui.put(freq);
    Control level = make_value(Look::Knob, "point-gain", name + " gain (dB)", x + 72, y, 64, 66, p.gain, bass ? kBassGainMin : kBandMin,
                               bass ? kBassGainMax : kBandMax, 0.5, [index](double v) { change_point(index, [v](EqPoint& q) { q.gain = v; }); });
    level.label = "Gain";
    level.label2 = gain ? signed_db(p.gain) + " dB" : "--";
    level.fine = 0.1;
    level.bipolar = true;
    level.def = 0.0;
    level.enabled = gain;
    level.dim = !p.on || !gain;
    if (!gain)
        level.tip = "This shape has no gain";
    ui.put(level);
    if (bass)
        return;
    Control width = make_value(Look::Knob, "point-width", name + " width (Q)", x + 144, y, 64, 66, p.q, kEqQMin, kEqQMax, 0.1,
                               [index](double v) { change_point(index, [v](EqPoint& q) { q.q = v; }); });
    width.label = "Width";
    width.label2 = format_text("Q %.2f", p.q);
    width.log = true;
    width.fine = 0.01;
    width.def = eq_shape_has_gain(p.shape) && p.shape != EqShape::Bell ? 0.71 : 1.0;
    width.dim = !p.on;
    width.wheel = [index](int steps) { narrow(index, steps); };
    width.tip = "A higher Q is narrower";
    ui.put(width);
}

static void simple_strip(Ui& ui, int l, int y, int w, int chosen)
{
    for (int i = kBass; i < band_count(); i++) {
        const EqPoint p = read_point(i);
        Control c = make_button(i == kBass ? "chip-bass" : format_text("chip-%d", i + 1), point_name(i) + ", " + hz_unit(p.freq),
                                l + 16 + (i + 1) * 68, y + 9, 60, 56, [i] { choose(i); }, Look::Chip);
        c.role = AccRole::Toggle;
        c.label = i == kBass ? "Bass" : std::to_string(i + 1);
        c.label2 = hz_text(p.freq);
        c.on = i == chosen;
        ui.put(c);
    }
    point_knobs(ui, chosen, l + w - 224, y + 4);
}

static void advanced_strip(Ui& ui, int l, int y, int w, int chosen)
{
    const EqPoint p = read_point(chosen);
    const int count = band_count();
    Control back = make_button("band-back", "Previous band", l + 16, y + 17, 32, 40, [chosen] { choose(chosen - 1); });
    back.label.clear();
    back.icon = Icon::Left;
    back.enabled = chosen > kBass;
    ui.put(back);
    ui.text(point_name(chosen), l + 52, y + 19, 80, 18, 13, true, g_theme.text, DT_CENTER);
    ui.text(format_text(count == 1 ? "%d band" : "%d bands", count), l + 52, y + 38, 80, 16, 11, false, g_theme.text2, DT_CENTER);
    Control next = make_button("band-next", "Next band", l + 136, y + 17, 32, 40, [chosen] { choose(chosen + 1); });
    next.label.clear();
    next.icon = Icon::Right;
    next.enabled = chosen < count - 1;
    ui.put(next);

    ui.text("Shape", l + 192, y + 7, 104, 16, 11, false, g_theme.text2);
    Control shape = make_button("shape", "Shape: " + std::string(eq_shape_name(p.shape)), l + 192, y + 25, 128, 32,
                                [chosen, l, y] { change_shape(chosen, l + 192, y + 57); }, Look::Field);
    shape.label = eq_shape_name(p.shape);
    shape.enabled = chosen != kBass;
    if (chosen == kBass)
        shape.tip = "The bass is always a low shelf";
    ui.put(shape);
    point_knobs(ui, chosen, l + 344, y + 4);

    Control on = make_button("band-on", point_name(chosen) + " on", l + 576, y + 17, 48, 40, [chosen] { change_point(chosen, [](EqPoint& q) { q.on = !q.on; }); }, Look::Toggle);
    on.label = p.on ? "On" : "Off";
    on.on = p.on;
    on.enabled = chosen != kBass;
    on.tip = "Turn this band on or off";
    ui.put(on);
    Control remove = make_button("band-delete", "Delete " + point_name(chosen), l + 632, y + 17, 64, 40, [chosen] { delete_band(chosen); });
    remove.label = "Delete";
    remove.enabled = chosen != kBass;
    remove.tip = "Delete this band";
    ui.put(remove);
    const int range = shown_range();
    Control scale = make_button("range", format_text("Range %d dB", range), l + 704, y + 17, 72, 40, [range] { choose_range(range == 6 ? 15 : range == 15 ? 30 : 6); });
    scale.label = format_text("\xC2\xB1%d dB", range);
    scale.tip = "Height of the curve";
    ui.put(scale);
    Control spectrum = make_button("spectrum", "Spectrum", l + w - 98, y + 17, 82, 40, [] { toggle_setting(SETTING_SPECTRUM); }, Look::Toggle);
    spectrum.on = read_setting(SETTING_SPECTRUM);
    spectrum.tip = "Shows the sound behind the curve";
    ui.put(spectrum);
}

static void curve_page(Ui& ui, int l, int t, int w, int h)
{
    const CurveArea area = { l, t, w, h, shown_range() };
    const bool advanced = g_cfg.mode == EQ_ADVANCED;
    const int chosen = selected();
    if (advanced) {
        Control add = make_button("curve", "Add a band", l, t, w, h - 22, [] { add_band(1000.0, 0.0); }, Look::Area);
        add.twice = [area](double x, double y) { add_band(area.freq(x), area.db(y)); };
        ui.put(add);
    }
    draw_curve_area(ui, area, chosen);
    if (advanced && !band_count())
        ui.text("Double-click to add a band", l, (int)area.middle() + 24, w, 24, 13, false, g_theme.disp_text2, DT_CENTER);
    for (int i = kBass; i < band_count(); i++)
        if (i != chosen)
            put_node(ui, area, i, false);
    put_node(ui, area, chosen, true); // on top of the others
    if (advanced)
        advanced_strip(ui, l, t + h, w, chosen);
    else
        simple_strip(ui, l, t + h, w, chosen);
}

void equalizer(Ui& ui, int y, int height)
{
    const int curve_h = height - kStripH, width = main_column_w();
    ui.card(kLeft, y, width, height);
    if (ui.shows(kLeft, y, kLeft + width, y + curve_h)) {
        // The display follows the round corners of the card at the top only.
        const int saved = SaveDC(ui.dc);
        IntersectClipRect(ui.dc, 0, 0, px((float)g_client_w), px((float)(y + 1 + curve_h)));
        fill_panel(ui.dc, kLeft + 1.0f, y + 1.0f, kLeft + width - 1.0f, y + curve_h + 12.0f,
                   std::max(0.0f, g_theme.radius - 1.0f), g_theme.disp, g_theme.disp2, nullptr, Relief::None);
        RestoreDC(ui.dc, saved);
    }
    ui.separator(kLeft + 1, y + 1 + curve_h, width - 2);
    if (g_cfg.mode == EQ_ORIGINAL)
        original_page(ui, kLeft + 1, y + 1, width - 2, curve_h);
    else
        curve_page(ui, kLeft + 1, y + 1, width - 2, curve_h);
}
