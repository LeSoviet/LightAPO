#pragma once

#include <windows.h>

#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "accessibility_logic.h"
#include "ui_theme.h"

// Everything a page needs to describe and draw itself. A page is a function that receives a Ui
// and puts cards, texts and controls on it. The same function runs to paint, to find what is
// under the mouse, to move with the keyboard and to answer a screen reader, so a control can
// never light up in one place and work in another.
//
// All positions are logical pixels (96 DPI).

extern float g_scale;
extern Theme g_theme;

int px(float v);
HFONT ui_font(int size, bool bold = false);
HFONT ui_mono_font(int size);
void ui_fonts_reset(); // after a change of theme or scale
std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& w);
std::string format_text(const char* fmt, ...);

// ---- Drawing ----

enum class Relief { None, Raised, Sunk };

void fill_round(HDC dc, float l, float t, float r, float b, float radius, COLORREF fill,
                const COLORREF* border = nullptr);
void fill_panel(HDC dc, float l, float t, float r, float b, float radius, COLORREF top,
                COLORREF bottom, const COLORREF* border, Relief relief);
void fill_circle(HDC dc, float cx, float cy, float radius, COLORREF fill,
                 const COLORREF* border = nullptr);
void draw_line(HDC dc, float x1, float y1, float x2, float y2, float width, COLORREF color);
void draw_curve(HDC dc, const std::vector<float>& xy, float width, COLORREF color);
void fill_area(HDC dc, const std::vector<float>& xy, COLORREF color, int alpha); // closed shape
void draw_text(HDC dc, const std::string& text, int x, int y, int w, int h, UINT flags,
               HFONT font, COLORREF color);
int text_width(const std::string& text, HFONT font); // logical pixels

enum class Icon { None, Down, Left, Right, Sliders, Power, Record, Pause, Play, Stop, Monitor, Mic, Both };
void draw_icon(HDC dc, Icon icon, float cx, float cy, COLORREF color);

// ---- Controls ----

enum class Look {
    Button,  // plain
    Main,    // filled with the accent
    Lamp,    // green when on
    Toggle,  // filled with the accent when on
    Option,  // one of a row, inside option_frame()
    Switch,  // a whole row with its switch at the right
    Nav,     // page of Settings
    Chip,    // band of the equalizer: two lines
    Round,   // recorder buttons
    Knob,
    Fader,   // vertical, thumb only
    Slider,  // horizontal
    Band,    // one of the 31 faders
    Node,    // point on the curve
    Area,    // the empty part of the curve: nothing is painted, only a double-click works
    Field,   // opens a menu
    Choice,  // big card, painted by the page
    Header,  // the line that opens and closes the mixer
    Scroll,  // bar of a list, for the mouse
    Window,  // a text box of Windows placed there, with its own screen reader support
    Plain,   // painted by the page; a ring appears under the mouse
    Text     // only read aloud and by tests
};

struct Control : AccControl {
    Look look = Look::Button;
    std::string label;       // what is painted, when it differs from the spoken name
    std::string label2;      // value under a knob, second line of a chip, hint of a row
    std::string tip;
    Icon icon = Icon::None;
    bool bipolar = false;    // the colored part starts at zero
    bool log = false;        // frequency: equal steps are equal ratios
    bool dim = false;        // works, but has no effect now
    double def = NAN;        // double-click goes back here
    bool hidden = false;     // for the mouse only: the keyboard and screen readers do not see it
    int thumb = 12;          // height of a fader's or scroll bar's thumb
    double fine = 0.0;       // a drag moves in steps of this size, when it is not "step"
    std::function<void()> press;
    std::function<void(double)> set;
    std::function<void(double, double)> drag;    // nodes: position in the page
    std::function<void(double, double)> twice;   // double-click, with its position in the page
    std::function<void(int)> wheel;              // when the wheel does something else than set
    std::function<void(int)> side;               // Left and Right keys
    std::function<void(int)> move;               // Up, Down, Page, Home and End keys: rows of a list
    std::function<void()> menu;                  // right click
    std::function<void()> remove;                // Delete key
};

int control_id(const std::string& key); // the same number for the same key while the app runs

Control make_control(Look look, const std::string& key, const std::string& name, int l, int t, int w, int h);
Control make_button(const std::string& key, const std::string& name, int l, int t, int w, int h,
                    std::function<void()> press, Look look = Look::Button);
Control make_value(Look look, const std::string& key, const std::string& name, int l, int t, int w, int h,
                   double value, double min, double max, double step, std::function<void(double)> set);

// 0 to 1 along the travel of a control, and back.
double control_fraction(const Control& c, double value);
double control_value_at(const Control& c, double fraction);
double control_round(const Control& c, double value); // to the nearest value it can have
double control_step(const Control& c, double value, int steps);

struct Ui {
    HDC dc = nullptr; // nullptr: only collects the controls
    int hot = 0;      // under the mouse
    int down = 0;     // pressed or being dragged
    std::vector<Control> controls;

    void put(Control c);
    bool shows(int l, int t, int r, int b) const; // false when nothing has to be painted there

    void card(int l, int t, int w, int h);
    void inner_card(int l, int t, int w, int h);
    void display(int l, int t, int w, int h, bool border = true);
    void separator(int l, int y, int w);
    void option_frame(int l, int t, int w, int h);
    void text(const std::string& s, int l, int t, int w, int h, int size, bool bold, COLORREF color,
              UINT align = DT_LEFT);
    void title(const std::string& s, int l, int t, int w, int h); // also for screen readers
    void bar(int l, int t, int w, int h, double level, COLORREF color); // vertical, 0 to 1
};

const Control* find_control(const std::vector<Control>& all, int id);
const Control* control_at(const std::vector<Control>& all, int x, int y); // the top one
void draw_focus(HDC dc, const Control& c);
void draw_tip(HDC dc, const std::string& tip, const Control& c, int client_w, int client_h);
