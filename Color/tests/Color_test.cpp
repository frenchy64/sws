// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Color/Color.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "ReaperApiMock.h"
#include "sws_util.h"

using testing::_;
using testing::ElementsAreArray;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

namespace {

const char* const kIniPath = "color_test.ini";
constexpr int kCustColorsBytes = sizeof(g_custColors);

// SWELL's ini functions are pointers that REAPER fills in at load time, so they
// are faked the same way as the REAPER API.
class SwellIniMock {
 public:
  static void Install(SwellIniMock& mock);
  static void Uninstall();

  MOCK_METHOD(BOOL, WritePrivateProfileString,
              (const char*, const char*, const char*, const char*));
  MOCK_METHOD(BOOL, WritePrivateProfileStruct,
              (const char*, const char*, const void*, int, const char*));
  MOCK_METHOD(BOOL, GetPrivateProfileStruct,
              (const char*, const char*, void*, int, const char*));
};

SwellIniMock* g_swellIni = nullptr;

BOOL Trampoline_WritePrivateProfileString(const char* app, const char* key,
                                          const char* val, const char* fn) {
  return g_swellIni->WritePrivateProfileString(app, key, val, fn);
}

BOOL Trampoline_WritePrivateProfileStruct(const char* app, const char* key,
                                          const void* buf, int size,
                                          const char* fn) {
  return g_swellIni->WritePrivateProfileStruct(app, key, buf, size, fn);
}

BOOL Trampoline_GetPrivateProfileStruct(const char* app, const char* key,
                                        void* buf, int size, const char* fn) {
  return g_swellIni->GetPrivateProfileStruct(app, key, buf, size, fn);
}

void SwellIniMock::Install(SwellIniMock& mock) {
  g_swellIni = &mock;
  ::WritePrivateProfileString = &Trampoline_WritePrivateProfileString;
  ::WritePrivateProfileStruct = &Trampoline_WritePrivateProfileStruct;
  ::GetPrivateProfileStruct = &Trampoline_GetPrivateProfileStruct;
}

void SwellIniMock::Uninstall() {
  g_swellIni = nullptr;
  ::WritePrivateProfileString = nullptr;
  ::WritePrivateProfileStruct = nullptr;
  ::GetPrivateProfileStruct = nullptr;
}

class PersistColorsTest : public testing::Test {
 protected:
  void SetUp() override {
    std::memset(g_custColors, 0, sizeof(g_custColors));
    g_crGradStart = 0;
    g_crGradEnd = 0;

    ON_CALL(reaper, get_ini_file()).WillByDefault(Return(kIniPath));
    ReaperApiMock::Install(reaper);
    SwellIniMock::Install(swell);
  }

  void TearDown() override {
    SwellIniMock::Uninstall();
    ReaperApiMock::Uninstall();
  }

  NiceMock<ReaperApiMock> reaper;
  NiceMock<SwellIniMock> swell;
};

TEST_F(PersistColorsTest, WritesGradientColorsWithPortableFlag) {
  g_crGradStart = 0x112233;
  g_crGradEnd = 0x445566;

  // PORTABLE_FLAG (0x2000000) is set on each stored color
  EXPECT_CALL(swell,
              WritePrivateProfileString(StrEq(SWS_INI), StrEq("ColorGradients"),
                                        StrEq(std::to_string(0x2112233) + " " +
                                              std::to_string(0x2445566)),
                                        StrEq(kIniPath)))
      .WillOnce(Return(TRUE));

  PersistColors();
}

TEST_F(PersistColorsTest, UnsetGradientColorsAreStoredAsZero) {
  EXPECT_CALL(swell,
              WritePrivateProfileString(StrEq(SWS_INI), StrEq("ColorGradients"),
                                        StrEq("0 0"), StrEq(kIniPath)))
      .WillOnce(Return(TRUE));

  PersistColors();
}

TEST_F(PersistColorsTest, CustomColorsRoundTripThroughIniFile) {
  g_custColors[0] = 0x0000FF;
  g_custColors[7] = 0x80FF40;
  g_custColors[15] = 0x123456;
  COLORREF expected[16];
  std::memcpy(expected, g_custColors, sizeof(expected));

  std::vector<char> stored;
  EXPECT_CALL(swell,
              WritePrivateProfileStruct(StrEq("REAPER"), StrEq("custcolors"), _,
                                        kCustColorsBytes, StrEq(kIniPath)))
      .WillOnce([&stored](const char*, const char*, const void* buf, int size,
                          const char*) {
        const char* bytes = static_cast<const char*>(buf);
        stored.assign(bytes, bytes + size);
        return TRUE;
      });
  EXPECT_CALL(swell,
              GetPrivateProfileStruct(StrEq("REAPER"), StrEq("custcolors"), _,
                                      kCustColorsBytes, StrEq(kIniPath)))
      .WillOnce([&stored](const char*, const char*, void* buf, int size,
                          const char*) {
        std::memcpy(buf, stored.data(), size);
        return TRUE;
      });

  PersistColors();
  std::memset(g_custColors, 0, sizeof(g_custColors));
  UpdateCustomColors();

  EXPECT_THAT(g_custColors, ElementsAreArray(expected));
}

}  // namespace
