#define NOMINMAX
#include "app.h"
#include "audio_recorder.h"
#include "list_logic.h"
#include "presets.h"
#include "recordings.h"

#include <algorithm>

// The two pages with a list: Presets and Recordings.

static std::vector<PresetListRow> g_rows;           // with the names of the parts
static std::vector<PresetHistoryEntry> g_earlier;   // versions of the preset in use
static std::vector<RecordingEntry> g_recordings;
static ListView g_preset_list, g_earlier_list, g_recording_list;

static const int kTop = 60, kPad = 12;

static int card_h()
{
    return g_client_h - kTop - 12;
}

void refresh_lists()
{
    if (g_page == PAGE_PRESETS) {
        scan_profile_dir();
        g_rows = preset_rows();
        g_earlier = preset_history(g_profile);
    }
    if (g_page == PAGE_RECORDINGS)
        g_recordings = list_recordings();
}

// ---- Lists ----

// The part of the list that is painted: from "first" and up to "visible" rows.
static void place_list(Ui& ui, const char* key, ListView* list, int count, int visible, int l, int t, int w, int h)
{
    list->count = count;
    list->visible = visible;
    list->move_to(list->first);
    Control back = make_control(Look::Area, std::string(key) + "-list", "", l, t, w, h);
    back.hidden = true;
    back.wheel = [list](int steps) { list->move_to(list->first - steps); repaint(); };
    ui.put(back);
    if (!list->scrolls())
        return;
    Control bar = make_value(Look::Scroll, std::string(key) + "-scroll", "", l + w - 20, t + kPad, 16, h - 2 * kPad,
                             list->first, 0, list->last_first(), 1, [list](double row) { list->move_to((int)row); repaint(); });
    bar.thumb = list->thumb(h - 2 * kPad);
    bar.hidden = true;
    bar.wheel = back.wheel;
    ui.put(bar);
}

// Wheel and keys of the control "key-row".
static void in_list(Control* c, const std::string& key, ListView* list, int row, const std::function<bool(int)>& usable)
{
    c->group = control_id(key + "-group");
    c->wheel = [list](int steps) { list->move_to(list->first - steps); repaint(); };
    c->move = [=](int rows) {
        int to = std::min(std::max(row + rows, 0), list->count - 1);
        const int dir = rows > 0 ? 1 : -1;
        while (to >= 0 && to < list->count && !usable(to))
            to += dir;
        if (to < 0 || to >= list->count) { // only the name of a part is left that way
            to = dir > 0 ? list->count - 1 : 0;
            list->reveal(to);
            while (!usable(to))
                to -= dir;
        }
        list->reveal(to);
        focus_key(key + "-" + std::to_string(to));
    };
}

static void page_top(Ui& ui, const char* title)
{
    Control back = make_button("back", "Back to the equalizer", 12, 12, 36, 36, [] { show_page(PAGE_MAIN); });
    back.label.clear();
    back.icon = Icon::Left;
    back.tip = "Back";
    ui.put(back);
    ui.title(title, 60, 12, 400, 36);
}

// ---- Presets ----

void presets_page(Ui& ui)
{
    page_top(ui, "Presets");
    const bool fixed = g_profile == "Default";
    Control save = make_button("save", "Save preset", g_client_w - 324, 12, 62, 36, save_preset);
    save.label = "Save";
    save.enabled = g_unsaved;
    save.tip = "Save the changes to this preset";
    ui.put(save);
    ui.put(make_button("save-as", "Save as", g_client_w - 254, 12, 78, 36, save_preset_as));
    Control rename = make_button("rename", "Rename", g_client_w - 168, 12, 76, 36, rename_preset);
    Control remove = make_button("delete", "Delete", g_client_w - 84, 12, 72, 36, delete_preset);
    rename.enabled = remove.enabled = !fixed;
    rename.tip = fixed ? "Default keeps its name" : "Change the name of " + g_profile;
    remove.tip = fixed ? "Default stays" : "Delete " + g_profile;
    ui.put(rename);
    ui.put(remove);

    const int w = (g_client_w - 32) / 2, h = card_h(), pitch = 42;
    ui.card(12, kTop, w, h);
    place_list(ui, "preset", &g_preset_list, (int)g_rows.size(), (h - 26) / pitch, 12, kTop, w, h);
    for (int i = g_preset_list.first; i < std::min(g_preset_list.count, g_preset_list.first + g_preset_list.visible); i++) {
        const PresetListRow& row = g_rows[i];
        const int y = kTop + 13 + (i - g_preset_list.first) * pitch;
        if (row.header) {
            ui.text(row.label, 28, y + 8, 300, 20, 13, true, g_theme.text2);
            continue;
        }
        const std::string name = row.label;
        Control c = make_button("preset-" + std::to_string(i), name, 24, y, w - 48, 38, [name] {
            select_profile(g_main_hwnd, name);
            refresh_lists();
        }, Look::Nav);
        c.on = name == g_profile;
        if (c.on && g_unsaved) {
            c.name += " (unsaved)";
            c.label += " *";
        }
        in_list(&c, "preset", &g_preset_list, i, [](int to) { return !g_rows[to].header; });
        ui.put(c);
    }

    const int x = 20 + w, list_t = kTop + 48;
    ui.card(x, kTop, w, h);
    ui.text("Earlier versions of " + g_profile, x + 16, kTop + 15, w - 32, 20, 14, true, g_theme.text);
    place_list(ui, "earlier", &g_earlier_list, (int)g_earlier.size(), (h - 68) / pitch, x, list_t - 12, w, h - 36);
    if (g_earlier.empty())
        ui.text("None yet. Every time you save changes, the version before them stays here.", x + 16, list_t, w - 32, 20, 13, false, g_theme.text2);
    for (int i = g_earlier_list.first; i < std::min(g_earlier_list.count, g_earlier_list.first + g_earlier_list.visible); i++) {
        const PresetHistoryEntry& e = g_earlier[i];
        const std::string path = e.path;
        Control c = make_button("earlier-" + std::to_string(i), e.label, x + 12, list_t + 1 + (i - g_earlier_list.first) * pitch, w - 48, 38,
                                [path] { load_earlier_version(path); }, Look::Nav);
        c.role = AccRole::Button;
        in_list(&c, "earlier", &g_earlier_list, i, [](int) { return true; });
        ui.put(c);
    }
}

// The arrow of the preset field: the same presets without leaving the equalizer.
void open_presets()
{
    scan_profile_dir();
    std::vector<std::string> items;
    int checked = -1;
    for (const PresetListRow& row : preset_rows()) {
        if (row.header && items.empty())
            continue;
        if (row.label == g_profile && !row.header)
            checked = (int)items.size();
        items.push_back(row.header ? "" : row.label);
    }
    items.push_back("");
    items.push_back("Manage presets");
    const int chosen = popup_menu(12, 48, items, checked);
    if (chosen == (int)items.size() - 1)
        show_page(PAGE_PRESETS);
    else if (chosen >= 0)
        select_profile(g_main_hwnd, items[chosen]);
}

// ---- Recordings ----

static void play_or_stop(const std::wstring& path)
{
    if (playing_recording() == path)
        stop_playback();
    else if (!play_recording(path))
        set_status("Could not play the recording");
    playback_changed();
}

void recordings_page(Ui& ui)
{
    page_top(ui, "Recordings");
    ui.put(make_button("open-folder", "Open folder", g_client_w - 124, 12, 112, 36, open_recordings_folder));
    const int w = g_client_w - 24, h = card_h();
    ui.card(12, kTop, w, h);
    const int pitch = 56, count = (int)g_recordings.size();
    place_list(ui, "recording", &g_recording_list, count, (h - 40) / pitch, 12, kTop, w, h);
    if (!count) {
        ui.text("No recordings yet", 12, kTop + h / 2 - 28, w, 20, 14, true, g_theme.text, DT_CENTER);
        ui.text("What you record on the main page is saved here.", 12, kTop + h / 2 - 4, w, 20, 13, false, g_theme.text2, DT_CENTER);
        return;
    }
    const std::wstring playing = playing_recording();
    const auto all = [](int) { return true; };
    const int first = g_recording_list.first, end = std::min(count, first + g_recording_list.visible);
    for (int i = first; i < end; i++) {
        const RecordingEntry& e = g_recordings[i];
        const int y = kTop + 20 + (i - first) * pitch;
        if (i > first)
            ui.separator(28, y, w - 48);
        ui.text(e.name, 28, y + 9, w - 276, 20, 14, false, g_theme.text);
        ui.text(e.meta, 28, y + 30, w - 276, 16, 11, false, g_theme.text2);
        const std::wstring path = e.path;
        Control copy = make_button("copy-" + std::to_string(i), "Copy " + e.name, w - 196, y + 10, 80, 36, [path] {
            set_status(copy_file_to_clipboard(g_main_hwnd, path) ? "Copied. Paste it with Ctrl+V" : "Could not copy the recording");
        });
        copy.label = "Copy";
        copy.tip = "Copies the file, to paste it in a chat or a folder";
        in_list(&copy, "copy", &g_recording_list, i, all);
        ui.put(copy);
    }
    for (int i = first; i < end; i++) { // after all the Copy buttons, so each column is one Tab stop
        const std::wstring path = g_recordings[i].path;
        const bool on = path == playing;
        Control play = make_button("play-" + std::to_string(i), (on ? "Stop " : "Play ") + g_recordings[i].name, w - 108, kTop + 30 + (i - first) * pitch, 88, 36,
                                   [path] { play_or_stop(path); }, on ? Look::Main : Look::Button);
        play.label = on ? "Stop" : "Play";
        in_list(&play, "play", &g_recording_list, i, all);
        ui.put(play);
    }
}
