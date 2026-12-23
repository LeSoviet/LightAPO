#define NOMINMAX
#include "app.h"
#include "audio_recorder.h"
#include "eq_modes.h"

#include <algorithm>

// Settings: the list of pages at the left and the chosen page at the right.

static const int kX = 224, kW = 884;
static const int kRowH = 44;

struct NavItem { int page; const char* key; const char* name; };
static const NavItem kNav[] = {
    { PAGE_GENERAL, "general", "General" },
    { PAGE_APPEARANCE, "appearance", "Appearance" },
    { PAGE_EQUALIZER, "equalizer", "Equalizer" },
    { PAGE_RECORDING, "recording", "Recording" },
    { PAGE_MICROPHONE, "microphone", "Microphone" },
    { PAGE_CONNECTORS, "connectors", "Connectors" },
    { PAGE_HELP, "help", "Help" },
};

// A card with a title. Returns where its first row starts.
static int section(Ui& ui, int x, int y, int w, const std::string& title, int content_h)
{
    ui.card(x, y, w, content_h + 52);
    ui.text(title, x + 16, y + 15, w - 32, 20, 14, true, g_theme.text);
    return y + 41;
}

static int section_end(int rows_y, int content_h)
{
    return rows_y - 41 + content_h + 52 + 8;
}

static void row_label(Ui& ui, int x, int y, int w, const std::string& label, const std::string& hint = "")
{
    if (hint.empty()) {
        ui.text(label, x, y, w, kRowH, 13, false, g_theme.text);
    } else {
        ui.text(label, x, y + 6, w, 18, 13, false, g_theme.text);
        ui.text(hint, x, y + 23, w, 16, 11, false, g_theme.text2);
    }
}

static void setting_switch(Ui& ui, int y, int setting, const char* key, const char* label, const char* hint = "", bool enabled = true)
{
    Control c = make_button(key, label, kX + 16, y, kW - 32, kRowH, [setting] { toggle_setting(setting); }, Look::Switch);
    c.label2 = hint;
    c.on = read_setting(setting);
    c.enabled = enabled;
    ui.put(c);
}

static void options(Ui& ui, int right, int y, int item_w, const std::vector<std::string>& labels, const std::string& key,
                    const std::string& name, int chosen, std::function<void(int)> pick, bool enabled = true)
{
    const int n = (int)labels.size(), w = n * item_w + (n - 1) * 4 + 6, l = right - w;
    ui.option_frame(l, y, w, 36);
    for (int i = 0; i < n; i++) {
        Control c = make_button(key + "-" + std::to_string(i), name + ": " + labels[i], l + 3 + i * (item_w + 4), y + 4, item_w, 28,
                                [pick, i] { pick(i); }, Look::Option);
        c.label = labels[i];
        c.on = i == chosen;
        c.enabled = enabled;
        ui.put(c);
    }
}

// A field that opens the list of devices.
static void device_field(Ui& ui, const std::string& key, const std::string& name, int l, int t, int w, const std::vector<std::string>& devices,
                         int now, std::function<void(int)> pick, const std::string& missing = "")
{
    const std::string shown = now >= 0 ? devices[now] : missing;
    Control c = make_control(Look::Field, key, name + ": " + shown, l, t, w, 36);
    c.label = shown;
    c.press = [c, devices, now, pick] {
        const int picked = popup_menu(c.l, c.b, devices, now);
        if (picked >= 0 && picked != now)
            pick(picked);
    };
    ui.put(c);
}

static std::vector<std::string> microphone_names()
{
    std::vector<std::string> names;
    for (const MicDevice& m : g_mic.devices)
        names.push_back(m.name);
    return names;
}

// ---- Microphone ----

static void microphone(Ui& ui)
{
    if (g_mic.chosen < 0) {
        const int y = section(ui, kX, 60, kW, "Microphone", kRowH);
        ui.text("Windows has no microphone ready. Connect one, or turn it on in the sound settings of Windows.", kX + 16, y, kW - 32,
                kRowH, 13, false, g_theme.text2);
        return;
    }
    const int right = kX + kW - 16;
    device_field(ui, "mic-device", "Microphone", kX + kW - 340, 12, 340, microphone_names(), g_mic.chosen, choose_microphone);
    int y = section(ui, kX, 60, kW, "Works with any driver", kRowH * 3);
    row_label(ui, kX + 16, y, 160, "Volume");
    Control vol = make_value(Look::Slider, "mic-volume", "Microphone volume (%)", kX + 193, y + 8, 490, 28, std::round(g_mic.volume * 100.0),
                             0.0, 100.0, 1.0, set_mic_volume);
    ui.put(vol);
    ui.text(format_text("%.0f%%", vol.value), kX + 700, y, 60, kRowH, 13, true, g_theme.text, DT_RIGHT);
    Control mute = make_button("mic-mute", "Mute microphone", right - 80, y + 4, 80, 36, toggle_mic_mute, Look::Toggle);
    mute.label = "Mute";
    mute.on = g_mic.muted;
    ui.put(mute);
    y += kRowH;
    row_label(ui, kX + 16, y, 160, "Level");
    if (ui.shows(kX + 193, y, right, y + kRowH)) {
        const float l = kX + 193.0f, t = y + 16.0f, filled = (float)std::min(1.0, level_fraction(g_mic_level)) * 488.0f;
        fill_round(ui.dc, l, t, l + 490, t + 12, 0, g_theme.disp, &g_theme.mark);
        if (filled >= 0.5f)
            fill_round(ui.dc, l + 1, t + 1, l + 1 + filled, t + 11, 0, g_theme.green);
    }
    ui.text(g_mic_level > 0.001f ? format_text("%.1f dB", 20.0 * std::log10(g_mic_level)) : "-inf", kX + 690, y, 70, kRowH, 13, true, g_theme.text, DT_RIGHT);
    Control level = make_control(Look::Text, "mic-level", "Microphone level", kX + 193, y + 8, 490, 28);
    ui.put(level);
    y += kRowH;
    row_label(ui, kX + 16, y, 160, "Format");
    Control format = make_control(Look::Field, "mic-format", "Format: " + (g_mic.format_ok ? mic_format_label(g_mic.format) : "not available"), right - 280, y + 4, 280, 36);
    format.label = g_mic.format_ok ? mic_format_label(g_mic.format) : "Not available";
    format.enabled = g_mic.format_ok && !g_mic.formats.empty();
    format.press = [format] {
        std::vector<std::string> labels;
        int now = -1;
        for (size_t i = 0; i < g_mic.formats.size(); i++) {
            labels.push_back(mic_format_label(g_mic.formats[i]));
            if (labels.back() == mic_format_label(g_mic.format))
                now = (int)i;
        }
        labels.push_back("Reset to the default of the driver");
        const int picked = popup_menu(format.l, format.b, labels, now);
        if (picked == (int)labels.size() - 1)
            reset_mic_format();
        else if (picked >= 0)
            set_mic_format(picked);
    };
    ui.put(format);

    y = section(ui, kX, section_end(y - kRowH * 2, kRowH * 3), kW, "Depends on the manufacturer", kRowH * 4);
    const std::string no = "Not offered by this device";
    row_label(ui, kX + 16, y, 400, "Boost", "Extra gain for quiet microphones");
    if (g_mic.boost_ok) {
        std::vector<std::string> labels;
        std::vector<double> steps;
        const double step = std::max(1.0f, g_mic.boost_step);
        for (double db = g_mic.boost_min; db <= g_mic.boost_max + 0.01 && labels.size() < 5; db += step) {
            steps.push_back(db);
            labels.push_back(std::fabs(db) < 0.05 ? "Off" : format_text("%+.0f dB", db));
        }
        int chosen = 0;
        for (size_t i = 0; i < steps.size(); i++)
            if (std::fabs(steps[i] - g_mic.boost) < std::fabs(steps[chosen] - g_mic.boost))
                chosen = (int)i;
        options(ui, right, y + 4, 64, labels, "mic-boost", "Microphone boost", chosen, [steps](int i) { set_mic_boost(steps[i]); });
    } else {
        ui.text(no, right - 300, y, 300, kRowH, 13, false, g_theme.text2, DT_RIGHT);
    }
    struct Effect { const char* key; const char* label; const char* hint; bool ok, on; void (*press)(); };
    const Effect effects[] = {
        { "mic-agc", "Automatic gain", "Evens out your voice", g_mic.agc_ok, g_mic.agc, toggle_mic_agc },
        { "mic-noise", "Noise suppression", "Lowers fans and hum. Applies to the next recording.", g_mic.ns_ok, g_mic.ns, toggle_mic_noise },
        { "mic-echo", "Echo cancellation", "Removes your speakers from the microphone", g_mic.aec_ok, g_mic.aec, toggle_mic_echo },
    };
    for (const Effect& e : effects) {
        y += kRowH;
        if (e.ok) {
            Control c = make_button(e.key, e.label, kX + 16, y, kW - 32, kRowH, e.press, Look::Switch);
            c.label2 = e.hint;
            c.on = e.on;
            ui.put(c);
        } else {
            row_label(ui, kX + 16, y, 400, e.label, e.hint);
            ui.text(no, right - 300, y, 300, kRowH, 13, false, g_theme.text2, DT_RIGHT);
        }
    }
}

// ---- Connectors ----

struct JackLook { const char* color; COLORREF paint; };

// Color of the real connector as the card reports it, or the usual color of its use.
static JackLook jack_look(const Jack& pin)
{
    switch (pin.color) {
    case 1: return { "Black", RGB(70, 70, 70) };
    case 2: return { "Grey", RGB(150, 150, 150) };
    case 3: return { "Blue", RGB(79, 163, 227) };
    case 4: return { "Green", RGB(61, 165, 93) };
    case 5: return { "Red", RGB(214, 69, 65) };
    case 6: return { "Orange", RGB(235, 137, 47) };
    case 7: return { "Yellow", RGB(226, 190, 60) };
    case 8: return { "Purple", RGB(143, 99, 190) };
    case 9: return { "Pink", RGB(233, 130, 165) };
    case 14: return { "White", RGB(240, 240, 240) };
    default: break;
    }
    switch (pin.role) {
    case ROLE_LINE_IN: return { "", RGB(79, 163, 227) };
    case ROLE_MICROPHONE: return { "", RGB(233, 130, 165) };
    case ROLE_HEADPHONES: case ROLE_SPEAKERS: return { "", RGB(61, 165, 93) };
    default: return { "", RGB(150, 150, 150) };
    }
}

static const char* role_name(unsigned role)
{
    switch (role) {
    case ROLE_LINE_IN: return "Line in";
    case ROLE_MICROPHONE: return "Microphone";
    case ROLE_HEADPHONES: return "Headphones";
    case ROLE_SPEAKERS: return "Speakers";
    case ROLE_REAR: return "Rear speakers";
    case ROLE_CENTER: return "Center and subwoofer";
    case ROLE_SIDE: return "Side speakers";
    default: return "Unknown";
    }
}

static const char* role_use(unsigned role)
{
    switch (role) {
    case ROLE_LINE_IN: return "A phone, player or console";
    case ROLE_MICROPHONE: return "A headset or desk microphone";
    case ROLE_HEADPHONES: return "Also a headset with one plug";
    case ROLE_SPEAKERS: return "Desktop speakers, front left and right";
    case ROLE_REAR: return "Of a 5.1 or 7.1 set";
    case ROLE_CENTER: return "Of a 5.1 or 7.1 set";
    case ROLE_SIDE: return "Of a 7.1 set";
    default: return "";
    }
}

static void jack_menu(int index, int l, int b)
{
    static const unsigned kRoles[] = { ROLE_LINE_IN, ROLE_MICROPHONE, ROLE_HEADPHONES, ROLE_SPEAKERS, ROLE_REAR, ROLE_CENTER, ROLE_SIDE };
    const Jack pin = g_cards[g_card].connectors[index];
    std::vector<unsigned> roles;
    std::vector<std::string> labels;
    int now = -1;
    for (unsigned role : kRoles) {
        if (!(pin.supported_mask & (1u << role)) && role != pin.role)
            continue;
        if (role == pin.role)
            now = (int)roles.size();
        roles.push_back(role);
        labels.push_back(role_name(role));
    }
    const int picked = popup_menu(l, b, labels, now);
    if (picked >= 0 && picked != now)
        set_jack_role(index, roles[picked]);
}

// Why a card has no connectors to show.
static const char* no_connectors(CardLink link)
{
    switch (link) {
    case CardLink::Usb: return "This device connects by USB. It has no connectors to change.";
    case CardLink::Bluetooth: return "This device connects by Bluetooth. It has no connectors to change.";
    case CardLink::Screen: return "This sound goes to a screen through its video cable. It has no connectors to change.";
    case CardLink::Virtual: return "This device is made by a program. It has no connectors.";
    default: return "The driver of this card does not say which connectors it has.";
    }
}

static void connectors(Ui& ui)
{
    if (g_cards.empty()) {
        const int y = section(ui, kX, 60, kW, "Connectors", kRowH);
        ui.text("Windows has no sound card ready.", kX + 16, y, kW - 32, kRowH, 13, false, g_theme.text2);
        return;
    }
    std::vector<std::string> names;
    for (const SoundCard& c : g_cards)
        names.push_back(c.name);
    device_field(ui, "card", "Sound card", kX + kW - 340, 12, 340, names, g_card, choose_card);
    const SoundCard& card = g_cards[g_card];
    const std::vector<Jack>& jacks = card.connectors;
    if (jacks.empty()) {
        const int y = section(ui, kX, 60, kW, card.name, kRowH);
        ui.text(no_connectors(card.link), kX + 16, y, kW - 32, kRowH, 13, false, g_theme.text2);
        return;
    }
    // Some drivers do not say where each connector is: then they all go together.
    const bool located = std::all_of(jacks.begin(), jacks.end(), [](const Jack& p) { return p.located; });
    const int half = ((int)jacks.size() + 1) / 2;
    const auto side_of = [&](int i) { return located ? (jacks[i].front ? 0 : 1) : (i < half ? 0 : 1); };
    int count[2] = {};
    for (int i = 0; i < (int)jacks.size(); i++)
        count[side_of(i)]++;
    const int most = std::max(1, std::max(count[0], count[1]));
    const int step = std::min(80, 430 / most), height = 70 + most * step; // always fits with the card below
    const int column = located ? (kW - 8) / 2 : kW / 2;
    if (!located) {
        ui.card(kX, 60, kW, height);
        ui.text("Connectors", kX + 16, 75, 200, 20, 14, true, g_theme.text);
        ui.text("The driver does not say which ones are at the front", kX + 16, 97, 400, 16, 11, false, g_theme.text2);
    }
    for (int side = 0; side < 2; side++) {
        const int x = kX + side * (located ? column + 8 : column - 12), w = located ? column - 32 : column - 20;
        if (located) {
            ui.card(x, 60, column, height);
            ui.text(side ? "Rear panel" : "Front panel", x + 16, 75, 200, 20, 14, true, g_theme.text);
            ui.text(side ? "On the back of the PC" : "On the front or top of the PC", x + 16, 97, 300, 16, 11, false, g_theme.text2);
            if (!count[side])
                ui.text("No connectors found", x + 16, 124, 300, 40, 13, false, g_theme.text2);
        }
        int y = 122;
        for (int i = 0; i < (int)jacks.size(); i++) {
            const Jack& pin = jacks[i];
            if (side_of(i) != side)
                continue;
            const JackLook look = jack_look(pin);
            const bool changes = pin.widget != 0;
            const char* state = !pin.detects ? "" : pin.plugged ? "Plugged in" : "Empty";
            Control c = make_control(changes ? Look::Choice : Look::Text, format_text("connector-%d", i + 1),
                                     format_text("%s%s%s%s.%s%s", !located ? "" : side ? "Rear panel, " : "Front panel, ", look.color,
                                                 *look.color ? " " : "", role_name(pin.role), *state ? " " : "", state),
                                     x + 16, y, w, step - 8);
            if (changes) {
                c.role = AccRole::Button;
                c.press = [i, c] { jack_menu(i, c.l, c.b); };
                c.tip = "Choose what this connector is for";
            } else {
                ui.inner_card(c.l, c.t, w, step - 8);
            }
            ui.put(c);
            const int mid = (c.t + c.b) / 2;
            if (ui.dc) {
                const float cx = c.l + 34.0f, cy = (float)mid;
                fill_circle(ui.dc, cx, cy, 19.0f, RGB(255, 255, 255));
                fill_circle(ui.dc, cx, cy, 17.0f, look.paint);
                fill_circle(ui.dc, cx, cy, 10.0f, RGB(255, 255, 255));
                fill_circle(ui.dc, cx, cy, 8.0f, RGB(20, 20, 20));
                if (pin.plugged && pin.detects)
                    fill_circle(ui.dc, cx, cy, 5.0f, RGB(255, 255, 255));
            }
            const int end = changes ? 40 : 16; // the arrow of the ones that change
            ui.text(role_name(pin.role), c.l + 66, mid - 20, 220, 20, 14, true, g_theme.text);
            ui.text(role_use(pin.role), c.l + 66, mid + 1, 220, 18, 12, false, g_theme.text2);
            ui.text(look.color, c.r - end - 104, mid - (*state ? 19 : 9), 104, 18, 12, false, g_theme.text, DT_RIGHT);
            ui.text(state, c.r - end - 104, mid + (*look.color ? 1 : -9), 104, 18, 12, pin.plugged, pin.plugged ? g_theme.text : g_theme.text2, DT_RIGHT);
            if (changes)
                draw_icon(ui.dc, Icon::Down, c.r - 20.0f, (float)mid, g_theme.text2);
            y += step;
        }
    }
    if (!card_is_realtek()) {
        ui.card(kX, 60 + height + 8, kW, 60);
        ui.text("To change what a connector is for, use the app of the manufacturer of this card.", kX + 16, 60 + height + 8, kW - 32, 60, 13, false, g_theme.text2);
        return;
    }
    const int y = section(ui, kX, 60 + height + 8, kW, "Realtek only", kRowH * 2);
    Control ask = make_button("ask-front", "Ask when something is plugged in front", kX + 16, y, kW - 32, kRowH, toggle_front_popup, Look::Switch);
    ask.label2 = "Off keeps the front and the rear working together";
    ask.on = !g_front_popup_disabled;
    ui.put(ask);
    Control split = make_button("separate-inputs", "Show each input as its own device", kX + 16, y + kRowH, kW - 32, kRowH, toggle_inputs_separate, Look::Switch);
    split.label2 = "Off joins the inputs of the same type";
    split.on = g_inputs_separate;
    ui.put(split);
}

// ---- Equalizer ----

static void bands_preview(Ui& ui, int l, int t, int w, int h)
{
    ui.display(l, t, w, h);
    if (!ui.shows(l, t, l + w, t + h))
        return;
    const float mid = t + h / 2.0f - 10;
    fill_round(ui.dc, l + 1.0f, mid - 1.25f, l + w - 1.0f, mid + 1.25f, 0, g_theme.curve);
    const std::vector<EqPoint> points = g_cfg.simple.empty() ? eq_simple_defaults(simple_bands()) : g_cfg.simple;
    const float r = g_theme.radius <= 2 ? 0.0f : 12.0f;
    const auto node = [&](double freq, const std::string& name, int size) {
        const int x = l + (int)std::lround(std::log10(freq / 20.0) / 3.0 * w);
        fill_round(ui.dc, x - size / 2.0f, mid - 12, x + size / 2.0f, mid + 12, r, g_theme.disp, &g_theme.curve);
        ui.text(name, x - size / 2, (int)mid - 12, size, 24, 11, true, g_theme.disp_text, DT_CENTER);
        ui.text(hz_text(freq), x - 20, (int)mid + 20, 40, 16, 11, false, g_theme.disp_text2, DT_CENTER);
    };
    node(g_cfg.lowshelf_fc, "Bass", 44);
    for (size_t i = 0; i < points.size(); i++)
        node(points[i].freq, std::to_string(i + 1), 24);
}

static void equalizer_settings(Ui& ui)
{
    const int right = kX + kW - 16;
    int y = section(ui, kX, 60, kW, "Simple", kRowH + 128);
    row_label(ui, kX + 16, y, 500, "Bands", "Bass has its own point");
    const int count = simple_bands();
    options(ui, right, y + 4, 56, { "4", "6", "8" }, "simple-bands", "Bands", count == 4 ? 0 : count == 6 ? 1 : count == 8 ? 2 : -1,
            [](int i) { set_simple_bands(4 + i * 2); });
    bands_preview(ui, kX + 16, y + kRowH + 8, kW - 32, 116);

    y = section(ui, kX, section_end(y, kRowH + 128), kW, "Advanced", kRowH * 2);
    row_label(ui, kX + 16, y, 500, "Bands", "Double-click the curve to add one");
    ui.text(format_text("Up to %d", kEqAdvancedMax), right - 200, y, 200, kRowH, 13, false, g_theme.text, DT_RIGHT);

    setting_switch(ui, y + kRowH, SETTING_SPECTRUM, "spectrum", "Show the spectrum");

    y = section(ui, kX, section_end(y, kRowH * 2), kW, "Original", kRowH);
    row_label(ui, kX + 16, y, 500, "Bands", "Keeps its own values");
    ui.text("31, fixed", right - 200, y, 200, kRowH, 13, false, g_theme.text, DT_RIGHT);
}

// ---- Recording ----

static void recording(Ui& ui)
{
    const int right = kX + kW - 16;
    int y = section(ui, kX, 60, kW, "Source", 139);
    struct Source { int id; const char* key; const char* name; const char* hint; Icon icon; };
    const Source sources[] = {
        { RECORDER_SOURCE_STEREO, "source-pc", "PC audio", "Everything you hear, without the equalizer", Icon::Monitor },
        { RECORDER_SOURCE_MIC, "source-mic", "Microphone", "Only your voice", Icon::Mic },
        { RECORDER_SOURCE_BOTH, "source-both", "Both", "Your voice and the PC in one file", Icon::Both },
    };
    const bool busy = recorder_is_recording();
    for (int i = 0; i < 3; i++) {
        const Source& s = sources[i];
        Control c = make_button(s.key, std::string(s.name) + ". " + s.hint, kX + 16 + i * 287, y + 3, 278, 128, [s] { set_rec_source(s.id); }, Look::Choice);
        c.on = g_rec_source == s.id;
        c.enabled = !busy;
        c.tip = busy ? "Stop the recording to change this" : "";
        ui.put(c);
        if (ui.dc) {
            draw_icon(ui.dc, s.icon, c.l + 28.0f, c.t + 28.0f, g_theme.text);
            fill_circle(ui.dc, c.r - 22.0f, c.t + 28.0f, 8.5f, g_theme.disp, &g_theme.mark);
            if (c.on)
                fill_circle(ui.dc, c.r - 22.0f, c.t + 28.0f, 4.5f, contrast_ratio(g_theme.accent, g_theme.disp) >= 3.0 ? g_theme.accent : g_theme.disp_text);
        }
        ui.text(s.name, c.l + 14, c.t + 76, 250, 20, 14, true, g_theme.text);
        ui.text(s.hint, c.l + 14, c.t + 98, 256, 16, 11, false, g_theme.text2);
    }

    y = section(ui, kX, section_end(y, 139), kW, "Microphone", kRowH * 2);
    row_label(ui, kX + 16, y, 300, "Device");
    std::vector<std::string> names = { "Windows default" };
    int chosen = g_rec_mic.empty() ? 0 : -1;
    for (const MicDevice& m : g_mic.devices) {
        if (m.id == g_rec_mic)
            chosen = (int)names.size();
        names.push_back(m.name);
    }
    device_field(ui, "rec-device", "Microphone to record", right - 340, y + 4, 340, names, chosen,
                 [](int i) { set_rec_microphone(i ? g_mic.devices[i - 1].id : L""); }, "Not connected: uses the Windows default");
    y += kRowH;
    const bool both = g_rec_source == RECORDER_SOURCE_BOTH;
    Control level = make_button("auto-level", "Auto level", kX + 16, y, kW - 32, kRowH, [] { set_rec_auto_level(!g_rec_auto_level); }, Look::Switch);
    level.label2 = "Keeps your voice above the PC audio. Needs Both.";
    level.on = g_rec_auto_level && both;
    level.enabled = both;
    ui.put(level);

    y = section(ui, kX, section_end(y - kRowH, kRowH * 2), kW, "Files", kRowH * 2);
    row_label(ui, kX + 16, y, 500, "Folder", "Music, LightAPO Recordings");
    ui.put(make_button("open-folder", "Open folder", right - 104, y + 4, 104, 36, open_recordings_folder));
    row_label(ui, kX + 16, y + kRowH, 300, "Format");
    ui.text("MP3, 128 kbps", right - 200, y + kRowH, 200, kRowH, 13, false, g_theme.text, DT_RIGHT);
}

// ---- Appearance ----

static const char* const kThemeHints[THEME_COUNT] = {
    "The look of LightAPO", "White panels, dark text", "A late 90s music player", "An early 2000s media player",
    "Music software, in gray", "Black ink on white", "Music software, in black"
};
static const int kThemeOrder[THEME_COUNT] = {
    THEME_DARK, THEME_LIGHT, THEME_STUDIO, THEME_STUDIO_BLACK, THEME_RETRO, THEME_BLUE, THEME_PAPER
};

// The main window in small, with the colors of the theme.
static void theme_preview(HDC dc, const Theme& t, float l, float top)
{
    const float round = t.radius > 2 ? 2.0f : 0.0f;
    const auto px = [](float v) { return std::round(v * 190 / 262); };
    const auto box = [&](float x0, float y0, float x1, float y1, COLORREF fill, const COLORREF* border = nullptr) {
        fill_round(dc, l + px(x0), top + px(y0), l + px(x1), top + px(y1), round, fill, border);
    };
    fill_round(dc, l, top, l + 190, top + px(130), 0, t.bg);
    fill_round(dc, l, top, l + 190, top + px(9), 0, t.title);
    // Top bar: preset, modes, Settings, On.
    box(6, 14, 54, 24, t.control, &t.mark);
    box(11, 18, 34, 20, t.text);
    box(84, 14, 160, 24, t.control, &t.mark);
    box(109, 15, 135, 23, t.fill);
    box(196, 14, 226, 24, t.control, &t.mark);
    box(230, 14, 256, 24, t.green);
    // Curve.
    box(6, 29, 211, 91, t.disp, &t.mark);
    for (int x = 47; x < 211; x += 41)
        fill_round(dc, l + px((float)x), top + px(29) + 1, l + px((float)x) + 1, top + px(91) - 1, 0, t.grid);
    std::vector<float> curve;
    const auto height = [](float x) { return 61 - 17 * std::sin(x * 9.4f - 0.6f) * (0.5f + 0.5f * x); };
    for (int i = 0; i <= 64; i++) {
        curve.push_back(l + (8 + i / 64.0f * 201) * 190 / 262);
        curve.push_back(top + height(i / 64.0f) * 190 / 262);
    }
    draw_curve(dc, curve, 2.0f, t.curve);
    for (float x : { 0.23f, 0.565f, 0.9f })
        fill_circle(dc, l + (8 + x * 201) * 190 / 262, top + height(x) * 190 / 262, 3.5f, t.disp, &t.curve);
    // Recorder and mixer.
    box(6, 95, 211, 113, t.card, &t.card_border);
    fill_circle(dc, l + px(17), top + px(104), 3, t.rec);
    box(28, 102, 58, 106, t.text);
    box(150, 99, 162, 109, t.fill);
    box(168, 99, 204, 109, t.control, &t.mark);
    box(6, 117, 211, 125, t.card, &t.card_border);
    // Master.
    box(216, 29, 256, 125, t.card, &t.card_border);
    box(224, 35, 235, 101, t.disp, &t.mark);
    box(238, 35, 249, 101, t.disp, &t.mark);
    box(225, 48, 234, 60, t.peak);
    box(239, 53, 248, 64, t.peak);
    box(225, 60, 234, 100, t.green);
    box(239, 64, 248, 100, t.green);
    box(222, 107, 251, 119, t.disp, &t.mark);
}

static void appearance(Ui& ui)
{
    const ThemeChoice now = theme_choice();
    int y = section(ui, kX, 60, kW, "Theme", 312);
    for (int n = 0; n < THEME_COUNT; n++) {
        const int i = kThemeOrder[n], l = kX + 16 + n % 4 * 215, t = y + 3 + n / 4 * 156;
        Control c = make_button(format_text("theme-%d", i), std::string("Theme: ") + kThemeNames[i] + ". " + kThemeHints[i], l, t, 206, 148,
                                [i] { set_theme(i); }, Look::Choice);
        c.on = now.theme == i;
        ui.put(c);
        if (ui.shows(l, t, l + 206, t + 148)) {
            ThemeChoice preview = now;
            preview.theme = i;
            theme_preview(ui.dc, make_theme(preview), l + 8.0f, t + 8.0f);
        }
        ui.text(kThemeNames[i], l + 10, t + 106, 130, 20, 13, true, g_theme.text);
        ui.text(kThemeHints[i], l + 10, t + 125, 186, 16, 11, false, g_theme.text2);
        if (c.on)
            ui.text("In use", l + 136, t + 106, 60, 20, 11, true, g_theme.text, DT_RIGHT);
    }

    const bool dark = now.theme == THEME_DARK, colors = dark || now.theme == THEME_LIGHT;
    y = section(ui, kX, section_end(y, 312), kW, std::string("Colors of ") + kThemeNames[now.theme], dark ? 124 : colors ? 60 : 32);
    if (!colors) {
        ui.text("This theme keeps its own colors. Dark and Light let you choose them.", kX + 16, y, kW - 32, 32, 13, false, g_theme.text2);
        return;
    }
    const auto swatches = [&](int top, const char* title, const char* hint, const char* key, int count, const char* const* names, int chosen,
                              std::function<ThemeChoice(int)> sample, std::function<void(int)> pick) {
        ui.text(title, kX + 16, top + 10, 230, 18, 13, false, g_theme.text);
        ui.text(hint, kX + 16, top + 28, 230, 16, 11, false, g_theme.text2);
        for (int i = 0; i < count; i++) {
            const int l = kX + 252 + i * 89;
            const bool windows = i == ACCENT_WINDOWS;
            Control c = make_button(format_text("%s-%d", key, i), std::string(title) + ": " + (windows ? "Windows" : names[i]), l, top, 80, 56,
                                    [pick, i] { pick(i); }, Look::Choice);
            c.on = i == chosen;
            if (windows)
                c.tip = "The accent color of Windows";
            ui.put(c);
            if (ui.shows(l, top, l + 80, top + 56)) {
                const Theme t = make_theme(sample(i));
                const bool back = names == kToneNames;
                fill_round(ui.dc, l + 8.0f, top + 8.0f, l + 72.0f, top + 32.0f, 3, back ? t.bg : t.accent, &g_theme.mark);
                if (back)
                    fill_round(ui.dc, l + 40.0f, top + 9.0f, l + 71.0f, top + 31.0f, 2, t.card);
            }
            ui.text(windows ? "Windows" : names[i], l, top + 34, 80, 18, 12, c.on, g_theme.text, DT_CENTER);
        }
    };
    swatches(y + 3, "Main color", "Buttons, knobs and the curve", "accent", ACCENT_COUNT + (now.has_windows_accent ? 1 : 0), kAccentNames,
             now.use_windows_accent ? ACCENT_WINDOWS : now.accent, [now](int i) {
                 ThemeChoice c = now;
                 c.use_windows_accent = i == ACCENT_WINDOWS;
                 c.accent = i;
                 return c;
             }, [](int i) { set_theme_colors(-1, i); });
    if (dark)
        swatches(y + 67, "Background", "The window and its panels", "background", TONE_COUNT, kToneNames, now.tone, [now](int i) {
            ThemeChoice c = now;
            c.tone = i;
            return c;
        }, [](int i) { set_theme_colors(i, -1); });
}

// ---- General ----

static void general(Ui& ui)
{
    int y = section(ui, kX, 60, kW, "Startup", kRowH * 2);
    setting_switch(ui, y, SETTING_STARTUP, "startup", "Start with Windows");
    setting_switch(ui, y + kRowH, SETTING_START_IN_TRAY, "start-in-tray", "Start in the tray");
    y = section(ui, kX, section_end(y, kRowH * 2), kW, "Window", kRowH * 3);
    setting_switch(ui, y, SETTING_CLOSE_TO_TRAY, "close-to-tray", "Keep running in the tray when closed");
    setting_switch(ui, y + kRowH, SETTING_TOPMOST, "always-on-top", "Always on top");
    setting_switch(ui, y + kRowH * 2, SETTING_REMEMBER_POSITION, "remember-position", "Remember the position");
    y = section(ui, kX, section_end(y, kRowH * 3), kW, "Updates", kRowH);
    setting_switch(ui, y, SETTING_UPDATES, "auto-update-check", "Check once a day", "Only tells you. It never installs anything.");
    y = section(ui, kX, section_end(y, kRowH), kW, "Display", kRowH);
    setting_switch(ui, y, SETTING_MPO, "mpo", "Turn off Multi-Plane Overlay", "Can fix flicker on some graphics cards. Affects all of Windows and needs a restart.");
}

void settings_page(Ui& ui)
{
    Control back = make_button("back", "Back to the equalizer", 12, 12, 36, 36, [] { show_page(PAGE_MAIN); });
    back.label.clear();
    back.icon = Icon::Left;
    back.tip = "Back";
    ui.put(back);
    ui.text("Settings", 60, 12, 150, 36, 16, true, g_theme.text);
    int y = 60;
    const char* title = "";
    for (const NavItem& n : kNav) {
        Control c = make_button(n.key, n.name, 12, y, 200, 36, [n] { show_page(n.page); }, Look::Nav);
        c.on = g_page == n.page;
        if (c.on)
            title = n.name;
        ui.put(c);
        y += 40;
    }
    ui.title(title, kX, 12, 500, 36);
    switch (g_page) {
    case PAGE_MICROPHONE: microphone(ui); break;
    case PAGE_CONNECTORS: connectors(ui); break;
    case PAGE_EQUALIZER: equalizer_settings(ui); break;
    case PAGE_RECORDING: recording(ui); break;
    case PAGE_APPEARANCE: appearance(ui); break;
    case PAGE_HELP: help_page(ui); break;
    default: general(ui); break;
    }
}
