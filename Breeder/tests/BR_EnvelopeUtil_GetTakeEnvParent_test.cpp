// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::_;
using testing::Return;
using testing::StrEq;

using GetTakeEnvParentTest = MiscEnvelopeTest;

MediaItem* const kItem1 = reinterpret_cast<MediaItem*>(0x100);
MediaItem* const kItem2 = reinterpret_cast<MediaItem*>(0x101);
MediaItem_Take* const kTake1 = reinterpret_cast<MediaItem_Take*>(0x200);
MediaItem_Take* const kTake2 = reinterpret_cast<MediaItem_Take*>(0x201);

class GetTakeEnvParentProjectTest : public GetTakeEnvParentTest {
 protected:
  void SetUp() override {
    GetTakeEnvParentTest::SetUp();

    ON_CALL(reaper, CountMediaItems(_)).WillByDefault(Return(2));
    ON_CALL(reaper, GetMediaItem(_, 0)).WillByDefault(Return(kItem1));
    ON_CALL(reaper, GetMediaItem(_, 1)).WillByDefault(Return(kItem2));
    ON_CALL(reaper, CountTakes(_)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTake(kItem1, 0)).WillByDefault(Return(kTake1));
    ON_CALL(reaper, GetTake(kItem2, 0)).WillByDefault(Return(kTake2));
  }
};

TEST_F(GetTakeEnvParentProjectTest, FindsTakeOwningPanEnvelope) {
  TrackEnvelope* pan = reinterpret_cast<TrackEnvelope*>(0x300);
  ON_CALL(reaper, GetTakeEnvelopeByName(kTake2, StrEq("Pan")))
      .WillByDefault(Return(pan));

  BR_EnvType type = UNKNOWN;
  EXPECT_EQ(kTake2, GetTakeEnvParent(pan, &type));
  EXPECT_EQ(PAN, type);
}

TEST_F(GetTakeEnvParentProjectTest, ReportsParameterEnvelopeOnTake) {
  TrackEnvelope* fx = reinterpret_cast<TrackEnvelope*>(0x301);
  ON_CALL(reaper, CountTakeEnvelopes(kTake1)).WillByDefault(Return(1));
  ON_CALL(reaper, GetTakeEnvelope(kTake1, 0)).WillByDefault(Return(fx));

  BR_EnvType type = UNKNOWN;
  EXPECT_EQ(kTake1, GetTakeEnvParent(fx, &type));
  EXPECT_EQ(PARAMETER, type);
}

TEST_F(GetTakeEnvParentProjectTest, ReturnsNullForEnvelopeOfNoTake) {
  TrackEnvelope* orphan = reinterpret_cast<TrackEnvelope*>(0x302);

  BR_EnvType type = PLAYRATE;
  EXPECT_EQ(nullptr, GetTakeEnvParent(orphan, &type));
  EXPECT_EQ(UNKNOWN, type);
}

TEST_F(GetTakeEnvParentTest, ReturnsNullForNullEnvelope) {
  EXPECT_CALL(reaper, CountMediaItems(_)).Times(0);

  BR_EnvType type = PLAYRATE;
  EXPECT_EQ(nullptr, GetTakeEnvParent(nullptr, &type));
  EXPECT_EQ(UNKNOWN, type);
}

}  // namespace
