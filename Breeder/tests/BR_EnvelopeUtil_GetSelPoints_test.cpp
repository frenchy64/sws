// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::ElementsAre;
using testing::IsEmpty;

using GetSelPointsTest = MiscEnvelopeTest;

// Point flags are the 6th token of a PT line, bit 0 is the selected flag
TEST_F(GetSelPointsTest, ReturnsIdsOfSelectedPoints) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] =
      "ACT 1\n"
      "PT 0.0 0.5 0 0 1\n"
      "PT 1.0 0.25 0 0 0\n"
      "PT 2.0 0.1 0 0 3\n";

  EXPECT_THAT(GetSelPoints(env), ElementsAre(0, 2));
}

TEST_F(GetSelPointsTest, ReturnsEmptyWithoutPoints) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\nVIS 1 0 1\n";

  EXPECT_THAT(GetSelPoints(env), IsEmpty());
}

}  // namespace
