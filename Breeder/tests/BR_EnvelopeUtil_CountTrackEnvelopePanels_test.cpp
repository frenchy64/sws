// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::Return;
using testing::StrEq;

MediaTrack* const kPanelTrack = reinterpret_cast<MediaTrack*>(0x10);

class CountTrackEnvelopePanelsTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    MiscEnvelopeTest::SetUp();

    // Track header (without envelopes) is 50px high, with envelopes 150px
    ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_TCPH")))
        .WillByDefault(Return(50));
    ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_WNDH")))
        .WillByDefault(Return(150));
  }

  void AddEnvelope(int index, double tcpY, double tcpH) {
    TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x100 + index);
    ON_CALL(reaper, GetTrackEnvelope(kPanelTrack, index))
        .WillByDefault(Return(env));
    ON_CALL(reaper, GetEnvelopeInfo_Value(env, StrEq("I_TCPY")))
        .WillByDefault(Return(tcpY));
    ON_CALL(reaper, GetEnvelopeInfo_Value(env, StrEq("I_TCPH")))
        .WillByDefault(Return(tcpH));
  }
};

// Only visible envelopes below the track header are panels
TEST_F(CountTrackEnvelopePanelsTest, CountsVisibleEnvelopesBelowHeader) {
  ON_CALL(reaper, CountTrackEnvelopes(kPanelTrack)).WillByDefault(Return(4));
  AddEnvelope(0, 50, 40);   // visible panel
  AddEnvelope(1, 90, 0);    // hidden
  AddEnvelope(2, 10, 40);   // above the track header
  AddEnvelope(3, 120, 30);  // visible panel

  EXPECT_EQ(2, CountTrackEnvelopePanels(kPanelTrack));
}

TEST_F(CountTrackEnvelopePanelsTest, ReturnsZeroWhenNoEnvelopesAreShown) {
  ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_WNDH")))
      .WillByDefault(Return(50));
  ON_CALL(reaper, CountTrackEnvelopes(kPanelTrack)).WillByDefault(Return(1));
  AddEnvelope(0, 50, 40);

  EXPECT_EQ(0, CountTrackEnvelopePanels(kPanelTrack));
}

}  // namespace
