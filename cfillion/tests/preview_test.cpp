// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "cfillion/preview.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "ReaperApiMock.h"

using testing::_;
using testing::DoubleEq;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

namespace {

ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x1000);
MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x1001);
MediaTrack* const kOtherTrack = reinterpret_cast<MediaTrack*>(0x1002);

// Flags passed to PlayPreviewEx: Buffered | Varispeed
constexpr int kPlayFlags = 3;

// MIDI sources get routed to PitchShiftSource_MIDI, which needs no REAPER
// pitch-shift API. PitchShiftSource takes ownership of Duplicate()'s result,
// so this returns the fixture's instance and the fixture deletes it.
class FakeSource : public PCM_source {
public:
  explicit FakeSource(double length) : m_length { length } {}

  PCM_source *Duplicate() override { return this; }
  bool IsAvailable() override { return true; }
  bool SetFileName(const char *) override { return false; }
  const char *GetType() override { return "MIDI"; }
  int GetNumChannels() override { return 2; }
  double GetSampleRate() override { return 0.0; }
  double GetLength() override { return m_length; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t *) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t *) override {}
  void SaveState(ProjectStateContext *) override {}
  int LoadState(const char *, ProjectStateContext *) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}

private:
  double m_length;
};

class PreviewTest : public testing::Test {
protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);
    source = std::make_unique<FakeSource>(10.0);

    ON_CALL(reaper, PlayPreviewEx(_, _, _)).WillByDefault(Return(1));
    ON_CALL(reaper, PlayTrackPreview2Ex(_, _, _, _)).WillByDefault(Return(1));
    ON_CALL(reaper, StopPreview(_)).WillByDefault(Return(1));
    ON_CALL(reaper, StopTrackPreview2(_, _)).WillByDefault(Return(1));
    ON_CALL(reaper, ValidatePtr(_, _)).WillByDefault(Return(true));
    ON_CALL(reaper, ValidatePtr2(_, _, _)).WillByDefault(Return(true));
    ON_CALL(reaper, GetSetMediaTrackInfo(_, _, _))
        .WillByDefault([](MediaTrack *track, const char *, void *) -> void * {
          return track == kTrack ? kProject : nullptr;
        });
  }

  void TearDown() override {
    source.reset();
    ReaperApiMock::Uninstall();
  }

  NiceMock<ReaperApiMock> reaper;
  std::unique_ptr<FakeSource> source;
};

TEST_F(PreviewTest, ConstructorRegistersTimerForFirstPreview) {
  EXPECT_CALL(reaper, plugin_register(StrEq("timer"), _)).WillOnce(Return(1));
  EXPECT_CALL(reaper, plugin_register(StrEq("-timer"), _)).WillOnce(Return(1));

  { CF_Preview preview { source.get() }; }
}

TEST_F(PreviewTest, IsValidIsFalseForUnregisteredPreview) {
  CF_Preview *bogus = reinterpret_cast<CF_Preview *>(0x1234);
  EXPECT_FALSE(CF_Preview::isValid(bogus));
}

TEST_F(PreviewTest, IsValidTracksPlaybackState) {
  CF_Preview preview { source.get() };
  EXPECT_TRUE(CF_Preview::isValid(&preview));

  preview.play(false);
  EXPECT_TRUE(CF_Preview::isValid(&preview));

  preview.setFadeOutLen(0.1);
  EXPECT_FALSE(preview.stop());
  EXPECT_FALSE(CF_Preview::isValid(&preview));
}

TEST_F(PreviewTest, StopAllRequestsStopOfEveryPreview) {
  CF_Preview first { source.get() };
  auto second_source = std::make_unique<FakeSource>(10.0);
  CF_Preview second { second_source.get() };
  first.play(false);
  second.play(false);

  CF_Preview::stopAll();

  EXPECT_FALSE(CF_Preview::isValid(&first));
  EXPECT_FALSE(CF_Preview::isValid(&second));
}

TEST_F(PreviewTest, PlayStartsPreviewWithMeasureAlign) {
  CF_Preview preview { source.get() };
  preview.setMeasureAlign(0.5);
  EXPECT_CALL(reaper, PlayPreviewEx(_, kPlayFlags, DoubleEq(0.5)))
      .WillOnce(Return(1));

  EXPECT_TRUE(preview.play());
}

TEST_F(PreviewTest, PlayIgnoresMeasureAlignWhenNotObeyed) {
  CF_Preview preview { source.get() };
  preview.setMeasureAlign(0.5);
  EXPECT_CALL(reaper, PlayPreviewEx(_, kPlayFlags, DoubleEq(0.0)))
      .WillOnce(Return(1));

  EXPECT_TRUE(preview.play(false));
}

TEST_F(PreviewTest, PlayOnTrackUsesTrackPreview) {
  CF_Preview preview { source.get() };
  preview.setOutput(kTrack);
  EXPECT_CALL(reaper, PlayTrackPreview2Ex(kProject, _, kPlayFlags, _))
      .WillOnce(Return(1));

  EXPECT_TRUE(preview.play(false));
}

TEST_F(PreviewTest, PlayFailureLeavesPreviewIdle) {
  CF_Preview preview { source.get() };
  EXPECT_CALL(reaper, PlayPreviewEx(_, _, _)).WillOnce(Return(0));
  EXPECT_CALL(reaper, StopPreview(_)).Times(0);

  EXPECT_FALSE(preview.play(false));
  EXPECT_TRUE(preview.stop(false, false));
}

TEST_F(PreviewTest, PlayWhilePlayingDoesNotRestart) {
  CF_Preview preview { source.get() };
  EXPECT_CALL(reaper, PlayPreviewEx(_, _, _)).WillOnce(Return(1));

  EXPECT_TRUE(preview.play(false));
  EXPECT_TRUE(preview.play(false));
}

TEST_F(PreviewTest, StopHaltsPlaybackSynchronously) {
  CF_Preview preview { source.get() };
  preview.play(false);
  EXPECT_CALL(reaper, StopPreview(_)).WillOnce(Return(1));

  EXPECT_TRUE(preview.stop(false, false));
}

TEST_F(PreviewTest, StopWithoutPlaybackIsNoOp) {
  CF_Preview preview { source.get() };
  EXPECT_CALL(reaper, StopPreview(_)).Times(0);

  EXPECT_TRUE(preview.stop());
}

TEST_F(PreviewTest, StopAsyncDefersToTimerUntilDestroyed) {
  EXPECT_CALL(reaper, StopPreview(_)).Times(1);
  {
    CF_Preview preview { source.get() };
    preview.play(false);

    EXPECT_FALSE(preview.stop(false, true));
    EXPECT_FALSE(CF_Preview::isValid(&preview));
  }
}

TEST_F(PreviewTest, StopWithFadeOutDefersUntilFadeCompletes) {
  CF_Preview preview { source.get() };
  preview.setFadeOutLen(0.1);
  preview.play(false);

  EXPECT_FALSE(preview.stop());
  EXPECT_FALSE(preview.isDangling());
  EXPECT_TRUE(preview.stop(false, false));
}

TEST_F(PreviewTest, IsDanglingWhenIdle) {
  CF_Preview preview { source.get() };
  EXPECT_TRUE(preview.isDangling());
}

TEST_F(PreviewTest, IsDanglingWhenPastEndAndNotLooping) {
  CF_Preview preview { source.get() };
  preview.play(false);
  preview.setPosition(10.0);

  EXPECT_TRUE(preview.isDangling());
}

TEST_F(PreviewTest, IsNotDanglingWhenPastEndButLooping) {
  CF_Preview preview { source.get() };
  preview.setLoop(true);
  preview.play(false);
  preview.setPosition(10.0);

  EXPECT_FALSE(preview.isDangling());
}

TEST_F(PreviewTest, IsDanglingWhenProjectIsInvalid) {
  CF_Preview preview { source.get() };
  preview.setOutput(kTrack);
  preview.play(false);
  EXPECT_FALSE(preview.isDangling());

  EXPECT_CALL(reaper, ValidatePtr(kProject, _)).WillOnce(Return(false));
  EXPECT_TRUE(preview.isDangling());
}

TEST_F(PreviewTest, IsDanglingWhenPreviewTrackIsInvalid) {
  CF_Preview preview { source.get() };
  preview.setOutput(kTrack);
  preview.play(false);

  EXPECT_CALL(reaper, ValidatePtr2(kProject, kTrack, _)).WillOnce(Return(false));
  EXPECT_TRUE(preview.isDangling());
}

TEST_F(PreviewTest, PositionRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getPosition());

  preview.setPosition(4.0);
  EXPECT_DOUBLE_EQ(4.0, preview.getPosition());
}

TEST_F(PreviewTest, LengthIsDelegatedToSource) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(10.0, preview.getLength());
}

TEST_F(PreviewTest, PeakReadsSourceChannelsOnly) {
  CF_Preview preview { source.get() };
  double peak = -1.0;

  EXPECT_TRUE(preview.getPeak(0, &peak));
  EXPECT_DOUBLE_EQ(0.0, peak);
  EXPECT_FALSE(preview.getPeak(16, &peak)); // MIDI sources report 16 channels
}

TEST_F(PreviewTest, OutputChannelDefaultsAndRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_EQ(0, preview.getOutputChannel());
  EXPECT_EQ(nullptr, preview.getOutputTrack());

  preview.setOutput(2);
  EXPECT_EQ(2, preview.getOutputChannel());
  EXPECT_EQ(nullptr, preview.getOutputTrack());
}

TEST_F(PreviewTest, NegativeOutputChannelIsIgnored) {
  CF_Preview preview { source.get() };
  preview.setOutput(2);
  preview.setOutput(-1);
  EXPECT_EQ(2, preview.getOutputChannel());
}

TEST_F(PreviewTest, OutputTrackRoundTrips) {
  CF_Preview preview { source.get() };
  preview.setOutput(kTrack);

  EXPECT_EQ(kTrack, preview.getOutputTrack());
  EXPECT_EQ(-1, preview.getOutputChannel());
}

TEST_F(PreviewTest, SetOutputWhilePlayingRedirectsToNewChannel) {
  CF_Preview preview { source.get() };
  preview.setOutput(kTrack);
  preview.play(false);

  preview.setOutput(2);

  EXPECT_EQ(2, preview.getOutputChannel());
  EXPECT_EQ(nullptr, preview.getOutputTrack());
}

TEST_F(PreviewTest, LoopRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_FALSE(preview.getLoop());

  preview.setLoop(true);
  EXPECT_TRUE(preview.getLoop());
}

TEST_F(PreviewTest, MeasureAlignRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getMeasureAlign());

  preview.setMeasureAlign(1.5);
  EXPECT_DOUBLE_EQ(1.5, preview.getMeasureAlign());
}

TEST_F(PreviewTest, VolumeRoundTripsAndRejectsNegative) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(1.0, preview.getVolume());

  preview.setVolume(0.5);
  EXPECT_DOUBLE_EQ(0.5, preview.getVolume());

  preview.setVolume(-1.0);
  EXPECT_DOUBLE_EQ(0.5, preview.getVolume());
}

TEST_F(PreviewTest, PanRoundTripsAndRejectsOutOfRange) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getPan());

  preview.setPan(0.25);
  EXPECT_DOUBLE_EQ(0.25, preview.getPan());

  preview.setPan(2.0);
  EXPECT_DOUBLE_EQ(0.25, preview.getPan());
}

TEST_F(PreviewTest, PlayRateRoundTripsAndRejectsOutOfRange) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(1.0, preview.getPlayRate());

  preview.setPlayRate(2.0);
  EXPECT_DOUBLE_EQ(2.0, preview.getPlayRate());

  preview.setPlayRate(0.001);
  EXPECT_DOUBLE_EQ(2.0, preview.getPlayRate());
}

TEST_F(PreviewTest, PitchRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getPitch());

  preview.setPitch(5.0);
  EXPECT_DOUBLE_EQ(5.0, preview.getPitch());
}

TEST_F(PreviewTest, PreservePitchRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_TRUE(preview.getPreservePitch());

  preview.setPreservePitch(false);
  EXPECT_FALSE(preview.getPreservePitch());
}

TEST_F(PreviewTest, PitchModeRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_EQ(-1, preview.getPitchMode());

  preview.setPitchMode(2);
  EXPECT_EQ(2, preview.getPitchMode());
}

TEST_F(PreviewTest, FadeInLenRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getFadeInLen());

  preview.setFadeInLen(0.5);
  EXPECT_DOUBLE_EQ(0.5, preview.getFadeInLen());
}

TEST_F(PreviewTest, FadeOutLenRoundTrips) {
  CF_Preview preview { source.get() };
  EXPECT_DOUBLE_EQ(0.0, preview.getFadeOutLen());

  preview.setFadeOutLen(0.5);
  EXPECT_DOUBLE_EQ(0.5, preview.getFadeOutLen());
}

}  // namespace
