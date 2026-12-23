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

inline bool recwin_close_hit(int x, int y)
{
    return recwin_point_in(x, y, 464, 23, 528, 53);
}

inline int recwin_slot_row_y(int row, int scroll)
{
    int slot = row - scroll;
    if (slot < 0 || slot >= kRecWinVisibleRows)
        return -1;
    return kRecWinListY + slot * kRecWinRowPitch;
}

inline bool recwin_play_hit(int x, int y, int row, int scroll)
{
    int ry = recwin_slot_row_y(row, scroll);
    return ry >= 0 && recwin_point_in(x, y, 432, ry + 8, 508, ry + 38);
}

inline bool recwin_copy_hit(int x, int y, int row, int scroll)
{
    int ry = recwin_slot_row_y(row, scroll);
    return ry >= 0 && recwin_point_in(x, y, 368, ry + 8, 424, ry + 38);
}

inline bool recwin_has_scrollbar(int count)
{
    return count > kRecWinVisibleRows;
}

inline int recwin_scroll_thumb_h(int count)
{
    if (count <= kRecWinVisibleRows)
        return kRecWinScrollH;
    int h = kRecWinScrollH * kRecWinVisibleRows / count;
    if (h < 28)
        h = 28;
    if (h > kRecWinScrollH)
        h = kRecWinScrollH;
    return h;
}

inline int recwin_scroll_thumb_y(int count, int scroll)
{
    int range = count - kRecWinVisibleRows;
    if (range <= 0)
        return kRecWinScrollTop;
    int travel = kRecWinScrollH - recwin_scroll_thumb_h(count);
    return kRecWinScrollTop + (travel * scroll + range / 2) / range;
}

inline bool recwin_scrollbar_hit(int x, int y, int count)
{
    return recwin_has_scrollbar(count) &&
           recwin_point_in(x, y, kRecWinScrollX - 4, kRecWinScrollTop,
                           kRecWinScrollX + kRecWinScrollW + 4, kRecWinScrollTop + kRecWinScrollH);
}

inline int recwin_clamp_scroll(int scroll, int count)
{
    int max_scroll = count - kRecWinVisibleRows;
    if (max_scroll < 0)
        max_scroll = 0;
    if (scroll > max_scroll)
        scroll = max_scroll;
    if (scroll < 0)
        scroll = 0;
    return scroll;
}

inline int recwin_scroll_from_y(int y, int count)
{
    int range = count - kRecWinVisibleRows;
    if (range <= 0)
        return 0;
    int thumb_h = recwin_scroll_thumb_h(count);
    int travel = kRecWinScrollH - thumb_h;
    if (travel <= 0)
        return 0;
    int pos = y - kRecWinScrollTop - thumb_h / 2;
    if (pos < 0) pos = 0;
    if (pos > travel) pos = travel;
    int scroll = (pos * range + travel / 2) / travel;
    return recwin_clamp_scroll(scroll, count);
}

inline int recwin_row_at(int x, int y, int count, int scroll)
{
    if (x < kRecWinRowX || x > kRecWinRowX + kRecWinRowW)
        return -1;
    if (y < kRecWinListY)
        return -1;
    int rel = y - kRecWinListY;
    int slot = rel / kRecWinRowPitch;
    int offset = rel % kRecWinRowPitch;
    if (slot < 0 || slot >= kRecWinVisibleRows || offset > kRecWinRowH)
        return -1;
    int idx = scroll + slot;
    if (idx < 0 || idx >= count)
        return -1;
    return idx;
}
