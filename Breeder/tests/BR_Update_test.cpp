// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Update.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>

#include "ReaperApiMock.h"

#include <cstring>
#include <map>
#include <string>

namespace {

// In-memory stand-in for the INI profile API, keyed by "section/key".
std::map<std::string, std::string> profileValues;

}  // namespace

extern "C" {
DWORD FakeGetPrivateProfileString(const char* appname, const char* keyname,
                                  const char* def, char* ret, int retsize,
                                  const char*) {
  auto it = profileValues.find(std::string(appname) + "/" + keyname);
  std::string value = it != profileValues.end() ? it->second : def;
  snprintf(ret, retsize, "%s", value.c_str());
  return static_cast<DWORD>(strlen(ret));
}

BOOL FakeWritePrivateProfileString(const char* appname, const char* keyname,
                                   const char* val, const char*) {
  profileValues[std::string(appname) + "/" + keyname] = val;
  return TRUE;
}
}

// Startup version-check options live in the SWS section of the ini file. The
// profile API is faked in memory so each test starts from an empty file.
class StartupSearchOptionsTest : public testing::Test {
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

TEST_F(StartupSearchOptionsTest, DefaultsWhenNothingIsStored) {
  bool official = false, beta = true;
  unsigned int lastTime = 1;
  GetStartupSearchOptions(&official, &beta, &lastTime);

  EXPECT_TRUE(official);
  EXPECT_FALSE(beta);
  EXPECT_EQ(lastTime, 0u);
}

TEST_F(StartupSearchOptionsTest, SetThenGetRoundTrips) {
  SetStartupSearchOptions(false, true, 12345);

  bool official = true, beta = false;
  unsigned int lastTime = 0;
  GetStartupSearchOptions(&official, &beta, &lastTime);

  EXPECT_FALSE(official);
  EXPECT_TRUE(beta);
  EXPECT_EQ(lastTime, 12345u);
}

TEST_F(StartupSearchOptionsTest, ZeroLastTimeKeepsPreviouslyStoredTime) {
  SetStartupSearchOptions(true, false, 777);
  SetStartupSearchOptions(false, true, 0);

  bool official = true, beta = false;
  unsigned int lastTime = 0;
  GetStartupSearchOptions(&official, &beta, &lastTime);

  EXPECT_FALSE(official);
  EXPECT_TRUE(beta);
  EXPECT_EQ(lastTime, 777u);
}

TEST_F(StartupSearchOptionsTest, NullOutputsAreIgnored) {
  SetStartupSearchOptions(true, true, 42);

  bool beta = false;
  unsigned int lastTime = 0;
  GetStartupSearchOptions(nullptr, &beta, nullptr);
  EXPECT_TRUE(beta);

  GetStartupSearchOptions(nullptr, nullptr, &lastTime);
  EXPECT_EQ(lastTime, 42u);
}
