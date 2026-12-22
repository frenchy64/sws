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

namespace {
int FakeSwellDialogBox(SWELL_DialogResourceIndex*, const char*, HWND, DLGPROC,
                       LPARAM) {
  ++g_modalDialogs;
  return 0;
}

HWND FakeSwellCreateDialog(SWELL_DialogResourceIndex*, const char*, HWND,
                           DLGPROC, LPARAM) {
  ++g_modelessDialogs;
  return reinterpret_cast<HWND>(static_cast<intptr_t>(g_modelessDialogs));
}

decltype(SWELL_DialogBox) savedDialogBox = nullptr;
decltype(SWELL_CreateDialog) savedCreateDialog = nullptr;
}  // namespace

void InstallFakeSwellDialogs() {
  savedDialogBox = SWELL_DialogBox;
  savedCreateDialog = SWELL_CreateDialog;
  SWELL_DialogBox = &FakeSwellDialogBox;
  SWELL_CreateDialog = &FakeSwellCreateDialog;
}

void UninstallFakeSwellDialogs() {
  SWELL_DialogBox = savedDialogBox;
  SWELL_CreateDialog = savedCreateDialog;
}
