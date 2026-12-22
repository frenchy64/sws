// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Timer.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include "ReaperApiMock.h"
#include "SharedStubs.h"

namespace {

std::string consoleOutput;

// Output lines look like "<time> ms to execute: <message>\n". Returns the
// numeric time and stores the message part in `message`.
double ParseTimeLine(const std::string& line, std::string* message) {
  char* end = nullptr;
  double ms = std::strtod(line.c_str(), &end);
  const std::string separator = " ms to execute: ";
  EXPECT_EQ(std::string(end).substr(0, separator.size()), separator) << line;
  if (message) *message = std::string(end + separator.size());
  return ms;
}

void SleepMs(int ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

}  // namespace

extern "C" {
void FakeShowConsoleMsg(const char* msg) { consoleOutput += msg; }
}

class BRTimerTest : public testing::Test {
 protected:
  void SetUp() override {
    consoleOutput.clear();
    savedShowConsoleMsg = ShowConsoleMsg;
    ShowConsoleMsg = &FakeShowConsoleMsg;
  }

  void TearDown() override { ShowConsoleMsg = savedShowConsoleMsg; }

  void (*savedShowConsoleMsg)(const char*);
};

// CommandTimer runs the action through doCommand by default.
TEST_F(BRTimerTest, CommandTimerCallsDoCommandAndPrintsDescription) {
  static int doCommandCalls = 0;
  doCommandCalls = 0;
  static COMMAND_T* received = nullptr;
  received = nullptr;

  COMMAND_T ct = {};
  ct.accel.desc = "SWS/BR: timed action";
  ct.doCommand = [](COMMAND_T* c) {
    ++doCommandCalls;
    received = c;
  };

  CommandTimer(&ct);

  EXPECT_EQ(doCommandCalls, 1);
  EXPECT_EQ(received, &ct);
  std::string message;
  double ms = ParseTimeLine(consoleOutput, &message);
  EXPECT_GE(ms, 0);
  EXPECT_EQ(message, "SWS/BR: timed action\n");
}

// commandHook2 routes the call through onAction with all its arguments.
TEST_F(BRTimerTest, CommandTimerCallsOnActionWhenHook2Requested) {
  struct Call {
    COMMAND_T* ct;
    int val, valhw, relmode;
    HWND hwnd;
  };
  static Call call{};
  call = {};

  COMMAND_T ct = {};
  ct.accel.desc = "SWS/BR: hook2";
  ct.onAction = [](COMMAND_T* c, int val, int valhw, int relmode, HWND hwnd) {
    call = {c, val, valhw, relmode, hwnd};
  };

  HWND hwnd = reinterpret_cast<HWND>(0x42);
  CommandTimer(&ct, 7, 8, 9, hwnd, true);

  EXPECT_EQ(call.ct, &ct);
  EXPECT_EQ(call.val, 7);
  EXPECT_EQ(call.valhw, 8);
  EXPECT_EQ(call.relmode, 9);
  EXPECT_EQ(call.hwnd, hwnd);
  EXPECT_THAT(consoleOutput, testing::EndsWith(": SWS/BR: hook2\n"));
}

TEST_F(BRTimerTest, CommandTimerIgnoresOnActionWithoutHook2) {
  static int onActionCalls = 0;
  onActionCalls = 0;
  static int doCommandCalls = 0;
  doCommandCalls = 0;

  COMMAND_T ct = {};
  ct.accel.desc = "SWS/BR: plain";
  ct.doCommand = [](COMMAND_T*) { ++doCommandCalls; };
  ct.onAction = [](COMMAND_T*, int, int, int, HWND) { ++onActionCalls; };

  CommandTimer(&ct);

  EXPECT_EQ(doCommandCalls, 1);
  EXPECT_EQ(onActionCalls, 0);
}

// A running timer reports at least the time it slept.
TEST_F(BRTimerTest, ProgressReportsElapsedTimeWhileRunning) {
  BR_Timer timer("work", false);
  SleepMs(30);
  timer.Progress();

  std::string message;
  double ms = ParseTimeLine(consoleOutput, &message);
  EXPECT_GE(ms, 25);
  EXPECT_LT(ms, 5000);
  EXPECT_EQ(message, "work\n");
}

// Progress(message) replaces the constructor message for that line only.
TEST_F(BRTimerTest, ProgressUsesSuppliedMessageOverConstructorMessage) {
  BR_Timer timer("constructor message", false);
  timer.Progress("custom message");

  std::string message;
  ParseTimeLine(consoleOutput, &message);
  EXPECT_EQ(message, "custom message\n");
}

// Progress() with no argument falls back to the constructor message.
TEST_F(BRTimerTest, ProgressWithoutArgumentUsesConstructorMessage) {
  BR_Timer timer("constructor message", false);
  timer.Progress();
  timer.Progress(nullptr);

  std::string message;
  std::string::size_type first = consoleOutput.find('\n');
  ParseTimeLine(consoleOutput.substr(0, first + 1), &message);
  EXPECT_EQ(message, "constructor message\n");
  EXPECT_THAT(consoleOutput, testing::EndsWith(": constructor message\n"));
}

// Progress does not stop a running timer, so measurement continues afterwards.
TEST_F(BRTimerTest, ProgressDoesNotStopRunningTimer) {
  BR_Timer timer("work", false);
  timer.Progress();
  SleepMs(40);
  timer.Progress();

  std::string::size_type first = consoleOutput.find('\n');
  double firstMs = ParseTimeLine(consoleOutput.substr(0, first + 1), nullptr);
  double secondMs = ParseTimeLine(consoleOutput.substr(first + 1), nullptr);
  EXPECT_GE(secondMs, firstMs + 30);
}

// Progress does not resume a paused timer.
TEST_F(BRTimerTest, ProgressKeepsPausedTimerPaused) {
  BR_Timer timer("work", false);
  timer.Pause();
  SleepMs(60);
  timer.Progress();
  SleepMs(60);
  timer.Progress();

  std::string::size_type first = consoleOutput.find('\n');
  double firstMs = ParseTimeLine(consoleOutput.substr(0, first + 1), nullptr);
  double secondMs = ParseTimeLine(consoleOutput.substr(first + 1), nullptr);
  EXPECT_LT(firstMs, 60);
  EXPECT_LT(secondMs, 60);
}

// Time spent paused is excluded from the measurement.
TEST_F(BRTimerTest, PauseExcludesPausedTimeFromProgress) {
  BR_Timer timer("work", false);
  SleepMs(20);
  timer.Pause();
  SleepMs(120);
  timer.Resume();
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_GE(ms, 15);
  EXPECT_LT(ms, 120);
}

// Pausing twice keeps the original pause point.
TEST_F(BRTimerTest, RepeatedPauseKeepsOriginalPausePoint) {
  BR_Timer timer("work", false);
  timer.Pause();
  SleepMs(60);
  timer.Pause();
  timer.Resume();
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_LT(ms, 60);
}

// Resume restarts counting from the moment it is called.
TEST_F(BRTimerTest, ResumeCountsTimeAfterResume) {
  BR_Timer timer("work", false);
  timer.Pause();
  SleepMs(60);
  timer.Resume();
  SleepMs(30);
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_GE(ms, 25);
  EXPECT_LT(ms, 60);
}

// Resume on a running timer changes nothing.
TEST_F(BRTimerTest, ResumeOnRunningTimerIsNoOp) {
  BR_Timer timer("work", false);
  SleepMs(40);
  timer.Resume();
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_GE(ms, 35);
}

// Reset restarts the measurement from zero.
TEST_F(BRTimerTest, ResetRestartsMeasurement) {
  BR_Timer timer("work", false);
  SleepMs(80);
  timer.Reset();
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_LT(ms, 80);
}

// Reset while paused keeps the timer paused at the reset point.
TEST_F(BRTimerTest, ResetWhilePausedStaysPaused) {
  BR_Timer timer("work", false);
  timer.Pause();
  SleepMs(60);
  timer.Reset();
  SleepMs(60);
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_LT(ms, 60);
}

// autoStart=false creates the timer paused, so it only counts after Resume.
TEST_F(BRTimerTest, AutoStartFalseCreatesPausedTimer) {
  BR_Timer timer("work", false, false);
  SleepMs(60);
  timer.Progress();

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_LT(ms, 60);
}

// autoPrint=true prints the elapsed time when the timer leaves scope.
TEST_F(BRTimerTest, DestructorPrintsWhenAutoPrintEnabled) {
  {
    BR_Timer timer("scoped work");
    SleepMs(10);
  }

  std::string message;
  double ms = ParseTimeLine(consoleOutput, &message);
  EXPECT_GE(ms, 5);
  EXPECT_EQ(message, "scoped work\n");
}

// autoPrint=false stays silent when the timer leaves scope.
TEST_F(BRTimerTest, DestructorSilentWhenAutoPrintDisabled) {
  {
    BR_Timer timer("scoped work", false);
    SleepMs(10);
  }

  EXPECT_TRUE(consoleOutput.empty());
}

// The destructor prints a paused timer's time without resuming it first.
TEST_F(BRTimerTest, DestructorPrintsPausedTimeWithoutCountingPause) {
  {
    BR_Timer timer("scoped work");
    timer.Pause();
    SleepMs(60);
  }

  double ms = ParseTimeLine(consoleOutput, nullptr);
  EXPECT_LT(ms, 60);
}
