// Stand-ins for the UI, menu and command helpers that Color.cpp references.
// The persistence tests never reach them, so they only need to link.

// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "SnM/SnM_Dlg.h"
#include "WDL/localize/localize.h"
#include "sws_util.h"

HWND g_hwndParent = nullptr;

HWND __localizeDialog(HINSTANCE, const char*, HWND, DLGPROC, LPARAM, int) {
  return nullptr;
}

int SWSRegisterCmds(COMMAND_T*, const char*, bool) { return 0; }

int SWSGetCommandID(void (*)(COMMAND_T*), INT_PTR, const char**) { return 0; }

void SaveWindowPos(HWND, const char*) {}

void RestoreWindowPos(HWND, const char*, bool) {}

int NumSelTracks() { return 0; }

int GetFolderDepth(MediaTrack*, int*, MediaTrack**) { return 0; }

HMENU FindMenuItem(HMENU, int, int*) { return nullptr; }

void AddToMenuOrdered(HMENU, const char*, int, int, bool, UINT) {}

void AddSubMenu(HMENU, HMENU, const char*, int, UINT) {}

WDL_DLGRET SNM_HookThemeColorsMessage(HWND, UINT, WPARAM, LPARAM, bool) {
  return 0;
}
