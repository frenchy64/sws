// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using GetDefaultPointShapeTest = MiscEnvelopeTest;

// The default shape is stored in the upper 16 bits of the "defenvs" config var
TEST_F(GetDefaultPointShapeTest, DefaultsToLinearWithoutConfigVar) {
  EXPECT_EQ(LINEAR, GetDefaultPointShape());
}

TEST_F(GetDefaultPointShapeTest, IgnoresLowerBits) {
  configVars["defenvs"] = (FAST_END << 16) | 0xFFFF;

  EXPECT_EQ(FAST_END, GetDefaultPointShape());
}

}  // namespace
