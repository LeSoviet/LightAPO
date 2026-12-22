#pragma once

#include <algorithm>
#include <string>
#include <vector>

// Order of the recordings, without Windows calls so it can be tested.

struct RecordingEntry {
    std::wstring path;
    std::string name;
    std::string meta;
    unsigned long long mtime = 0; // FILETIME ticks
};

inline void sort_recordings(std::vector<RecordingEntry>& items) // newest first
{
    std::sort(items.begin(), items.end(),
              [](const RecordingEntry& a, const RecordingEntry& b) { return a.mtime > b.mtime; });
}
