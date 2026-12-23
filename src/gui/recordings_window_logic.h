#pragma once

#include <algorithm>
#include <string>
#include <vector>

// Recent recordings window rules without Windows calls, so they can be tested.

// Layout in logical pixels (96 DPI).
static const int kRecWinW = 560;
static const int kRecWinH = 572;
static const int kRecWinListY = 94;
static const int kRecWinRowX = 28;
static const int kRecWinRowW = 488;
static const int kRecWinRowH = 46;
static const int kRecWinRowPitch = 52;
static const int kRecWinVisibleRows = 8;
// 12 px gutter between row end (28+488=516) and the scrollbar.
static const int kRecWinScrollX = 528;
static const int kRecWinScrollW = 8;
static const int kRecWinScrollTop = kRecWinListY;
static const int kRecWinScrollH = kRecWinVisibleRows * kRecWinRowPitch;
// Embedded in the 960x824 main client: wider rows, more visible, same gutter.
static const int kRecEmbRowW = 880;
static const int kRecEmbScrollX = 920;
static const int kRecEmbVisibleRows = 13;

struct RecordingEntry {
    std::wstring path;
    std::string name;
    std::string meta;
    unsigned long long mtime = 0; // FILETIME ticks, newest first
};

inline unsigned long long recording_filetime(unsigned int high, unsigned int low)
{
    return ((unsigned long long)high << 32) | low;
}

inline bool recording_newer(unsigned long long a, unsigned long long b)
{
    return a > b;
}

inline bool recording_list_should_add(bool is_directory)
{
    return !is_directory;
}

inline void sort_recordings(std::vector<RecordingEntry>& items)
{
    std::sort(items.begin(), items.end(),
              [](const RecordingEntry& a, const RecordingEntry& b) {
                  return recording_newer(a.mtime, b.mtime);
              });
}

inline bool recwin_point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

inline bool recwin_close_hit(int x, int y, bool embedded = false)
{
    return embedded ? recwin_point_in(x, y, 848, 23, 928, 53)
                    : recwin_point_in(x, y, 464, 23, 528, 53);
}

inline int recwin_slot_row_y(int row, int scroll, int visible_rows = kRecWinVisibleRows)
{
    int slot = row - scroll;
    if (slot < 0 || slot >= visible_rows)
        return -1;
    return kRecWinListY + slot * kRecWinRowPitch;
}

inline bool recwin_play_hit(int x, int y, int row, int scroll,
                            int visible_rows = kRecWinVisibleRows, bool embedded = false)
{
    int ry = recwin_slot_row_y(row, scroll, visible_rows);
    return ry >= 0 && (embedded ? recwin_point_in(x, y, 824, ry + 8, 900, ry + 38)
                                : recwin_point_in(x, y, 432, ry + 8, 508, ry + 38));
}

inline bool recwin_copy_hit(int x, int y, int row, int scroll,
                            int visible_rows = kRecWinVisibleRows, bool embedded = false)
{
    int ry = recwin_slot_row_y(row, scroll, visible_rows);
    return ry >= 0 && (embedded ? recwin_point_in(x, y, 760, ry + 8, 816, ry + 38)
                                : recwin_point_in(x, y, 368, ry + 8, 424, ry + 38));
}

inline bool recwin_has_scrollbar(int count, int visible_rows = kRecWinVisibleRows)
{
    return count > visible_rows;
}

inline int recwin_scroll_thumb_h(int count, int visible_rows = kRecWinVisibleRows)
{
    const int scroll_h = visible_rows * kRecWinRowPitch;
    if (count <= visible_rows)
        return scroll_h;
    int h = scroll_h * visible_rows / count;
    if (h < 28)
        h = 28;
    if (h > scroll_h)
        h = scroll_h;
    return h;
}

inline int recwin_scroll_thumb_y(int count, int scroll, int visible_rows = kRecWinVisibleRows)
{
    int range = count - visible_rows;
    if (range <= 0)
        return kRecWinScrollTop;
    int travel = visible_rows * kRecWinRowPitch - recwin_scroll_thumb_h(count, visible_rows);
    return kRecWinScrollTop + (travel * scroll + range / 2) / range;
}

inline bool recwin_scrollbar_hit(int x, int y, int count, int scroll_x = kRecWinScrollX,
                                 int visible_rows = kRecWinVisibleRows)
{
    return recwin_has_scrollbar(count, visible_rows) &&
           recwin_point_in(x, y, scroll_x - 4, kRecWinScrollTop,
                           scroll_x + kRecWinScrollW + 4,
                           kRecWinScrollTop + visible_rows * kRecWinRowPitch);
}

inline int recwin_clamp_scroll(int scroll, int count, int visible_rows = kRecWinVisibleRows)
{
    int max_scroll = count - visible_rows;
    if (max_scroll < 0)
        max_scroll = 0;
    if (scroll > max_scroll)
        scroll = max_scroll;
    if (scroll < 0)
        scroll = 0;
    return scroll;
}

inline int recwin_scroll_from_y(int y, int count, int visible_rows = kRecWinVisibleRows)
{
    int range = count - visible_rows;
    if (range <= 0)
        return 0;
    const int scroll_h = visible_rows * kRecWinRowPitch;
    int thumb_h = recwin_scroll_thumb_h(count, visible_rows);
    int travel = scroll_h - thumb_h;
    if (travel <= 0)
        return 0;
    int pos = y - kRecWinScrollTop - thumb_h / 2;
    if (pos < 0) pos = 0;
    if (pos > travel) pos = travel;
    int scroll = (pos * range + travel / 2) / travel;
    return recwin_clamp_scroll(scroll, count, visible_rows);
}

inline int recwin_row_at(int x, int y, int count, int scroll,
                         int visible_rows = kRecWinVisibleRows, int row_w = kRecWinRowW)
{
    if (x < kRecWinRowX || x > kRecWinRowX + row_w)
        return -1;
    if (y < kRecWinListY)
        return -1;
    int rel = y - kRecWinListY;
    int slot = rel / kRecWinRowPitch;
    int offset = rel % kRecWinRowPitch;
    if (slot < 0 || slot >= visible_rows || offset > kRecWinRowH)
        return -1;
    int idx = scroll + slot;
    if (idx < 0 || idx >= count)
        return -1;
    return idx;
}
