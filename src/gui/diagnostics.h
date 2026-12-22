#pragma once

#include <windows.h>
#include <string>

#include "diagnostics_logic.h"

// Adds what Windows says to the state of the app. The text itself is made in diagnostics_logic.
void add_system_details(DiagnosticsSnapshot* snapshot);
bool copy_text_to_clipboard(HWND owner, const std::string& utf8);
