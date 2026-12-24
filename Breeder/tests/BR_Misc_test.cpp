// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Misc.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"
#include "SharedStubs.h"

// Defined in BR_Misc.cpp; not exported through the header.
extern HWND g_adjustPlayrateWnd;

namespace {

using testing::_;
using testing::HasSubstr;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

HWND const kMainHwnd = reinterpret_cast<HWND>(0x500);
HWND const kPlayrateWnd = reinterpret_cast<HWND>(0x501);
ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x502);

COMMAND_T MakeCommand(int user) {
  COMMAND_T ct{};
  ct.user = user;
  ct.accel.desc = "SWS/BR: test misc action";
  return ct;
}

// Messages shown through MessageBox, and the answer the next call returns.
std::vector<std::string> messages;
int messageBoxAnswer = IDYES;
// .ini values written through WritePrivateProfileString.
std::map<std::string, std::string> profileWrites;
std::vector<HWND> destroyedWindows;

int FakeMessageBox(HWND, const char* msg, const char*, int) {
  messages.push_back(msg);
  return messageBoxAnswer;
}
BOOL FakeWritePrivateProfileString(const char* app, const char* key,
                                   const char* val, const char*) {
  profileWrites[std::string(app) + "/" + key] = val;
  return TRUE;
}
void FakeRefreshToolbar(int) {}
void FakeDestroyWindow(HWND hwnd) { destroyedWindows.push_back(hwnd); }
// No child controls exist, so the arrange window is never found.
HWND FakeGetDlgItem(HWND, int) { return nullptr; }
bool FakeGetWindowRect(HWND, RECT* r) {
  *r = RECT{};
  return false;
}

class BrMiscTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);
    ON_CALL(reaper, get_ini_file()).WillByDefault(Return("unused.ini"));
    ON_CALL(reaper, GetMainHwnd()).WillByDefault(Return(kMainHwnd));
    // Project-scoped state (cursor and slot tables) is keyed by project; a
    // stable project keeps it across calls.
    ON_CALL(reaper, GetCurrentProjectInLoadSave())
        .WillByDefault(Return(kProject));
    ON_CALL(reaper, EnumProjects(_, _, _)).WillByDefault(Return(kProject));
    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          if (size) *size = sizeof(int);
          return &configVars[name];
        });

    messages.clear();
    messageBoxAnswer = IDYES;
    profileWrites.clear();
    destroyedWindows.clear();
    savedMessageBox = MessageBox;
    savedWrite = WritePrivateProfileString;
    savedRefresh = RefreshToolbar;
    savedDestroy = DestroyWindow;
    MessageBox = &FakeMessageBox;
    WritePrivateProfileString = &FakeWritePrivateProfileString;
    RefreshToolbar = &FakeRefreshToolbar;
    DestroyWindow = &FakeDestroyWindow;
    savedGetDlgItem = GetDlgItem;
    GetDlgItem = &FakeGetDlgItem;
    savedGetWindowRect = GetWindowRect;
    GetWindowRect = &FakeGetWindowRect;

    // Every test starts from the default state of the auto-stretch toggle.
    COMMAND_T on = MakeCommand(1);
    SetAutoStretchMarkers(&on);
    g_adjustPlayrateWnd = nullptr;
  }

  void TearDown() override {
    MessageBox = savedMessageBox;
    WritePrivateProfileString = savedWrite;
    RefreshToolbar = savedRefresh;
    DestroyWindow = savedDestroy;
    GetDlgItem = savedGetDlgItem;
    GetWindowRect = savedGetWindowRect;
    g_adjustPlayrateWnd = nullptr;
    ReaperApiMock::Uninstall();
  }

  NiceMock<ReaperApiMock> reaper;
  ConfigVarMap configVars;

  decltype(MessageBox) savedMessageBox = nullptr;
  decltype(WritePrivateProfileString) savedWrite = nullptr;
  decltype(RefreshToolbar) savedRefresh = nullptr;
  decltype(DestroyWindow) savedDestroy = nullptr;
  decltype(GetDlgItem) savedGetDlgItem = nullptr;
  decltype(GetWindowRect) savedGetWindowRect = nullptr;
};

/******************************************************************************
 * Toggle states: config-var backed options                                    *
 ******************************************************************************/

// projshowgrid bit 15 set means snap does NOT follow grid visibility.
TEST_F(BrMiscTest, IsSnapFollowsGridVisOnReflectsBit15) {
  COMMAND_T ct = MakeCommand(0);
  EXPECT_EQ(IsSnapFollowsGridVisOn(&ct), 1);  // missing var reads as 0
  SetConfigVar(configVars, "projshowgrid", 1 << 15);
  EXPECT_EQ(IsSnapFollowsGridVisOn(&ct), 0);
  SetConfigVar(configVars, "projshowgrid", 0);
  EXPECT_EQ(IsSnapFollowsGridVisOn(&ct), 1);
}

TEST_F(BrMiscTest, IsPlaybackFollowsTempoChangeOnReflectsBit5) {
  COMMAND_T ct = MakeCommand(0);
  EXPECT_EQ(IsPlaybackFollowsTempoChangeOn(&ct), 0);
  SetConfigVar(configVars, "seekmodes", 1 << 5);
  EXPECT_EQ(IsPlaybackFollowsTempoChangeOn(&ct), 1);
}

TEST_F(BrMiscTest, IsTrimNewVolPanEnvsOnComparesModeToUser) {
  SetConfigVar(configVars, "envtrimadjmode", 2);
  COMMAND_T two = MakeCommand(2);
  COMMAND_T one = MakeCommand(1);
  EXPECT_EQ(IsTrimNewVolPanEnvsOn(&two), 1);
  EXPECT_EQ(IsTrimNewVolPanEnvsOn(&one), 0);
}

// Action 4 is inverted: it reports on when the bit is clear.
TEST_F(BrMiscTest, IsToggleDisplayItemLabelsOnHandlesInvertedUser4) {
  COMMAND_T bit1 = MakeCommand(1);
  COMMAND_T user4 = MakeCommand(4);

  SetConfigVar(configVars, "labelitems2", 1 << 1);
  EXPECT_EQ(IsToggleDisplayItemLabelsOn(&bit1), 1);
  EXPECT_EQ(IsToggleDisplayItemLabelsOn(&user4), 1);  // bit 4 clear

  SetConfigVar(configVars, "labelitems2", 1 << 4);
  EXPECT_EQ(IsToggleDisplayItemLabelsOn(&bit1), 0);
  EXPECT_EQ(IsToggleDisplayItemLabelsOn(&user4), 0);  // bit 4 set
}

TEST_F(BrMiscTest, IsSetMidiResetOnPlayStopOnIsInverted) {
  COMMAND_T ct = MakeCommand(3);
  EXPECT_EQ(IsSetMidiResetOnPlayStopOn(&ct), 1);  // bit clear
  SetConfigVar(configVars, "midisendflags", 1 << 3);
  EXPECT_EQ(IsSetMidiResetOnPlayStopOn(&ct), 0);
}

TEST_F(BrMiscTest, IsSetOptionsFXOnUser1RequiresRunFxWhenStopped) {
  COMMAND_T ct = MakeCommand(1);
  SetConfigVar(configVars, "runallonstop", 0);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 0);  // option disabled
  SetConfigVar(configVars, "runallonstop", 1 | (1 << 3));
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 1);
  SetConfigVar(configVars, "runallonstop", 1);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 0);
}

TEST_F(BrMiscTest, IsSetOptionsFXOnUser2ReadsLoopStopFxBit0) {
  COMMAND_T ct = MakeCommand(2);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 0);
  SetConfigVar(configVars, "loopstopfx", 1);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 1);
}

TEST_F(BrMiscTest, IsSetOptionsFXOnOtherUsersMatchRunAfterStop) {
  COMMAND_T ct = MakeCommand(-3);
  SetConfigVar(configVars, "runallonstop", 0);
  SetConfigVar(configVars, "runafterstop", 3);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 1);
  SetConfigVar(configVars, "runafterstop", 2);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 0);
  // With "Run FX when stopped" on, these options are disabled.
  SetConfigVar(configVars, "runallonstop", 1);
  SetConfigVar(configVars, "runafterstop", 3);
  EXPECT_EQ(IsSetOptionsFXOn(&ct), 0);
}

TEST_F(BrMiscTest, IsSetMoveCursorOnPasteOnHandlesNegativeUser) {
  SetConfigVar(configVars, "itemclickmovecurs", 1 << 2);
  COMMAND_T pos = MakeCommand(2);
  COMMAND_T neg = MakeCommand(-2);
  EXPECT_EQ(IsSetMoveCursorOnPasteOn(&pos), 1);
  EXPECT_EQ(IsSetMoveCursorOnPasteOn(&neg), 0);
}

TEST_F(BrMiscTest, IsSetPlaybackStopOptionsOnUsesStopProjLenForUser0) {
  COMMAND_T user0 = MakeCommand(0);
  COMMAND_T user1 = MakeCommand(1);
  SetConfigVar(configVars, "stopprojlen", 1);
  SetConfigVar(configVars, "viewadvance", 1 << 1);
  EXPECT_EQ(IsSetPlaybackStopOptionsOn(&user0), 1);
  EXPECT_EQ(IsSetPlaybackStopOptionsOn(&user1), 1);
}

TEST_F(BrMiscTest, IsSetGridMarkerZOrderOnMatchesSlotForBothVariables) {
  COMMAND_T front = MakeCommand(1);  // gridinbg == 0
  COMMAND_T back = MakeCommand(-1);  // gridinbg2 == 0
  SetConfigVar(configVars, "gridinbg", 0);
  SetConfigVar(configVars, "gridinbg2", 1);
  EXPECT_EQ(IsSetGridMarkerZOrderOn(&front), 1);
  EXPECT_EQ(IsSetGridMarkerZOrderOn(&back), 0);
}

// Toggle state of the process-wide auto-stretch flag, which starts on.
TEST_F(BrMiscTest, IsSetAutoStretchMarkersOnStartsOn) {
  COMMAND_T ct = MakeCommand(0);
  EXPECT_EQ(IsSetAutoStretchMarkersOn(&ct), 1);
}

TEST_F(BrMiscTest, IsAdjustPlayrateOptionsVisibleTracksWindowHandle) {
  COMMAND_T ct = MakeCommand(0);
  EXPECT_EQ(IsAdjustPlayrateOptionsVisible(&ct), 0);
  g_adjustPlayrateWnd = kPlayrateWnd;
  EXPECT_EQ(IsAdjustPlayrateOptionsVisible(&ct), 1);
}

/******************************************************************************
 * Commands: Misc - REAPER preferences                                         *
 ******************************************************************************/

TEST_F(BrMiscTest, SnapFollowsGridVisFlipsBit15AndSaves) {
  SetConfigVar(configVars, "projshowgrid", 0);
  COMMAND_T ct = MakeCommand(0);
  SnapFollowsGridVis(&ct);
  EXPECT_EQ(configVars["projshowgrid"], 1 << 15);
  SnapFollowsGridVis(&ct);
  EXPECT_EQ(configVars["projshowgrid"], 0);
}

TEST_F(BrMiscTest, PlaybackFollowsTempoChangeFlipsBit5AndSaves) {
  SetConfigVar(configVars, "seekmodes", 0);
  COMMAND_T ct = MakeCommand(0);
  PlaybackFollowsTempoChange(&ct);
  EXPECT_EQ(configVars["seekmodes"], 1 << 5);
  EXPECT_EQ(profileWrites["REAPER/seekmodes"], "32");
}

TEST_F(BrMiscTest, TrimNewVolPanEnvsWritesUserAsMode) {
  COMMAND_T ct = MakeCommand(2);
  TrimNewVolPanEnvs(&ct);
  EXPECT_EQ(configVars["envtrimadjmode"], 2);
  EXPECT_EQ(profileWrites["REAPER/envtrimadjmode"], "2");
}

TEST_F(BrMiscTest, ToggleDisplayItemLabelsFlipsBitNamedByUser) {
  SetConfigVar(configVars, "labelitems2", 0);
  COMMAND_T ct = MakeCommand(4);
  ToggleDisplayItemLabels(&ct);
  EXPECT_EQ(configVars["labelitems2"], 1 << 4);
  ToggleDisplayItemLabels(&ct);
  EXPECT_EQ(configVars["labelitems2"], 0);
}

TEST_F(BrMiscTest, SetMidiResetOnPlayStopFlipsBitNamedByUser) {
  SetConfigVar(configVars, "midisendflags", 0);
  COMMAND_T ct = MakeCommand(1);
  SetMidiResetOnPlayStop(&ct);
  EXPECT_EQ(configVars["midisendflags"], 1 << 1);
}

TEST_F(BrMiscTest, SetOptionsFXUser1TogglesBit3WhenRunFxWhenStopped) {
  SetConfigVar(configVars, "runallonstop", 1);
  COMMAND_T ct = MakeCommand(1);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["runallonstop"], 1 | (1 << 3));
  EXPECT_EQ(profileWrites["REAPER/runallonstop"], "9");
}

TEST_F(BrMiscTest, SetOptionsFXUser1IsNoOpWhenRunFxWhenStoppedOff) {
  SetConfigVar(configVars, "runallonstop", 0);
  COMMAND_T ct = MakeCommand(1);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["runallonstop"], 0);
  EXPECT_TRUE(profileWrites.empty());
}

TEST_F(BrMiscTest, SetOptionsFXUser2TogglesLoopStopFx) {
  SetConfigVar(configVars, "loopstopfx", 0);
  COMMAND_T ct = MakeCommand(2);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["loopstopfx"], 1);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["loopstopfx"], 0);
}

TEST_F(BrMiscTest, SetOptionsFXOtherUsersSetRunAfterStopWhenRunFxOff) {
  SetConfigVar(configVars, "runallonstop", 0);
  SetConfigVar(configVars, "runafterstop", 0);
  COMMAND_T ct = MakeCommand(-2);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["runafterstop"], 2);
  EXPECT_EQ(profileWrites["REAPER/runafterstop"], "2");
}

TEST_F(BrMiscTest, SetOptionsFXOtherUsersIsNoOpWhenRunFxWhenStoppedOn) {
  SetConfigVar(configVars, "runallonstop", 1);
  SetConfigVar(configVars, "runafterstop", 0);
  COMMAND_T ct = MakeCommand(2);
  SetOptionsFX(&ct);
  EXPECT_EQ(configVars["runafterstop"], 0);
}

TEST_F(BrMiscTest, SetMoveCursorOnPasteFlipsBitForAbsoluteUser) {
  SetConfigVar(configVars, "itemclickmovecurs", 0);
  COMMAND_T ct = MakeCommand(-1);
  SetMoveCursorOnPaste(&ct);
  EXPECT_EQ(configVars["itemclickmovecurs"], 1 << 1);
}

TEST_F(BrMiscTest, SetPlaybackStopOptionsFlipsBitInCorrectVariable) {
  SetConfigVar(configVars, "stopprojlen", 0);
  SetConfigVar(configVars, "viewadvance", 0);
  COMMAND_T user0 = MakeCommand(0);
  SetPlaybackStopOptions(&user0);
  EXPECT_EQ(configVars["stopprojlen"], 1);
  EXPECT_EQ(configVars["viewadvance"], 0);

  COMMAND_T user2 = MakeCommand(2);
  SetPlaybackStopOptions(&user2);
  EXPECT_EQ(configVars["viewadvance"], 1 << 2);
}

TEST_F(BrMiscTest, SetGridMarkerZOrderStoresSlotIndex) {
  COMMAND_T front = MakeCommand(1);
  SetGridMarkerZOrder(&front);
  EXPECT_EQ(configVars["gridinbg"], 0);
  COMMAND_T back = MakeCommand(-2);
  SetGridMarkerZOrder(&back);
  EXPECT_EQ(configVars["gridinbg2"], 1);
}

TEST_F(BrMiscTest, SetAutoStretchMarkersSetsOrTogglesFlag) {
  COMMAND_T off = MakeCommand(0);
  SetAutoStretchMarkers(&off);
  EXPECT_EQ(IsSetAutoStretchMarkersOn(&off), 0);

  COMMAND_T on = MakeCommand(1);
  SetAutoStretchMarkers(&on);
  EXPECT_EQ(IsSetAutoStretchMarkersOn(&on), 1);

  COMMAND_T toggle = MakeCommand(-1);
  SetAutoStretchMarkers(&toggle);
  EXPECT_EQ(IsSetAutoStretchMarkersOn(&toggle), 0);
  SetAutoStretchMarkers(&toggle);
  EXPECT_EQ(IsSetAutoStretchMarkersOn(&toggle), 1);
}

// Modes 0 -> 1 -> 2 -> 0 issue record-mode actions 40252, 40076, 40253.
TEST_F(BrMiscTest, CycleRecordModesAdvancesThroughThreeModes) {
  const int expected[] = {40252, 40076, 40253};
  COMMAND_T ct = MakeCommand(0);
  SetConfigVar(configVars, "projrecmode", 0);
  for (int i = 0; i < 3; ++i) {
    EXPECT_CALL(reaper, Main_OnCommand(expected[i], 0)).Times(1);
    CycleRecordModes(&ct);
    // The mode is read from the project, so reflect the change it made.
    configVars["projrecmode"] = (configVars["projrecmode"] + 1) % 3;
  }
}

/******************************************************************************
 * Commands: Misc - cursor and mute/solo slots                                 *
 ******************************************************************************/

TEST_F(BrMiscTest, CursorPosSlotRestoresSavedPositionAndCreatesUndo) {
  double cursor = 5.0;
  ON_CALL(reaper, GetCursorPositionEx(_)).WillByDefault([&] { return cursor; });
  COMMAND_T save = MakeCommand(101);
  COMMAND_T restore = MakeCommand(101);
  SaveCursorPosSlot(&save);

  cursor = 7.5;
  EXPECT_CALL(reaper, SetEditCurPos2(_, 5.0, true, false)).Times(1);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(1);
  RestoreCursorPosSlot(&restore);
}

TEST_F(BrMiscTest, CursorPosSlotRestoreIsNoOpWhenCursorUnchanged) {
  double cursor = 2.0;
  ON_CALL(reaper, GetCursorPositionEx(_)).WillByDefault([&] { return cursor; });
  COMMAND_T ct = MakeCommand(102);
  SaveCursorPosSlot(&ct);

  EXPECT_CALL(reaper, SetEditCurPos2(_, _, _, _)).Times(0);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  RestoreCursorPosSlot(&ct);
}

TEST_F(BrMiscTest, CursorPosSlotRestoreUnknownSlotIsNoOp) {
  COMMAND_T ct = MakeCommand(199);
  EXPECT_CALL(reaper, SetEditCurPos2(_, _, _, _)).Times(0);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  RestoreCursorPosSlot(&ct);
}

// With an empty project there are no items to capture, so restoring must not
// report a change.
TEST_F(BrMiscTest, ItemMuteSlotWithNoItemsRestoresNothing) {
  COMMAND_T save = MakeCommand(1);
  COMMAND_T restore = MakeCommand(1);
  SaveItemMuteStateSlot(&save);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  RestoreItemMuteStateSlot(&restore);
}

TEST_F(BrMiscTest, TrackSoloMuteSlotWithNoTracksRestoresNothing) {
  COMMAND_T save = MakeCommand(-2);
  COMMAND_T restore = MakeCommand(-2);
  SaveTrackSoloMuteStateSlot(&save);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  RestoreTrackSoloMuteStateSlot(&restore);
}

/******************************************************************************
 * Commands: Misc - project track selection action                             *
 ******************************************************************************/

// Captures the projectconfig extension so tests can feed it project lines.
project_config_extension_t* trackSelExtension = nullptr;

class BrMiscTrackSelTest : public BrMiscTest {
 protected:
  void SetUp() override {
    BrMiscTest::SetUp();
    // SNM_NamedCommandLookup only accepts commands listed in the main section.
    mainSection.action_list = mainCmds;
    mainSection.action_list_cnt = 1;
    ON_CALL(reaper, SectionFromUniqueID(_)).WillByDefault(Return(&mainSection));
    ON_CALL(reaper, plugin_register(_, _))
        .WillByDefault([](const char* name, void* ptr) {
          if (!strcmp(name, "projectconfig"))
            trackSelExtension = static_cast<project_config_extension_t*>(ptr);
          return 1;
        });
    ON_CALL(reaper, NamedCommandLookup(_)).WillByDefault(Return(0));
    ON_CALL(reaper, kbd_getTextFromCmd(_, _))
        .WillByDefault(Return("Test Action"));
    ProjectTrackSelInitExit(true);
    // Loading a project clears the action, so every test starts without one.
    trackSelExtension->BeginLoadProjectState(false, trackSelExtension);
  }

  // Sets the project's action the way loading a project does.
  void LoadAction(const char* id) {
    std::string line = std::string("BR_PROJ_TRACK_SEL_ACTION ") + id;
    trackSelExtension->ProcessExtensionLine(line.c_str(), nullptr, false,
                                            trackSelExtension);
  }

  void DefineAction(const char* id, int cmd) {
    mainCmds[0].cmd = cmd;
    ON_CALL(reaper, NamedCommandLookup(_)).WillByDefault(Return(0));
    ON_CALL(reaper, NamedCommandLookup(StrEq(id))).WillByDefault(Return(cmd));
    LoadAction(id);
  }

  KbdCmd mainCmds[1] = {};
  KbdSectionInfo mainSection = {};
};

TEST_F(BrMiscTrackSelTest, ProjectTrackSelInitExitRegistersAndUnregisters) {
  EXPECT_CALL(reaper, plugin_register(StrEq("projectconfig"), _))
      .WillOnce(Return(1));
  EXPECT_EQ(ProjectTrackSelInitExit(true), 1);
  EXPECT_CALL(reaper, plugin_register(StrEq("-projectconfig"), _))
      .WillOnce(Return(0));
  EXPECT_EQ(ProjectTrackSelInitExit(false), 1);
}

TEST_F(BrMiscTrackSelTest, ExecuteTrackSelActionWithoutActionDoesNothing) {
  EXPECT_CALL(reaper, Main_OnCommand(_, _)).Times(0);
  ExecuteTrackSelAction();
}

TEST_F(BrMiscTrackSelTest, ExecuteTrackSelActionRunsDefinedAction) {
  DefineAction("_TEST_TRACK_SEL", 40123);
  EXPECT_CALL(reaper, Main_OnCommand(40123, 0)).Times(1);
  ExecuteTrackSelAction();
}

TEST_F(BrMiscTrackSelTest, ProcessExtensionLineStoresAction) {
  LoadAction("_TEST_TRACK_SEL");
  EXPECT_STREQ(GetProjectTrackSelectionAction()->Get()->Get(),
               "_TEST_TRACK_SEL");
}

TEST_F(BrMiscTrackSelTest, GetProjectTrackSelectionActionReturnsStableConfig) {
  EXPECT_NE(GetProjectTrackSelectionAction(), nullptr);
  EXPECT_EQ(GetProjectTrackSelectionAction(), GetProjectTrackSelectionAction());
}

TEST_F(BrMiscTrackSelTest, ShowWithoutActionSaysNoneIsDefined) {
  trackSelExtension->BeginLoadProjectState(false, trackSelExtension);
  COMMAND_T ct = MakeCommand(0);
  ShowProjectTrackSelAction(&ct);
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_THAT(messages[0], HasSubstr("No project track selection action"));
}

TEST_F(BrMiscTrackSelTest, ShowWithActionNamesIt) {
  DefineAction("_TEST_TRACK_SEL", 40123);
  COMMAND_T ct = MakeCommand(0);
  ShowProjectTrackSelAction(&ct);
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_THAT(messages[0], HasSubstr("'Test Action' is defined"));
}

TEST_F(BrMiscTrackSelTest, ClearWithoutActionShowsMessageAndChangesNothing) {
  trackSelExtension->BeginLoadProjectState(false, trackSelExtension);
  COMMAND_T ct = MakeCommand(0);
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  ClearProjectTrackSelAction(&ct);
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_THAT(messages[0], HasSubstr("No project track selection action"));
}

TEST_F(BrMiscTrackSelTest, ClearWithActionAndConfirmedRemovesIt) {
  DefineAction("_TEST_TRACK_SEL", 40123);
  COMMAND_T ct = MakeCommand(0);
  messageBoxAnswer = IDYES;
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(1);
  ClearProjectTrackSelAction(&ct);
  EXPECT_STREQ(GetProjectTrackSelectionAction()->Get()->Get(), "");
}

TEST_F(BrMiscTrackSelTest, ClearWithActionAndDeclinedKeepsIt) {
  DefineAction("_TEST_TRACK_SEL", 40123);
  COMMAND_T ct = MakeCommand(0);
  messageBoxAnswer = IDNO;
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  ClearProjectTrackSelAction(&ct);
  EXPECT_STREQ(GetProjectTrackSelectionAction()->Get()->Get(),
               "_TEST_TRACK_SEL");
}

// Declining the confirmation leaves the current action alone and never
// reaches the prompt for a new one.
TEST_F(BrMiscTrackSelTest, SetWithActionAndDeclinedKeepsIt) {
  DefineAction("_TEST_TRACK_SEL", 40123);
  COMMAND_T ct = MakeCommand(0);
  messageBoxAnswer = IDNO;
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  SetProjectTrackSelAction(&ct);
  EXPECT_STREQ(GetProjectTrackSelectionAction()->Get()->Get(),
               "_TEST_TRACK_SEL");
}

/******************************************************************************
 * Commands: Misc - playback at mouse                                          *
 ******************************************************************************/

// Recording blocks mouse playback before the mouse is even examined.
TEST_F(BrMiscTest, PlaybackAtMouseCursorDoesNothingWhileRecording) {
  ON_CALL(reaper, GetPlayStateEx(_)).WillByDefault(Return(4));
  EXPECT_CALL(reaper, GetCursorPos(_)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  PlaybackAtMouseCursor(&ct);
}

TEST_F(BrMiscTest, PlaybackAtMouseCursorInitRegistersContinuousActions) {
  // Registers the table of continuous actions; they stay registered for the
  // rest of the process, which is harmless for these tests.
  PlaybackAtMouseCursorInit();
}

}  // namespace
