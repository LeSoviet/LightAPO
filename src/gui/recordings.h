#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "recordings_logic.h"

// The recordings on disk: list, copy and playback of one at a time.

std::vector<RecordingEntry> list_recordings();
// Copies one file to the clipboard as CF_HDROP with the copy drop effect.
bool copy_file_to_clipboard(HWND owner, const std::wstring& path);

bool play_recording(const std::wstring& path);
void stop_playback();
const std::wstring& playing_recording(); // empty when nothing plays; notices when the file ends
