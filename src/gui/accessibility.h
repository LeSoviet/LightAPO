#pragma once

#include <windows.h>

#include <vector>

#include "accessibility_logic.h"

// UI Automation view of the main window. Nothing is created, and UIAutomationCore.dll is not
// loaded, until a screen reader or a UI test asks for it.
struct AccHost {
    std::vector<AccControl> (*controls)();
    void (*activate)(HWND hwnd, int id);
    void (*set_value)(HWND hwnd, int id, double value);
    void (*focus)(HWND hwnd, int id);
    int (*focused)();
    float (*scale)();
};

void acc_init(HWND hwnd, const AccHost& host);
LRESULT acc_get_object(WPARAM wp, LPARAM lp); // for WM_GETOBJECT; 0 if it is not for us
void acc_sync();                              // reports changes since the last call
void acc_shutdown();
