#pragma once

// Index of the row under y in a list that starts at top, or -1 outside the list.
// The check before dividing matters: integer division rounds toward zero, so a point
// just above the list would otherwise count as the first row.
inline int row_index_at(int y, int top, int row_height, int count)
{
    if (y < top || row_height <= 0)
        return -1;
    int row = (y - top) / row_height;
    return row < count ? row : -1;
}
