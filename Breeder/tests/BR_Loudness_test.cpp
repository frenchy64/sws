// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Loudness.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"
#include "SharedStubs.h"

using testing::_;
using testing::DoubleEq;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

namespace {

// Mirrors the column enum in BR_Loudness.cpp, which is not exported.
enum {
  COL_ID = 0,
  COL_TRACK,
  COL_TAKE,
  COL_INTEGRATED,
  COL_RANGE,
  COL_TRUEPEAK,
  COL_SHORTTERM,
  COL_MOMENTARY,
};

MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x5000);
MediaTrack* const kOtherTrack = reinterpret_cast<MediaTrack*>(0x5001);
MediaItem_Take* const kTake = reinterpret_cast<MediaItem_Take*>(0x6000);
MediaItem* const kItem = reinterpret_cast<MediaItem*>(0x6100);
AudioAccessor* const kAccessor = reinterpret_cast<AudioAccessor*>(0x7000);
ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x9000);

GUID const kTrackGuid = {0x11111111, 0x2222, 0x3333, {1, 2, 3, 4, 5, 6, 7, 8}};
GUID const kTakeGuid = {0x22222222, 0x3333, 0x4444, {9, 8, 7, 6, 5, 4, 3, 2}};

// Fake REAPER project state read and written by the callbacks below. Reset in
// LoudnessTest::SetUp().
GUID g_trackGuid, g_takeGuid;
MediaTrack* g_relinkTrack = nullptr;
MediaItem_Take* g_relinkTake = nullptr;
bool g_isMidi = false;
std::string g_trackName, g_takeName;
double g_trackVolume = 1.0;
int g_trackSelected = 0;
bool g_itemSelected = false;
double g_accessorStart = 0;
double g_accessorEnd = 10;

std::map<std::string, std::string> g_profileValues;

void* FakeGetSetMediaTrackInfo(MediaTrack*, const char* param, void* set) {
  if (!strcmp(param, "GUID")) return &g_trackGuid;
  if (!strcmp(param, "P_NAME")) return const_cast<char*>(g_trackName.c_str());
  if (!strcmp(param, "I_SELECTED")) {
    if (set) g_trackSelected = *static_cast<int*>(set);
    return &g_trackSelected;
  }
  if (!strcmp(param, "D_VOL")) {
    if (set) g_trackVolume = *static_cast<double*>(set);
    return &g_trackVolume;
  }
  return nullptr;
}

void* FakeGetSetMediaItemTakeInfo(MediaItem_Take*, const char* param,
                                  void* set) {
  if (!strcmp(param, "GUID")) return &g_takeGuid;
  if (!strcmp(param, "P_NAME")) return const_cast<char*>(g_takeName.c_str());
  static double s_volume = 1.0, s_pan = 0;
  static int s_chanMode = 0;
  if (!strcmp(param, "D_VOL")) return &s_volume;
  if (!strcmp(param, "D_PAN")) return &s_pan;
  if (!strcmp(param, "I_CHANMODE")) return &s_chanMode;
  return nullptr;
}

void* FakeGetSetMediaItemInfo(MediaItem*, const char* param, void* set) {
  if (!strcmp(param, "B_UISEL")) {
    if (set) g_itemSelected = *static_cast<bool*>(set);
    return &g_itemSelected;
  }
  static double s_volume = 1.0;
  if (!strcmp(param, "D_VOL")) return &s_volume;
  return nullptr;
}

MediaItem_Take* FakeGetMediaItemTakeByGUID(ReaProject*, const GUID*) {
  return g_relinkTake;
}
MediaItem* FakeGetMediaItemTake_Item(MediaItem_Take*) { return kItem; }
MediaTrack* FakeGetMediaItemTake_Track(MediaItem_Take*) { return kTrack; }
bool FakeTakeIsMIDI(MediaItem_Take*) { return g_isMidi; }
ReaProject* FakeEnumProjects(int, char*, int) { return nullptr; }
AudioAccessor* FakeCreateTrackAudioAccessor(MediaTrack*) { return kAccessor; }
AudioAccessor* FakeCreateTakeAudioAccessor(MediaItem_Take*) {
  return kAccessor;
}
void FakeDestroyAudioAccessor(AudioAccessor*) {}
void FakeGetAudioAccessorHash(AudioAccessor*, char* hash) {
  snprintf(hash, 128, "hash");
}
double FakeGetAudioAccessorStartTime(AudioAccessor*) { return g_accessorStart; }
double FakeGetAudioAccessorEndTime(AudioAccessor*) { return g_accessorEnd; }
bool FakeAudioAccessorValidateState(AudioAccessor*) { return false; }
double FakeParseTimestrLen(const char*, double, int) { return 1.0; }

DWORD FakeGetPrivateProfileString(const char* appname, const char* keyname,
                                  const char* def, char* ret, int retsize,
                                  const char*) {
  auto it = g_profileValues.find(std::string(appname) + "/" + keyname);
  std::string value = it != g_profileValues.end() ? it->second : def;
  snprintf(ret, retsize, "%s", value.c_str());
  return static_cast<DWORD>(strlen(ret));
}

BOOL FakeWritePrivateProfileString(const char* appname, const char* keyname,
                                   const char* val, const char*) {
  g_profileValues[std::string(appname) + "/" + keyname] = val;
  return TRUE;
}

void FakeDestroyWindow(HWND) {}
void FakeUpdateItemInProject(MediaItem*) {}
bool FakeValidatePtr2(ReaProject*, void* ptr, const char*) {
  return ptr != nullptr;
}
ReaProject* FakeGetCurrentProjectInLoadSave() { return kProject; }
void FakeScreensetRegisterNew(char*, screensetNewCallbackFunc, void*) {}
void FakeScreensetUnregister(char*) {}
void FakeDockUpdateDockID(const char*, int) {}
int FakeDockIsChildOfDock(HWND, bool* isFloating) {
  if (isFloating) *isFloating = false;
  return -1;
}
bool FakeIsWindow(HWND hwnd) { return hwnd != nullptr; }
HWND FakeGetDlgItem(HWND, int) { return reinterpret_cast<HWND>(0x1234); }
BOOL FakeCoolSBGetScrollInfo(HWND, int, LPSCROLLINFO si) {
  if (si) si->nPos = si->nPage = 0;
  return TRUE;
}
BOOL FakeInvalidateRect(HWND, const RECT*, int) { return TRUE; }
std::vector<WPARAM> g_sentCommands;
LRESULT FakeSendMessage(HWND, UINT msg, WPARAM wParam, LPARAM) {
  if (msg == WM_COMMAND) g_sentCommands.push_back(LOWORD(wParam));
  return 0;
}
BOOL FakeGetPrivateProfileStruct(const char*, const char*, void*, int,
                                 const char*) {
  return FALSE;
}
BOOL FakeWritePrivateProfileStruct(const char*, const char*, const void*, int,
                                   const char*) {
  return TRUE;
}

// REAPER's GUID <-> string format: {8-4-4-4-12 hex digits}.
void FakeGuidToString(const GUID* g, char* str) {
  snprintf(str, 64, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
           g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1], g->Data4[2],
           g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

void FakeStringToGuid(const char* str, GUID* g) {
  unsigned d1, d2, d3, d4[8];
  sscanf(str, "{%8X-%4X-%4X-%2X%2X-%2X%2X%2X%2X%2X%2X}", &d1, &d2, &d3, &d4[0],
         &d4[1], &d4[2], &d4[3], &d4[4], &d4[5], &d4[6], &d4[7]);
  g->Data1 = d1;
  g->Data2 = static_cast<unsigned short>(d2);
  g->Data3 = static_cast<unsigned short>(d3);
  for (int i = 0; i < 8; ++i) g->Data4[i] = static_cast<unsigned char>(d4[i]);
}
void FakeRefreshToolbar(int) {}
void FakeShowWindow(HWND, int) {}
void FakeSetFocus(HWND) {}

// In-memory project state context used for
// SaveObject/RestoreObject/LoadProjPref.
class FakeStateCtx : public ProjectStateContext {
 public:
  explicit FakeStateCtx(std::vector<std::string> lines = {})
      : input(std::move(lines)) {}

  void AddLine(const char* fmt, ...) override {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output.push_back(buf);
  }
  int GetLine(char* buf, int buflen) override {
    if (pos >= input.size()) return -1;
    snprintf(buf, buflen, "%s", input[pos++].c_str());
    return 0;
  }
  INT64 GetOutputSize() override { return 0; }
  int GetTempFlag() override { return 0; }
  void SetTempFlag(int) override {}

  std::vector<std::string> input;
  std::vector<std::string> output;
  size_t pos = 0;
};

class FakePcmSource : public PCM_source {
 public:
  PCM_source* Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  void SetAvailable(bool) override {}
  const char* GetType() override { return "WAVE"; }
  bool SetFileName(const char*) override { return false; }
  int GetNumChannels() override { return 2; }
  double GetSampleRate() override { return 44100; }
  double GetLength() override { return 10; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override {}
  int LoadState(const char*, ProjectStateContext*) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}
};

class LoudnessTest : public testing::Test {
 protected:
  void SetUp() override {
    g_trackGuid = kTrackGuid;
    g_takeGuid = kTakeGuid;
    g_relinkTrack = kTrack;
    g_relinkTake = kTake;
    g_isMidi = false;
    g_trackName = "Drums";
    g_takeName = "Vox";
    g_trackVolume = 1.0;
    g_trackSelected = 0;
    g_itemSelected = false;
    g_accessorStart = 0;
    g_accessorEnd = 10;
    g_profileValues.clear();

    savedGetPrivateProfileString = GetPrivateProfileString;
    savedWritePrivateProfileString = WritePrivateProfileString;
    GetPrivateProfileString = &FakeGetPrivateProfileString;
    WritePrivateProfileString = &FakeWritePrivateProfileString;

    InstallFakeSwellDialogs();
    ResetLocalizedDialogs();
    DestroyWindow = &FakeDestroyWindow;
    RefreshToolbar = &FakeRefreshToolbar;
    ShowWindow = &FakeShowWindow;
    SetFocus = &FakeSetFocus;

    ReaperApiMock::Install(reaper);
    ON_CALL(reaper, get_ini_file()).WillByDefault(Return("unused.ini"));
    ON_CALL(reaper, ValidatePtr(_, _))
        .WillByDefault([](void* ptr, const char*) { return ptr != nullptr; });
    ON_CALL(reaper, GetMediaItemTake_Source(_)).WillByDefault(Return(&source));
    ON_CALL(reaper, GetMediaTrackInfo_Value(_, StrEq("I_NCHAN")))
        .WillByDefault(Return(2));
    ON_CALL(reaper, GetMediaTrackInfo_Value(_, StrEq("IP_TRACKNUMBER")))
        .WillByDefault(Return(3));
    ON_CALL(reaper, GetMediaItemInfo_Value(_, StrEq("IP_ITEMNUMBER")))
        .WillByDefault(Return(1));
    ON_CALL(reaper, GetMediaItemInfo_Value(_, StrEq("D_POSITION")))
        .WillByDefault(Return(0));
    ON_CALL(reaper, GetMasterTrack(_)).WillByDefault(Return(nullptr));
    // GuidToTrack (a SWS helper) resolves tracks through these REAPER calls.
    ON_CALL(reaper, CountTracks(_)).WillByDefault([](ReaProject*) {
      return g_relinkTrack ? 1 : 0;
    });
    ON_CALL(reaper, GetTrack(_, _)).WillByDefault([](ReaProject*, int) {
      return g_relinkTrack;
    });

    GetSetMediaTrackInfo = &FakeGetSetMediaTrackInfo;
    GetSetMediaTrackInfo = &FakeGetSetMediaTrackInfo;
    GetSetMediaItemTakeInfo = &FakeGetSetMediaItemTakeInfo;
    GetSetMediaItemInfo = &FakeGetSetMediaItemInfo;
    GetMediaItemTakeByGUID = &FakeGetMediaItemTakeByGUID;
    GetMediaItemTake_Item = &FakeGetMediaItemTake_Item;
    GetMediaItemTake_Track = &FakeGetMediaItemTake_Track;
    TakeIsMIDI = &FakeTakeIsMIDI;
    EnumProjects = &FakeEnumProjects;
    UpdateItemInProject = &FakeUpdateItemInProject;
    ValidatePtr2 = &FakeValidatePtr2;
    GetCurrentProjectInLoadSave = &FakeGetCurrentProjectInLoadSave;
    screenset_registerNew = &FakeScreensetRegisterNew;
    screenset_unregister = &FakeScreensetUnregister;
    Dock_UpdateDockID = &FakeDockUpdateDockID;
    DockIsChildOfDock = &FakeDockIsChildOfDock;
    IsWindow = &FakeIsWindow;
    InvalidateRect = &FakeInvalidateRect;
    GetDlgItem = &FakeGetDlgItem;
    CoolSB_GetScrollInfo = &FakeCoolSBGetScrollInfo;
    SendMessage = &FakeSendMessage;
    g_sentCommands.clear();
    GetPrivateProfileStruct = &FakeGetPrivateProfileStruct;
    WritePrivateProfileStruct = &FakeWritePrivateProfileStruct;
    guidToString = &FakeGuidToString;
    stringToGuid = &FakeStringToGuid;
    CreateTrackAudioAccessor = &FakeCreateTrackAudioAccessor;
    CreateTakeAudioAccessor = &FakeCreateTakeAudioAccessor;
    DestroyAudioAccessor = &FakeDestroyAudioAccessor;
    GetAudioAccessorHash = &FakeGetAudioAccessorHash;
    GetAudioAccessorStartTime = &FakeGetAudioAccessorStartTime;
    GetAudioAccessorEndTime = &FakeGetAudioAccessorEndTime;
    AudioAccessorValidateState = &FakeAudioAccessorValidateState;
    parse_timestr_len = &FakeParseTimestrLen;
  }

  void TearDown() override {
    ReaperApiMock::Uninstall();
    GetSetMediaTrackInfo = nullptr;
    GetSetMediaItemTakeInfo = nullptr;
    GetSetMediaItemInfo = nullptr;
    GetMediaItemTakeByGUID = nullptr;
    GetMediaItemTake_Item = nullptr;
    GetMediaItemTake_Track = nullptr;
    TakeIsMIDI = nullptr;
    EnumProjects = nullptr;
    UpdateItemInProject = nullptr;
    ValidatePtr2 = nullptr;
    GetCurrentProjectInLoadSave = nullptr;
    screenset_registerNew = nullptr;
    screenset_unregister = nullptr;
    Dock_UpdateDockID = nullptr;
    DockIsChildOfDock = nullptr;
    IsWindow = nullptr;
    InvalidateRect = nullptr;
    GetDlgItem = nullptr;
    CoolSB_GetScrollInfo = nullptr;
    SendMessage = nullptr;
    GetPrivateProfileStruct = nullptr;
    WritePrivateProfileStruct = nullptr;
    guidToString = nullptr;
    stringToGuid = nullptr;
    CreateTrackAudioAccessor = nullptr;
    CreateTakeAudioAccessor = nullptr;
    DestroyAudioAccessor = nullptr;
    GetAudioAccessorHash = nullptr;
    GetAudioAccessorStartTime = nullptr;
    GetAudioAccessorEndTime = nullptr;
    AudioAccessorValidateState = nullptr;
    parse_timestr_len = nullptr;
    DestroyWindow = nullptr;
    RefreshToolbar = nullptr;
    ShowWindow = nullptr;
    SetFocus = nullptr;
    UninstallFakeSwellDialogs();
    GetPrivateProfileString = savedGetPrivateProfileString;
    WritePrivateProfileString = savedWritePrivateProfileString;
  }

  // Builds the ini/project-state text that RestoreObject expects for a track.
  static std::vector<std::string> TrackObjectLines(
      const std::string& measurements, const std::string& momentary = "",
      const std::string& shortTerm = "") {
    // String form of kTrackGuid.
    const std::string guid = "{11111111-2222-3333-0102-030405060708}";
    std::vector<std::string> lines = {
        "<BR_ANALYZED_LOUDNESS_OBJECT",
        "TARGET 1 " + guid,
        "MEASUREMENTS " + measurements,
        "STATUS 1 1 1 0 1 1 1",
    };
    if (!shortTerm.empty()) lines.push_back("PT_SHORT_TERM " + shortTerm);
    if (!momentary.empty()) lines.push_back("PT_MOMENTARY " + momentary);
    lines.push_back(">");
    return lines;
  }

  NiceMock<ReaperApiMock> reaper;
  FakePcmSource source;
  decltype(GetPrivateProfileString) savedGetPrivateProfileString = nullptr;
  decltype(WritePrivateProfileString) savedWritePrivateProfileString = nullptr;
};

// ---------------------------------------------------------------------------
// BR_LoudnessObject
// ---------------------------------------------------------------------------

using ObjectTest = LoudnessTest;

TEST_F(ObjectTest, DefaultObjectHasNoTargetAndDefaultOptions) {
  g_relinkTrack = nullptr;
  g_relinkTake = nullptr;
  BR_LoudnessObject obj;

  EXPECT_FALSE(obj.IsTrack());
  EXPECT_FALSE(obj.IsTargetValid());
  EXPECT_FALSE(obj.IsRunning());
  EXPECT_DOUBLE_EQ(obj.GetProgress(), 0);
  EXPECT_TRUE(obj.GetDoTruePeak());
  EXPECT_TRUE(obj.GetDoHighPrecisionMode());
  EXPECT_TRUE(obj.GetDoDualMonoMode());

  double integrated, range, truePeak, truePeakPos, shortTermMax, momentaryMax;
  obj.GetAnalyzeData(&integrated, &range, &truePeak, &truePeakPos,
                     &shortTermMax, &momentaryMax, nullptr, nullptr);
  EXPECT_EQ(integrated, NEGATIVE_INF);
  EXPECT_EQ(range, 0);
  EXPECT_EQ(truePeak, NEGATIVE_INF);
  EXPECT_EQ(truePeakPos, -1);
  EXPECT_EQ(shortTermMax, NEGATIVE_INF);
  EXPECT_EQ(momentaryMax, NEGATIVE_INF);
}

TEST_F(ObjectTest, DefaultObjectReportsInvalidGeometryAndTrackNumbers) {
  g_relinkTrack = nullptr;
  g_relinkTake = nullptr;
  BR_LoudnessObject obj;

  EXPECT_EQ(obj.GetAudioLength(), -1);
  EXPECT_EQ(obj.GetAudioStart(), -1);
  EXPECT_EQ(obj.GetAudioEnd(), -1);
  EXPECT_EQ(obj.GetMaxMomentaryPos(true), -1);
  EXPECT_EQ(obj.GetMaxShorttermPos(false), -1);
  EXPECT_EQ(obj.GetTruePeakPos(true), -1);
  EXPECT_EQ(obj.GetTrackNumber(), -1);
  EXPECT_EQ(obj.GetItemNumber(), -1);
  EXPECT_FALSE(obj.IsSelectedInProject());
}

TEST_F(ObjectTest, OptionSettersRoundTrip) {
  BR_LoudnessObject obj;

  obj.SetDoTruePeak(false);
  obj.SetDoHighPrecisionMode(false);
  obj.SetDoDualMonoMode(false);
  EXPECT_FALSE(obj.GetDoTruePeak());
  EXPECT_FALSE(obj.GetDoHighPrecisionMode());
  EXPECT_FALSE(obj.GetDoDualMonoMode());

  obj.SetDoTruePeak(true);
  obj.SetDoHighPrecisionMode(true);
  obj.SetDoDualMonoMode(true);
  EXPECT_TRUE(obj.GetDoTruePeak());
  EXPECT_TRUE(obj.GetDoHighPrecisionMode());
  EXPECT_TRUE(obj.GetDoDualMonoMode());
}

TEST_F(ObjectTest, TrackObjectMatchesItsTrackOnly) {
  BR_LoudnessObject obj(kTrack);

  EXPECT_TRUE(obj.IsTrack());
  EXPECT_TRUE(obj.IsTargetValid());
  EXPECT_TRUE(obj.CheckTarget(kTrack));
  EXPECT_FALSE(obj.CheckTarget(kOtherTrack));
  EXPECT_FALSE(obj.CheckTarget(kTake));
}

TEST_F(ObjectTest, TrackNumberMapsReaperIndices) {
  BR_LoudnessObject obj(kTrack);

  EXPECT_CALL(reaper, GetMediaTrackInfo_Value(kTrack, StrEq("IP_TRACKNUMBER")))
      .WillOnce(Return(3));
  EXPECT_EQ(obj.GetTrackNumber(), 3);

  EXPECT_CALL(reaper, GetMediaTrackInfo_Value(kTrack, StrEq("IP_TRACKNUMBER")))
      .WillOnce(Return(-1));
  EXPECT_EQ(obj.GetTrackNumber(), 0);  // master

  EXPECT_CALL(reaper, GetMediaTrackInfo_Value(kTrack, StrEq("IP_TRACKNUMBER")))
      .WillOnce(Return(0));
  EXPECT_EQ(obj.GetTrackNumber(), -1);  // not found

  EXPECT_EQ(obj.GetItemNumber(), -1);  // items don't apply to track targets
}

TEST_F(ObjectTest, SelectionMirrorsTrackSelectedFlag) {
  BR_LoudnessObject obj(kTrack);

  g_trackSelected = 1;
  EXPECT_TRUE(obj.IsSelectedInProject());

  obj.SetSelectedInProject(false);
  EXPECT_EQ(g_trackSelected, 0);
  EXPECT_FALSE(obj.IsSelectedInProject());

  obj.SetSelectedInProject(true);
  EXPECT_EQ(g_trackSelected, 1);
}

TEST_F(ObjectTest, TrackNameIsReportedInColumns) {
  BR_LoudnessObject obj(kTrack);

  char str[256];
  obj.GetColumnStr(COL_TRACK, str, sizeof(str), 0);
  EXPECT_STREQ(str, "Drums");

  obj.GetColumnStr(COL_TAKE, str, sizeof(str), 0);
  EXPECT_STREQ(str, "-");
}

TEST_F(ObjectTest, TakeObjectMatchesItsTakeAndItem) {
  BR_LoudnessObject obj(kTake);

  EXPECT_FALSE(obj.IsTrack());
  EXPECT_TRUE(obj.IsTargetValid());
  EXPECT_TRUE(obj.CheckTarget(kTake));
  EXPECT_FALSE(obj.CheckTarget(kTrack));
  EXPECT_FALSE(obj.CheckTarget(static_cast<MediaTrack*>(nullptr)));

  EXPECT_CALL(reaper, GetMediaItemInfo_Value(kItem, StrEq("IP_ITEMNUMBER")))
      .WillOnce(Return(2));
  EXPECT_EQ(obj.GetItemNumber(), 3);
  EXPECT_EQ(obj.GetTrackNumber(), 3);  // resolved through the take's track

  char str[256];
  obj.GetColumnStr(COL_TAKE, str, sizeof(str), 0);
  EXPECT_STREQ(str, "Vox");
  obj.GetColumnStr(COL_TRACK, str, sizeof(str), 0);
  EXPECT_STREQ(str, "Drums");
}

TEST_F(ObjectTest, TakeSelectionUsesItemUiSelectFlag) {
  BR_LoudnessObject obj(kTake);

  g_itemSelected = true;
  EXPECT_TRUE(obj.IsSelectedInProject());

  obj.SetSelectedInProject(false);
  EXPECT_FALSE(g_itemSelected);
  EXPECT_FALSE(obj.IsSelectedInProject());
}

TEST_F(ObjectTest, StaleTrackPointerIsRelinkedByGuid) {
  BR_LoudnessObject obj(kTrack);

  ON_CALL(reaper, ValidatePtr(kTrack, _)).WillByDefault(Return(false));
  g_relinkTrack = kOtherTrack;

  EXPECT_TRUE(obj.IsTargetValid());
  EXPECT_CALL(reaper,
              GetMediaTrackInfo_Value(kOtherTrack, StrEq("IP_TRACKNUMBER")))
      .WillOnce(Return(5));
  EXPECT_EQ(obj.GetTrackNumber(), 5);
}

TEST_F(ObjectTest, InvalidTargetIsRejectedByAccessors) {
  EXPECT_CALL(reaper, ValidatePtr(_, _)).WillRepeatedly(Return(false));
  g_relinkTrack = nullptr;
  g_relinkTake = nullptr;
  BR_LoudnessObject obj(kTrack);

  EXPECT_FALSE(obj.IsTargetValid());
  EXPECT_FALSE(obj.CheckTarget(kTrack));
  EXPECT_EQ(obj.GetAudioLength(), -1);
  EXPECT_EQ(obj.GetTrackNumber(), -1);
  EXPECT_FALSE(obj.IsSelectedInProject());
  EXPECT_FALSE(obj.NormalizeIntegrated(-23));
  EXPECT_FALSE(obj.Analyze(false, true, false, false));
  EXPECT_FALSE(obj.IsRunning());
}

TEST_F(ObjectTest, GoToCommandsAreNoOpsWithoutValidTarget) {
  EXPECT_CALL(reaper, ValidatePtr(_, _)).WillRepeatedly(Return(false));
  g_relinkTrack = nullptr;
  g_relinkTake = nullptr;
  BR_LoudnessObject obj(kTrack);

  EXPECT_CALL(reaper, SetEditCurPos2(_, _, _, _)).Times(0);
  obj.GoToTarget();
  obj.GoToTruePeak();
  obj.GoToMomentaryMax(false);
  obj.GoToShortTermMax(true);
}

TEST_F(ObjectTest, AbortAnalyzeWithoutAnalysisIsNoOp) {
  BR_LoudnessObject obj(kTrack);

  obj.AbortAnalyze();
  EXPECT_FALSE(obj.IsRunning());
  EXPECT_DOUBLE_EQ(obj.GetProgress(), 0);
}

TEST_F(ObjectTest, RestoreObjectLoadsMeasurementsAndStatus) {
  BR_LoudnessObject obj;
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -16.0",
                                    "-16.0 -15.0", "-17.0 -18.0"));

  EXPECT_TRUE(obj.RestoreObject(&ctx));
  EXPECT_TRUE(obj.IsTrack());

  char str[256];
  EXPECT_DOUBLE_EQ(obj.GetColumnVal(COL_INTEGRATED, 0), -20.0);
  EXPECT_DOUBLE_EQ(obj.GetColumnVal(COL_RANGE, 0), 4.5);
  EXPECT_DOUBLE_EQ(obj.GetColumnVal(COL_TRUEPEAK, 0), -1.5);
  EXPECT_DOUBLE_EQ(obj.GetColumnVal(COL_SHORTTERM, 0), -17.0);
  EXPECT_DOUBLE_EQ(obj.GetColumnVal(COL_MOMENTARY, 0), -16.0);

  obj.GetColumnStr(COL_INTEGRATED, str, sizeof(str), 0);
  EXPECT_STREQ(str, "-20.0 LUFS");
  obj.GetColumnStr(COL_RANGE, str, sizeof(str), 0);
  EXPECT_STREQ(str, "4.5 LU");
  obj.GetColumnStr(COL_TRUEPEAK, str, sizeof(str), 0);
  EXPECT_STREQ(str, "-1.5 dBTP");

  EXPECT_TRUE(obj.GetDoTruePeak());
  EXPECT_TRUE(obj.GetDoHighPrecisionMode());
  EXPECT_TRUE(obj.GetDoDualMonoMode());

  std::vector<double> shortTerm, momentary;
  obj.GetAnalyzeData(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                     &shortTerm, &momentary);
  EXPECT_EQ(shortTerm, (std::vector<double>{-17.0, -18.0}));
  EXPECT_EQ(momentary, (std::vector<double>{-16.0, -15.0}));
}

TEST_F(ObjectTest, RestoreObjectRejectsMissingTarget) {
  g_relinkTrack = nullptr;
  g_relinkTake = nullptr;
  BR_LoudnessObject obj;
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -16.0"));

  EXPECT_FALSE(obj.RestoreObject(&ctx));
  EXPECT_FALSE(obj.IsTargetValid());
}

TEST_F(ObjectTest, SaveObjectWritesNothingWithoutValidTarget) {
  EXPECT_CALL(reaper, ValidatePtr(_, _)).WillRepeatedly(Return(false));
  g_relinkTrack = nullptr;
  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx;

  obj.SaveObject(&ctx);
  EXPECT_TRUE(ctx.output.empty());
}

TEST_F(ObjectTest, SaveObjectRoundTripsThroughRestoreObject) {
  BR_LoudnessObject source(kTrack);
  FakeStateCtx input(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -16.0",
                                      "-16.0 -15.0", "-17.0 -18.0"));
  ASSERT_TRUE(source.RestoreObject(&input));

  // Restore a fresh object from the lines written by SaveObject.
  FakeStateCtx saved;
  source.SaveObject(&saved);
  ASSERT_FALSE(saved.output.empty());
  EXPECT_EQ(saved.output.front(), "<BR_ANALYZED_LOUDNESS_OBJECT");
  EXPECT_EQ(saved.output.back(), ">");

  BR_LoudnessObject copy;
  FakeStateCtx replay(saved.output);
  EXPECT_TRUE(copy.RestoreObject(&replay));
  EXPECT_DOUBLE_EQ(copy.GetColumnVal(COL_INTEGRATED, 0),
                   source.GetColumnVal(COL_INTEGRATED, 0));
  EXPECT_DOUBLE_EQ(copy.GetColumnVal(COL_MOMENTARY, 0),
                   source.GetColumnVal(COL_MOMENTARY, 0));
}

TEST_F(ObjectTest, AudioBoundsFollowTheAccessor) {
  g_accessorStart = 2;
  g_accessorEnd = 10;
  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -16.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  EXPECT_DOUBLE_EQ(obj.GetAudioStart(), 2);
  EXPECT_DOUBLE_EQ(obj.GetAudioEnd(), 10);
  EXPECT_DOUBLE_EQ(obj.GetAudioLength(), 8);
}

TEST_F(ObjectTest, MaxMomentaryPositionAdvancesBy400ms) {
  g_accessorStart = 2;
  BR_LoudnessObject obj(kTrack);
  // The max momentary (-15.0) is the third sample, so it sits 2 * 0.4 s in.
  FakeStateCtx ctx(
      TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -15.0", "-20.0 -18.0 -15.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  EXPECT_NEAR(obj.GetMaxMomentaryPos(false), 0.8, 1e-9);
  EXPECT_NEAR(obj.GetMaxMomentaryPos(true), 2.8, 1e-9);
}

TEST_F(ObjectTest, MaxShortTermPositionAdvancesBy3s) {
  g_accessorStart = 2;
  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -15.0", "",
                                    "-20.0 -17.0 -19.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  EXPECT_NEAR(obj.GetMaxShorttermPos(false), 3.0, 1e-9);
  EXPECT_NEAR(obj.GetMaxShorttermPos(true), 5.0, 1e-9);
}

TEST_F(ObjectTest, TruePeakPositionIsOffsetOnlyWhenPresent) {
  g_accessorStart = 2;
  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 1.5 -17.0 -16.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  EXPECT_DOUBLE_EQ(obj.GetTruePeakPos(false), 1.5);
  EXPECT_DOUBLE_EQ(obj.GetTruePeakPos(true), 3.5);

  BR_LoudnessObject none(kTrack);
  FakeStateCtx noPeak(TrackObjectLines("-20.0 4.5 -1.5 -1 -17.0 -16.0"));
  ASSERT_TRUE(none.RestoreObject(&noPeak));
  EXPECT_EQ(none.GetTruePeakPos(true), -1);
}

TEST_F(ObjectTest, NormalizeIntegratedScalesTrackVolume) {
  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 0.5 -17.0 -16.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  g_trackVolume = 1.0;
  EXPECT_TRUE(obj.NormalizeIntegrated(-23));
  EXPECT_NEAR(g_trackVolume, std::pow(10.0, -3.0 / 20.0), 1e-6);
}

TEST_F(ObjectTest, NormalizeIntegratedWithoutAnalysisLeavesVolume) {
  BR_LoudnessObject obj(kTrack);

  g_trackVolume = 0.5;
  EXPECT_FALSE(obj.NormalizeIntegrated(-23));
  EXPECT_DOUBLE_EQ(g_trackVolume, 0.5);
}

TEST_F(ObjectTest, UnanalyzedRangeFormatsAsZeroLU) {
  BR_LoudnessObject obj(kTrack);
  char str[256];

  obj.GetColumnStr(COL_RANGE, str, sizeof(str), 0);
  EXPECT_STREQ(str, "0.0 LU");
}

TEST_F(ObjectTest, CreateGraphFailsWithoutValidTarget) {
  EXPECT_CALL(reaper, ValidatePtr(_, _)).WillRepeatedly(Return(false));
  g_relinkTrack = nullptr;
  BR_LoudnessObject obj(kTrack);
  BR_Envelope envelope;

  EXPECT_FALSE(obj.CreateGraph(envelope, -41, -14, false, false));
}

// ---------------------------------------------------------------------------
// Free functions
// ---------------------------------------------------------------------------

using FunctionTest = LoudnessTest;

TEST_F(FunctionTest, NFDoAnalyzeTakeLoudnessRejectsNullAndMidiTakes) {
  double integrated = -1, range = -1, truePeak = -1, truePeakPos = -1;
  double shortTerm = -1, momentary = -1, shortTermPos = -1, momentaryPos = -1;

  EXPECT_FALSE(NFDoAnalyzeTakeLoudness_IntegratedOnly(nullptr, &integrated));
  EXPECT_FALSE(NFDoAnalyzeTakeLoudness(nullptr, true, &integrated, &range,
                                       &truePeak, &truePeakPos, &shortTerm,
                                       &momentary));
  EXPECT_FALSE(NFDoAnalyzeTakeLoudness2(
      nullptr, true, &integrated, &range, &truePeak, &truePeakPos, &shortTerm,
      &momentary, &shortTermPos, &momentaryPos));

  g_isMidi = true;
  EXPECT_FALSE(NFDoAnalyzeTakeLoudness(kTake, true, &integrated, &range,
                                       &truePeak, &truePeakPos, &shortTerm,
                                       &momentary));
  EXPECT_FALSE(NFDoAnalyzeTakeLoudness2(
      kTake, true, &integrated, &range, &truePeak, &truePeakPos, &shortTerm,
      &momentary, &shortTermPos, &momentaryPos));

  // Nothing is written and no progress dialog is shown on failure.
  EXPECT_EQ(integrated, -1);
  EXPECT_EQ(range, -1);
  EXPECT_EQ(LocalizedDialogCount(1), 0);
}

TEST_F(FunctionTest, NFDoAnalyzeTakeLoudnessWithInvalidTargetSkipsAnalysis) {
  EXPECT_CALL(reaper, ValidatePtr(_, _)).WillRepeatedly(Return(false));
  g_relinkTake = nullptr;
  double integrated = -1;

  EXPECT_FALSE(NFDoAnalyzeTakeLoudness_IntegratedOnly(kTake, &integrated));
  EXPECT_EQ(integrated, -1);
  EXPECT_EQ(LocalizedDialogCount(1), 0);
}

TEST_F(FunctionTest, NormalizeLoudnessTogglesNormalizeDialog) {
  EXPECT_EQ(IsNormalizeLoudnessVisible(nullptr), 0);

  COMMAND_T open = {};
  open.user = 0;
  NormalizeLoudness(&open);
  EXPECT_EQ(IsNormalizeLoudnessVisible(nullptr), 1);
  EXPECT_EQ(LocalizedDialogCount(0), 1);

  NormalizeLoudness(&open);
  EXPECT_EQ(IsNormalizeLoudnessVisible(nullptr), 0);
}

TEST_F(FunctionTest, NormalizeLoudnessActionRunsProgressEvenWithoutSelection) {
  COMMAND_T normalizeItems = {};
  normalizeItems.user = 1;
  NormalizeLoudness(&normalizeItems);

  // The progress dialog is shown even when there is nothing to normalize.
  EXPECT_EQ(LocalizedDialogCount(1), 1);
}

TEST_F(FunctionTest, NormalizeAndShowProgressRunsOneModalDialog) {
  BR_NormalizeData data = {nullptr, -23, true, false};
  NormalizeAndShowProgress(&data);
  EXPECT_EQ(LocalizedDialogCount(1), 1);
  EXPECT_FALSE(data.normalized);
}

TEST_F(FunctionTest, NFAnalyzeItemsLoudnessAndShowProgressRunsOneModalDialog) {
  BR_NormalizeData data = {nullptr, -23, false, false};
  NFAnalyzeItemsLoudnessAndShowProgress(&data);
  EXPECT_EQ(LocalizedDialogCount(1), 1);
}

TEST_F(FunctionTest, LoudnessInitRegistersAndExitSavesPreferences) {
  EXPECT_CALL(reaper, plugin_register(StrEq("projectconfig"), _))
      .WillOnce(Return(1));
  EXPECT_EQ(LoudnessInitExit(true), 1);

  EXPECT_CALL(reaper, plugin_register(StrEq("-projectconfig"), _))
      .WillOnce(Return(1));
  EXPECT_EQ(LoudnessInitExit(false), 1);
  EXPECT_TRUE(g_profileValues.count("SWS/BR - LoudnessPref"));
}

TEST_F(FunctionTest, LoudnessUpdateWithoutWindowsIsSafe) {
  LoudnessUpdate(false);
  LoudnessUpdate(true);
  EXPECT_EQ(LocalizedDialogCount(0), 0);
}

TEST_F(FunctionTest, ToggleLoudnessPrefShowsAndHidesPreferenceDialog) {
  COMMAND_T ct = {};
  EXPECT_EQ(IsLoudnessPrefVisible(nullptr), 0);

  ToggleLoudnessPref(&ct);
  EXPECT_EQ(IsLoudnessPrefVisible(nullptr), 1);
  EXPECT_EQ(LocalizedDialogCount(0), 1);

  ToggleLoudnessPref(&ct);
  EXPECT_EQ(IsLoudnessPrefVisible(nullptr), 0);
}

// ---------------------------------------------------------------------------
// BR_LoudnessPref
// ---------------------------------------------------------------------------

using PrefTest = LoudnessTest;

TEST_F(PrefTest, DefaultsUseMinus23LufsReferenceAndGraphRange) {
  BR_LoudnessPref& pref = BR_LoudnessPref::Get();
  EXPECT_DOUBLE_EQ(pref.GetReferenceLU(), -23);
  EXPECT_DOUBLE_EQ(pref.GetGraphMin(), -41);
  EXPECT_DOUBLE_EQ(pref.GetGraphMax(), -14);
}

TEST_F(PrefTest, LuConversionsAreRelativeToReference) {
  BR_LoudnessPref& pref = BR_LoudnessPref::Get();
  EXPECT_DOUBLE_EQ(pref.LUtoLUFS(0), -23);
  EXPECT_DOUBLE_EQ(pref.LUFStoLU(-23), 0);
  EXPECT_DOUBLE_EQ(pref.LUtoLUFS(2), -21);
  EXPECT_DOUBLE_EQ(pref.LUFStoLU(-20), 3);
}

TEST_F(PrefTest, GlobalPrefRoundTripsThroughIni) {
  g_profileValues["SWS/BR - LoudnessPref"] = "-18 0 -50 -10";
  BR_LoudnessPref& pref = BR_LoudnessPref::Get();
  pref.LoadGlobalPref();

  EXPECT_DOUBLE_EQ(pref.GetReferenceLU(), -18);
  EXPECT_DOUBLE_EQ(pref.GetGraphMin(), -50);
  EXPECT_DOUBLE_EQ(pref.GetGraphMax(), -10);

  pref.SaveGlobalPref();
  EXPECT_EQ(g_profileValues["SWS/BR - LoudnessPref"],
            "-18.000000 0 -50.000000 -10.000000");

  // Restore defaults for other tests (the preference object is a singleton).
  g_profileValues.clear();
  pref.LoadGlobalPref();
}

TEST_F(PrefTest, ProjectPrefOverridesGlobalUntilCleaned) {
  // Global format LU_K (index 2) so the formatted string is deterministic.
  g_profileValues["SWS/BR - LoudnessPref"] = "-23 2 -41 -14";
  BR_LoudnessPref& pref = BR_LoudnessPref::Get();
  pref.LoadGlobalPref();

  FakeStateCtx ctx({"<BR_LOUDNESS", "LU -20", "GRAPH -45 -12", ">"});
  pref.LoadProjPref(&ctx);

  EXPECT_DOUBLE_EQ(pref.GetReferenceLU(), -20);
  EXPECT_DOUBLE_EQ(pref.GetGraphMin(), -45);
  EXPECT_DOUBLE_EQ(pref.GetGraphMax(), -12);
  EXPECT_EQ(std::string(pref.GetFormatedLUString().Get()), "LU K-20");

  FakeStateCtx saved;
  pref.SaveProjPref(&saved);
  EXPECT_EQ(saved.output,
            (std::vector<std::string>{"<BR_LOUDNESS", "LU -20.000000",
                                      "GRAPH -45.000000 -12.000000", ">"}));

  pref.CleanProjPref();
  EXPECT_DOUBLE_EQ(pref.GetReferenceLU(), -23);
  EXPECT_DOUBLE_EQ(pref.GetGraphMin(), -41);
}

TEST_F(PrefTest, SaveProjPrefWritesNothingWithoutOverrides) {
  BR_LoudnessPref::Get().CleanProjPref();
  FakeStateCtx ctx;
  BR_LoudnessPref::Get().SaveProjPref(&ctx);
  EXPECT_TRUE(ctx.output.empty());
}

TEST_F(PrefTest, PreferenceDialogVisibilityFollowsShowAndHide) {
  BR_LoudnessPref& pref = BR_LoudnessPref::Get();
  EXPECT_FALSE(pref.IsPreferenceDlgVisible());

  pref.UpdatePreferenceDlg();
  EXPECT_TRUE(g_sentCommands.empty());  // no dialog to update yet

  pref.ShowPreferenceDlg(true);
  EXPECT_TRUE(pref.IsPreferenceDlgVisible());
  EXPECT_EQ(LocalizedDialogCount(0), 1);

  pref.UpdatePreferenceDlg();
  EXPECT_EQ(g_sentCommands, (std::vector<WPARAM>{0xF001}));  // READ_PROJDATA

  pref.ShowPreferenceDlg(false);
  EXPECT_FALSE(pref.IsPreferenceDlgVisible());
}

// ---------------------------------------------------------------------------
// BR_AnalyzeLoudnessWnd / BR_AnalyzeLoudnessView / window-backed functions
// ---------------------------------------------------------------------------

// The analyze window is a process-wide singleton, so each test tears it down.
class WindowTest : public LoudnessTest {
 protected:
  void TearDown() override {
    LoudnessInitExit(false);
    LoudnessTest::TearDown();
  }
};

TEST_F(WindowTest, DockableOptionsRoundTripThroughSetAndGetProperty) {
  BR_AnalyzeLoudnessWnd wnd;

  EXPECT_TRUE(
      wnd.SetProperty(BR_AnalyzeLoudnessWnd::DO_HIGH_PRECISION_MODE, false));
  EXPECT_FALSE(wnd.GetProperty(BR_AnalyzeLoudnessWnd::DO_HIGH_PRECISION_MODE));
  EXPECT_TRUE(wnd.SetProperty(BR_AnalyzeLoudnessWnd::DO_DUAL_MONO_MODE, false));
  EXPECT_FALSE(wnd.GetProperty(BR_AnalyzeLoudnessWnd::DO_DUAL_MONO_MODE));
}

TEST_F(WindowTest, ReadOnlyPropertiesCannotBeSet) {
  BR_AnalyzeLoudnessWnd wnd;

  EXPECT_FALSE(wnd.SetProperty(BR_AnalyzeLoudnessWnd::TIME_SEL_OVER_MAX, true));
  EXPECT_FALSE(wnd.GetProperty(BR_AnalyzeLoudnessWnd::TIME_SEL_OVER_MAX));
  EXPECT_FALSE(wnd.SetProperty(BR_AnalyzeLoudnessWnd::USING_LU, true));
  EXPECT_FALSE(wnd.GetProperty(BR_AnalyzeLoudnessWnd::USING_LU));
}

TEST_F(WindowTest, PropertiesSaveAndLoadThroughIni) {
  BR_AnalyzeLoudnessWnd wnd;
  wnd.SetProperty(BR_AnalyzeLoudnessWnd::DO_HIGH_PRECISION_MODE, false);
  wnd.SaveProperties();
  EXPECT_EQ(g_profileValues["SWS/BR - AnalyzeLoudness"],
            "0 1 1 1 0 1 1 1 0 0 1");

  wnd.SetProperty(BR_AnalyzeLoudnessWnd::DO_HIGH_PRECISION_MODE, true);
  wnd.LoadProperties();
  EXPECT_FALSE(wnd.GetProperty(BR_AnalyzeLoudnessWnd::DO_HIGH_PRECISION_MODE));
}

TEST_F(WindowTest, UpdateAndDialogCallsAreNoOpsWithoutWindow) {
  BR_AnalyzeLoudnessWnd wnd;

  wnd.Update(true);
  wnd.Update(false);
  wnd.KillNormalizeDlg();
  wnd.ClearList();
  EXPECT_EQ(LocalizedDialogCount(0), 0);
  EXPECT_EQ(LocalizedDialogCount(1), 0);
}

TEST_F(WindowTest, ToggleHighPrecisionOptionFlipsEnabledState) {
  COMMAND_T ct = {};
  EXPECT_EQ(IsHighPrecisionOptionEnabled(nullptr), 0);

  ToggleHighPrecisionOption(&ct);
  EXPECT_EQ(IsHighPrecisionOptionEnabled(nullptr), 1);
  EXPECT_EQ(g_profileValues["SWS/BR - AnalyzeLoudness"].substr(0, 1), "0");

  ToggleHighPrecisionOption(&ct);
  EXPECT_EQ(IsHighPrecisionOptionEnabled(nullptr), 0);
}

TEST_F(WindowTest, ToggleDualMonoOptionFlipsEnabledState) {
  COMMAND_T ct = {};
  EXPECT_EQ(IsDualMonoOptionEnabled(nullptr), 0);

  ToggleDualMonoOption(&ct);
  EXPECT_EQ(IsDualMonoOptionEnabled(nullptr), 1);

  ToggleDualMonoOption(&ct);
  EXPECT_EQ(IsDualMonoOptionEnabled(nullptr), 0);
}

TEST_F(WindowTest, AnalyzeLoudnessActionCreatesAnalyzerDialog) {
  EXPECT_EQ(IsAnalyzeLoudnessVisible(nullptr), 0);

  COMMAND_T ct = {};
  AnalyzeLoudness(&ct);
  // The dialog proc isn't pumped in the harness, so the window is created but
  // not yet reported as visible.
  EXPECT_EQ(LocalizedDialogCount(0), 1);
}

TEST_F(WindowTest, GoToCommandsMoveEditCursorToAnalysisMaxima) {
  g_accessorStart = 2;
  // The GoTo commands consult the analyze window, so make sure it exists.
  IsHighPrecisionOptionEnabled(nullptr);

  BR_LoudnessObject obj(kTrack);
  FakeStateCtx ctx(TrackObjectLines("-20.0 4.5 -1.5 1.5 -17.0 -15.0",
                                    "-20.0 -18.0 -15.0", "-20.0 -17.0 -19.0"));
  ASSERT_TRUE(obj.RestoreObject(&ctx));

  // Project-time positions: audio start (2) plus the offset of each maximum.
  EXPECT_CALL(reaper, SetEditCurPos2(_, DoubleEq(2.8), true, false));
  obj.GoToMomentaryMax(false);

  EXPECT_CALL(reaper, SetEditCurPos2(_, DoubleEq(5.0), true, false));
  obj.GoToShortTermMax(false);

  EXPECT_CALL(reaper, SetEditCurPos2(_, DoubleEq(3.5), true, false));
  obj.GoToTruePeak();
}

}  // namespace
