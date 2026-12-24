// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_ContinuousActions.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"
#include "SharedStubs.h"

using testing::_;
using testing::Return;
using testing::StrEq;

namespace {

// Matches ACTION_FLAG in BR_ContinuousActions.cpp, which marks timer-driven
// runs
constexpr int kActionFlag = -666;
constexpr int kUndoFlag = 4;

// Each registered action stays in the global list for the life of the process,
// so commands and actions are allocated in deques that never move or free their
// elements.
COMMAND_T& NewCommand(int uniqueSectionId = SECTION_MAIN) {
  static std::deque<COMMAND_T> commands;
  commands.emplace_back();
  COMMAND_T& ct = commands.back();
  ct.id = "BR_CONT_TEST";
  ct.accel.desc = "SWS/BR: test continuous action";
  ct.doCommand = [](COMMAND_T*) {};
  ct.uniqueSectionId = uniqueSectionId;
  return ct;
}

// Command IDs handed out by the mocked plugin_register(). Spaced apart so tests
// can reference an ID that no action is registered under.
int g_nextCmdId = 60000;
int FreshCmdId() { return g_nextCmdId += 10; }

struct CallbackLog {
  std::vector<std::pair<COMMAND_T*, bool>> inits;  // (ct, init) per Init() call
  int doUndoCalls = 0;
  int initResult = 1;
  int undoFlag = kUndoFlag;
};
CallbackLog g_log;

bool RecordInit(COMMAND_T* ct, bool init) {
  g_log.inits.emplace_back(ct, init);
  return g_log.initResult != 0;
}

int RecordDoUndo(COMMAND_T*) {
  ++g_log.doUndoCalls;
  return g_log.undoFlag;
}

void RecordOnAction(COMMAND_T*, int, int, int, HWND) {}

std::vector<bool> InitArgsFor(COMMAND_T* ct) {
  std::vector<bool> args;
  for (const auto& call : g_log.inits)
    if (call.first == ct) args.push_back(call.second);
  return args;
}

BR_ContinuousAction& NewAction(COMMAND_T& ct,
                               bool (*init)(COMMAND_T*, bool) = RecordInit,
                               int (*doUndo)(COMMAND_T*) = RecordDoUndo) {
  static std::deque<BR_ContinuousAction> actions;
  actions.emplace_back(&ct, init, doUndo);
  return actions.back();
}

// Action registered via the public API so the hook can find it
BR_ContinuousAction& NewRegisteredAction(
    bool (*init)(COMMAND_T*, bool) = RecordInit,
    int (*doUndo)(COMMAND_T*) = RecordDoUndo) {
  BR_ContinuousAction& action = NewAction(NewCommand(), init, doUndo);
  EXPECT_TRUE(ContinuousActionRegister(&action));
  return action;
}

extern "C" {
void FakeContinuousDestroyWindow(HWND) {}
// No windows exist, so the arrange and ruler windows are NULL and never hooked
HWND FakeContinuousGetDlgItem(HWND, int) { return nullptr; }
}

class ContinuousActionsTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);
    g_log = CallbackLog{};

    savedDestroyWindow = DestroyWindow;
    DestroyWindow = &FakeContinuousDestroyWindow;
    savedGetDlgItem = GetDlgItem;
    GetDlgItem = &FakeContinuousGetDlgItem;

    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          if (size) *size = sizeof(int);
          return &configVars[name];
        });
    ON_CALL(reaper, plugin_register(_, _))
        .WillByDefault([this](const char* name, void*) {
          registrations.push_back(name);
          const std::string kind = name;
          if (kind == "command_id" || kind == "custom_action")
            return commandIdOverride ? commandIdOverride : FreshCmdId();
          return 1;
        });
  }

  void TearDown() override {
    ContinuousActionStopAll();
    DestroyWindow = savedDestroyWindow;
    GetDlgItem = savedGetDlgItem;
    ReaperApiMock::Uninstall();
  }

  int CountRegistrations(const std::string& name) const {
    return static_cast<int>(
        std::count(registrations.begin(), registrations.end(), name));
  }

  testing::NiceMock<ReaperApiMock> reaper;
  std::map<std::string, int> configVars;
  // plugin_register() names seen by the code under test, in call order
  std::vector<std::string> registrations;
  // When nonzero, command and custom action registrations return this ID
  int commandIdOverride = 0;
  decltype(DestroyWindow) savedDestroyWindow = nullptr;
  decltype(GetDlgItem) savedGetDlgItem = nullptr;
};

// Constructor

TEST_F(ContinuousActionsTest, MainSectionActionIsRegisteredWithItsCommandId) {
  commandIdOverride = FreshCmdId();

  COMMAND_T& ct = NewCommand();
  BR_ContinuousAction& action = NewAction(ct);

  EXPECT_EQ(action.ct, &ct);
  EXPECT_EQ(ct.cmdId, commandIdOverride);
  EXPECT_EQ(ct.accel.accel.cmd, commandIdOverride);
  EXPECT_EQ(CountRegistrations("command_id"), 1);
  EXPECT_EQ(action.Init, &RecordInit);
  EXPECT_EQ(action.DoUndo, &RecordDoUndo);
  EXPECT_EQ(action.SetMouse, nullptr);
  EXPECT_EQ(action.SetTooltip, nullptr);
}

TEST_F(ContinuousActionsTest,
       MidiEditorActionWithoutCustomActionIsNotRegistered) {
  COMMAND_T& ct = NewCommand(SECTION_MIDI_EDITOR);
  NewAction(ct);

  EXPECT_EQ(ct.cmdId, 0);
  EXPECT_TRUE(registrations.empty());
}

TEST_F(ContinuousActionsTest, MidiEditorActionWithCustomActionIsRegistered) {
  commandIdOverride = FreshCmdId();

  COMMAND_T& ct = NewCommand(SECTION_MIDI_EDITOR);
  ct.onAction = &RecordOnAction;
  NewAction(ct);

  EXPECT_EQ(ct.cmdId, commandIdOverride);
  EXPECT_EQ(CountRegistrations("custom_action"), 1);
}

TEST_F(ContinuousActionsTest, OtherSectionClearsCommandIdEvenWhenPreset) {
  COMMAND_T& ct = NewCommand(12345);
  ct.cmdId = 999;
  ct.accel.accel.cmd = 999;
  NewAction(ct);

  EXPECT_EQ(ct.cmdId, 0);
  EXPECT_EQ(ct.accel.accel.cmd, 0);
  EXPECT_TRUE(registrations.empty());
}

// ContinuousActionRegister

TEST_F(ContinuousActionsTest, RegisterRejectsNullAction) {
  EXPECT_FALSE(ContinuousActionRegister(nullptr));
}

TEST_F(ContinuousActionsTest, RegisterRejectsActionWithoutCommandId) {
  BR_ContinuousAction& action = NewAction(NewCommand(SECTION_MIDI_EDITOR));

  EXPECT_FALSE(ContinuousActionRegister(&action));
}

TEST_F(ContinuousActionsTest, RegisterAcceptsActionOnlyOnce) {
  BR_ContinuousAction& action = NewAction(NewCommand());

  EXPECT_TRUE(ContinuousActionRegister(&action));
  EXPECT_FALSE(ContinuousActionRegister(&action));
}

TEST_F(ContinuousActionsTest, RegisterRejectsDifferentActionWithSameCommandId) {
  commandIdOverride = FreshCmdId();

  BR_ContinuousAction& first = NewAction(NewCommand());
  BR_ContinuousAction& second = NewAction(NewCommand());

  EXPECT_TRUE(ContinuousActionRegister(&first));
  EXPECT_FALSE(ContinuousActionRegister(&second));
}

// ContinuousActionHook

TEST_F(ContinuousActionsTest, HookIgnoresCommandsOutsideRegisteredRange) {
  NewRegisteredAction();

  EXPECT_FALSE(ContinuousActionHook(nullptr, 1, 0, nullptr));
  EXPECT_TRUE(g_log.inits.empty());
}

TEST_F(ContinuousActionsTest, HookIgnoresUnregisteredCommandWithinRange) {
  COMMAND_T& a = NewCommand();
  COMMAND_T& b = NewCommand();
  BR_ContinuousAction& actionA = NewAction(a);
  BR_ContinuousAction& actionB = NewAction(b);
  ASSERT_TRUE(ContinuousActionRegister(&actionA));
  ASSERT_TRUE(ContinuousActionRegister(&actionB));

  // Command IDs are spaced by 10, so the one in between is never assigned
  const int gap = std::min(a.cmdId, b.cmdId) + 1;
  EXPECT_FALSE(ContinuousActionHook(nullptr, gap, 0, nullptr));
  EXPECT_TRUE(g_log.inits.empty());
}

TEST_F(ContinuousActionsTest, HookStartsSuccessfulActionAndSwallowsRetriggers) {
  BR_ContinuousAction& action = NewRegisteredAction();
  const int cmd = action.ct->cmdId;

  EXPECT_FALSE(ContinuousActionHook(action.ct, cmd, 0, nullptr));
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true}));

  // Timer-driven run of the same action must pass through
  EXPECT_FALSE(ContinuousActionHook(action.ct, cmd, kActionFlag, nullptr));
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true}));

  // A user pressing the shortcut again while it runs is swallowed
  EXPECT_TRUE(ContinuousActionHook(action.ct, cmd, 0, nullptr));
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true}));
}

TEST_F(ContinuousActionsTest, HookSwallowsActionWhenInitFails) {
  g_log.initResult = 0;
  BR_ContinuousAction& action = NewRegisteredAction();

  EXPECT_TRUE(ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr));
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false}));
}

TEST_F(ContinuousActionsTest, ActionTriggeredWhileAnotherRunsIsSwallowed) {
  BR_ContinuousAction& first = NewRegisteredAction();
  BR_ContinuousAction& second = NewRegisteredAction();

  ContinuousActionHook(first.ct, first.ct->cmdId, 0, nullptr);

  EXPECT_TRUE(ContinuousActionHook(second.ct, second.ct->cmdId, 0, nullptr));
  EXPECT_EQ(InitArgsFor(first.ct), std::vector<bool>({true}));
  EXPECT_TRUE(InitArgsFor(second.ct).empty());
}

// ContinuousActionStopAll and ContinuousActionsExit

TEST_F(ContinuousActionsTest, StopAllCreatesUndoPointAndEndsAction) {
  BR_ContinuousAction& action = NewRegisteredAction();
  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);

  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(nullptr, _, kUndoFlag, -1))
      .Times(1);
  ContinuousActionStopAll();

  EXPECT_EQ(g_log.doUndoCalls, 1);
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false}));
}

TEST_F(ContinuousActionsTest, StoppedActionCanBeStartedAgain) {
  BR_ContinuousAction& action = NewRegisteredAction();
  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);
  ContinuousActionStopAll();

  EXPECT_FALSE(ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr));
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false, true}));
}

TEST_F(ContinuousActionsTest, StopAllSkipsUndoWhenDoUndoIsNull) {
  BR_ContinuousAction& action = NewRegisteredAction(RecordInit, nullptr);
  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);

  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  ContinuousActionStopAll();

  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false}));
}

TEST_F(ContinuousActionsTest, StopAllSkipsUndoWhenDoUndoReturnsZero) {
  g_log.undoFlag = 0;
  BR_ContinuousAction& action = NewRegisteredAction();
  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);

  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  ContinuousActionStopAll();

  EXPECT_EQ(g_log.doUndoCalls, 1);
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false}));
}

TEST_F(ContinuousActionsTest, StopAllWithoutRunningActionDoesNothing) {
  NewRegisteredAction();

  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  ContinuousActionStopAll();

  EXPECT_EQ(g_log.doUndoCalls, 0);
  EXPECT_TRUE(g_log.inits.empty());
}

TEST_F(ContinuousActionsTest, ExitStopsRunningActionLikeStopAll) {
  BR_ContinuousAction& action = NewRegisteredAction();
  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);

  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(nullptr, _, kUndoFlag, -1))
      .Times(1);
  ContinuousActionsExit();

  EXPECT_EQ(g_log.doUndoCalls, 1);
  EXPECT_EQ(InitArgsFor(action.ct), std::vector<bool>({true, false}));
}

// ContinuousActionTooltips

TEST_F(ContinuousActionsTest, TooltipsOptionIsReadWhenActionStarts) {
  SetConfigVar(configVars, "tooltips", 5);
  BR_ContinuousAction& action = NewRegisteredAction();

  ContinuousActionHook(action.ct, action.ct->cmdId, 0, nullptr);

  EXPECT_EQ(ContinuousActionTooltips(), 5);
}

// ContinuousActionsInitExit

TEST_F(ContinuousActionsTest, InitExitFalseRegistersNothing) {
  ContinuousActionsInitExit(false);

  EXPECT_TRUE(registrations.empty());
}

TEST_F(ContinuousActionsTest, InitExitTrueRegistersBuiltInActions) {
  ContinuousActionsInitExit(true);

  EXPECT_GT(CountRegistrations("command_id"), 0);
}

}  // namespace
