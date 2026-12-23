// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "cfillion/cfillion.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>

#include "ReaperApiMock.h"
#include "cfillion/preview.hpp"
#include "version.h"

using testing::_;
using testing::DoubleEq;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

namespace {

ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x1000);
MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x1001);
MediaTrack* const kOtherTrack = reinterpret_cast<MediaTrack*>(0x1002);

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
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override {}
  int LoadState(const char*, ProjectStateContext*) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}

  int Extended(int call, void* parm1, void* parm2, void* parm3) override {
    lastCall = call;
    if (extendedHandler) return extendedHandler(call, parm1, parm2, parm3);
    return 0;
  }

  std::string m_type;
  int m_channels{2};
  int m_bitsPerSample{24};
  double m_sampleRate{48000.0};
  bool m_available{true};
  int lastCall{-1};
  std::function<int(int, void*, void*, void*)> extendedHandler;
};

class CFillionTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);

    ON_CALL(reaper, plugin_register(_, _)).WillByDefault(Return(1));
    ON_CALL(reaper, PlayPreviewEx(_, _, _)).WillByDefault(Return(1));
    ON_CALL(reaper, StopPreview(_)).WillByDefault(Return(1));
    ON_CALL(reaper, ValidatePtr(_, _)).WillByDefault(Return(true));
    ON_CALL(reaper, ValidatePtr2(_, _, _)).WillByDefault(Return(true));
    ON_CALL(reaper, GetSetMediaTrackInfo(_, _, _))
        .WillByDefault([](MediaTrack* track, const char*, void*) -> void* {
          return track == kTrack ? kProject : nullptr;
        });

    source = std::make_unique<FakeSource>();
  }

  void TearDown() override {
    source.reset();
    ReaperApiMock::Uninstall();
  }

  NiceMock<ReaperApiMock> reaper;
  std::unique_ptr<FakeSource> source;
};

}  // namespace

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
  source->extendedHandler = [](int call, void* name, void* buf, void* size) {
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

TEST_F(CFillionTest, EnumSelectedFXReturnsMinusOneForNullChain) {
  EXPECT_EQ(-1, CF_EnumSelectedFX(nullptr));
}

TEST_F(CFillionTest, GetTrackFXChainReturnsNullForNullTrack) {
  EXPECT_EQ(nullptr, CF_GetTrackFXChain(nullptr));
  EXPECT_EQ(nullptr, CF_GetTrackFXChainEx(nullptr, nullptr, true));
}

TEST_F(CFillionTest, GetTakeFXChainReturnsNullForNullTake) {
  EXPECT_EQ(nullptr, CF_GetTakeFXChain(nullptr));
}

TEST_F(CFillionTest, SelectTakeFXRejectsNullTake) {
  EXPECT_FALSE(CF_SelectTakeFX(nullptr, 0));
}

TEST_F(CFillionTest, CreatePreviewReturnsNullForNullSource) {
  EXPECT_EQ(nullptr, CF_CreatePreview(nullptr));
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

TEST_F(CFillionTest, PreviewStopAllDoesNotCrashWithoutPreviews) {
  CF_Preview_StopAll();
}
