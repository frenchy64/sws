// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_MouseUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "ReaperApiMock.h"

// These tests run headless: there is no arrange, ruler or MIDI window under the
// cursor, so every query takes its "nothing under mouse" path. Window-dependent
// hit testing needs a real window hierarchy and is not covered here.

namespace {

HWND const kArrangeWnd = reinterpret_cast<HWND>(0x1000);
HWND const kRulerWnd = reinterpret_cast<HWND>(0x2000);

// Control IDs of the arrange and ruler windows (WndControlIDs in BR_Util.cpp).
const int kMainArrangeId = 0x3E8;
const int kMainRulerId = 0x3ED;

HWND FakeGetDlgItem(HWND, int id) {
  if (id == kMainArrangeId) return kArrangeWnd;
  if (id == kMainRulerId) return kRulerWnd;
  return nullptr;
}
HWND FakeGetParent(HWND) { return nullptr; }
void FakeClientToScreen(HWND, POINT*) {}
void FakeScreenToClient(HWND, POINT*) {}
bool FakeGetWindowRect(HWND, RECT* r) {
  *r = RECT{100, 100, 200, 200};
  return true;
}
void FakeGetClientRect(HWND, RECT* r) { *r = RECT{0, 0, 100, 100}; }
HWND FakeWindowFromPoint(POINT) { return nullptr; }
HWND FakeFindWindowEx(HWND, HWND, const char*, const char*) { return nullptr; }
LONG_PTR FakeGetWindowLong(HWND, int) { return 0; }
void FakeGetCursorPos(POINT* pt) {
  pt->x = 0;
  pt->y = 0;
}

}  // namespace

class BRMouseUtilTest : public testing::Test {
 protected:
  void SetUp() override {
    savedGetDlgItem = GetDlgItem;
    savedGetParent = GetParent;
    savedClientToScreen = ClientToScreen;
    savedScreenToClient = ScreenToClient;
    savedGetWindowRect = GetWindowRect;
    savedGetClientRect = GetClientRect;
    savedWindowFromPoint = WindowFromPoint;
    savedGetCursorPos = GetCursorPos;
    savedFindWindowEx = FindWindowEx;
    savedGetWindowLong = GetWindowLong;

    GetDlgItem = &FakeGetDlgItem;
    GetParent = &FakeGetParent;
    ClientToScreen = &FakeClientToScreen;
    ScreenToClient = &FakeScreenToClient;
    GetWindowRect = &FakeGetWindowRect;
    GetClientRect = &FakeGetClientRect;
    WindowFromPoint = &FakeWindowFromPoint;
    GetCursorPos = &FakeGetCursorPos;
    FindWindowEx = &FakeFindWindowEx;
    GetWindowLong = &FakeGetWindowLong;

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override {
    ReaperApiMock::Uninstall();

    GetDlgItem = savedGetDlgItem;
    GetParent = savedGetParent;
    ClientToScreen = savedClientToScreen;
    ScreenToClient = savedScreenToClient;
    GetWindowRect = savedGetWindowRect;
    GetClientRect = savedGetClientRect;
    WindowFromPoint = savedWindowFromPoint;
    GetCursorPos = savedGetCursorPos;
    FindWindowEx = savedFindWindowEx;
    GetWindowLong = savedGetWindowLong;
  }

  testing::NiceMock<ReaperApiMock> reaper;

  decltype(GetDlgItem) savedGetDlgItem = nullptr;
  decltype(GetParent) savedGetParent = nullptr;
  decltype(ClientToScreen) savedClientToScreen = nullptr;
  decltype(ScreenToClient) savedScreenToClient = nullptr;
  decltype(GetWindowRect) savedGetWindowRect = nullptr;
  decltype(GetClientRect) savedGetClientRect = nullptr;
  decltype(WindowFromPoint) savedWindowFromPoint = nullptr;
  decltype(GetCursorPos) savedGetCursorPos = nullptr;
  decltype(FindWindowEx) savedFindWindowEx = nullptr;
  decltype(GetWindowLong) savedGetWindowLong = nullptr;
};

TEST_F(BRMouseUtilTest,
       PositionAtMouseCursorReturnsMinusOneWhenNotOverArrange) {
  int yOffset = 123;
  bool overRuler = true;
  EXPECT_EQ(PositionAtMouseCursor(false, true, &yOffset, &overRuler), -1);
  EXPECT_EQ(yOffset, -1);
  EXPECT_FALSE(overRuler);
}

TEST_F(BRMouseUtilTest, PositionAtMouseCursorAcceptsNullOutputs) {
  EXPECT_EQ(PositionAtMouseCursor(true), -1);
  EXPECT_EQ(PositionAtMouseCursor(true, false), -1);
}

TEST_F(BRMouseUtilTest,
       PositionAtMouseCursorIgnoresRulerWhenNoWindowUnderCursor) {
  int yOffset = 123;
  bool overRuler = true;
  EXPECT_EQ(PositionAtMouseCursor(true, true, &yOffset, &overRuler), -1);
  EXPECT_EQ(yOffset, -1);
  EXPECT_FALSE(overRuler);
}

TEST_F(BRMouseUtilTest, ItemAtMouseCursorReturnsNullAndNegativePosition) {
  double position = 0;
  MediaItem_Take* take = reinterpret_cast<MediaItem_Take*>(0x1);
  EXPECT_EQ(ItemAtMouseCursor(&position, &take), nullptr);
  EXPECT_EQ(position, -1.0);
  EXPECT_EQ(take, reinterpret_cast<MediaItem_Take*>(0x1));
}

TEST_F(BRMouseUtilTest, ItemAtMouseCursorAcceptsNullOutputs) {
  EXPECT_EQ(ItemAtMouseCursor(nullptr), nullptr);
}

TEST_F(BRMouseUtilTest, TakeAtMouseCursorReturnsNullAndNegativePosition) {
  double position = 0;
  EXPECT_EQ(TakeAtMouseCursor(&position), nullptr);
  EXPECT_EQ(position, -1.0);
}

TEST_F(BRMouseUtilTest, TakeAtMouseCursorAcceptsNullOutputs) {
  EXPECT_EQ(TakeAtMouseCursor(nullptr), nullptr);
}

TEST_F(BRMouseUtilTest, TrackAtMouseCursorReturnsNullWithNoContext) {
  int context = 99;
  double position = 0;
  EXPECT_EQ(TrackAtMouseCursor(&context, &position), nullptr);
  EXPECT_EQ(context, -1);
  EXPECT_EQ(position, -1);
}

TEST_F(BRMouseUtilTest, TrackAtMouseCursorAcceptsNullOutputs) {
  EXPECT_EQ(TrackAtMouseCursor(nullptr, nullptr), nullptr);
}

TEST_F(BRMouseUtilTest, DefaultConstructedInfoHasUnknownState) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  EXPECT_STREQ(info.GetWindow(), "unknown");
  EXPECT_STREQ(info.GetSegment(), "");
  EXPECT_STREQ(info.GetDetails(), "");
  EXPECT_EQ(info.GetTrack(), nullptr);
  EXPECT_EQ(info.GetItem(), nullptr);
  EXPECT_EQ(info.GetTake(), nullptr);
  EXPECT_EQ(info.GetEnvelope(), nullptr);
  EXPECT_EQ(info.GetTakeId(), -1);
  EXPECT_EQ(info.GetAutomationItem(), -1);
  EXPECT_EQ(info.GetEnvelopePoint(), -1);
  EXPECT_EQ(info.GetStretchMarker(), -1);
  EXPECT_FALSE(info.IsTakeEnvelope());
  EXPECT_EQ(info.GetMidiEditor(), nullptr);
  EXPECT_FALSE(info.IsInlineMidi());
  EXPECT_EQ(info.GetNoteRow(), -1);
  EXPECT_EQ(info.GetPianoRollMode(), -1);
  EXPECT_EQ(info.GetPosition(), -1);
}

TEST_F(BRMouseUtilTest, GetCCLaneReportsNoLaneByDefault) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  int ccLane = 0, ccLaneVal = 0, ccLaneId = 0;
  EXPECT_FALSE(info.GetCCLane(&ccLane, &ccLaneVal, &ccLaneId));
  EXPECT_EQ(ccLane, -2);
  EXPECT_EQ(ccLaneVal, -1);
  EXPECT_EQ(ccLaneId, -1);
}

TEST_F(BRMouseUtilTest, GetCCLaneAcceptsNullOutputs) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  EXPECT_FALSE(info.GetCCLane(nullptr, nullptr, nullptr));
}

TEST_F(BRMouseUtilTest, SetDetectedCCLaneAsLastClickedFailsWithoutCCLane) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  EXPECT_FALSE(info.SetDetectedCCLaneAsLastClicked());
}

TEST_F(BRMouseUtilTest, UpdateWithNoWindowUnderCursorLeavesUnknownState) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  POINT p = {0, 0};
  info.Update(&p);
  EXPECT_STREQ(info.GetWindow(), "unknown");
  EXPECT_EQ(info.GetTrack(), nullptr);
  EXPECT_EQ(info.GetPosition(), -1);
}

TEST_F(BRMouseUtilTest, UpdateWithoutPointUsesCursorAndLeavesUnknownState) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  info.Update();
  EXPECT_STREQ(info.GetWindow(), "unknown");
  EXPECT_EQ(info.GetPosition(), -1);
}

TEST_F(BRMouseUtilTest, ConstructorUpdatesImmediatelyByDefault) {
  BR_MouseInfo info;
  EXPECT_STREQ(info.GetWindow(), "unknown");
  EXPECT_EQ(info.GetPosition(), -1);
}

TEST_F(BRMouseUtilTest, ConstructorWithUpdateNowFalseSkipsUpdate) {
  BR_MouseInfo info(BR_MouseInfo::MODE_RULER, false);
  EXPECT_STREQ(info.GetWindow(), "unknown");
}

TEST_F(BRMouseUtilTest, SetModeAcceptsAllModeFlagsWithoutAffectingDefaults) {
  BR_MouseInfo info(BR_MouseInfo::MODE_ALL, false);
  info.SetMode(BR_MouseInfo::MODE_ARRANGE |
               BR_MouseInfo::MODE_IGNORE_ENVELOPE_LANE_SEGMENT);
  EXPECT_STREQ(info.GetWindow(), "unknown");
  info.SetMode(BR_MouseInfo::MODE_MIDI_EDITOR_ALL);
  EXPECT_EQ(info.GetPosition(), -1);
}
