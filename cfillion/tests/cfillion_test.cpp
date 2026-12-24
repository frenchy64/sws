// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "cfillion/cfillion.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"
#include "cfillion/preview.hpp"
#include "version.h"

#if !defined(__APPLE__) && !defined(_WIN32) && !defined(SWS_NOGDK)
#include <glib.h>
#endif

// Declared in cfillion.cpp, which owns the strings handed out by
// CF_GetClipboardBig
extern WDL_PtrList_DOD<WDL_FastString> g_script_strs;

using testing::_;
using testing::IsNull;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

namespace {

ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x1000);
MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x1001);
MediaTrack* const kOtherTrack = reinterpret_cast<MediaTrack*>(0x1002);
MediaTrack* const kMaster = reinterpret_cast<MediaTrack*>(0x1003);
MediaItem* const kItem = reinterpret_cast<MediaItem*>(0x1100);
MediaItem_Take* const kTake = reinterpret_cast<MediaItem_Take*>(0x1101);
HWND const kMainWnd = reinterpret_cast<HWND>(0x2000);
HWND const kArrangeWnd = reinterpret_cast<HWND>(0x2001);
HWND const kChainWnd = reinterpret_cast<HWND>(0x2002);
HWND const kListWnd = reinterpret_cast<HWND>(0x2003);
KbdSectionInfo* const kSection = reinterpret_cast<KbdSectionInfo*>(0x3000);

// Extended() requests for the PCM_source fields exercised below
class FakeSource : public PCM_source {
 public:
  explicit FakeSource(const char* type = "MIDI") : m_type{type} {}

  PCM_source* Duplicate() override { return this; }
  bool IsAvailable() override { return m_available; }
  void SetAvailable(bool available) override { m_available = available; }
  bool SetFileName(const char*) override { return false; }
  const char* GetType() override { return m_type.c_str(); }
  int GetNumChannels() override { return m_channels; }
  int GetBitsPerSample() override { return m_bitsPerSample; }
  double GetSampleRate() override { return m_sampleRate; }
  double GetLength() override { return 10.0; }
  PCM_source* GetSource() override { return m_sectionSource; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override { ++saveCount; }
  int LoadState(const char* type, ProjectStateContext*) override {
    loadedType = type;
    ++loadCount;
    return 0;
  }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}

  int Extended(int call, void* parm1, void* parm2, void* parm3) override {
    if (extendedHandler) return extendedHandler(call, parm1, parm2, parm3);
    return 0;
  }

  std::string m_type;
  int m_channels{2};
  int m_bitsPerSample{24};
  double m_sampleRate{48000.0};
  bool m_available{true};
  PCM_source* m_sectionSource{};
  int saveCount{};
  int loadCount{};
  std::string loadedType;
  std::function<int(int, void*, void*, void*)> extendedHandler;
};

// The custom colors live in the REAPER ini file. The ini functions are assigned
// directly, as BR_Loudness_test.cpp does, because they are not bound by
// ReaperApiMock.
int storedColors[16];

// Window lookups are also assigned directly, since BR_MouseUtil_test.cpp fakes
// them
HWND g_findWindowResult{};
std::function<void(const char*)> g_onFindWindowEx;

HWND FakeFindWindowEx(HWND, HWND, const char*, const char* title) {
  if (g_onFindWindowEx) g_onFindWindowEx(title);
  return g_findWindowResult;
}

HWND FakeGetDlgItem(HWND parent, int) {
  return parent == kChainWnd ? kListWnd : kArrangeWnd;
}

struct ShellExecuteCall {
  std::string action;
  std::string file;
  std::string args;
  bool hasArgs;
};
std::vector<ShellExecuteCall> g_shellCalls;
BOOL g_shellExecuteResult;

BOOL FakeShellExecute(HWND, const char* action, const char* file,
                      const char* args, const char*, int) {
  g_shellCalls.push_back({action, file, args ? args : "", args != nullptr});
  return g_shellExecuteResult;
}

BOOL FakeGetPrivateProfileStruct(const char*, const char*, void* buf, int size,
                                 const char*) {
  std::memcpy(buf, storedColors, size);
  return TRUE;
}

BOOL FakeWritePrivateProfileStruct(const char*, const char*, const void* buf,
                                   int size, const char*) {
  std::memcpy(storedColors, buf, size);
  return TRUE;
}

BOOL FakeWritePrivateProfileString(const char*, const char*, const char*,
                                   const char*) {
  return TRUE;
}

class CFillionTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);

    savedGetPrivateProfileStruct = GetPrivateProfileStruct;
    savedWritePrivateProfileStruct = WritePrivateProfileStruct;
    savedWritePrivateProfileString = WritePrivateProfileString;
    GetPrivateProfileStruct = &FakeGetPrivateProfileStruct;
    WritePrivateProfileStruct = &FakeWritePrivateProfileStruct;
    WritePrivateProfileString = &FakeWritePrivateProfileString;
    std::memset(storedColors, 0, sizeof(storedColors));
    savedGetDlgItem = GetDlgItem;
    savedFindWindowEx = FindWindowEx;
    savedShellExecute = ShellExecute;
    GetDlgItem = &FakeGetDlgItem;
    FindWindowEx = &FakeFindWindowEx;
    ShellExecute = &FakeShellExecute;
    g_shellCalls.clear();
    g_shellExecuteResult = FALSE;

    ON_CALL(reaper, plugin_register(_, _))
        .WillByDefault([this](const char* name, void* fn) {
          if (!std::strcmp(name, "timer"))
            timer = fn;
          else if (!std::strcmp(name, "-timer"))
            timer = nullptr;
          return 1;
        });
    ON_CALL(reaper, PlayPreviewEx(_, _, _)).WillByDefault(Return(1));
    ON_CALL(reaper, StopPreview(_)).WillByDefault(Return(1));
    ON_CALL(reaper, ValidatePtr(_, _)).WillByDefault(Return(true));
    ON_CALL(reaper, ValidatePtr2(_, _, _)).WillByDefault(Return(true));
    ON_CALL(reaper, GetMainHwnd()).WillByDefault(Return(kMainWnd));
    ON_CALL(reaper, GetMasterTrack(_)).WillByDefault(Return(kMaster));
    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          auto it = configVars.find(name);
          if (it == configVars.end()) return nullptr;
          if (size) *size = sizeof(int);
          return &it->second;
        });

    ON_CALL(reaper, GetSetMediaTrackInfo(_, _, _))
        .WillByDefault(
            [this](MediaTrack* track, const char* parm, void*) -> void* {
              if (!std::strcmp(parm, "P_NAME")) return trackName;
              if (!std::strcmp(parm, "I_WNDH")) return &windowHeight;
              return track == kTrack ? kProject : nullptr;
            });
    ON_CALL(reaper, GetSetMediaTrackInfo_String(_, _, _, _))
        .WillByDefault(
            [this](MediaTrack*, const char* parm, char* buf, bool set) {
              if (!std::strcmp(parm, "GUID")) {
                std::strcpy(buf, "{TRACK-GUID}");
              } else if (!std::strcmp(parm, "P_NAME") && set) {
                std::strcpy(trackName, buf);
              }
              return true;
            });
    ON_CALL(reaper, GetSetMediaItemTakeInfo_String(_, _, _, _))
        .WillByDefault(
            [this](MediaItem_Take*, const char* parm, char* buf, bool set) {
              if (!std::strcmp(parm, "GUID")) {
                std::strcpy(buf, "{TAKE-GUID}");
              } else if (!std::strcmp(parm, "P_NAME") && set) {
                std::strcpy(takeName, buf);
              }
              return true;
            });
    ON_CALL(reaper, GetTakeName(_)).WillByDefault(Return(takeName));
    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault([this](void* obj, const char* str) -> char* {
          if (str && *str != '\0') {
            chunks[obj] = str;
            return nullptr;
          }
          char* copy{static_cast<char*>(std::malloc(chunks[obj].size() + 1))};
          std::strcpy(copy, chunks[obj].c_str());
          return copy;
        });
    ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
      std::free(ptr);
    });
    ON_CALL(reaper, realloc_cmd_ptr(_, _, _))
        .WillByDefault([](char** ptr, int* size, int newSize) {
          if (*size <= newSize) {
            *ptr = static_cast<char*>(std::calloc(newSize + 1, 1));
            *size = newSize + 1;
          }
          return true;
        });
    ON_CALL(reaper, GetMediaItemTake_Item(_)).WillByDefault(Return(kItem));
    ON_CALL(reaper, GetTrackMediaItem(_, _)).WillByDefault(Return(kItem));
    ON_CALL(reaper, GetMediaItemTake(_, _)).WillByDefault(Return(kTake));
    ON_CALL(reaper, SectionFromUniqueID(_)).WillByDefault(Return(kSection));
    ON_CALL(reaper, GetMediaTrackInfo_Value(_, _))
        .WillByDefault([this](MediaTrack* track, const char* parm) {
          return TrackValue(track, parm);
        });

    // Track 1 is a visible, unbypassed track 20px below the top of the arrange
    // view
    trackValues[kTrack] = {{"IP_TRACKNUMBER", 1},
                           {"B_SHOWINTCP", 1},
                           {"I_WNDH", 50},
                           {"I_TCPY", 20}};
    trackValues[kMaster] = {{"IP_TRACKNUMBER", -1}};
    std::strcpy(trackName, "Track 1");
    std::strcpy(takeName, "Take 1");

    source = std::make_unique<FakeSource>();
  }

  void TearDown() override {
    source.reset();
    ReaperApiMock::Uninstall();
    GetPrivateProfileStruct = savedGetPrivateProfileStruct;
    WritePrivateProfileStruct = savedWritePrivateProfileStruct;
    WritePrivateProfileString = savedWritePrivateProfileString;
    GetDlgItem = savedGetDlgItem;
    FindWindowEx = savedFindWindowEx;
    ShellExecute = savedShellExecute;
    g_findWindowResult = nullptr;
    g_onFindWindowEx = nullptr;
  }

  double TrackValue(MediaTrack* track, const char* parm) {
    if (!std::strcmp(parm, "I_FXEN"))
      return trackValues[track].count(parm) ? trackValues[track][parm] : 1;
    return trackValues[track][parm];
  }

  // The preview timer deletes stopped previews and unregisters itself once none
  // remain
  void ReleaseStoppedPreviews() {
    for (int i{}; i < 100 && timer; ++i) reinterpret_cast<void (*)()>(timer)();
  }

  NiceMock<ReaperApiMock> reaper;
  std::unique_ptr<FakeSource> source;
  std::map<std::string, int> configVars;
  std::map<MediaTrack*, std::map<std::string, double>> trackValues;
  char trackName[128]{};
  char takeName[128]{};
  int windowHeight{50};
  std::map<void*, std::string> chunks;
  void* timer{};
  decltype(GetPrivateProfileStruct) savedGetPrivateProfileStruct{};
  decltype(WritePrivateProfileStruct) savedWritePrivateProfileStruct{};
  decltype(WritePrivateProfileString) savedWritePrivateProfileString{};
  decltype(GetDlgItem) savedGetDlgItem{};
  decltype(FindWindowEx) savedFindWindowEx{};
  decltype(ShellExecute) savedShellExecute{};
};

}  // namespace

#if !defined(__APPLE__) && !defined(_WIN32) && !defined(SWS_NOGDK)
// Stands in for GLib's normalizer, which is not linked into the test binary.
namespace {
GNormalizeMode g_lastNormalizeMode;
int g_freeCount;
bool g_failNormalize;
}  // namespace

extern "C" gchar* g_utf8_normalize(const gchar* str, gssize,
                                   GNormalizeMode mode) {
  g_lastNormalizeMode = mode;
  if (g_failNormalize) return nullptr;
  // generous allocation: the caller copies up to its whole output buffer
  gchar* copy{static_cast<gchar*>(std::calloc(64, 1))};
  std::strcpy(copy, str);
  return copy;
}

#undef g_free  // glib defines it as a macro; the fake needs the real symbol
extern "C" void g_free(gpointer p) {
  ++g_freeCount;
  std::free(p);
}
#endif

// Version

TEST_F(CFillionTest, GetSWSVersionWritesDottedVersion) {
  char buf[64]{};
  CF_GetSWSVersion(buf, sizeof(buf));

  int major, minor, patch, build;
  EXPECT_EQ(4, std::sscanf(buf, "%d.%d.%d.%d", &major, &minor, &patch, &build));
}

TEST_F(CFillionTest, GetSWSVersionTruncatesToBufferSize) {
  char buf[4]{};
  CF_GetSWSVersion(buf, sizeof(buf));

  EXPECT_EQ(3u, std::strlen(buf));
}

// Clipboard

TEST_F(CFillionTest, SetClipboardCopiesTextIntoClipboardMemory) {
  char memory[16]{};
  EXPECT_CALL(reaper, GlobalAlloc(_, 6))
      .WillOnce(Return(reinterpret_cast<HANDLE>(memory)));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault([](HANDLE h) {
    return static_cast<void*>(h);
  });
  HANDLE set{};
  EXPECT_CALL(reaper, OpenClipboard(kMainWnd)).WillOnce(Return(true));
  EXPECT_CALL(reaper, EmptyClipboard());
  EXPECT_CALL(reaper, SetClipboardData(_, _)).WillOnce([&set](UINT, HANDLE h) {
    set = h;
  });
  EXPECT_CALL(reaper, CloseClipboard());

  CF_SetClipboard("hello");

  EXPECT_EQ(reinterpret_cast<HANDLE>(memory), set);
  EXPECT_STREQ("hello", memory);
}

TEST_F(CFillionTest, GetClipboardCopiesClipboardText) {
  char memory[]{"clip"};
  ON_CALL(reaper, GetClipboardData(_))
      .WillByDefault(Return(reinterpret_cast<HANDLE>(memory)));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault([](HANDLE h) {
    return static_cast<void*>(h);
  });

  char buf[32]{"unchanged"};
  CF_GetClipboard(buf, sizeof(buf));

  EXPECT_STREQ("clip", buf);
}

TEST_F(CFillionTest, GetClipboardLeavesBufferUntouchedWhenEmpty) {
  ON_CALL(reaper, GetClipboardData(_)).WillByDefault(Return(nullptr));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault(Return(nullptr));

  char buf[32]{"unchanged"};
  CF_GetClipboard(buf, sizeof(buf));

  EXPECT_STREQ("unchanged", buf);
}

TEST_F(CFillionTest, GetClipboardBigRejectsUnregisteredString) {
  char memory[]{"big"};
  ON_CALL(reaper, GetClipboardData(_))
      .WillByDefault(Return(reinterpret_cast<HANDLE>(memory)));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault([](HANDLE h) {
    return static_cast<void*>(h);
  });

  WDL_FastString output;
  EXPECT_EQ(nullptr, CF_GetClipboardBig(&output));
}

TEST_F(CFillionTest, GetClipboardBigReadsIntoRegisteredString) {
  char memory[]{"big text"};
  ON_CALL(reaper, GetClipboardData(_))
      .WillByDefault(Return(reinterpret_cast<HANDLE>(memory)));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault([](HANDLE h) {
    return static_cast<void*>(h);
  });

  WDL_FastString* output{new WDL_FastString};
  g_script_strs.Add(output);
  const char* text = CF_GetClipboardBig(output);
  EXPECT_STREQ("big text", text);
  g_script_strs.Delete(g_script_strs.Find(output), true);
}

TEST_F(CFillionTest, GetClipboardBigFailsWhenClipboardIsEmpty) {
  ON_CALL(reaper, GetClipboardData(_)).WillByDefault(Return(nullptr));
  ON_CALL(reaper, GlobalLock(_)).WillByDefault(Return(nullptr));

  WDL_FastString* output{new WDL_FastString};
  g_script_strs.Add(output);
  EXPECT_EQ(nullptr, CF_GetClipboardBig(output));
  g_script_strs.Delete(g_script_strs.Find(output), true);
}

// Shell

TEST_F(CFillionTest, ShellExecuteOpensFileWithDefaultHandler) {
  g_shellExecuteResult = TRUE;

  EXPECT_TRUE(CF_ShellExecute("file.txt"));
  ASSERT_EQ(1u, g_shellCalls.size());
  EXPECT_EQ("open", g_shellCalls[0].action);
  EXPECT_EQ("file.txt", g_shellCalls[0].file);
  EXPECT_FALSE(g_shellCalls[0].hasArgs);
}

TEST_F(CFillionTest, ShellExecuteForwardsArgumentsAndFailure) {
  g_shellExecuteResult = FALSE;

  EXPECT_FALSE(CF_ShellExecute("app", "-v"));
  ASSERT_EQ(1u, g_shellCalls.size());
  EXPECT_EQ("app", g_shellCalls[0].file);
  EXPECT_EQ("-v", g_shellCalls[0].args);
}

TEST_F(CFillionTest, LocateInExplorerSelectsQuotedFile) {
  g_shellExecuteResult = TRUE;

  EXPECT_TRUE(CF_LocateInExplorer("my file.txt"));
  ASSERT_EQ(1u, g_shellCalls.size());
  EXPECT_EQ("explorer.exe", g_shellCalls[0].file);
  EXPECT_EQ("/select,\"my file.txt\"", g_shellCalls[0].args);
}

// Custom colors

TEST_F(CFillionTest, GetCustomColorReturnsZeroOutOfRange) {
  storedColors[0] = 0x00FFFFFF;

  EXPECT_EQ(0, CF_GetCustomColor(-1));
  EXPECT_EQ(0, CF_GetCustomColor(16));
}

TEST_F(CFillionTest, GetCustomColorReadsStoredColor) {
  storedColors[3] = 0x00ABCDEF;

  EXPECT_EQ(0x00ABCDEF, CF_GetCustomColor(3));
}

TEST_F(CFillionTest, SetCustomColorWritesColorToIni) {
  CF_SetCustomColor(5, 0x123456);

  EXPECT_EQ(0x123456, storedColors[5]);
}

TEST_F(CFillionTest, SetCustomColorIgnoresOutOfRangeIndex) {
  CF_SetCustomColor(-1, 0x123456);
  CF_SetCustomColor(16, 0x123456);

  for (int color : storedColors) EXPECT_EQ(0, color);
}

// Media sources

TEST_F(CFillionTest, MediaSourceBitDepthIsZeroForNullSource) {
  EXPECT_EQ(0, CF_GetMediaSourceBitDepth(nullptr));
}

TEST_F(CFillionTest, MediaSourceBitDepthReportsSourceBitsPerSample) {
  EXPECT_EQ(24, CF_GetMediaSourceBitDepth(source.get()));
}

TEST_F(CFillionTest, MediaSourceBitRateIsZeroForNullSource) {
  EXPECT_DOUBLE_EQ(0.0, CF_GetMediaSourceBitRate(nullptr));
}

TEST_F(CFillionTest, MediaSourceBitRateUsesReportedRateWhenAvailable) {
  source->extendedHandler = [](int, void* brate, void*, void*) {
    *static_cast<double*>(brate) = 320000.0;
    return 1;
  };

  EXPECT_DOUBLE_EQ(320000.0, CF_GetMediaSourceBitRate(source.get()));
}

TEST_F(CFillionTest, MediaSourceBitRateIsConstantForWave) {
  source = std::make_unique<FakeSource>("WAVE");

  EXPECT_DOUBLE_EQ(48000.0 * 24 * 2, CF_GetMediaSourceBitRate(source.get()));
}

TEST_F(CFillionTest, MediaSourceBitRateIsZeroForNonWaveWithoutReportedRate) {
  EXPECT_DOUBLE_EQ(0.0, CF_GetMediaSourceBitRate(source.get()));
}

TEST_F(CFillionTest, MediaSourceOnlineIsFalseForNullSource) {
  EXPECT_FALSE(CF_GetMediaSourceOnline(nullptr));
}

TEST_F(CFillionTest, SetMediaSourceOnlineUpdatesAvailability) {
  CF_SetMediaSourceOnline(source.get(), false);
  EXPECT_FALSE(CF_GetMediaSourceOnline(source.get()));

  CF_SetMediaSourceOnline(source.get(), true);
  EXPECT_TRUE(CF_GetMediaSourceOnline(source.get()));
}

TEST_F(CFillionTest, SetMediaSourceOnlineIgnoresNullSource) {
  CF_SetMediaSourceOnline(nullptr, true);
}

TEST_F(CFillionTest, MediaSourceMetadataFailsForNullSource) {
  char buf[16];
  EXPECT_FALSE(CF_GetMediaSourceMetadata(nullptr, "TITLE", buf, sizeof(buf)));
}

TEST_F(CFillionTest, MediaSourceMetadataReportsExtendedResult) {
  source->extendedHandler = [](int, void* name, void* buf, void* size) {
    EXPECT_STREQ("TITLE", static_cast<const char*>(name));
    EXPECT_EQ(16, static_cast<int>(reinterpret_cast<intptr_t>(size)));
    std::strcpy(static_cast<char*>(buf), "song");
    return 1;
  };

  char buf[16]{};
  EXPECT_TRUE(
      CF_GetMediaSourceMetadata(source.get(), "TITLE", buf, sizeof(buf)));
  EXPECT_STREQ("song", buf);
}

TEST_F(CFillionTest, MediaSourceRPPFailsForNullSource) {
  char buf[64];
  EXPECT_FALSE(CF_GetMediaSourceRPP(nullptr, buf, sizeof(buf)));
}

TEST_F(CFillionTest, MediaSourceRPPFailsWithoutAssociatedProject) {
  char buf[64];
  EXPECT_FALSE(CF_GetMediaSourceRPP(source.get(), buf, sizeof(buf)));
}

TEST_F(CFillionTest, MediaSourceRPPCopiesAssociatedProjectPath) {
  static char rpp[]{"/tmp/project.rpp"};
  source->extendedHandler = [](int, void* out, void*, void*) {
    *static_cast<char**>(out) = rpp;
    return 1;
  };

  char buf[64];
  EXPECT_TRUE(CF_GetMediaSourceRPP(source.get(), buf, sizeof(buf)));
  EXPECT_STREQ("/tmp/project.rpp", buf);
}

TEST_F(CFillionTest, EnumMediaSourceCuesReturnsZeroForNullSource) {
  double time, endTime;
  bool isRegion, isChapter;
  char name[32];
  EXPECT_EQ(0, CF_EnumMediaSourceCues(nullptr, 0, &time, &endTime, &isRegion,
                                      name, sizeof(name), &isChapter));
}

TEST_F(CFillionTest, EnumMediaSourceCuesReportsCueFields) {
  static char cueName[]{"verse"};
  source->extendedHandler = [](int, void*, void* cueOut, void*) {
    auto* cue = static_cast<REAPER_cue*>(cueOut);
    cue->m_time = 1.5;
    cue->m_endtime = 2.5;
    cue->m_isregion = true;
    cue->m_name = cueName;
    cue->m_flags = 4;
    return 1;
  };

  double time{}, endTime{};
  bool isRegion{}, isChapter{};
  char name[32]{};
  const int next =
      CF_EnumMediaSourceCues(source.get(), 2, &time, &endTime, &isRegion, name,
                             sizeof(name), &isChapter);

  EXPECT_EQ(3, next);
  EXPECT_DOUBLE_EQ(1.5, time);
  EXPECT_DOUBLE_EQ(2.5, endTime);
  EXPECT_TRUE(isRegion);
  EXPECT_TRUE(isChapter);
  EXPECT_STREQ("verse", name);
}

TEST_F(CFillionTest, EnumMediaSourceCuesReturnsZeroWhenNoMoreCues) {
  double time{};
  EXPECT_EQ(0, CF_EnumMediaSourceCues(source.get(), 0, &time, nullptr, nullptr,
                                      nullptr, 0, nullptr));
}

TEST_F(CFillionTest, ExportMediaSourceFailsForNullSource) {
  EXPECT_FALSE(CF_ExportMediaSource(nullptr, "/tmp/out.wav"));
}

TEST_F(CFillionTest, ExportMediaSourceReportsExtendedResult) {
  source->extendedHandler = [](int, void* file, void*, void*) {
    EXPECT_STREQ("/tmp/out.wav", static_cast<const char*>(file));
    return 1;
  };

  EXPECT_TRUE(CF_ExportMediaSource(source.get(), "/tmp/out.wav"));
}

TEST_F(CFillionTest, SetSectionInfoRejectsNullSection) {
  EXPECT_FALSE(CF_PCM_Source_SetSectionInfo(nullptr, source.get(), 0.0, 1.0,
                                            false, nullptr));
}

TEST_F(CFillionTest, SetSectionInfoRejectsSectionThatIsItsOwnSource) {
  auto section = std::make_unique<FakeSource>("SECTION");
  EXPECT_FALSE(CF_PCM_Source_SetSectionInfo(section.get(), section.get(), 0.0,
                                            1.0, false, nullptr));
}

TEST_F(CFillionTest, SetSectionInfoRejectsNonSectionSource) {
  EXPECT_FALSE(CF_PCM_Source_SetSectionInfo(source.get(), nullptr, 0.0, 1.0,
                                            false, nullptr));
}

TEST_F(CFillionTest, SetSectionInfoLoadsSourceIntoSection) {
  auto section = std::make_unique<FakeSource>("SECTION");
  const double fade = 0.25;

  EXPECT_TRUE(CF_PCM_Source_SetSectionInfo(section.get(), source.get(), 1.0,
                                           2.0, true, &fade));

  EXPECT_EQ(1, section->loadCount);
  EXPECT_EQ("<SOURCE SECTION", section->loadedType);
  EXPECT_EQ(1, source->saveCount);
}

TEST_F(CFillionTest, SetSectionInfoUsesSectionSourceWhenNoneGiven) {
  auto section = std::make_unique<FakeSource>("SECTION");
  section->m_sectionSource = source.get();

  EXPECT_TRUE(CF_PCM_Source_SetSectionInfo(section.get(), nullptr, 0.0, 0.0,
                                           false, nullptr));
  EXPECT_EQ(1, source->saveCount);
}

TEST_F(CFillionTest, SetSectionInfoFailsWithoutAnySource) {
  auto section = std::make_unique<FakeSource>("SECTION");

  EXPECT_FALSE(CF_PCM_Source_SetSectionInfo(section.get(), nullptr, 0.0, 0.0,
                                            false, nullptr));
  EXPECT_EQ(0, section->loadCount);
}

// FX chains

TEST_F(CFillionTest, EnumSelectedFXReturnsMinusOneForNullChain) {
  EXPECT_EQ(-1, CF_EnumSelectedFX(nullptr));
}

TEST_F(CFillionTest, EnumSelectedFXQueriesSelectedListItems) {
  EXPECT_CALL(reaper, ListView_GetNextItem(kListWnd, -1, LVNI_SELECTED))
      .WillOnce(Return(4));

  EXPECT_EQ(4, CF_EnumSelectedFX(kChainWnd));
}

TEST_F(CFillionTest, EnumSelectedFXStartsSearchAtIndex) {
  EXPECT_CALL(reaper, ListView_GetNextItem(kListWnd, 2, LVNI_SELECTED))
      .WillOnce(Return(5));

  EXPECT_EQ(5, CF_EnumSelectedFX(kChainWnd, 2));
}

TEST_F(CFillionTest, GetTrackFXChainReturnsNullForNullTrack) {
  EXPECT_EQ(nullptr, CF_GetTrackFXChain(nullptr));
  EXPECT_EQ(nullptr, CF_GetTrackFXChainEx(nullptr, nullptr, true));
}

TEST_F(CFillionTest, GetTrackFXChainFindsMasterTrackWindow) {
  std::string title;
  g_onFindWindowEx = [&title](const char* t) { title = t; };
  g_findWindowResult = kChainWnd;

  EXPECT_EQ(kChainWnd, CF_GetTrackFXChain(kMaster));
  EXPECT_EQ("FX: Master Track", title);
}

TEST_F(CFillionTest, GetTrackFXChainTitlesBypassedMonitoringChain) {
  trackValues[kMaster]["I_FXEN"] = 0;
  std::string title;
  g_onFindWindowEx = [&title](const char* t) { title = t; };
  g_findWindowResult = kChainWnd;

  EXPECT_EQ(kChainWnd, CF_GetTrackFXChainEx(nullptr, kMaster, true));
  EXPECT_EQ("FX: Monitoring [BYPASSED]", title);
}

TEST_F(CFillionTest, GetTrackFXChainTemporarilyRenamesTrackToGUID) {
  // The chain window is identified by the track's GUID, which is used as its
  // name for the duration of the lookup and restored afterwards
  std::string title, nameDuringLookup;
  g_onFindWindowEx = [this, &title, &nameDuringLookup](const char* t) {
    if (title.empty()) {
      title = t;
      nameDuringLookup = trackName;
    }
  };

  EXPECT_EQ(nullptr, CF_GetTrackFXChain(kTrack));
  EXPECT_NE(std::string::npos, title.find("{TRACK-GUID}"));
  EXPECT_EQ("{TRACK-GUID}", nameDuringLookup);
  EXPECT_STREQ("Track 1", trackName);
}

TEST_F(CFillionTest, GetTakeFXChainReturnsNullForNullTake) {
  EXPECT_EQ(nullptr, CF_GetTakeFXChain(nullptr));
}

TEST_F(CFillionTest, GetTakeFXChainRestoresTakeName) {
  std::string title, nameDuringLookup;
  g_onFindWindowEx = [this, &title, &nameDuringLookup](const char* t) {
    if (title.empty()) {
      title = t;
      nameDuringLookup = takeName;
    }
  };

  EXPECT_EQ(nullptr, CF_GetTakeFXChain(kTake));
  EXPECT_NE(std::string::npos, title.find("{TAKE-GUID}"));
  EXPECT_EQ("{TAKE-GUID}", nameDuringLookup);
  EXPECT_STREQ("Take 1", takeName);
}

TEST_F(CFillionTest, GetFocusedFXChainIsNullWithoutFocus) {
  ON_CALL(reaper, GetFocusedFX(_, _, _)).WillByDefault(Return(0));

  EXPECT_EQ(nullptr, CF_GetFocusedFXChain());
}

TEST_F(CFillionTest, GetFocusedFXChainUsesFocusedMasterTrack) {
  EXPECT_CALL(reaper, GetFocusedFX(_, _, _))
      .WillOnce([](int* track, int* item, int* fx) {
        *track = 0;
        *item = -1;
        *fx = -1;
        return 1;
      });
  std::string title;
  g_onFindWindowEx = [&title](const char* t) { title = t; };
  g_findWindowResult = kChainWnd;

  EXPECT_EQ(kChainWnd, CF_GetFocusedFXChain());
  EXPECT_EQ("FX: Master Track", title);
}

TEST_F(CFillionTest, GetFocusedFXChainUsesFocusedTrack) {
  EXPECT_CALL(reaper, GetFocusedFX(_, _, _))
      .WillOnce([](int* track, int* item, int* fx) {
        *track = 2;
        *item = -1;
        *fx = -1;
        return 1;
      });
  EXPECT_CALL(reaper, GetTrack(nullptr, 1)).WillOnce(Return(kOtherTrack));
  trackValues[kOtherTrack] = {{"IP_TRACKNUMBER", 2}};

  EXPECT_EQ(nullptr, CF_GetFocusedFXChain());
}

TEST_F(CFillionTest, GetFocusedFXChainUsesFocusedTakeFX) {
  EXPECT_CALL(reaper, GetFocusedFX(_, _, _))
      .WillOnce([](int* track, int* item, int* fx) {
        *track = 1;
        *item = 0;
        *fx = (2 << 16) | 0;
        return 2;
      });
  EXPECT_CALL(reaper, GetTrack(nullptr, 0)).WillOnce(Return(kTrack));
  EXPECT_CALL(reaper, GetTrackMediaItem(kTrack, 0)).WillOnce(Return(kItem));
  EXPECT_CALL(reaper, GetMediaItemTake(kItem, 2)).WillOnce(Return(kTake));

  EXPECT_EQ(nullptr, CF_GetFocusedFXChain());
}

TEST_F(CFillionTest, GetFocusedFXChainIsNullForUnknownFocusType) {
  ON_CALL(reaper, GetFocusedFX(_, _, _)).WillByDefault(Return(3));

  EXPECT_EQ(nullptr, CF_GetFocusedFXChain());
}

TEST_F(CFillionTest, SelectTrackFXRejectsNullTrackAndOutOfRangeIndex) {
  ON_CALL(reaper, TrackFX_GetCount(_)).WillByDefault(Return(2));

  EXPECT_FALSE(CF_SelectTrackFX(nullptr, 0));
  EXPECT_FALSE(CF_SelectTrackFX(kTrack, -1));
  EXPECT_FALSE(CF_SelectTrackFX(kTrack, 2));
}

TEST_F(CFillionTest, SelectTrackFXShowsEffectInOpenChain) {
  ON_CALL(reaper, TrackFX_GetCount(_)).WillByDefault(Return(2));
  ON_CALL(reaper, TrackFX_GetChainVisible(_)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, TrackFX_Show(kTrack, 1, 1));

  EXPECT_TRUE(CF_SelectTrackFX(kTrack, 1));
}

TEST_F(CFillionTest, SelectTrackFXPatchesChunkWhenChainIsClosed) {
  ON_CALL(reaper, TrackFX_GetCount(_)).WillByDefault(Return(2));
  ON_CALL(reaper, TrackFX_GetChainVisible(_)).WillByDefault(Return(-1));
  chunks[kTrack] = "<TRACK\n<FXCHAIN\nLASTSEL 0\n>\n>\n";

  EXPECT_TRUE(CF_SelectTrackFX(kTrack, 1));
  EXPECT_NE(std::string::npos, chunks[kTrack].find("LASTSEL 1"));
}

TEST_F(CFillionTest, SelectTakeFXRejectsInvalidArguments) {
  ON_CALL(reaper, TakeFX_GetCount(_)).WillByDefault(Return(2));

  EXPECT_FALSE(CF_SelectTakeFX(nullptr, 0));
  EXPECT_FALSE(CF_SelectTakeFX(kTake, -1));
  EXPECT_FALSE(CF_SelectTakeFX(kTake, 2));
}

TEST_F(CFillionTest, SelectTakeFXShowsEffectInOpenChain) {
  ON_CALL(reaper, TakeFX_GetCount(_)).WillByDefault(Return(2));
  ON_CALL(reaper, TakeFX_GetChainVisible(_)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, TakeFX_Show(kTake, 1, 1));

  EXPECT_TRUE(CF_SelectTakeFX(kTake, 1));
}

TEST_F(CFillionTest, SelectTakeFXPatchesItemChunkWhenChainIsClosed) {
  ON_CALL(reaper, TakeFX_GetCount(_)).WillByDefault(Return(2));
  ON_CALL(reaper, TakeFX_GetChainVisible(_)).WillByDefault(Return(-1));
  ON_CALL(reaper, CountTakes(_)).WillByDefault(Return(1));
  ON_CALL(reaper, GetTake(_, _)).WillByDefault(Return(kTake));
  chunks[kItem] = "<ITEM\nPOSITION 0\nNAME t\n<TAKEFX\nLASTSEL 0\n>\n>\n";

  EXPECT_TRUE(CF_SelectTakeFX(kTake, 1));
  EXPECT_NE(std::string::npos, chunks[kItem].find("LASTSEL 1"));
}

TEST_F(CFillionTest, SelectTakeFXFailsWhenTakeIsNotInItem) {
  ON_CALL(reaper, TakeFX_GetCount(_)).WillByDefault(Return(2));
  ON_CALL(reaper, TakeFX_GetChainVisible(_)).WillByDefault(Return(-1));
  ON_CALL(reaper, CountTakes(_)).WillByDefault(Return(0));

  EXPECT_FALSE(CF_SelectTakeFX(kTake, 1));
}

// Keyboard and actions

TEST_F(CFillionTest, SendActionShortcutIgnoresInvalidWindow) {
  ON_CALL(reaper, IsWindow(_)).WillByDefault(Return(false));
  EXPECT_CALL(reaper, kbd_translateAccelerator(_, _, _)).Times(0);

  EXPECT_FALSE(CF_SendActionShortcut(kMainWnd, 0, 'A', nullptr));
}

TEST_F(CFillionTest, SendActionShortcutTranslatesModifiedKey) {
  ON_CALL(reaper, IsWindow(_)).WillByDefault(Return(true));
  EXPECT_CALL(reaper, SectionFromUniqueID(7)).WillOnce(Return(kSection));
  MSG sent{};
  EXPECT_CALL(reaper, kbd_translateAccelerator(kMainWnd, _, kSection))
      .WillOnce([&sent](HWND, MSG* msg, KbdSectionInfo*) {
        sent = *msg;
        return 1;
      });
  const int mods{4 | 8};  // Ctrl + Shift

  EXPECT_EQ(1, CF_SendActionShortcut(kMainWnd, 7, 'A', &mods));

  EXPECT_EQ(WM_KEYDOWN, sent.message);
  EXPECT_EQ(static_cast<WPARAM>('A'), sent.wParam);
  EXPECT_TRUE(sent.lParam & FCONTROL);
  EXPECT_TRUE(sent.lParam & FSHIFT);
  EXPECT_FALSE(sent.lParam & FALT);
}

TEST_F(CFillionTest, SendActionShortcutReadsHeldModifiersWithoutOverride) {
  ON_CALL(reaper, IsWindow(_)).WillByDefault(Return(true));
  ON_CALL(reaper, GetAsyncKeyState(_)).WillByDefault([](int key) -> WORD {
    return key == VK_CONTROL ? 0x8000 : 0;
  });
  MSG sent{};
  EXPECT_CALL(reaper, kbd_translateAccelerator(_, _, _))
      .WillOnce([&sent](HWND, MSG* msg, KbdSectionInfo*) {
        sent = *msg;
        return 0;
      });

  EXPECT_EQ(0, CF_SendActionShortcut(kMainWnd, 0, 'B', nullptr));

  EXPECT_TRUE(sent.lParam & FCONTROL);
  EXPECT_FALSE(sent.lParam & FSHIFT);
}

TEST_F(CFillionTest, EnumerateActionsReturnsCommandAndName) {
  EXPECT_CALL(reaper, kbd_enumerateActions(kSection, 2, _))
      .WillOnce([](KbdSectionInfo*, int, const char** name) {
        *name = "Action name";
        return 1234;
      });

  char buf[64];
  EXPECT_EQ(1234, CF_EnumerateActions(0, 2, buf, sizeof(buf)));
  EXPECT_STREQ("Action name", buf);
}

TEST_F(CFillionTest, EnumerateActionsTruncatesNameToBuffer) {
  ON_CALL(reaper, kbd_enumerateActions(_, _, _))
      .WillByDefault([](KbdSectionInfo*, int, const char** name) {
        *name = "Action name";
        return 1;
      });

  char buf[4];
  CF_EnumerateActions(0, 0, buf, sizeof(buf));
  EXPECT_STREQ("Act", buf);
}

TEST_F(CFillionTest, GetCommandTextReturnsActionText) {
  EXPECT_CALL(reaper, kbd_getTextFromCmd(42, kSection))
      .WillOnce(Return("Shortcut text"));

  EXPECT_STREQ("Shortcut text", CF_GetCommandText(0, 42));
}

// Scrolling

TEST_F(CFillionTest, GetScrollInfoPassesThroughForHorizontalBar) {
  SCROLLINFO si{};
  si.fMask = SIF_ALL;
  EXPECT_CALL(reaper, CoolSB_GetScrollInfo(kArrangeWnd, SB_HORZ, &si))
      .WillOnce(Return(TRUE));

  EXPECT_TRUE(CF_GetScrollInfo(kArrangeWnd, SB_HORZ, &si));
  EXPECT_EQ(static_cast<UINT>(SIF_ALL), si.fMask);
}

TEST_F(CFillionTest,
       GetScrollInfoDerivesVerticalPositionFromFirstVisibleTrack) {
  // GetArrangeWnd caches the handle it finds first, possibly in another suite
  const HWND arrange{GetArrangeWnd()};
  ON_CALL(reaper, GetNumTracks()).WillByDefault(Return(1));
  ON_CALL(reaper, CSurf_TrackFromID(0, false)).WillByDefault(Return(kTrack));
  SCROLLINFO si{};
  si.fMask = SIF_ALL;
  EXPECT_CALL(reaper, CoolSB_GetScrollInfo(arrange, SB_VERT, &si))
      .WillOnce([](HWND, int, LPSCROLLINFO info) {
        // SIF_POS is masked out so that the stale position is not read
        EXPECT_EQ(0u, info->fMask & SIF_POS);
        return TRUE;
      });

  EXPECT_TRUE(CF_GetScrollInfo(arrange, SB_VERT, &si));
  EXPECT_EQ(-20, si.nPos);  // -I_TCPY, with no track spacer
  EXPECT_NE(0u, si.fMask & SIF_POS);
}

TEST_F(CFillionTest, GetScrollInfoKeepsPositionWithoutVisibleTrack) {
  const HWND arrange{GetArrangeWnd()};
  trackValues[kTrack]["B_SHOWINTCP"] = 0;
  ON_CALL(reaper, GetNumTracks()).WillByDefault(Return(1));
  ON_CALL(reaper, CSurf_TrackFromID(0, false)).WillByDefault(Return(kTrack));
  SCROLLINFO si{};
  si.fMask = SIF_ALL;
  si.nPos = 77;
  EXPECT_CALL(reaper, CoolSB_GetScrollInfo(arrange, SB_VERT, &si))
      .WillOnce(Return(TRUE));

  CF_GetScrollInfo(arrange, SB_VERT, &si);
  EXPECT_EQ(77, si.nPos);
}

TEST_F(CFillionTest, GetScrollInfoIgnoresVerticalBarOfOtherWindows) {
  SCROLLINFO si{};
  si.fMask = SIF_ALL;
  EXPECT_CALL(reaper, CoolSB_GetScrollInfo(kMainWnd, SB_VERT, &si))
      .WillOnce(Return(TRUE));

  CF_GetScrollInfo(kMainWnd, SB_VERT, &si);
  EXPECT_EQ(static_cast<UINT>(SIF_ALL), si.fMask);
}

TEST_F(CFillionTest, SetTcpScrollPositionsGivenTrack) {
  const HWND arrange{GetArrangeWnd()};
  ON_CALL(reaper, CSurf_TrackToID(kTrack, false)).WillByDefault(Return(3));
  ON_CALL(reaper, CSurf_TrackFromID(0, false)).WillByDefault(Return(kTrack));
  int position{};
  EXPECT_CALL(reaper, CoolSB_SetScrollInfo(arrange, SB_VERT, _, _))
      .WillOnce([&position](HWND, int, LPSCROLLINFO si, BOOL) {
        position = si->nPos;
        return 0;
      });
  EXPECT_CALL(reaper, SendMessage(arrange, WM_VSCROLL, _, 0));

  CF_SetTcpScroll(kTrack, 10);

  EXPECT_EQ(10 + 50,
            position);  // extra pixels plus the height of the one track above
}

TEST_F(CFillionTest, SetTcpScrollPositionsInPixelsWithoutTrack) {
  const HWND arrange{GetArrangeWnd()};
  int position{};
  EXPECT_CALL(reaper, CoolSB_SetScrollInfo(arrange, SB_VERT, _, _))
      .WillOnce([&position](HWND, int, LPSCROLLINFO si, BOOL) {
        position = si->nPos;
        return 0;
      });
  EXPECT_CALL(reaper, SendMessage(arrange, WM_VSCROLL, _, 0));

  CF_SetTcpScroll(nullptr, 10);

  EXPECT_EQ(10, position);
}

// Normalization

#if !defined(__APPLE__) && !defined(_WIN32) && !defined(SWS_NOGDK)
TEST_F(CFillionTest, NormalizeUTF8MapsModeToNormalizationForm) {
  const struct {
    unsigned int mode;
    GNormalizeMode form;
  } cases[]{
      {0, G_NORMALIZE_NFD},  {1, G_NORMALIZE_NFC}, {2, G_NORMALIZE_NFKD},
      {3, G_NORMALIZE_NFKC}, {5, G_NORMALIZE_NFC},  // only the low two bits
                                                    // select the form
  };

  for (const auto& c : cases) {
    char buf[16]{};
    CF_NormalizeUTF8("text", c.mode, buf, sizeof(buf));
    EXPECT_EQ(c.form, g_lastNormalizeMode) << "mode " << c.mode;
  }
}

TEST_F(CFillionTest, NormalizeUTF8CopiesNormalizedText) {
  g_freeCount = 0;
  g_failNormalize = false;

  char buf[16]{};
  CF_NormalizeUTF8("abc", 1, buf, sizeof(buf));

  EXPECT_STREQ("abc", buf);
  EXPECT_EQ(1, g_freeCount);
}

TEST_F(CFillionTest, NormalizeUTF8KeepsInputWhenNormalizationFails) {
  g_freeCount = 0;
  g_failNormalize = true;

  char buf[16]{};
  CF_NormalizeUTF8("abc", 1, buf, sizeof(buf));

  g_failNormalize = false;
  EXPECT_STREQ("abc", buf);
  EXPECT_EQ(0, g_freeCount);
}
#endif

// Previews

TEST_F(CFillionTest, CreatePreviewReturnsNullForNullSource) {
  EXPECT_EQ(nullptr, CF_CreatePreview(nullptr));
}

TEST_F(CFillionTest, CreatePreviewReturnsValidPreview) {
  CF_Preview* preview{CF_CreatePreview(source.get())};

  EXPECT_TRUE(CF_Preview::isValid(preview));
  EXPECT_TRUE(CF_Preview_Stop(preview));
  ReleaseStoppedPreviews();
  EXPECT_EQ(nullptr, timer);
}

TEST_F(CFillionTest, PreviewGetValueRejectsInvalidArguments) {
  double value{};
  EXPECT_FALSE(CF_Preview_GetValue(nullptr, "D_LENGTH", &value));

  CF_Preview preview{source.get()};
  EXPECT_FALSE(CF_Preview_GetValue(&preview, nullptr, &value));
  EXPECT_FALSE(CF_Preview_GetValue(&preview, "D_LENGTH", nullptr));
  EXPECT_FALSE(CF_Preview_GetValue(&preview, "NOT_A_PARAM", &value));
}

TEST_F(CFillionTest, PreviewGetValueReportsLength) {
  CF_Preview preview{source.get()};

  double length{};
  EXPECT_TRUE(CF_Preview_GetValue(&preview, "D_LENGTH", &length));
  EXPECT_DOUBLE_EQ(10.0, length);
}

TEST_F(CFillionTest, PreviewSetValueRoundTripsVolume) {
  CF_Preview preview{source.get()};

  EXPECT_TRUE(CF_Preview_SetValue(&preview, "D_VOLUME", 0.5));

  double volume{};
  EXPECT_TRUE(CF_Preview_GetValue(&preview, "D_VOLUME", &volume));
  EXPECT_DOUBLE_EQ(0.5, volume);
}

TEST_F(CFillionTest, PreviewSetValueRejectsInvalidArguments) {
  EXPECT_FALSE(CF_Preview_SetValue(nullptr, "D_VOLUME", 0.5));

  CF_Preview preview{source.get()};
  EXPECT_FALSE(CF_Preview_SetValue(&preview, nullptr, 0.5));
  EXPECT_FALSE(CF_Preview_SetValue(&preview, "D_LENGTH", 1.0));  // read-only
  EXPECT_FALSE(CF_Preview_SetValue(&preview, "NOT_A_PARAM", 1.0));
}

TEST_F(CFillionTest, PreviewGetPeakRejectsInvalidArguments) {
  double peak{};
  EXPECT_FALSE(CF_Preview_GetPeak(nullptr, 0, &peak));

  CF_Preview preview{source.get()};
  EXPECT_FALSE(CF_Preview_GetPeak(&preview, 0, nullptr));
}

TEST_F(CFillionTest, PreviewOutputTrackRoundTrips) {
  CF_Preview preview{source.get()};

  EXPECT_FALSE(CF_Preview_SetOutputTrack(&preview, kProject, nullptr));
  EXPECT_TRUE(CF_Preview_SetOutputTrack(&preview, kProject, kTrack));
  EXPECT_EQ(kTrack, CF_Preview_GetOutputTrack(&preview));
}

TEST_F(CFillionTest, PreviewOutputTrackIsNullForInvalidPreview) {
  EXPECT_EQ(nullptr, CF_Preview_GetOutputTrack(nullptr));
  EXPECT_FALSE(CF_Preview_SetOutputTrack(nullptr, kProject, kTrack));
}

TEST_F(CFillionTest, PreviewPlayAndStopReportSuccess) {
  CF_Preview preview{source.get()};

  EXPECT_TRUE(CF_Preview_Play(&preview));
  EXPECT_TRUE(CF_Preview_Stop(&preview));
}

TEST_F(CFillionTest, PreviewPlayAndStopRejectInvalidPreview) {
  EXPECT_FALSE(CF_Preview_Play(nullptr));
  EXPECT_FALSE(CF_Preview_Stop(nullptr));
}

TEST_F(CFillionTest, PreviewGetPeakReadsValidChannelsOnly) {
  CF_Preview preview{source.get()};

  double peak = -1.0;
  EXPECT_TRUE(CF_Preview_GetPeak(&preview, 0, &peak));
  EXPECT_DOUBLE_EQ(0.0, peak);
  EXPECT_FALSE(CF_Preview_GetPeak(&preview, 16,
                                  &peak));  // peak buffer holds 16 channels
}

TEST_F(CFillionTest, PreviewParametersRoundTrip) {
  CF_Preview preview{source.get()};
  const struct {
    const char* name;
    double value;
  } params[]{
      {"B_LOOP", 1},         {"B_PPITCH", 1},         {"D_FADEINLEN", 0.1},
      {"D_FADEOUTLEN", 0.2}, {"D_MEASUREALIGN", 0.5}, {"D_PAN", -0.5},
      {"D_PITCH", 2},        {"D_PLAYRATE", 1.5},     {"D_POSITION", 3},
      {"D_VOLUME", 0.5},
  };

  for (const auto& param : params) {
    EXPECT_TRUE(CF_Preview_SetValue(&preview, param.name, param.value))
        << param.name;

    double value{};
    EXPECT_TRUE(CF_Preview_GetValue(&preview, param.name, &value))
        << param.name;
    EXPECT_DOUBLE_EQ(param.value, value) << param.name;
  }

  double pitchMode{}, outChannel{};
  EXPECT_TRUE(CF_Preview_GetValue(&preview, "I_PITCHMODE", &pitchMode));
  EXPECT_TRUE(CF_Preview_GetValue(&preview, "I_OUTCHAN", &outChannel));
}

TEST_F(CFillionTest, PreviewStopAllStopsActivePreviews) {
  CF_Preview preview{source.get()};
  EXPECT_TRUE(CF_Preview_Play(&preview));

  CF_Preview_StopAll();

  EXPECT_FALSE(CF_Preview::isValid(&preview));
}

TEST_F(CFillionTest, PreviewStopAllDoesNotCrashWithoutPreviews) {
  CF_Preview_StopAll();
}
