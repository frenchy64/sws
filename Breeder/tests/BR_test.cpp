// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>

#include "ReaperApiMock.h"

namespace {

// In-memory stand-in for the INI profile API, keyed by "section/key".
std::map<std::string, std::string> profileValues;

}  // namespace

extern "C" {
static DWORD FakeGetPrivateProfileString(const char* appname, const char* keyname,
                                  const char* def, char* ret, int retsize,
                                  const char*) {
  auto it = profileValues.find(std::string(appname) + "/" + keyname);
  std::string value = it != profileValues.end() ? it->second : def;
  snprintf(ret, retsize, "%s", value.c_str());
  return static_cast<DWORD>(strlen(ret));
}

static BOOL FakeWritePrivateProfileString(const char* appname, const char* keyname,
                                   const char* val, const char*) {
  profileValues[std::string(appname) + "/" + keyname] = val;
  return TRUE;
}
}

class BRTest : public testing::Test {
 protected:
  void SetUp() override {
    using testing::Return;
    profileValues.clear();
    savedGet = GetPrivateProfileString;
    savedWrite = WritePrivateProfileString;
    GetPrivateProfileString = &FakeGetPrivateProfileString;
    WritePrivateProfileString = &FakeWritePrivateProfileString;
    ReaperApiMock::Install(reaper);
    ON_CALL(reaper, get_ini_file()).WillByDefault(Return("unused.ini"));
  }

  void TearDown() override {
    ReaperApiMock::Uninstall();
    GetPrivateProfileString = savedGet;
    WritePrivateProfileString = savedWrite;
    profileValues.clear();
  }

  testing::NiceMock<ReaperApiMock> reaper;
  decltype(GetPrivateProfileString) savedGet = nullptr;
  decltype(WritePrivateProfileString) savedWrite = nullptr;
};

// ---------------------------------------------------------------------------
// Command hook
// ---------------------------------------------------------------------------

// Before any "apply next action" request is pending, there is no action to
// apply, so the hook reports nothing and the command is not consumed.
TEST_F(BRTest, GlobalActionHookPassesThroughUnrelatedCommands) {
  EXPECT_CALL(reaper, plugin_register(testing::_, testing::_)).Times(0);
  EXPECT_FALSE(BR_GlobalActionHook(12345, 0, 0, 0, nullptr));
}

// Opening an item in the built-in MIDI editor schedules a deferred toolbar
// refresh by registering a timer callback.
TEST_F(BRTest, GlobalActionHookSchedulesRefreshForOpenInMidiEditor) {
  EXPECT_CALL(reaper, plugin_register(testing::StrEq("timer"), testing::_))
      .Times(1);
  EXPECT_FALSE(BR_GlobalActionHook(40153, 0, 0, 0, nullptr));
}

// Commands that are not Breeder actions are not handled by the SWS hook.
TEST_F(BRTest, SwsActionHookIgnoresNonBreederCommands) {
  COMMAND_T ct = {};
  ct.cmdId = 99999;
  EXPECT_FALSE(BR_SwsActionHook(&ct, 0, nullptr));
}

// The menu hook only changes menus for the "Run FX when stopped" options. Any
// other command leaves the menu untouched, so this is a safe no-op check.
TEST_F(BRTest, MenuHookIgnoresCommandsOtherThanSetOptionsFX) {
  COMMAND_T ct = {};
  ct.doCommand = nullptr;
  EXPECT_CALL(reaper, get_config_var(testing::_, testing::_)).Times(0);
  BR_MenuHook(&ct, nullptr, 0);
}

// Nothing has been queued for "apply next action", so the stored command ID
// is zero.
TEST_F(BRTest, GetNextActionToApplyIsZeroByDefault) {
  EXPECT_EQ(BR_GetNextActionToApply(), 0);
}

// ---------------------------------------------------------------------------
// CSurf
// ---------------------------------------------------------------------------

// With no play-state listeners registered, the call is a no-op.
TEST_F(BRTest, CSurfSetPlayStateWithoutListenersDoesNothing) {
  BR_CSurf_SetPlayState(true, false, false);
  BR_CSurf_SetPlayState(false, true, true);
}

// CSURF_EXT_RESET refreshes the loudness dialogs; with none open this must
// complete and report success (0).
TEST_F(BRTest, CSurfExtendedResetReturnsZero) {
  EXPECT_EQ(BR_CSurf_Extended(CSURF_EXT_RESET, nullptr, nullptr, nullptr), 0);
}

// Send volume/pan notifications without a track or send index are ignored.
TEST_F(BRTest, CSurfExtendedSendNotificationsIgnoreNullArguments) {
  EXPECT_CALL(reaper, GetSetTrackSendInfo(testing::_, testing::_, testing::_,
                                          testing::_, testing::_))
      .Times(0);
  EXPECT_EQ(BR_CSurf_Extended(CSURF_EXT_SETSENDVOLUME, nullptr, nullptr,
                              nullptr),
            0);
  EXPECT_EQ(
      BR_CSurf_Extended(CSURF_EXT_SETSENDPAN, nullptr, nullptr, nullptr), 0);
}

// Unhandled extended calls return 0.
TEST_F(BRTest, CSurfExtendedUnknownCallReturnsZero) {
  EXPECT_EQ(BR_CSurf_Extended(0x7FFF, nullptr, nullptr, nullptr), 0);
}

// ---------------------------------------------------------------------------
// Continuous actions
// ---------------------------------------------------------------------------

// Registering continuous actions must complete without touching REAPER in a
// way that fails under the mock.
TEST_F(BRTest, RegisterContinuousActionsRuns) {
  BR_RegisterContinuousActions();
}

// ---------------------------------------------------------------------------
// Init / exit
// ---------------------------------------------------------------------------

TEST_F(BRTest, InitPostReturnsSuccess) {
  EXPECT_EQ(BR_InitPost(), 1);
}

// ---------------------------------------------------------------------------
// Init / exit
// ---------------------------------------------------------------------------

// BR_Init and BR_Exit touch the project-config and window-manager state, so
// each test here exits again in TearDown to leave nothing registered.
static BOOL FakeGetPrivateProfileStruct(const char*, const char*, void*, int,
                                        const char*) {
  return FALSE;
}

static int FakeGetPrivateProfileInt(const char* appname, const char* keyname,
                                    int def, const char*) {
  auto it = profileValues.find(std::string(appname) + "/" + keyname);
  return it != profileValues.end() ? std::atoi(it->second.c_str()) : def;
}

class BRInitExitTest : public BRTest {
 protected:
  void SetUp() override {
    BRTest::SetUp();
    using testing::Return;
    // No dock-window state is stored, so no window is created on init.
    savedGetStruct = GetPrivateProfileStruct;
    savedGetInt = GetPrivateProfileInt;
    GetPrivateProfileStruct = &FakeGetPrivateProfileStruct;
    GetPrivateProfileInt = &FakeGetPrivateProfileInt;
    // GetIniFileBR caches the BR.ini path for the whole process, so the
    // resource path must be the same fixed value in every test.
    resourcePath = (std::filesystem::temp_directory_path() / "br_test").string();
    ON_CALL(reaper, GetResourcePath())
        .WillByDefault(Return(resourcePath.c_str()));
    ON_CALL(reaper, GetAppVersion()).WillByDefault(Return("7.00"));
  }

  void TearDown() override {
    BR_Exit();
    GetPrivateProfileStruct = savedGetStruct;
    GetPrivateProfileInt = savedGetInt;
    BRTest::TearDown();
  }

  std::string resourcePath;
  decltype(GetPrivateProfileStruct) savedGetStruct = nullptr;
  decltype(GetPrivateProfileInt) savedGetInt = nullptr;
};

// Init registers the project-config extensions used to save and load Breeder
// state with the project.
TEST_F(BRInitExitTest, InitRegistersProjectConfigExtensions) {
  // Other registrations (gaccel, command_id, ...) are not under test here.
  EXPECT_CALL(reaper, plugin_register(testing::_, testing::_))
      .WillRepeatedly(testing::Return(0));
  EXPECT_CALL(reaper, plugin_register(testing::StrEq("projectconfig"),
                                      testing::_))
      .Times(testing::AtLeast(1));
  EXPECT_EQ(BR_Init(), 1);
}

// Exit unregisters the project-config extensions again.
TEST_F(BRInitExitTest, ExitUnregistersProjectConfigExtensions) {
  EXPECT_EQ(BR_Init(), 1);
  EXPECT_CALL(reaper, plugin_register(testing::_, testing::_))
      .WillRepeatedly(testing::Return(0));
  EXPECT_CALL(reaper, plugin_register(testing::StrEq("-projectconfig"),
                                      testing::_))
      .Times(testing::AtLeast(1));
  BR_Exit();
}

// With no ini entry, auto-stretch markers default to on, and Exit saves that.
TEST_F(BRInitExitTest, ExitSavesDefaultAutoStretchMarkersOn) {
  EXPECT_EQ(BR_Init(), 1);
  BR_Exit();
  EXPECT_EQ(profileValues["common/autoStretchMarkersTempo"], "1");
}

// A stored "0" survives a round trip: Init reads it, Exit writes it back.
TEST_F(BRInitExitTest, ExitSavesAutoStretchMarkersOffFromIni) {
  profileValues["common/autoStretchMarkersTempo"] = "0";
  EXPECT_EQ(BR_Init(), 1);
  BR_Exit();
  EXPECT_EQ(profileValues["common/autoStretchMarkersTempo"], "0");
}
