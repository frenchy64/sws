// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_MidiEditor.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "ReaperApiMock.h"
#include "SharedStubs.h"

namespace {

using testing::_;
using testing::NiceMock;
using testing::Return;

HWND const kEditor = reinterpret_cast<HWND>(0x400);
MediaItem_Take* const kTake = reinterpret_cast<MediaItem_Take*>(0x401);
TrackEnvelope* const kTempoEnv = reinterpret_cast<TrackEnvelope*>(0x402);

using Handler = void (*)(COMMAND_T*, int, int, int, HWND);

COMMAND_T MakeCommand(int user) {
  COMMAND_T ct{};
  ct.user = user;
  ct.accel.desc = "SWS/BR: test MIDI editor action";
  return ct;
}

struct NamedHandler {
  const char* name;
  Handler fn;
};

// Every command in BR_MidiEditor.h that takes the standard COMMAND_T signature.
const NamedHandler kCommands[] = {
    {"ME_StopMidiTakePreview", ME_StopMidiTakePreview},
    {"ME_PreviewActiveTake", ME_PreviewActiveTake},
    {"ME_CCEventAtEditCursor", ME_CCEventAtEditCursor},
    {"ME_ShowUsedCCLanesDetect14Bit", ME_ShowUsedCCLanesDetect14Bit},
    {"ME_CreateCCLaneLastClicked", ME_CreateCCLaneLastClicked},
    {"ME_MoveCCLaneUpDown", ME_MoveCCLaneUpDown},
    {"ME_SetAllCCLanesHeight", ME_SetAllCCLanesHeight},
    {"ME_IncDecAllCCLanesHeight", ME_IncDecAllCCLanesHeight},
    {"ME_HideCCLanes", ME_HideCCLanes},
    {"ME_ToggleHideCCLanes", ME_ToggleHideCCLanes},
    {"ME_CCToEnvPoints", ME_CCToEnvPoints},
    {"ME_EnvPointsToCC", ME_EnvPointsToCC},
    {"ME_CopySelCCToLane", ME_CopySelCCToLane},
    {"ME_DeleteEventsLastClickedLane", ME_DeleteEventsLastClickedLane},
    {"ME_SaveCursorPosSlot", ME_SaveCursorPosSlot},
    {"ME_RestoreCursorPosSlot", ME_RestoreCursorPosSlot},
    {"ME_SaveNoteSelSlot", ME_SaveNoteSelSlot},
    {"ME_RestoreNoteSelSlot", ME_RestoreNoteSelSlot},
    {"ME_SaveCCEventsSlot", ME_SaveCCEventsSlot},
    {"ME_RestoreCCEventsSlot", ME_RestoreCCEventsSlot},
    {"ME_RestoreCCEvents2Slot", ME_RestoreCCEvents2Slot},
};

class BrMidiEditorTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);
    // The project always has a tempo envelope. Without one, "no selected
    // envelope" would compare equal to the tempo envelope (both null).
    ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
        .WillByDefault(Return(kTempoEnv));
  }
  void TearDown() override { ReaperApiMock::Uninstall(); }

  NiceMock<ReaperApiMock> reaper;
};

// With no MIDI editor open, every command must return without touching the
// project: no undo point is created and no take is read or modified.
TEST_F(BrMidiEditorTest, CommandsAreNoOpsWithoutAnActiveEditor) {
  ON_CALL(reaper, MIDIEditor_GetActive()).WillByDefault(Return(nullptr));
  ON_CALL(reaper, MIDIEditor_GetTake(_)).WillByDefault(Return(nullptr));
  // The mouse is over no window, so BR_MouseInfo finds no MIDI editor.
  ON_CALL(reaper, GetCursorPos(_)).WillByDefault([](LPPOINT p) {
    p->x = p->y = 0;
  });
  ON_CALL(reaper, WindowFromPoint(_)).WillByDefault(Return(nullptr));
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  EXPECT_CALL(reaper, GetMediaItemTake_Item(_)).Times(0);

  for (const NamedHandler& cmd : kCommands) {
    SCOPED_TRACE(cmd.name);
    for (int user : {0, 1, 2, -1}) {
      COMMAND_T ct = MakeCommand(user);
      cmd.fn(&ct, 0, 0, 0, nullptr);
    }
  }
}

// A MIDI editor window with no take in it (e.g. after its item was deleted)
// must not be dereferenced.
TEST_F(BrMidiEditorTest, CommandsAreNoOpsWhenEditorHasNoTake) {
  ON_CALL(reaper, MIDIEditor_GetActive()).WillByDefault(Return(kEditor));
  ON_CALL(reaper, MIDIEditor_GetTake(kEditor)).WillByDefault(Return(nullptr));
  ON_CALL(reaper, MIDIEditor_GetMode(kEditor)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, Undo_OnStateChangeEx2(_, _, _, _)).Times(0);
  EXPECT_CALL(reaper, GetMediaItemTake_Item(_)).Times(0);

  for (const NamedHandler& cmd : kCommands) {
    SCOPED_TRACE(cmd.name);
    COMMAND_T ct = MakeCommand(1);
    cmd.fn(&ct, 0, 0, 0, nullptr);
  }
}

// The toggle state is a process-wide flag. It starts off, and the command
// accepts any COMMAND_T without reading it.
TEST_F(BrMidiEditorTest, ToggleHideCCLanesStateStartsOff) {
  COMMAND_T ct = MakeCommand(1);
  EXPECT_EQ(ME_IsToggleHideCCLanesOn(&ct), 0);
}

}  // namespace
