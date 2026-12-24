// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_MidiUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"

// Takes live in an in-memory model: notes, CCs and text/sysex events per take,
// items with their takes, and state chunks keyed by object. The MIDI_* fakes
// address events by index, exactly like REAPER does.
//
// Time: 960 PPQ at 120 BPM, so one second is 1920 PPQ.

namespace {

using testing::_;
using testing::NiceMock;
using testing::Return;

constexpr double kPpqPerSecond = 1920.0;
constexpr double kMeasurePpq = 3840.0;

HWND const kEditor = reinterpret_cast<HWND>(0x800);
HWND const kNotesView = reinterpret_cast<HWND>(0x801);
MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x810);

MediaItem* Item(int n) { return reinterpret_cast<MediaItem*>(0x600 + n); }
MediaItem_Take* Take(int n) {
  return reinterpret_cast<MediaItem_Take*>(0x700 + n);
}

class FakeSource : public PCM_source {
 public:
  explicit FakeSource(std::string type = "MIDI") : type_(std::move(type)) {}

  PCM_source* Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  void SetAvailable(bool) override {}
  const char* GetType() override { return type_.c_str(); }
  const char* GetFileName() override { return fileName_.c_str(); }
  bool SetFileName(const char*) override { return false; }
  int GetNumChannels() override { return 1; }
  double GetSampleRate() override { return 0; }
  double GetLength() override { return length_; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override {}
  int LoadState(const char*, ProjectStateContext*) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}
  int Extended(int call, void*, void*, void*) override {
    return call == PCM_SOURCE_EXT_INLINEEDITOR ? inlineEditor_ : 0;
  }

  std::string type_;
  std::string fileName_;  // empty: the source lives in the project
  double length_ = 8;     // seconds
  int inlineEditor_ = 0;
};

struct FakeItem {
  double position = 0;
  double length = 8;
  double beatAttachMode = 0;
  bool loopSrc = false;
  int activeTake = 0;
  std::vector<MediaItem_Take*> takes;
};

struct FakeNote {
  bool selected = false;
  bool muted = false;
  double start = 0;
  double end = 0;
  int chan = 0;
  int pitch = 60;
  int vel = 100;
};

struct FakeCC {
  bool selected = false;
  bool muted = false;
  double ppq = 0;
  int chanMsg = STATUS_CC;
  int chan = 0;
  int msg2 = 0;
  int msg3 = 0;
  int shape = 0;
  double bezTension = 0;
};

struct FakeText {
  bool selected = false;
  bool muted = false;
  double ppq = 0;
  int type = 1;
  std::string msg;
};

struct FakeTake {
  MediaItem* item = nullptr;
  FakeSource source;
  double playrate = 1;
  double startOffs = 0;
  std::vector<FakeNote> notes;
  std::vector<FakeCC> ccs;
  std::vector<FakeText> texts;
};

std::map<MediaItem*, FakeItem> g_items;
std::map<MediaItem_Take*, FakeTake> g_takes;
std::map<void*, std::string> g_chunks;
std::map<HWND, MediaItem_Take*> g_editorTakes;  // MIDIEditor_GetTake()
std::set<int> g_namedPitches;                   // GetTrackMIDINoteNameEx()
HWND g_activeEditor = nullptr;
int g_editorMode = 0;         // MIDIEditor_GetMode()
int g_lastClickedCC = 0x200;  // MIDIEditor_GetSetting_int()

// Window fakes installed over SWELL's GetDlgItem and GetWindowRect.
decltype(GetDlgItem) g_savedGetDlgItem = nullptr;
decltype(GetWindowRect) g_savedGetWindowRect = nullptr;
// Control ID of the MIDI notes view (WndControlIDs::midi_notesView in
// BR_Util.cpp).
const int kMidiNotesViewId = 0x3E9;
HWND FakeGetDlgItem(HWND hwnd, int id) {
  if (hwnd == kEditor && id == kMidiNotesViewId) return kNotesView;
  return nullptr;
}
bool FakeGetWindowRect(HWND hwnd, RECT* r) {
  if (hwnd != kNotesView) return false;
  *r = RECT{0, 0, 100, 400};
  return true;
}

FakeTake* FindTake(MediaItem_Take* take) {
  auto it = g_takes.find(take);
  return it == g_takes.end() ? nullptr : &it->second;
}
FakeItem* FindItem(MediaItem* item) {
  auto it = g_items.find(item);
  return it == g_items.end() ? nullptr : &it->second;
}

// Adds `take` to `item` and returns it. Takes can be modified through g_takes.
MediaItem_Take* AddTake(MediaItem* item, MediaItem_Take* take) {
  g_items[item].takes.push_back(take);
  g_takes[take].item = item;
  return take;
}

template <typename T, typename V>
void Store(T* out, V value) {
  if (out) *out = static_cast<T>(value);
}
template <typename T>
void Assign(const T* in, T& field) {
  if (in) field = *in;
}

// --- Items and takes -------------------------------------------------------

double FakeGetMediaItemInfo_Value(MediaItem* item, const char* name) {
  FakeItem* it = FindItem(item);
  if (!it) return 0;
  if (!strcmp(name, "D_POSITION")) return it->position;
  if (!strcmp(name, "D_LENGTH")) return it->length;
  if (!strcmp(name, "C_BEATATTACHMODE")) return it->beatAttachMode;
  if (!strcmp(name, "B_LOOPSRC")) return it->loopSrc ? 1 : 0;
  return 0;
}
bool FakeSetMediaItemInfo_Value(MediaItem* item, const char* name, double v) {
  FakeItem* it = FindItem(item);
  if (!it) return false;
  if (!strcmp(name, "D_POSITION"))
    it->position = v;
  else if (!strcmp(name, "D_LENGTH"))
    it->length = v;
  else if (!strcmp(name, "C_BEATATTACHMODE"))
    it->beatAttachMode = v;
  else if (!strcmp(name, "B_LOOPSRC"))
    it->loopSrc = v != 0;
  return true;
}
double FakeGetMediaItemTakeInfo_Value(MediaItem_Take* take, const char* name) {
  FakeTake* t = FindTake(take);
  if (!t) return 0;
  if (!strcmp(name, "D_STARTOFFS")) return t->startOffs;
  if (!strcmp(name, "D_PLAYRATE")) return t->playrate;
  return 0;
}
bool FakeSetMediaItemTakeInfo_Value(MediaItem_Take* take, const char* name,
                                    double v) {
  FakeTake* t = FindTake(take);
  if (!t) return false;
  if (!strcmp(name, "D_STARTOFFS"))
    t->startOffs = v;
  else if (!strcmp(name, "D_PLAYRATE"))
    t->playrate = v;
  return true;
}
MediaItem* FakeGetMediaItemTake_Item(MediaItem_Take* take) {
  FakeTake* t = FindTake(take);
  return t ? t->item : nullptr;
}
PCM_source* FakeGetMediaItemTake_Source(MediaItem_Take* take) {
  FakeTake* t = FindTake(take);
  return t ? &t->source : nullptr;
}
MediaTrack* FakeGetMediaItemTake_Track(MediaItem_Take*) { return kTrack; }
int FakeCountTakes(MediaItem* item) {
  FakeItem* it = FindItem(item);
  return it ? static_cast<int>(it->takes.size()) : 0;
}
MediaItem_Take* FakeGetTake(MediaItem* item, int idx) {
  FakeItem* it = FindItem(item);
  if (!it || idx < 0 || idx >= static_cast<int>(it->takes.size()))
    return nullptr;
  return it->takes[idx];
}
MediaItem_Take* FakeGetActiveTake(MediaItem* item) {
  return FakeGetTake(item, FindItem(item) ? FindItem(item)->activeTake : -1);
}
void FakeSetActiveTake(MediaItem_Take* take) {
  FakeTake* t = FindTake(take);
  FakeItem* it = t ? FindItem(t->item) : nullptr;
  if (!it) return;
  for (size_t i = 0; i < it->takes.size(); ++i)
    if (it->takes[i] == take) it->activeTake = static_cast<int>(i);
}
char* FakeGetSetObjectState(void* obj, const char*) {
  auto it = g_chunks.find(obj);
  return it == g_chunks.end() ? nullptr : &it->second[0];
}
const char* FakeGetTrackMIDINoteNameEx(ReaProject*, MediaTrack*, int pitch,
                                       int) {
  return g_namedPitches.count(pitch) ? "name" : nullptr;
}

// --- Time conversion and measures -----------------------------------------

double FakePPQFromProjTime(MediaItem_Take*, double time) {
  return time * kPpqPerSecond;
}
double FakeProjTimeFromPPQ(MediaItem_Take*, double ppq) {
  return ppq / kPpqPerSecond;
}
double FakeStartOfMeasure(MediaItem_Take*, double ppq) {
  return std::floor(ppq / kMeasurePpq) * kMeasurePpq;
}
double FakeEndOfMeasure(MediaItem_Take*, double ppq) {
  return FakeStartOfMeasure(nullptr, ppq) + kMeasurePpq;
}
double FakeTimeToQN(double time) { return time * 2; }

// --- Notes -----------------------------------------------------------------

// The fakes write zeros to out-params of missing events, so callers never read
// uninitialised values. REAPER leaves them untouched; this only keeps the tests
// deterministic when the code under test reads past the last event.
int FakeMIDICountEvts(MediaItem_Take* take, int* notes, int* ccs, int* texts) {
  FakeTake* t = FindTake(take);
  const int n = t ? static_cast<int>(t->notes.size()) : 0;
  const int c = t ? static_cast<int>(t->ccs.size()) : 0;
  const int s = t ? static_cast<int>(t->texts.size()) : 0;
  Store(notes, n);
  Store(ccs, c);
  Store(texts, s);
  return n + c + s;
}
bool FakeMIDIGetNote(MediaItem_Take* take, int idx, bool* sel, bool* mute,
                     double* start, double* end, int* chan, int* pitch,
                     int* vel) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->notes.size())) {
    Store(sel, false);
    Store(mute, false);
    Store(start, 0.0);
    Store(end, 0.0);
    Store(chan, 0);
    Store(pitch, 0);
    Store(vel, 0);
    return false;
  }
  const FakeNote& n = t->notes[idx];
  Store(sel, n.selected);
  Store(mute, n.muted);
  Store(start, n.start);
  Store(end, n.end);
  Store(chan, n.chan);
  Store(pitch, n.pitch);
  Store(vel, n.vel);
  return true;
}
bool FakeMIDISetNote(MediaItem_Take* take, int idx, const bool* sel,
                     const bool* mute, const double* start, const double* end,
                     const int* chan, const int* pitch, const int* vel,
                     const bool*) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->notes.size())) return false;
  FakeNote& n = t->notes[idx];
  Assign(sel, n.selected);
  Assign(mute, n.muted);
  Assign(start, n.start);
  Assign(end, n.end);
  Assign(chan, n.chan);
  Assign(pitch, n.pitch);
  Assign(vel, n.vel);
  return true;
}
bool FakeMIDIInsertNote(MediaItem_Take* take, bool sel, bool mute, double start,
                        double end, int chan, int pitch, int vel, const bool*) {
  FakeTake* t = FindTake(take);
  if (!t) return false;
  t->notes.push_back(FakeNote{sel, mute, start, end, chan, pitch, vel});
  return true;
}
bool FakeMIDIDeleteNote(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->notes.size())) return false;
  t->notes.erase(t->notes.begin() + idx);
  return true;
}
int FakeMIDIEnumSelNotes(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t) return -1;
  for (int i = idx + 1; i < static_cast<int>(t->notes.size()); ++i)
    if (t->notes[i].selected) return i;
  return -1;
}

// --- CCs -------------------------------------------------------------------

bool FakeMIDIGetCC(MediaItem_Take* take, int idx, bool* sel, bool* mute,
                   double* ppq, int* chanMsg, int* chan, int* msg2, int* msg3) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->ccs.size())) {
    Store(sel, false);
    Store(mute, false);
    Store(ppq, 0.0);
    Store(chanMsg, 0);
    Store(chan, 0);
    Store(msg2, 0);
    Store(msg3, 0);
    return false;
  }
  const FakeCC& c = t->ccs[idx];
  Store(sel, c.selected);
  Store(mute, c.muted);
  Store(ppq, c.ppq);
  Store(chanMsg, c.chanMsg);
  Store(chan, c.chan);
  Store(msg2, c.msg2);
  Store(msg3, c.msg3);
  return true;
}
bool FakeMIDISetCC(MediaItem_Take* take, int idx, const bool* sel,
                   const bool* mute, const double* ppq, const int* chanMsg,
                   const int* chan, const int* msg2, const int* msg3,
                   const bool*) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->ccs.size())) return false;
  FakeCC& c = t->ccs[idx];
  Assign(sel, c.selected);
  Assign(mute, c.muted);
  Assign(ppq, c.ppq);
  Assign(chanMsg, c.chanMsg);
  Assign(chan, c.chan);
  Assign(msg2, c.msg2);
  Assign(msg3, c.msg3);
  return true;
}
bool FakeMIDIInsertCC(MediaItem_Take* take, bool sel, bool mute, double ppq,
                      int chanMsg, int chan, int msg2, int msg3) {
  FakeTake* t = FindTake(take);
  if (!t) return false;
  FakeCC c;
  c.selected = sel;
  c.muted = mute;
  c.ppq = ppq;
  c.chanMsg = chanMsg;
  c.chan = chan;
  c.msg2 = msg2;
  c.msg3 = msg3;
  t->ccs.push_back(c);
  return true;
}
bool FakeMIDIDeleteCC(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->ccs.size())) return false;
  t->ccs.erase(t->ccs.begin() + idx);
  return true;
}
bool FakeMIDIGetCCShape(MediaItem_Take* take, int idx, int* shape,
                        double* bez) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->ccs.size())) return false;
  Store(shape, t->ccs[idx].shape);
  Store(bez, t->ccs[idx].bezTension);
  return true;
}
bool FakeMIDISetCCShape(MediaItem_Take* take, int idx, int shape, double bez,
                        const bool*) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->ccs.size())) return false;
  t->ccs[idx].shape = shape;
  t->ccs[idx].bezTension = bez;
  return true;
}
int FakeMIDIEnumSelCC(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t) return -1;
  for (int i = idx + 1; i < static_cast<int>(t->ccs.size()); ++i)
    if (t->ccs[i].selected) return i;
  return -1;
}

// --- Text and sysex events -------------------------------------------------

bool FakeMIDIGetTextSysexEvt(MediaItem_Take* take, int idx, bool* sel,
                             bool* mute, double* ppq, int* type, char* msg,
                             int* msgSz) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->texts.size())) {
    Store(sel, false);
    Store(mute, false);
    Store(ppq, 0.0);
    Store(type, 0);
    Store(msgSz, 0);
    return false;
  }
  const FakeText& e = t->texts[idx];
  Store(sel, e.selected);
  Store(mute, e.muted);
  Store(ppq, e.ppq);
  Store(type, e.type);
  if (msg && msgSz)
    memcpy(msg, e.msg.data(), std::min<size_t>(*msgSz, e.msg.size()));
  Store(msgSz, static_cast<int>(e.msg.size()));
  return true;
}
bool FakeMIDISetTextSysexEvt(MediaItem_Take* take, int idx, const bool* sel,
                             const bool* mute, const double* ppq,
                             const int* type, const char* msg, int msgSz,
                             const bool*) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->texts.size())) return false;
  FakeText& e = t->texts[idx];
  Assign(sel, e.selected);
  Assign(mute, e.muted);
  Assign(ppq, e.ppq);
  Assign(type, e.type);
  if (msg) e.msg.assign(msg, msgSz);
  return true;
}
bool FakeMIDIInsertTextSysexEvt(MediaItem_Take* take, bool sel, bool mute,
                                double ppq, int type, const char* msg,
                                int msgSz) {
  FakeTake* t = FindTake(take);
  if (!t) return false;
  FakeText e;
  e.selected = sel;
  e.muted = mute;
  e.ppq = ppq;
  e.type = type;
  if (msg) e.msg.assign(msg, msgSz);
  t->texts.push_back(e);
  return true;
}
bool FakeMIDIDeleteTextSysexEvt(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t || idx < 0 || idx >= static_cast<int>(t->texts.size())) return false;
  t->texts.erase(t->texts.begin() + idx);
  return true;
}
int FakeMIDIEnumSelTextSysexEvts(MediaItem_Take* take, int idx) {
  FakeTake* t = FindTake(take);
  if (!t) return -1;
  for (int i = idx + 1; i < static_cast<int>(t->texts.size()); ++i)
    if (t->texts[i].selected) return i;
  return -1;
}

// --- Editors ---------------------------------------------------------------

HWND FakeMIDIEditorGetActive() { return g_activeEditor; }
MediaItem_Take* FakeMIDIEditorGetTake(HWND editor) {
  auto it = g_editorTakes.find(editor);
  return it == g_editorTakes.end() ? nullptr : it->second;
}
int FakeMIDIEditorGetMode(HWND) { return g_editorMode; }
int FakeMIDIEditorGetSettingInt(HWND, const char* name) {
  return strcmp(name, "last_clicked_cc_lane") == 0 ? g_lastClickedCC : 0;
}

// --- Chunks ----------------------------------------------------------------

struct LaneSpec {
  int lane;
  int mainHeight;
  int inlineHeight;
};

// The settings BR_MidiEditor::Build() reads from a take's SOURCE block.
struct MidiView {
  std::vector<LaneSpec> lanes;
  double startPos = 0;
  double hZoom = 50;
  int vPosMain = 0, vZoomMain = 0;  // main editor: CFGEDITVIEW tokens 3 and 4
  int vPosInline = 0,
      vZoomInline = 0;       // inline editor: CFGEDITVIEW tokens 7 and 6
  int pianoRoll = 0;         // CFGEDIT token 6
  int drawChannel = 0;       // CFGEDIT token 9 holds drawChannel + 1
  int noteshow = 0;          // CFGEDIT token 18
  int timebase = 0;          // CFGEDIT token 19
  int filterFlags = 0;       // EVTFILTER token 7: bit 0 enabled, bit 2 inverted
  int filterChannels = 0;    // EVTFILTER token 1: 0 means every channel
  int filterEventType = -1;  // EVTFILTER token 2: -1 means every type
  std::string
      extraSource;  // raw lines added to the SOURCE block, e.g. IGNTEMPO
};

// The first take in an item starts at its NAME line; SNM adds the TAKE line
// itself. A TAKE line before NAME would mean a NULL take.
std::string TakeChunkText(const MidiView& v) {
  std::ostringstream out;
  out << "NAME test\n<SOURCE MIDI\nHASDATA 1 960 QN\n" << v.extraSource;
  for (const LaneSpec& l : v.lanes)
    out << "VELLANE " << l.lane << " " << l.mainHeight << " " << l.inlineHeight
        << "\n";
  out << "CFGEDITVIEW " << v.startPos << " " << v.hZoom << " " << v.vPosMain
      << " " << v.vZoomMain << " 0 " << v.vZoomInline << " " << v.vPosInline
      << "\n";
  out << "EVTFILTER " << v.filterChannels << " " << v.filterEventType
      << " 0 0 0 0 " << v.filterFlags << " 0 0 0 0 0 0 0 0 0 0 0\n";
  int cfg[20] = {0};
  cfg[6] = v.pianoRoll;
  cfg[9] = v.drawChannel + 1;
  cfg[18] = v.noteshow;
  cfg[19] = v.timebase;
  out << "CFGEDIT";
  for (int i = 1; i <= 19; ++i) out << " " << cfg[i];
  out << "\n>\n";
  return out.str();
}

// A whole item chunk holding one take, as REAPER writes it.
std::string ItemChunkText(const MidiView& v) {
  return "<ITEM\nPOSITION 0\n" + TakeChunkText(v) + ">\n";
}

// --- Fixture ---------------------------------------------------------------

class BrMidiUtilTest : public testing::Test {
 protected:
  void SetUp() override {
    g_items.clear();
    g_takes.clear();
    g_chunks.clear();
    g_editorTakes.clear();
    g_namedPitches.clear();
    g_activeEditor = nullptr;
    g_editorMode = 0;
    g_lastClickedCC = 0x200;

    g_savedGetDlgItem = GetDlgItem;
    GetDlgItem = &FakeGetDlgItem;
    g_savedGetWindowRect = GetWindowRect;
    GetWindowRect = &FakeGetWindowRect;

    ReaperApiMock::Install(reaper);
    ON_CALL(reaper, GetMediaItemInfo_Value(_, _))
        .WillByDefault(FakeGetMediaItemInfo_Value);
    ON_CALL(reaper, SetMediaItemInfo_Value(_, _, _))
        .WillByDefault(FakeSetMediaItemInfo_Value);
    ON_CALL(reaper, GetMediaItemTakeInfo_Value(_, _))
        .WillByDefault(FakeGetMediaItemTakeInfo_Value);
    ON_CALL(reaper, SetMediaItemTakeInfo_Value(_, _, _))
        .WillByDefault(FakeSetMediaItemTakeInfo_Value);
    ON_CALL(reaper, GetMediaItemTake_Item(_))
        .WillByDefault(FakeGetMediaItemTake_Item);
    ON_CALL(reaper, GetMediaItemTake_Source(_))
        .WillByDefault(FakeGetMediaItemTake_Source);
    ON_CALL(reaper, GetMediaItemTake_Track(_))
        .WillByDefault(FakeGetMediaItemTake_Track);
    ON_CALL(reaper, CountTakes(_)).WillByDefault(FakeCountTakes);
    ON_CALL(reaper, GetTake(_, _)).WillByDefault(FakeGetTake);
    ON_CALL(reaper, GetActiveTake(_)).WillByDefault(FakeGetActiveTake);
    ON_CALL(reaper, SetActiveTake(_)).WillByDefault(FakeSetActiveTake);
    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault(FakeGetSetObjectState);
    ON_CALL(reaper, GetTrackMIDINoteNameEx(_, _, _, _))
        .WillByDefault(FakeGetTrackMIDINoteNameEx);
    ON_CALL(reaper, GetHZoomLevel()).WillByDefault(Return(50.0));
    ON_CALL(reaper, TimeMap_timeToQN(_)).WillByDefault(FakeTimeToQN);
    ON_CALL(reaper, MIDI_GetPPQPosFromProjTime(_, _))
        .WillByDefault(FakePPQFromProjTime);
    ON_CALL(reaper, MIDI_GetProjTimeFromPPQPos(_, _))
        .WillByDefault(FakeProjTimeFromPPQ);
    ON_CALL(reaper, MIDI_GetPPQPos_StartOfMeasure(_, _))
        .WillByDefault(FakeStartOfMeasure);
    ON_CALL(reaper, MIDI_GetPPQPos_EndOfMeasure(_, _))
        .WillByDefault(FakeEndOfMeasure);
    ON_CALL(reaper, MIDI_CountEvts(_, _, _, _))
        .WillByDefault(FakeMIDICountEvts);
    ON_CALL(reaper, MIDI_GetNote(_, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIGetNote);
    ON_CALL(reaper, MIDI_SetNote(_, _, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDISetNote);
    ON_CALL(reaper, MIDI_InsertNote(_, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIInsertNote);
    ON_CALL(reaper, MIDI_DeleteNote(_, _)).WillByDefault(FakeMIDIDeleteNote);
    ON_CALL(reaper, MIDI_EnumSelNotes(_, _))
        .WillByDefault(FakeMIDIEnumSelNotes);
    ON_CALL(reaper, MIDI_GetCC(_, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIGetCC);
    ON_CALL(reaper, MIDI_SetCC(_, _, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDISetCC);
    ON_CALL(reaper, MIDI_InsertCC(_, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIInsertCC);
    ON_CALL(reaper, MIDI_DeleteCC(_, _)).WillByDefault(FakeMIDIDeleteCC);
    ON_CALL(reaper, MIDI_GetCCShape(_, _, _, _))
        .WillByDefault(FakeMIDIGetCCShape);
    ON_CALL(reaper, MIDI_SetCCShape(_, _, _, _, _))
        .WillByDefault(FakeMIDISetCCShape);
    ON_CALL(reaper, MIDI_EnumSelCC(_, _)).WillByDefault(FakeMIDIEnumSelCC);
    ON_CALL(reaper, MIDI_GetTextSysexEvt(_, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIGetTextSysexEvt);
    ON_CALL(reaper, MIDI_SetTextSysexEvt(_, _, _, _, _, _, _, _, _))
        .WillByDefault(FakeMIDISetTextSysexEvt);
    ON_CALL(reaper, MIDI_InsertTextSysexEvt(_, _, _, _, _, _, _))
        .WillByDefault(FakeMIDIInsertTextSysexEvt);
    ON_CALL(reaper, MIDI_DeleteTextSysexEvt(_, _))
        .WillByDefault(FakeMIDIDeleteTextSysexEvt);
    ON_CALL(reaper, MIDI_EnumSelTextSysexEvts(_, _))
        .WillByDefault(FakeMIDIEnumSelTextSysexEvts);
    ON_CALL(reaper, MIDIEditor_GetActive())
        .WillByDefault(FakeMIDIEditorGetActive);
    ON_CALL(reaper, MIDIEditor_GetTake(_)).WillByDefault(FakeMIDIEditorGetTake);
    ON_CALL(reaper, MIDIEditor_GetMode(_)).WillByDefault(FakeMIDIEditorGetMode);
    ON_CALL(reaper, MIDIEditor_GetSetting_int(_, _))
        .WillByDefault(FakeMIDIEditorGetSettingInt);

    // Item 1 holds take 1 (MIDI, in project) and sits at 1 s for 8 s.
    g_items[Item(1)].position = 1;
    AddTake(Item(1), Take(1));
  }

  void TearDown() override {
    GetDlgItem = g_savedGetDlgItem;
    GetWindowRect = g_savedGetWindowRect;
    ReaperApiMock::Uninstall();
  }

  // Gives Take(1) the chunk for `view`, and maps `editor` to it.
  void UseView(const MidiView& view, HWND editor = nullptr) {
    g_chunks[Item(1)] = ItemChunkText(view);
    if (editor) g_editorTakes[editor] = Take(1);
  }

  NiceMock<ReaperApiMock> reaper;
};

// --- Pure helpers ----------------------------------------------------------

TEST(BrMidiUtilPureTest, IsMidiNoteBlackMarksBlackKeysOnly) {
  for (int note = 0; note < 128; ++note) {
    const int pc = note % 12;
    const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    EXPECT_EQ(IsMidiNoteBlack(note), black) << "note " << note;
  }
  EXPECT_FALSE(IsMidiNoteBlack(60));  // C4
  EXPECT_TRUE(IsMidiNoteBlack(61));   // C#4
}

TEST(BrMidiUtilPureTest, IsVelLaneValidCoversVelocityThroughOffVelocity) {
  EXPECT_TRUE(IsVelLaneValid(CC_VELOCITY));
  EXPECT_TRUE(IsVelLaneValid(0));
  EXPECT_TRUE(IsVelLaneValid(CC_VELOCITY_OFF));
  EXPECT_FALSE(IsVelLaneValid(CC_VELOCITY - 1));
  EXPECT_FALSE(IsVelLaneValid(CC_VELOCITY_OFF + 1));
}

TEST(BrMidiUtilPureTest, ConvertLaneToStatusMsgMapsLanesToStatusBytes) {
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_VELOCITY), STATUS_NOTE_ON);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_VELOCITY_OFF), STATUS_NOTE_OFF);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_PITCH), STATUS_PITCH);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_PROGRAM), STATUS_PROGRAM);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_CHANNEL_PRESSURE),
            STATUS_CHANNEL_PRESSURE);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_BANK_SELECT), STATUS_PROGRAM);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_SYSEX), STATUS_SYS);
  EXPECT_EQ(ConvertLaneToStatusMsg(0), STATUS_CC);
  EXPECT_EQ(ConvertLaneToStatusMsg(7), STATUS_CC);
  EXPECT_EQ(ConvertLaneToStatusMsg(127), STATUS_CC);
  EXPECT_EQ(ConvertLaneToStatusMsg(CC_14BIT_START), STATUS_CC);
  EXPECT_EQ(ConvertLaneToStatusMsg(-2), 0);  // not a lane
}

TEST(BrMidiUtilPureTest, MapVelLaneToReaScriptCCUsesReaScriptScheme) {
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_VELOCITY), 0x200);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_VELOCITY_OFF), 0x207);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_NOTATION_EVENTS), 0x208);
  EXPECT_EQ(MapVelLaneToReaScriptCC(0), 0);
  EXPECT_EQ(MapVelLaneToReaScriptCC(127), 127);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_PITCH), 0x201);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_SYSEX), 0x206);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_14BIT_START), 0x100);
  EXPECT_EQ(MapVelLaneToReaScriptCC(CC_14BIT_START + 31), 0x11F);
  EXPECT_EQ(MapVelLaneToReaScriptCC(-2), -1);
  EXPECT_EQ(MapVelLaneToReaScriptCC(168), -1);
}

TEST(BrMidiUtilPureTest, MapReaScriptCCToVelLaneInvertsTheMapping) {
  EXPECT_EQ(MapReaScriptCCToVelLane(0x200), CC_VELOCITY);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x207), CC_VELOCITY_OFF);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x208), CC_NOTATION_EVENTS);
  EXPECT_EQ(MapReaScriptCCToVelLane(0), 0);
  EXPECT_EQ(MapReaScriptCCToVelLane(127), 127);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x201), CC_PITCH);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x206), CC_SYSEX);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x100), CC_14BIT_START);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x11F), CC_14BIT_START + 31);
  EXPECT_EQ(MapReaScriptCCToVelLane(0x120), -2);  // not a 14-bit CC
  EXPECT_EQ(MapReaScriptCCToVelLane(0x209), -2);
  EXPECT_EQ(MapReaScriptCCToVelLane(-1), -2);
}

TEST(BrMidiUtilPureTest, VelLaneRoundTripsThroughReaScriptCC) {
  for (int lane = CC_VELOCITY; lane <= CC_VELOCITY_OFF; ++lane)
    EXPECT_EQ(MapReaScriptCCToVelLane(MapVelLaneToReaScriptCC(lane)), lane)
        << "lane " << lane;
}

// Writes `bytes` to a file in the working directory and returns its name.
std::string WriteFile(const char* name, const std::string& bytes) {
  FILE* f = fopen(name, "wb");
  EXPECT_NE(f, nullptr);
  if (f) {
    fwrite(bytes.data(), 1, bytes.size(), f);
    fclose(f);
  }
  return name;
}

TEST(BrMidiUtilPureTest, GetMIDIFilePPQReadsDivisionFromHeader) {
  // MThd, header length 6, format 1, 2 tracks, division 480 (0x01E0).
  const std::string name =
      WriteFile("br_midi_util_test_ppq.mid",
                std::string("MThd\0\0\0\x06\0\x01\0\x02\x01\xE0", 14));
  EXPECT_EQ(GetMIDIFilePPQ(name.c_str()), 480);
  remove(name.c_str());
}

TEST(BrMidiUtilPureTest, GetMIDIFilePPQReturnsZeroForNonMidiOrMissingFile) {
  const std::string name =
      WriteFile("br_midi_util_test_riff.mid",
                std::string("RIFF\0\0\0\x06\0\x01\0\x02\x01\xE0", 14));
  EXPECT_EQ(GetMIDIFilePPQ(name.c_str()), 0);
  remove(name.c_str());
  EXPECT_EQ(GetMIDIFilePPQ("br_midi_util_test_missing.mid"), 0);
}

// --- MIDI take helpers -----------------------------------------------------

TEST_F(BrMidiUtilTest, IsMidiAcceptsMidiSourcesOnly) {
  bool inProject = true;
  EXPECT_TRUE(IsMidi(Take(1), &inProject));
  EXPECT_TRUE(inProject);

  g_takes[Take(1)].source.fileName_ = "/media/song.mid";
  EXPECT_TRUE(IsMidi(Take(1), &inProject));
  EXPECT_FALSE(inProject);

  g_takes[Take(1)].source.type_ = "MIDIPOOL";
  EXPECT_TRUE(IsMidi(Take(1)));

  g_takes[Take(1)].source.type_ = "WAVE";
  EXPECT_FALSE(IsMidi(Take(1), &inProject));
  EXPECT_FALSE(inProject);

  EXPECT_FALSE(IsMidi(Take(9)));  // unknown take has no source
}

TEST_F(BrMidiUtilTest, IsOpenInInlineEditorNeedsActiveInProjectMidi) {
  // Take(1) is the item's active take by default.
  EXPECT_FALSE(
      IsOpenInInlineEditor(Take(1)));  // source reports no inline editor

  g_takes[Take(1)].source.inlineEditor_ = 1;
  EXPECT_TRUE(IsOpenInInlineEditor(Take(1)));

  // A second take that is not active has no inline editor open.
  AddTake(Item(1), Take(2));
  EXPECT_FALSE(IsOpenInInlineEditor(Take(2)));
  g_items[Item(1)].activeTake = 1;
  g_takes[Take(2)].source.inlineEditor_ = 1;
  EXPECT_TRUE(IsOpenInInlineEditor(Take(2)));
  EXPECT_FALSE(IsOpenInInlineEditor(Take(1)));

  g_takes[Take(2)].source.fileName_ = "/media/song.mid";  // not in the project
  EXPECT_FALSE(IsOpenInInlineEditor(Take(2)));
}

TEST_F(BrMidiUtilTest, GetSelectedNotesReturnsSelectedIndices) {
  FakeTake& t = g_takes[Take(1)];
  for (bool sel : {false, true, false, true}) t.notes.push_back(FakeNote{sel});
  EXPECT_THAT(GetSelectedNotes(Take(1)), testing::ElementsAre(1, 3));
  EXPECT_TRUE(GetSelectedNotes(Take(9)).empty());
}

TEST_F(BrMidiUtilTest, AreAllNotesUnselectedChecksEveryNote) {
  EXPECT_TRUE(AreAllNotesUnselected(Take(1)));  // no notes at all

  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false});
  t.notes.push_back(FakeNote{false});
  EXPECT_TRUE(AreAllNotesUnselected(Take(1)));

  t.notes[1].selected = true;
  EXPECT_FALSE(AreAllNotesUnselected(Take(1)));

  t.notes[1].selected = false;
  t.notes[0].selected = true;  // first note alone is enough to fail
  EXPECT_FALSE(AreAllNotesUnselected(Take(1)));
}

TEST_F(BrMidiUtilTest, MuteUnselectedNotesReturnsPreviousMuteStates) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{true, false});
  t.notes.push_back(FakeNote{false, false});
  t.notes.push_back(FakeNote{false, true});

  EXPECT_THAT(MuteUnselectedNotes(Take(1)), testing::ElementsAre(0, 0, 1));
  EXPECT_FALSE(t.notes[0].muted);  // selected notes keep their state
  EXPECT_TRUE(t.notes[1].muted);
  EXPECT_TRUE(t.notes[2].muted);
}

TEST_F(BrMidiUtilTest, SetMutedNotesWritesOnlyTheGivenRange) {
  FakeTake& t = g_takes[Take(1)];
  for (int i = 0; i < 4; ++i) t.notes.push_back(FakeNote{});
  SetMutedNotes(Take(1), {1, 0, 1});
  EXPECT_TRUE(t.notes[0].muted);
  EXPECT_FALSE(t.notes[1].muted);
  EXPECT_TRUE(t.notes[2].muted);
  EXPECT_FALSE(t.notes[3].muted);  // beyond the vector: untouched
}

TEST_F(BrMidiUtilTest, SetSelectedNotesReplacesSelectionWhenUnselectingOthers) {
  FakeTake& t = g_takes[Take(1)];
  for (bool sel : {true, true, true, true}) t.notes.push_back(FakeNote{sel});
  SetSelectedNotes(Take(1), {1, 3}, true);
  EXPECT_FALSE(t.notes[0].selected);
  EXPECT_TRUE(t.notes[1].selected);
  EXPECT_FALSE(t.notes[2].selected);
  EXPECT_TRUE(t.notes[3].selected);
}

TEST_F(BrMidiUtilTest, SetSelectedNotesKeepsOtherSelectionsWhenNotUnselecting) {
  FakeTake& t = g_takes[Take(1)];
  for (bool sel : {true, false, true, false}) t.notes.push_back(FakeNote{sel});
  SetSelectedNotes(Take(1), {1}, false);
  EXPECT_TRUE(t.notes[0].selected);
  EXPECT_TRUE(t.notes[1].selected);
  EXPECT_TRUE(t.notes[2].selected);
  EXPECT_FALSE(t.notes[3].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsClearsOnlyTheGivenCCLane) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 7, 0});
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 10, 0});
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 7, 0});
  UnselectAllEvents(Take(1), 7);
  EXPECT_FALSE(t.ccs[0].selected);
  EXPECT_TRUE(t.ccs[1].selected);
  EXPECT_FALSE(t.ccs[2].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsHandlesBankProgramAndPitchLanes) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_PROGRAM});
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_PITCH});
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CHANNEL_PRESSURE});

  UnselectAllEvents(Take(1),
                    CC_BANK_SELECT);  // bank select lane edits program events
  EXPECT_FALSE(t.ccs[0].selected);
  EXPECT_TRUE(t.ccs[1].selected);

  UnselectAllEvents(Take(1), CC_PITCH);
  EXPECT_FALSE(t.ccs[1].selected);
  EXPECT_TRUE(t.ccs[2].selected);

  UnselectAllEvents(Take(1), CC_CHANNEL_PRESSURE);
  EXPECT_FALSE(t.ccs[2].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsClearsNotesForVelocityLane) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{true});
  t.notes.push_back(FakeNote{true});
  UnselectAllEvents(Take(1), CC_VELOCITY);
  EXPECT_FALSE(t.notes[0].selected);
  EXPECT_FALSE(t.notes[1].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsSplitsTextAndSysexLanes) {
  FakeTake& t = g_takes[Take(1)];
  t.texts.push_back(FakeText{true, false, 0, 1, "text"});   // text event
  t.texts.push_back(FakeText{true, false, 0, -1, "\xF0"});  // sysex

  UnselectAllEvents(Take(1), CC_TEXT_EVENTS);
  EXPECT_FALSE(t.texts[0].selected);
  EXPECT_TRUE(t.texts[1].selected);

  t.texts[0].selected = true;
  UnselectAllEvents(Take(1), CC_SYSEX);
  EXPECT_TRUE(t.texts[0].selected);
  EXPECT_FALSE(t.texts[1].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsClearsBothFourteenBitHalves) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 0, 0});  // MSB of lane 0
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 1, 0});  // unrelated
  t.ccs.push_back(
      FakeCC{true, false, 0, STATUS_CC, 0, 32, 0});  // LSB of lane 0
  UnselectAllEvents(Take(1), CC_14BIT_START);
  EXPECT_FALSE(t.ccs[0].selected);
  EXPECT_TRUE(t.ccs[1].selected);
  EXPECT_FALSE(t.ccs[2].selected);
}

TEST_F(BrMidiUtilTest, UnselectAllEventsIgnoresNullTake) {
  UnselectAllEvents(nullptr, 7);  // must not touch anything
  SUCCEED();
}

TEST_F(BrMidiUtilTest, DeleteEventsInLaneRemovesMatchingCCs) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{false, false, 100, STATUS_CC, 0, 7, 0});
  t.ccs.push_back(FakeCC{true, false, 500, STATUS_CC, 0, 7, 0});
  t.ccs.push_back(FakeCC{false, false, 900, STATUS_CC, 0, 10, 0});

  // Range 200..600 contains only the selected CC7 at 500.
  EXPECT_TRUE(DeleteEventsInLane(Take(1), 7, false, 200, 600, true));
  ASSERT_EQ(t.ccs.size(), 2u);
  EXPECT_EQ(t.ccs[0].ppq, 100);
  EXPECT_EQ(t.ccs[1].msg2, 10);

  // Selected-only with no range: the remaining CC7 at 100 is unselected, so
  // nothing goes.
  EXPECT_FALSE(DeleteEventsInLane(Take(1), 7, true, 0, 0, false));
  EXPECT_EQ(t.ccs.size(), 2u);
}

TEST_F(BrMidiUtilTest, DeleteEventsInLaneReportsNothingDeleted) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 10, 0});
  EXPECT_FALSE(DeleteEventsInLane(Take(1), 7, false, 0, 0, false));
  EXPECT_EQ(t.ccs.size(), 1u);
}

// BUG (BR_MidiUtil.cpp, DeleteEventsInLane): for 14-bit lanes lane2 is computed
// as `lane + 32` (166 for lane 134) instead of `lane1 + 32`, so the LSB (CC 32)
// is never deleted. Disabled until that is fixed; see UnselectAllEvents for the
// correct arithmetic.
TEST_F(BrMidiUtilTest,
       DISABLED_DeleteEventsInLaneRemovesBothHalvesOfFourteenBitLane) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 0, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 1, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 32, 0});
  EXPECT_TRUE(DeleteEventsInLane(Take(1), CC_14BIT_START, false, 0, 0, false));
  ASSERT_EQ(t.ccs.size(), 1u);
  EXPECT_EQ(t.ccs[0].msg2, 1);
}

TEST_F(BrMidiUtilTest, DeleteEventsInLaneRemovesPitchBendEvents) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_PITCH, 0, 0, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 7, 0});
  EXPECT_TRUE(DeleteEventsInLane(Take(1), CC_PITCH, false, 0, 0, false));
  ASSERT_EQ(t.ccs.size(), 1u);
  EXPECT_EQ(t.ccs[0].chanMsg, STATUS_CC);
}

TEST_F(BrMidiUtilTest, DeleteEventsInLaneSplitsSysexFromText) {
  FakeTake& t = g_takes[Take(1)];
  t.texts.push_back(FakeText{false, false, 0, -1, "\xF0"});  // sysex
  t.texts.push_back(FakeText{false, false, 0, 1, "text"});   // text
  EXPECT_TRUE(DeleteEventsInLane(Take(1), CC_SYSEX, false, 0, 0, false));
  ASSERT_EQ(t.texts.size(), 1u);
  EXPECT_EQ(t.texts[0].type, 1);

  EXPECT_TRUE(DeleteEventsInLane(Take(1), CC_TEXT_EVENTS, false, 0, 0, false));
  EXPECT_TRUE(t.texts.empty());
}

TEST_F(BrMidiUtilTest, FindFirstNoteAndSelectedHelpersWithoutFilter) {
  EXPECT_EQ(FindFirstNote(Take(9), nullptr), -1);  // unknown take has no events

  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false});
  t.notes.push_back(FakeNote{true});
  t.notes.push_back(FakeNote{true});
  EXPECT_EQ(FindFirstNote(Take(1), nullptr), 0);
  EXPECT_EQ(FindFirstSelectedNote(Take(1), nullptr), 1);
  t.notes[1].selected = false;
  t.notes[2].selected = false;
  EXPECT_EQ(FindFirstSelectedNote(Take(1), nullptr), -1);
}

TEST_F(BrMidiUtilTest, FindFirstSelectedCCWithoutFilter) {
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 7, 0});
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 10, 0});
  EXPECT_EQ(FindFirstSelectedCC(Take(1), nullptr), 1);
  t.ccs[1].selected = false;
  EXPECT_EQ(FindFirstSelectedCC(Take(1), nullptr), -1);
}

TEST_F(BrMidiUtilTest, GetMidiSourceLengthPPQUsesSourceLength) {
  g_takes[Take(1)].source.length_ = 2;  // seconds
  bool isMidi = false;
  // Item starts at 1 s, so source spans 1 s to 3 s: 2 s = 3840 PPQ.
  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(Take(1), false, &isMidi),
                   2 * kPpqPerSecond);
  EXPECT_TRUE(isMidi);

  g_takes[Take(1)].source.type_ = "WAVE";
  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(Take(1), false, &isMidi), 0);
  EXPECT_FALSE(isMidi);

  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(nullptr, false), 0);
}

TEST_F(BrMidiUtilTest, GetOriginalPpqPosIsIdentityWithoutLooping) {
  g_items[Item(1)].length = 2;  // item 1 s to 3 s
  bool looped = true;
  double visStart = -1, visEnd = -1;
  EXPECT_DOUBLE_EQ(
      GetOriginalPpqPos(Take(1), 1000, &looped, &visStart, &visEnd), 1000);
  EXPECT_FALSE(looped);
  EXPECT_DOUBLE_EQ(visStart, 1 * kPpqPerSecond);
  EXPECT_DOUBLE_EQ(visEnd, 3 * kPpqPerSecond);
}

TEST_F(BrMidiUtilTest, GetOriginalPpqPosRejectsNonMidiTake) {
  g_takes[Take(1)].source.type_ = "WAVE";
  bool looped = true;
  double visStart = -1, visEnd = -1;
  EXPECT_DOUBLE_EQ(
      GetOriginalPpqPos(Take(1), 1000, &looped, &visStart, &visEnd), 0);
  EXPECT_FALSE(looped);
  EXPECT_DOUBLE_EQ(visStart, 0);
  EXPECT_DOUBLE_EQ(visEnd, 0);
}

TEST_F(BrMidiUtilTest, EffectiveMidiTakeStartUsesEarliestEvent) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 1920, 2000});  // 1.0 s
  t.ccs.push_back(FakeCC{false, false, 960});             // 0.5 s
  t.texts.push_back(FakeText{false, false, 480, 1});      // 0.25 s
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), false, false, false),
                   480 / kPpqPerSecond);
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), false, true, false),
                   960 / kPpqPerSecond);
}

TEST_F(BrMidiUtilTest, EffectiveMidiTakeStartSkipsMutedEventsWhenAsked) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, true, 480, 500});  // muted, earliest
  t.notes.push_back(FakeNote{false, false, 1920, 2000});
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), false, false, false),
                   480 / kPpqPerSecond);
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), true, false, false),
                   1920 / kPpqPerSecond);
}

TEST_F(BrMidiUtilTest, EffectiveMidiTakeStartFallsBackToItemPosition) {
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), false, false, false), 1);
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(nullptr, false, false, false), 0);
}

TEST_F(BrMidiUtilTest, EffectiveMidiTakeEndUsesLatestEvent) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 3840});
  t.notes.push_back(FakeNote{false, false, 0, 1920});
  t.ccs.push_back(FakeCC{false, false, 4800});  // past the last note end
  // CC ends one PPQ after its position so the event is included.
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeEnd(Take(1), false, false, false),
                   4801 / kPpqPerSecond);
}

// An empty take ends at 0, not at the item position as EffectiveMidiTakeStart
// does. Encoded as current behaviour; see the report on BR_MidiUtil.cpp.
TEST_F(BrMidiUtilTest, EffectiveMidiTakeEndOfEmptyTakeIsZero) {
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeEnd(Take(1), false, false, false), 0);
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeEnd(nullptr, false, false, false), 0);
}

TEST_F(BrMidiUtilTest, GetUsedCCLanesReportsLanesOfVisibleEvents) {
  MidiView view;
  UseView(view, kEditor);
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 7, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 10, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_PITCH, 0, 0, 0});
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_PROGRAM, 0, 0, 0});
  t.notes.push_back(FakeNote{});
  t.texts.push_back(FakeText{false, false, 0, -1, "\xF0"});
  t.texts.push_back(FakeText{false, false, 0, 1, "hi"});

  EXPECT_THAT(
      GetUsedCCLanes(kEditor, 0, false),
      testing::UnorderedElementsAre(7, 10, CC_PITCH, CC_PROGRAM, CC_BANK_SELECT,
                                    CC_VELOCITY, CC_SYSEX, CC_TEXT_EVENTS));
  // Only selected events: just the CC7 event.
  EXPECT_THAT(GetUsedCCLanes(kEditor, 0, true), testing::ElementsAre(7));
}

TEST_F(BrMidiUtilTest, GetUsedCCLanesIsEmptyWithoutTake) {
  EXPECT_TRUE(GetUsedCCLanes(kEditor, 0, false).empty());
}

TEST_F(BrMidiUtilTest, GetLastClickedVelLaneMapsEditorSetting) {
  EXPECT_EQ(GetLastClickedVelLane(nullptr), -2);
  g_lastClickedCC = 7;
  EXPECT_EQ(GetLastClickedVelLane(kEditor), 7);
  g_lastClickedCC = 0x200;
  EXPECT_EQ(GetLastClickedVelLane(kEditor), CC_VELOCITY);
}

TEST_F(BrMidiUtilTest, GetMaxCCLanesFullHeightUsesNotesViewHeight) {
  EXPECT_EQ(GetMaxCCLanesFullHeight(nullptr), 0);  // no notes view
  g_editorMode = -1;
  EXPECT_EQ(GetMaxCCLanesFullHeight(kEditor), 0);
  g_editorMode = 0;
  // Notes view is 400 px: 400 - MIDI_RULER_H - MIDI_MIN_NOTE_VIEW_H.
  EXPECT_EQ(GetMaxCCLanesFullHeight(kEditor),
            400 - MIDI_RULER_H - MIDI_MIN_NOTE_VIEW_H);
}

TEST_F(BrMidiUtilTest, MouseCursorPositionIsUnknownWithoutEditor) {
  EXPECT_DOUBLE_EQ(ME_PositionAtMouseCursor(true, true), -1);
  EXPECT_DOUBLE_EQ(ME_PositionAtMouseCursor(false, false), -1);
}

// --- BR_MidiItemTimePos ----------------------------------------------------

TEST_F(BrMidiUtilTest, ItemTimePosRestoresPositionLengthAndTimebase) {
  FakeItem& item = g_items[Item(1)];
  item.position = 2;
  item.length = 4;
  item.beatAttachMode = 1;
  // Restore only repositions takes that hold MIDI events, so give the take one.
  g_takes[Take(1)].notes.push_back(FakeNote{});

  BR_MidiItemTimePos saved(Item(1));

  // Simulate editing the item after saving.
  item.position = 5;
  item.length = 1;
  item.beatAttachMode = 0;

  saved.Restore();
  EXPECT_DOUBLE_EQ(item.position, 2);
  EXPECT_DOUBLE_EQ(item.length, 4);
  EXPECT_DOUBLE_EQ(item.beatAttachMode, 1);
}

TEST_F(BrMidiUtilTest, ItemTimePosRestoresEventsShiftedByOffset) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{true, false, 960, 1920, 0, 60, 90});
  t.ccs.push_back(FakeCC{false, true, 480, STATUS_CC, 1, 7, 64, 2, 0.25});
  t.texts.push_back(FakeText{false, false, 240, -1, "\xF0\x7D"});

  BR_MidiItemTimePos saved(Item(1));

  // Events move during editing; Restore puts them back where they were.
  t.notes.clear();
  t.ccs.clear();
  t.texts.clear();
  saved.Restore(0);

  ASSERT_EQ(t.notes.size(), 1u);
  EXPECT_DOUBLE_EQ(t.notes[0].start, 960);
  EXPECT_DOUBLE_EQ(t.notes[0].end, 1920);
  EXPECT_EQ(t.notes[0].pitch, 60);
  EXPECT_EQ(t.notes[0].vel, 90);
  EXPECT_TRUE(t.notes[0].selected);

  ASSERT_EQ(t.ccs.size(), 1u);
  EXPECT_DOUBLE_EQ(t.ccs[0].ppq, 480);
  EXPECT_EQ(t.ccs[0].msg2, 7);
  EXPECT_EQ(t.ccs[0].shape, 2);
  EXPECT_DOUBLE_EQ(t.ccs[0].bezTension, 0.25);
  EXPECT_TRUE(t.ccs[0].muted);

  ASSERT_EQ(t.texts.size(), 1u);
  EXPECT_EQ(t.texts[0].msg, std::string("\xF0\x7D", 2));
}

TEST_F(BrMidiUtilTest, ItemTimePosRestoreShiftsEventsByTimeOffset) {
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 960, 1920});

  BR_MidiItemTimePos saved(Item(1));
  saved.Restore(1.0);  // one second is 1920 PPQ

  ASSERT_EQ(t.notes.size(), 1u);
  EXPECT_NEAR(t.notes[0].start, 960 + kPpqPerSecond, 1e-9);
  EXPECT_NEAR(t.notes[0].end, 1920 + kPpqPerSecond, 1e-9);
}

// --- BR_MidiEditor: construction and state ---------------------------------

TEST_F(BrMidiUtilTest, DefaultEditorIsInvalidWithoutActiveEditor) {
  BR_MidiEditor editor;
  EXPECT_FALSE(editor.IsValid());
  EXPECT_EQ(editor.GetEditor(), nullptr);
  EXPECT_EQ(editor.GetActiveTake(), nullptr);
  EXPECT_EQ(editor.GetPPQ(), -1);
  EXPECT_EQ(editor.GetLastClickedCCLane(), -666);
  // CountCCLanes() is not asserted: m_ccLanesCount is uninitialised when
  // Build() is skipped.
  EXPECT_TRUE(editor.GetUsedNamedNotes().empty());
}

TEST_F(BrMidiUtilTest, NullTakeEditorIsInvalid) {
  BR_MidiEditor editor(static_cast<MediaItem_Take*>(nullptr));
  EXPECT_FALSE(editor.IsValid());
  EXPECT_EQ(editor.GetActiveTake(), nullptr);
}

TEST_F(BrMidiUtilTest, InlineEditorReadsViewAndLaneSettings) {
  MidiView view;
  view.lanes = {{7, 64, 40},
                {1, 64, 0}};  // inline height 0 falls back to the divider
  view.startPos = 1.5;
  view.hZoom = 33;
  view.vPosInline = 5;
  view.vZoomInline = 3;
  view.pianoRoll = 2;
  view.drawChannel = 4;
  view.noteshow = SHOW_ALL_NOTES;
  view.timebase = PROJECT_BEATS;  // inline editors always use PROJECT_SYNC
  UseView(view);

  BR_MidiEditor editor(Take(1));
  ASSERT_TRUE(editor.IsValid());
  EXPECT_EQ(editor.GetActiveTake(), Take(1));
  EXPECT_EQ(editor.GetEditor(), nullptr);
  EXPECT_EQ(editor.GetPPQ(), 960);
  EXPECT_DOUBLE_EQ(editor.GetStartPos(), 1);  // inline uses the item position
  EXPECT_DOUBLE_EQ(editor.GetHZoom(), 50);    // and the global horizontal zoom
  EXPECT_EQ(editor.GetVPos(), 5);
  EXPECT_EQ(editor.GetVZoom(), 3);
  EXPECT_EQ(editor.GetPianoRoll(), 0);  // no piano roll inline
  EXPECT_EQ(editor.GetDrawChannel(), 4);
  EXPECT_EQ(editor.GetNoteshow(), SHOW_ALL_NOTES);
  EXPECT_EQ(editor.GetTimebase(), PROJECT_SYNC);
  EXPECT_EQ(editor.GetLastClickedCCLane(),
            -666);  // only set for the main editor
}

TEST_F(BrMidiUtilTest, InlineEditorCCLanesFollowChunkOrder) {
  MidiView view;
  view.lanes = {{7, 64, 40}, {1, 64, 0}, {CC_PITCH, 30, 20}};
  UseView(view);

  BR_MidiEditor editor(Take(1));
  ASSERT_TRUE(editor.IsValid());
  EXPECT_EQ(editor.CountCCLanes(), 3);
  EXPECT_EQ(editor.GetCCLane(0), 7);
  EXPECT_EQ(editor.GetCCLane(1), 1);
  EXPECT_EQ(editor.GetCCLane(2), CC_PITCH);
  EXPECT_EQ(editor.GetCCLane(3), -1);
  EXPECT_EQ(editor.GetCCLane(-1), -1);

  EXPECT_EQ(editor.GetCCLaneHeight(0), 40);
  EXPECT_EQ(editor.GetCCLaneHeight(1), INLINE_MIDI_LANE_DIVIDER_H);
  EXPECT_EQ(editor.GetCCLaneHeight(2), 20);
  EXPECT_EQ(editor.GetCCLaneHeight(3), -1);

  EXPECT_EQ(editor.FindCCLane(1), 1);
  EXPECT_EQ(editor.FindCCLane(99), -1);
  EXPECT_TRUE(editor.IsCCLaneVisible(CC_PITCH));
  EXPECT_FALSE(editor.IsCCLaneVisible(10));

  // Inline editors do not add the scrollbar offset.
  const int full = 40 + INLINE_MIDI_LANE_DIVIDER_H + 20;
  EXPECT_EQ(editor.GetCCLanesFullheight(false), full);
  EXPECT_EQ(editor.GetCCLanesFullheight(true), full);
}

TEST_F(BrMidiUtilTest, MainEditorReadsSettingsAndLastClickedLane) {
  MidiView view;
  view.lanes = {{7, 64, 0}, {CC_VELOCITY, 30, 0}};
  view.startPos = 1.5;
  view.hZoom = 80;
  view.vPosMain = 7;
  view.vZoomMain = 9;
  view.pianoRoll = 2;
  view.drawChannel = 3;
  view.noteshow = HIDE_UNUSED_NOTES;
  view.timebase = PROJECT_TIME;
  UseView(view, kEditor);
  g_lastClickedCC = 7;

  BR_MidiEditor editor(kEditor);
  ASSERT_TRUE(editor.IsValid());
  EXPECT_EQ(editor.GetEditor(), kEditor);
  EXPECT_EQ(editor.GetActiveTake(), Take(1));
  EXPECT_DOUBLE_EQ(editor.GetStartPos(), 1.5);
  EXPECT_DOUBLE_EQ(editor.GetHZoom(), 80);
  EXPECT_EQ(editor.GetVPos(), 7);
  EXPECT_EQ(editor.GetVZoom(), 9);
  EXPECT_EQ(editor.GetPianoRoll(), 2);
  EXPECT_EQ(editor.GetDrawChannel(), 3);
  EXPECT_EQ(editor.GetNoteshow(), HIDE_UNUSED_NOTES);
  EXPECT_EQ(editor.GetTimebase(), PROJECT_TIME);
  EXPECT_EQ(editor.GetLastClickedCCLane(), 7);
}

TEST_F(BrMidiUtilTest,
       MainEditorFullHeightIncludesScrollbarOnlyForKeyboardView) {
  MidiView view;
  view.lanes = {{7, 64, 0}, {1, 30, 0}};
  UseView(view, kEditor);

  BR_MidiEditor editor(kEditor);
  ASSERT_TRUE(editor.IsValid());
  EXPECT_EQ(editor.GetCCLanesFullheight(false), 94);
  EXPECT_EQ(editor.GetCCLanesFullheight(true), 94 + SCROLLBAR_W - 3);
}

TEST_F(BrMidiUtilTest, EditorIsInvalidWhenMidiEditorHasNoMode) {
  MidiView view;
  UseView(view, kEditor);
  g_editorMode = -1;

  // CountCCLanes() is not asserted here: the constructor skips Build() and
  // never initialises m_ccLanesCount on this path (see BR_MidiUtil.cpp).
  BR_MidiEditor editor(kEditor);
  EXPECT_FALSE(editor.IsValid());
}

TEST_F(BrMidiUtilTest, EditorIsInvalidWhenChunkHasNoSource) {
  // A take whose item has no chunk cannot be read.
  BR_MidiEditor editor(Take(1));
  EXPECT_FALSE(editor.IsValid());
}

TEST_F(BrMidiUtilTest, SetCCLaneLastClickedFailsWithoutPianoView) {
  MidiView view;
  view.lanes = {{7, 64, 0}};
  UseView(view, kEditor);

  BR_MidiEditor mainEditor(kEditor);
  EXPECT_FALSE(mainEditor.SetCCLaneLastClicked(0));  // no piano keyboard window
  EXPECT_FALSE(mainEditor.SetCCLaneLastClicked(-1));
  EXPECT_FALSE(mainEditor.SetCCLaneLastClicked(1));

  BR_MidiEditor inlineEditor(Take(1));
  EXPECT_FALSE(
      inlineEditor.SetCCLaneLastClicked(0));  // inline editors have no keyboard
}

// --- BR_MidiEditor: event filter -------------------------------------------

// Filter: channel 0 only, event type CC.
MidiView FilteredView() {
  MidiView view;
  view.filterFlags = 1;     // enabled
  view.filterChannels = 1;  // bit 0: channel 0
  view.filterEventType = STATUS_CC;
  return view;
}

TEST_F(BrMidiUtilTest, DisabledFilterShowsEverything) {
  MidiView view;  // filterFlags 0
  view.filterChannels = 1;
  UseView(view);
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 0, 5});
  t.ccs.push_back(FakeCC{});
  t.texts.push_back(FakeText{});

  BR_MidiEditor editor(Take(1));
  EXPECT_TRUE(editor.IsChannelVisible(5));
  EXPECT_TRUE(editor.IsNoteVisible(Take(1), 0));
  EXPECT_TRUE(editor.IsCCVisible(Take(1), 0));
  EXPECT_TRUE(editor.IsSysVisible(Take(1), 0));
}

TEST_F(BrMidiUtilTest, EnabledFilterHidesOtherChannels) {
  MidiView view = FilteredView();
  view.filterEventType = -1;  // every event type, so only the channel decides
  UseView(view);
  BR_MidiEditor editor(Take(1));
  ASSERT_TRUE(editor.IsValid());
  EXPECT_TRUE(editor.IsChannelVisible(0));
  EXPECT_FALSE(editor.IsChannelVisible(1));

  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 0, 0});  // channel 0
  t.notes.push_back(FakeNote{false, false, 0, 0, 1});  // channel 1
  EXPECT_TRUE(editor.IsNoteVisible(Take(1), 0));
  EXPECT_FALSE(editor.IsNoteVisible(Take(1), 1));
  EXPECT_FALSE(editor.IsNoteVisible(nullptr, 0));
}

TEST_F(BrMidiUtilTest, EventTypeFilterHidesNotesWhenShowingCCs) {
  UseView(FilteredView());
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{});  // channel 0, note on
  t.ccs.push_back(FakeCC{false, false, 0, STATUS_CC, 0, 7, 0});
  t.texts.push_back(FakeText{});

  BR_MidiEditor editor(Take(1));
  EXPECT_FALSE(editor.IsNoteVisible(Take(1), 0));
  EXPECT_TRUE(editor.IsCCVisible(Take(1), 0));
  // Sysex ignores the channel filter but is still hidden by the type filter.
  EXPECT_FALSE(editor.IsSysVisible(Take(1), 0));
}

TEST_F(BrMidiUtilTest, InvertedFilterShowsTheComplement) {
  MidiView view = FilteredView();
  view.filterFlags = 1 | 4;  // enabled and inverted
  view.filterEventType = -1;
  UseView(view);
  BR_MidiEditor editor(Take(1));
  ASSERT_TRUE(editor.IsValid());
  EXPECT_FALSE(editor.IsChannelVisible(0));
  EXPECT_TRUE(editor.IsChannelVisible(1));

  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 0, 0});
  t.notes.push_back(FakeNote{false, false, 0, 0, 1});
  EXPECT_FALSE(editor.IsNoteVisible(Take(1), 0));
  EXPECT_TRUE(editor.IsNoteVisible(Take(1), 1));
}

TEST_F(BrMidiUtilTest, ZeroChannelMaskMeansEveryChannel) {
  MidiView view;
  view.filterFlags = 1;
  view.filterChannels = 0;
  UseView(view);
  BR_MidiEditor editor(Take(1));
  for (int ch = 0; ch < 16; ++ch)
    EXPECT_TRUE(editor.IsChannelVisible(ch)) << ch;
}

TEST_F(BrMidiUtilTest, FirstNoteHelpersHonourTheFilter) {
  MidiView view = FilteredView();
  view.filterEventType =
      -1;  // notes are hidden by the CC-only filter otherwise
  UseView(view);
  BR_MidiEditor editor(Take(1));
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(
      FakeNote{true, false, 0, 0, 1});  // selected, hidden channel
  t.notes.push_back(FakeNote{false, false, 0, 0, 0});  // visible, not selected
  t.notes.push_back(FakeNote{true, false, 0, 0, 0});   // visible and selected

  EXPECT_EQ(FindFirstNote(Take(1), &editor), 1);
  EXPECT_EQ(FindFirstSelectedNote(Take(1), &editor), 2);
  EXPECT_EQ(FindFirstSelectedNote(Take(1), nullptr), 0);
}

TEST_F(BrMidiUtilTest, FirstSelectedCCHonoursTheFilter) {
  UseView(FilteredView());
  BR_MidiEditor editor(Take(1));
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(
      FakeCC{true, false, 0, STATUS_PITCH, 0, 0, 0});           // hidden type
  t.ccs.push_back(FakeCC{true, false, 0, STATUS_CC, 0, 7, 0});  // visible

  EXPECT_EQ(FindFirstSelectedCC(Take(1), &editor), 1);
  EXPECT_EQ(FindFirstSelectedCC(Take(1), nullptr), 0);
}

// --- BR_MidiEditor: note names ---------------------------------------------

TEST_F(BrMidiUtilTest, UsedNamedNotesShowAllReturnsNothing) {
  MidiView view;
  view.noteshow = SHOW_ALL_NOTES;
  UseView(view);
  g_takes[Take(1)].notes.push_back(FakeNote{false, false, 0, 0, 0, 60});

  BR_MidiEditor editor(Take(1));
  EXPECT_TRUE(editor.GetUsedNamedNotes().empty());
}

TEST_F(BrMidiUtilTest, UsedNamedNotesHideUnusedReturnsPitchesInUse) {
  MidiView view;
  view.noteshow = HIDE_UNUSED_NOTES;
  UseView(view);
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 0, 0, 64});
  t.notes.push_back(FakeNote{false, false, 0, 0, 0, 60});
  t.notes.push_back(FakeNote{false, false, 0, 0, 0, 64});

  BR_MidiEditor editor(Take(1));
  EXPECT_THAT(editor.GetUsedNamedNotes(), testing::ElementsAre(60, 64));
}

TEST_F(BrMidiUtilTest, UsedNamedNotesHideUnnamedAlsoIncludesNamedPitches) {
  MidiView view;
  view.noteshow = HIDE_UNUSED_UNNAMED_NOTES;
  UseView(view);
  g_namedPitches = {62};
  g_takes[Take(1)].notes.push_back(FakeNote{false, false, 0, 0, 0, 60});

  BR_MidiEditor editor(Take(1));
  EXPECT_THAT(editor.GetUsedNamedNotes(), testing::ElementsAre(60, 62));
}

TEST_F(BrMidiUtilTest, UsedNamedNotesCustomViewReturnsTrackNoteOrder) {
  MidiView view;
  view.noteshow = CUSTOM_NOTES_VIEW;
  UseView(view);
  g_chunks[kTrack] = "<TRACK\nCUSTOM_NOTE_ORDER 62 60 64\n>\n";

  BR_MidiEditor editor(Take(1));
  EXPECT_THAT(editor.GetUsedNamedNotes(), testing::ElementsAre(62, 60, 64));
}

TEST_F(BrMidiUtilTest, GetUsedCCLanesDetects14BitPairsPerMode) {
  MidiView view;
  UseView(view, kEditor);
  FakeTake& t = g_takes[Take(1)];
  t.ccs.push_back(
      FakeCC{false, false, 100, STATUS_CC, 0, 1, 0});  // MSB of lane 1
  t.ccs.push_back(
      FakeCC{false, false, 100, STATUS_CC, 0, 33, 0});  // LSB of lane 1

  // 0: every CC on its own. 1: both halves plus the 14-bit lane. 2: the paired
  // lane only.
  EXPECT_THAT(GetUsedCCLanes(kEditor, 0, false), testing::ElementsAre(1, 33));
  EXPECT_THAT(GetUsedCCLanes(kEditor, 1, false),
              testing::ElementsAre(1, 33, CC_14BIT_START + 1));
  EXPECT_THAT(GetUsedCCLanes(kEditor, 2, false),
              testing::ElementsAre(CC_14BIT_START + 1));
}

TEST_F(BrMidiUtilTest,
       GetMidiSourceLengthPPQAccountsForIgnoredTempoAndPlayrate) {
  MidiView view;
  view.extraSource = "IGNTEMPO 1 120 4 4\n";  // ignore project tempo
  UseView(view);
  g_takes[Take(1)].source.length_ = 2;  // 3840 PPQ
  g_takes[Take(1)].playrate = 2;

  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(Take(1), false), 2 * kPpqPerSecond);
  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(Take(1), true),
                   kPpqPerSecond);  // divided by playrate
}

TEST_F(BrMidiUtilTest,
       GetMidiSourceLengthPPQIgnoresPlayrateWhenUsingProjectTempo) {
  MidiView view;
  view.extraSource = "IGNTEMPO 0 120 4 4\n";
  UseView(view);
  g_takes[Take(1)].source.length_ = 2;
  g_takes[Take(1)].playrate = 2;
  EXPECT_DOUBLE_EQ(GetMidiSourceLengthPPQ(Take(1), true), 2 * kPpqPerSecond);
}

TEST_F(BrMidiUtilTest, GetOriginalPpqPosMapsIntoSourceForLoopedItem) {
  // Item 0 s to 4 s, looping a 1 s source. Position 2.25 s is in loop 2.
  g_items[Item(1)].position = 0;
  g_items[Item(1)].length = 4;
  g_items[Item(1)].loopSrc = true;
  g_takes[Take(1)].source.length_ = 1;

  bool looped = false;
  double visStart = -1, visEnd = -1;
  EXPECT_DOUBLE_EQ(
      GetOriginalPpqPos(Take(1), 4320, &looped, &visStart, &visEnd),
      4320 - 2 * kPpqPerSecond);
  EXPECT_TRUE(looped);
  EXPECT_DOUBLE_EQ(visStart, 0);
  EXPECT_DOUBLE_EQ(visEnd, kPpqPerSecond);
}

TEST_F(BrMidiUtilTest, EffectiveMidiTakeBoundsIgnoreEventsOutsideItem) {
  // Item is 1 s to 9 s. The first note lies before it and is skipped.
  FakeTake& t = g_takes[Take(1)];
  t.notes.push_back(FakeNote{false, false, 0, 960});
  t.notes.push_back(FakeNote{false, false, 3840, 4800});

  EXPECT_DOUBLE_EQ(EffectiveMidiTakeStart(Take(1), false, false, true),
                   3840 / kPpqPerSecond);
  EXPECT_DOUBLE_EQ(EffectiveMidiTakeEnd(Take(1), false, false, true),
                   4800 / kPpqPerSecond);
}

}  // namespace
