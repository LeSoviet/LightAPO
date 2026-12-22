#pragma once

// UI tests build a second copy with its own window, mutex and settings, so they never
// touch the installed app. Its data folder comes from the ProgramData variable.
#ifdef LIGHTAPO_TEST_INSTANCE
#define LIGHTAPO_NAME "LightAPOTest"
#else
#define LIGHTAPO_NAME "LightAPO"
#endif

#define LIGHTAPO_WIDEN2(text) L##text
#define LIGHTAPO_WIDEN(text) LIGHTAPO_WIDEN2(text)

#define LIGHTAPO_WINDOW_CLASS LIGHTAPO_NAME "Window"
#define LIGHTAPO_REG_KEY L"Software\\" LIGHTAPO_WIDEN(LIGHTAPO_NAME)
#define LIGHTAPO_MUTEX L"Local\\" LIGHTAPO_WIDEN(LIGHTAPO_NAME) L".SingleInstance"
