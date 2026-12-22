// Stand-ins for SWS helpers referenced by BR_EnvelopeUtil.cpp.
//
// The real definitions live in BR_Util.cpp, sws_util.cpp and cfillion.cpp,
// which depend on most of the extension and cannot be linked into a standalone
// test. Only the helpers reached by BR_Envelope need a definition here. The bit
// and rounding helpers mirror the BR_Util.cpp implementations.

#include "SwsStubs.h"

// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Util.h"
#include "SnM/SnM_ChunkParserPatcher.h"
#include "WDL/localize/localize.h"
#include "cfillion/cfillion.hpp"
#include "sws_util.h"

bool g_bTrue = true;
bool g_bFalse = false;

// Only referenced by layout code that these tests never reach
int SCROLLBAR_W = 0;

namespace {
bool g_envelopesLocked = false;
}

void SetEnvelopesLocked(bool locked) { g_envelopesLocked = locked; }

bool IsLockingActive() { return g_envelopesLocked; }

bool IsLocked(int) { return g_envelopesLocked; }

int GetBit(int val, int bit) { return (val & 1 << bit) != 0; }

int SetBit(int val, int bit) { return val | 1 << bit; }

int SetBit(int val, int bit, bool set) {
  if (set)
    return SetBit(val, bit);
  else
    return ClearBit(val, bit);
}

int ClearBit(int val, int bit) { return val & ~(1 << bit); }

double Round(double val) {
  return (double)(int)(val + ((val < 0) ? (-0.5) : (0.5)));
}

void AppendLine(WDL_FastString& str, const char* line) {
  str.Append(line);
  str.Append("\n");
}

double EndOfProject(bool, bool) { return 0.0; }

void CenterArrange(double) {}

void MoveArrangeToTarget(double, double) {}

WDL_DLGRET SNM_HookThemeColorsMessage(HWND, UINT, WPARAM, LPARAM, bool) {
  return 0;
}

void CenterDialog(HWND, HWND, HWND) {}

void GetSetArrangeView(ReaProject*, bool, double*, double*) {}

HWND GetArrangeWnd() { return nullptr; }

BOOL CF_GetScrollInfo(HWND, const int, LPSCROLLINFO) { return FALSE; }

int GetTakeEnvHeight(MediaItem_Take*, int*) { return 0; }

int GetTrackEnvHeight(TrackEnvelope*, int*, bool, MediaTrack*) { return 0; }

TrackEnvelope* SWS_GetTakeEnvelopeByName(MediaItem_Take* take, const char* envname) {
  return GetTakeEnvelopeByName(take, envname);
}

TrackEnvelope* SWS_GetTrackEnvelopeByName(MediaTrack* track, const char* envname) {
  return GetTrackEnvelopeByName(track, envname);
}
