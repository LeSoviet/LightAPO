#pragma once

#include <windows.h>
#include <string>

#include "diagnostics_logic.h"

// Win32-facing diagnostics report: gathers system state into the snapshot
// and builds the clipboard report. Pure formatting lives in diagnostics_logic.
std::string build_diagnostics_report(DiagnosticsSnapshot snapshot);
bool copy_text_to_clipboard(HWND owner, const std::string& utf8);
