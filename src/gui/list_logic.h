#pragma once

#include <algorithm>

// A list that shows some of its rows and moves with the wheel, the keys or its scroll bar.
struct ListView {
    int first = 0;   // the row at the top
    int visible = 1; // rows that fit
    int count = 0;

    int last_first() const { return std::max(0, count - visible); }
    bool scrolls() const { return count > visible; }
    void move_to(int row) { first = std::min(std::max(row, 0), last_first()); }

    // Moves the list only as much as needed.
    void reveal(int row)
    {
        if (row < first)
            move_to(row);
        else if (row >= first + visible)
            move_to(row - visible + 1);
    }

    int thumb(int travel) const { return count <= 0 ? travel : std::max(28, travel * visible / std::max(count, visible)); }
};
