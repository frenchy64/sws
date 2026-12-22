// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_TempoDlg.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <string>

#include "ReaperApiMock.h"
#include "TempoStubs.h"
#include "resource.h"

namespace {

HWND const kDlg = reinterpret_cast<HWND>(0x3000);
bool g_checked = false;
std::string g_ratioText;

extern "C" {
HWND FakeGetDlgItem(HWND, int) { return reinterpret_cast<HWND>(0x3001); }
int FakeIsDlgButtonChecked(HWND, int) { return g_checked ? 1 : 0; }
BOOL FakeGetDlgItemText(HWND, int, char* text, int textlen) {
  std::strncpy(text, g_ratioText.c_str(), textlen);
  return TRUE;
}
BOOL FakeSetDlgItemText(HWND, int, const char* text) {
  g_ratioText = text;
  return TRUE;
}
void FakeEnableWindow(HWND, int) {}
}

class TempoShapeOptionsTest : public testing::Test {
 protected:
  void SetUp() override {
    savedGetDlgItem = GetDlgItem;
    savedIsDlgButtonChecked = IsDlgButtonChecked;
    savedGetDlgItemText = GetDlgItemText;
    savedSetDlgItemText = SetDlgItemText;
    savedEnableWindow = EnableWindow;
    GetDlgItem = &FakeGetDlgItem;
    IsDlgButtonChecked = &FakeIsDlgButtonChecked;
    GetDlgItemText = &FakeGetDlgItemText;
    SetDlgItemText = &FakeSetDlgItemText;
    EnableWindow = &FakeEnableWindow;
    g_checked = false;
    g_ratioText.clear();
  }

  void TearDown() override {
    GetDlgItem = savedGetDlgItem;
    IsDlgButtonChecked = savedIsDlgButtonChecked;
    GetDlgItemText = savedGetDlgItemText;
    SetDlgItemText = savedSetDlgItemText;
    EnableWindow = savedEnableWindow;
  }

  // Simulates the user setting the split checkbox and ratio, then applying
  // them. GetTempoShapeOptions() caches the dialog state for the whole process,
  // so each test reseeds it through the dialog rather than relying on the .ini
  // file.
  void ApplyDialogState(bool split, const std::string& ratio) {
    g_checked = split;
    g_ratioText = ratio;
    TempoShapeOptionsProc(kDlg, WM_COMMAND, IDC_BR_SHAPE_SPLIT, 0);
  }

  decltype(GetDlgItem) savedGetDlgItem = nullptr;
  decltype(IsDlgButtonChecked) savedIsDlgButtonChecked = nullptr;
  decltype(GetDlgItemText) savedGetDlgItemText = nullptr;
  decltype(SetDlgItemText) savedSetDlgItemText = nullptr;
  decltype(EnableWindow) savedEnableWindow = nullptr;
};

TEST_F(TempoShapeOptionsTest, EnabledSplitReturnsTrueWithRatio) {
  ApplyDialogState(true, "1/3");

  double ratio = -1;
  EXPECT_TRUE(GetTempoShapeOptions(&ratio));
  EXPECT_NEAR(ratio, 1.0 / 3.0, 1e-9);
}

TEST_F(TempoShapeOptionsTest, DisabledSplitReturnsFalseButKeepsRatio) {
  ApplyDialogState(false, "1/4");

  double ratio = -1;
  EXPECT_FALSE(GetTempoShapeOptions(&ratio));
  EXPECT_NEAR(ratio, 0.25, 1e-9);
}

TEST_F(TempoShapeOptionsTest, OutOfRangeRatioDisablesSplit) {
  ApplyDialogState(true, "1/1");

  double ratio = -1;
  EXPECT_FALSE(GetTempoShapeOptions(&ratio));
  EXPECT_EQ(ratio, 0);
}

TEST_F(TempoShapeOptionsTest, EditingRatioUpdatesOptions) {
  ApplyDialogState(true, "1/2");
  g_ratioText = "1/4";
  TempoShapeOptionsProc(kDlg, WM_COMMAND, IDC_BR_SHAPE_SPLIT_RATIO, 0);

  double ratio = -1;
  EXPECT_TRUE(GetTempoShapeOptions(&ratio));
  EXPECT_NEAR(ratio, 0.25, 1e-9);
}

TEST_F(TempoShapeOptionsTest, NullRatioPointerIsAccepted) {
  ApplyDialogState(true, "1/3");

  EXPECT_TRUE(GetTempoShapeOptions(nullptr));
}

}  // namespace
