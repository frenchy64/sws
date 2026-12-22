// Stand-ins used by more than one suite. They live here, rather than in a
// suite's stub file, because sws_unit_tests links every suite into a single
// executable and a symbol defined twice would fail to link.

// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "SharedStubs.h"

#include "SnM/SnM_ChunkParserPatcher.h"
#include "WDL/localize/localize.h"

int g_disable_chunk_guid_filtering = 0;

void SaveWindowPos(HWND, const char*) {}

void RestoreWindowPos(HWND, const char*, bool) {}

WDL_DLGRET SNM_HookThemeColorsMessage(HWND, UINT, WPARAM, LPARAM, bool) {
  return 0;
}

namespace {
int g_modelessDialogs = 0;
int g_modalDialogs = 0;
}  // namespace

void ResetLocalizedDialogs() {
  g_modelessDialogs = 0;
  g_modalDialogs = 0;
}

int LocalizedDialogCount(int mode) {
  return mode == 1 ? g_modalDialogs : g_modelessDialogs;
}

HWND g_hwndParent = nullptr;

HWND __localizeDialog(HINSTANCE, const char*, HWND, DLGPROC, LPARAM, int mode) {
  if (mode == 1) {
    ++g_modalDialogs;
    return nullptr;
  }
  ++g_modelessDialogs;
  return reinterpret_cast<HWND>(static_cast<intptr_t>(g_modelessDialogs));
}

const char* __localizeFunc(const char* str, const char*, int) { return str; }
