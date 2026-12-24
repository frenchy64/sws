#pragma once

#include <gmock/gmock.h>

#include "stdafx.h"

// X-macro listing every mocked REAPER function as X(return, name, (params)).
// Used to declare the gmock methods here and to wire up the REAPER function
// pointers in ReaperApiMock.cpp.
#define REAPER_API_MOCK_FUNCTIONS(X)                                           \
  X(int, CountEnvelopePoints, (TrackEnvelope*))                                \
  X(int, CountMediaItems, (ReaProject*))                                       \
  X(int, CountSelectedMediaItems, (ReaProject*))                               \
  X(int, CountTakeEnvelopes, (MediaItem_Take*))                                \
  X(int, CountTakes, (MediaItem*))                                             \
  X(int, CountTempoTimeSigMarkers, (ReaProject*))                              \
  X(int, CountTrackEnvelopes, (MediaTrack*))                                   \
  X(int, CountTracks, (ReaProject*))                                           \
  X(MediaTrack*, CSurf_TrackFromID, (int, bool))                               \
  X(int, CSurf_TrackToID, (MediaTrack*, bool))                                 \
  X(bool, DeleteEnvelopePointRange, (TrackEnvelope*, double, double))          \
  X(bool, Envelope_SortPoints, (TrackEnvelope*))                               \
  X(void, FreeHeapPtr, (void*))                                                \
  X(void*, get_config_var, (const char*, int*))                                \
  X(const char*, get_ini_file, ())                                             \
  X(const char*, GetResourcePath, ())                                          \
  X(const char*, GetAppVersion, ())                                            \
  X(double, GetCursorPosition, ())                                             \
  X(double, GetCursorPositionEx, (ReaProject*))                                \
  X(void, GetCursorPos, (LPPOINT))                                             \
  X(HWND, WindowFromPoint, (POINT))                                            \
  X(HWND, MIDIEditor_GetActive, ())                                            \
  X(MediaItem_Take*, MIDIEditor_GetTake, (HWND))                               \
  X(int, MIDIEditor_GetSetting_int, (HWND, const char*))                       \
  X(int, MIDIEditor_GetMode, (HWND))                                           \
  X(void, RefreshToolbar2, (int, int))                                         \
  X(double, MIDI_GetPPQPosFromProjTime, (MediaItem_Take*, double))             \
  X(double, GetEnvelopeInfo_Value, (TrackEnvelope*, const char*))              \
  X(bool, GetEnvelopeName, (TrackEnvelope*, char*, int))                       \
  X(bool, GetEnvelopePoint,                                                    \
    (TrackEnvelope*, int, double*, double*, int*, double*, bool*))             \
  X(int, GetEnvelopeScalingMode, (TrackEnvelope*))                             \
  X(bool, GetEnvelopeStateChunk, (TrackEnvelope*, char*, int, bool))           \
  X(int, GetGlobalAutomationOverride, ())                                      \
  X(double, GetHZoomLevel, ())                                                 \
  X(MediaTrack*, GetMasterTrack, (ReaProject*))                                \
  X(int, GetMasterTrackVisibility, ())                                         \
  X(MediaItem*, GetMediaItem, (ReaProject*, int))                              \
  X(double, GetMediaItemInfo_Value, (MediaItem*, const char*))                 \
  X(MediaItem_Take*, GetMediaItemTake, (MediaItem*, int))                      \
  X(PCM_source*, GetMediaItemTake_Source, (MediaItem_Take*))                   \
  X(double, GetMediaItemTakeInfo_Value, (MediaItem_Take*, const char*))        \
  X(double, GetMediaTrackInfo_Value, (MediaTrack*, const char*))               \
  X(int, GetNumTracks, ())                                                     \
  X(double, GetPlayPositionEx, (ReaProject*))                                  \
  X(int, GetPlayStateEx, (ReaProject*))                                        \
  X(void, GetProjectTimeSignature2, (ReaProject*, double*, double*))           \
  X(MediaItem*, GetSelectedMediaItem, (ReaProject*, int))                      \
  X(bool, GetSetEnvelopeState, (TrackEnvelope*, char*, int))                   \
  X(char*, GetSetObjectState, (void*, const char*))                            \
  X(void*, GetSetTrackSendInfo, (MediaTrack*, int, int, const char*, void*))   \
  X(MediaItem_Take*, GetTake, (MediaItem*, int))                               \
  X(TrackEnvelope*, GetTakeEnvelope, (MediaItem_Take*, int))                   \
  X(TrackEnvelope*, GetTakeEnvelopeByName, (MediaItem_Take*, const char*))     \
  X(bool, GetTempoTimeSigMarker,                                               \
    (ReaProject*, int, double*, int*, double*, double*, int*, int*, bool*))    \
  X(MediaTrack*, GetTrack, (ReaProject*, int))                                 \
  X(TrackEnvelope*, GetTrackEnvelope, (MediaTrack*, int))                      \
  X(TrackEnvelope*, GetTrackEnvelopeByName, (MediaTrack*, const char*))        \
  X(TrackEnvelope*, GetSelectedEnvelope, (ReaProject*))                        \
  X(TrackEnvelope*, GetSelectedTrackEnvelope, (ReaProject*))                   \
  X(MediaTrack*, GetSelectedTrack, (ReaProject*, int))                         \
  X(int, CountSelectedTracks, (ReaProject*))                                   \
  X(void, GetSet_ArrangeView2,                                                 \
    (ReaProject*, bool, int, int, double*, double*))                           \
  X(void, GetSet_LoopTimeRange2,                                               \
    (ReaProject*, bool, bool, double*, double*, bool))                         \
  X(void, Main_OnCommand, (int, int))                                          \
  X(void, SetCursorContext, (int, TrackEnvelope*))                             \
  X(void, SetEditCurPos, (double, bool, bool))                                 \
  X(double, ScaleFromEnvelopeMode, (int, double))                              \
  X(double, ScaleToEnvelopeMode, (int, double))                                \
  X(ReaProject*, EnumProjects, (int, char*, int))                              \
  X(ReaProject*, GetCurrentProjectInLoadSave, ())                              \
  X(void, MarkProjectDirty, (ReaProject*))                                     \
  X(HWND, GetFocus, ())                                                        \
  X(int, GetCursorContext2, (bool))                                            \
  X(int, Envelope_Evaluate,                                                    \
    (TrackEnvelope*, double, double, int, double*, double*, double*, double*)) \
  X(MediaItem*, GetTrackMediaItem, (MediaTrack*, int))                         \
  X(int, GetTrackNumMediaItems, (MediaTrack*))                                 \
  X(int, GetTrackNumSends, (MediaTrack*, int))                                 \
  X(double, GetTrackSendInfo_Value, (MediaTrack*, int, int, const char*))      \
  X(bool, InsertEnvelopePoint,                                                 \
    (TrackEnvelope*, double, double, int, double, bool, bool*))                \
  X(int, NamedCommandLookup, (const char*))                                    \
  X(int, plugin_register, (const char*, void*))                                \
  X(bool, ValidatePtr, (void*, const char*))                                   \
  X(bool, ValidatePtr2, (ReaProject*, void*, const char*))                     \
  X(int, PlayPreviewEx, (preview_register_t*, int, double))                    \
  X(int, PlayTrackPreview2Ex, (ReaProject*, preview_register_t*, int, double)) \
  X(void, PCM_Source_Destroy, (PCM_source*))                                   \
  X(int, StopPreview, (preview_register_t*))                                   \
  X(int, StopTrackPreview2, (ReaProject*, preview_register_t*))                \
  X(void*, GetSetMediaTrackInfo, (MediaTrack*, const char*, void*))            \
  X(void, PreventUIRefresh, (int))                                             \
  X(void*, projectconfig_var_addr, (ReaProject*, int))                         \
  X(int, projectconfig_var_getoffs, (const char*, int*))                       \
  X(void, SetEditCurPos2, (ReaProject*, double, bool, bool))                   \
  X(bool, SetEnvelopePoint,                                                    \
    (TrackEnvelope*, int, double*, double*, int*, double*, bool*, bool*))      \
  X(bool, SetEnvelopeStateChunk, (TrackEnvelope*, const char*, bool))          \
  X(int, SetMasterTrackVisibility, (int))                                      \
  X(bool, SetMediaItemInfo_Value, (MediaItem*, const char*, double))           \
  X(int, SetTakeStretchMarker, (MediaItem_Take*, int, double, const double*))  \
  X(bool, SetTempoTimeSigMarker,                                               \
    (ReaProject*, int, double, int, double, double, int, int, bool))           \
  X(double, SnapToGrid, (ReaProject*, double))                                 \
  X(void, TimeMap_GetTimeSigAtTime,                                            \
    (ReaProject*, double, int*, int*, double*))                                \
  X(double, TimeMap_QNToTime, (double))                                        \
  X(double, TimeMap_QNToTime_abs, (ReaProject*, double))                       \
  X(double, TimeMap_timeToQN, (double))                                        \
  X(double, TimeMap_timeToQN_abs, (ReaProject*, double))                       \
  X(double, TimeMap2_beatsToTime, (ReaProject*, double, const int*))           \
  X(double, TimeMap2_timeToBeats,                                              \
    (ReaProject*, double, int*, int*, double*, int*))                          \
  X(void, Undo_BeginBlock2, (ReaProject*))                                     \
  X(void, Undo_EndBlock2, (ReaProject*, const char*, int))                     \
  X(void, Undo_OnStateChangeEx2, (ReaProject*, const char*, int, int))         \
  X(void, UpdateArrange, ())                                                   \
  X(void, UpdateTimeline, ())                                                  \
  X(MediaItem_Take*, GetActiveTake, (MediaItem*))                              \
  X(void, SetActiveTake, (MediaItem_Take*))                                    \
  X(bool, SetMediaItemTakeInfo_Value, (MediaItem_Take*, const char*, double))  \
  X(MediaTrack*, GetMediaItemTake_Track, (MediaItem_Take*))                    \
  X(const char*, GetTrackMIDINoteNameEx, (ReaProject*, MediaTrack*, int, int)) \
  X(bool, MIDI_SetItemExtents, (MediaItem*, double, double))                   \
  X(double, MIDI_GetProjTimeFromPPQPos, (MediaItem_Take*, double))             \
  X(int, MIDI_CountEvts, (MediaItem_Take*, int*, int*, int*))                  \
  X(bool, MIDI_GetNote,                                                        \
    (MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*))  \
  X(bool, MIDI_SetNote,                                                        \
    (MediaItem_Take*, int, const bool*, const bool*, const double*,            \
     const double*, const int*, const int*, const int*, const bool*))          \
  X(bool, MIDI_InsertNote,                                                     \
    (MediaItem_Take*, bool, bool, double, double, int, int, int, const bool*)) \
  X(bool, MIDI_DeleteNote, (MediaItem_Take*, int))                             \
  X(bool, MIDI_GetCC,                                                          \
    (MediaItem_Take*, int, bool*, bool*, double*, int*, int*, int*, int*))     \
  X(bool, MIDI_SetCC,                                                          \
    (MediaItem_Take*, int, const bool*, const bool*, const double*,            \
     const int*, const int*, const int*, const int*, const bool*))             \
  X(bool, MIDI_InsertCC,                                                       \
    (MediaItem_Take*, bool, bool, double, int, int, int, int))                 \
  X(bool, MIDI_DeleteCC, (MediaItem_Take*, int))                               \
  X(bool, MIDI_GetCCShape, (MediaItem_Take*, int, int*, double*))              \
  X(bool, MIDI_SetCCShape, (MediaItem_Take*, int, int, double, const bool*))   \
  X(bool, MIDI_GetTextSysexEvt,                                                \
    (MediaItem_Take*, int, bool*, bool*, double*, int*, char*, int*))          \
  X(bool, MIDI_SetTextSysexEvt,                                                \
    (MediaItem_Take*, int, const bool*, const bool*, const double*,            \
     const int*, const char*, int, const bool*))                               \
  X(bool, MIDI_InsertTextSysexEvt,                                             \
    (MediaItem_Take*, bool, bool, double, int, const char*, int))              \
  X(bool, MIDI_DeleteTextSysexEvt, (MediaItem_Take*, int))                     \
  X(int, MIDI_EnumSelNotes, (MediaItem_Take*, int))                            \
  X(int, MIDI_EnumSelCC, (MediaItem_Take*, int))                               \
  X(int, MIDI_EnumSelTextSysexEvts, (MediaItem_Take*, int))                    \
  X(double, MIDI_GetPPQPos_StartOfMeasure, (MediaItem_Take*, double))          \
  X(double, MIDI_GetPPQPos_EndOfMeasure, (MediaItem_Take*, double))            \
  X(int, GetFocusedFX, (int*, int*, int*))                                     \
  X(MediaItem*, GetMediaItemTake_Item, (MediaItem_Take*))                      \
  X(bool, GetSetMediaItemTakeInfo_String,                                      \
    (MediaItem_Take*, const char*, char*, bool))                               \
  X(bool, GetSetMediaTrackInfo_String,                                         \
    (MediaTrack*, const char*, char*, bool))                                   \
  X(HWND, GetMainHwnd, ())                                                     \
  X(const char*, GetTakeName, (MediaItem_Take*))                               \
  X(int, kbd_enumerateActions, (KbdSectionInfo*, int, const char**))           \
  X(const char*, kbd_getTextFromCmd, (int, KbdSectionInfo*))                   \
  X(int, kbd_translateAccelerator, (HWND, MSG*, KbdSectionInfo*))              \
  X(KbdSectionInfo*, SectionFromUniqueID, (int))                               \
  X(bool, SetMediaTrackInfo_Value, (MediaTrack*, const char*, double))         \
  X(int, TakeFX_GetChainVisible, (MediaItem_Take*))                            \
  X(int, TakeFX_GetCount, (MediaItem_Take*))                                   \
  X(void, TakeFX_Show, (MediaItem_Take*, int, int))                            \
  X(int, TrackFX_GetChainVisible, (MediaTrack*))                               \
  X(int, TrackFX_GetCount, (MediaTrack*))                                      \
  X(void, TrackFX_Show, (MediaTrack*, int, int))                               \
  X(bool, IsWindow, (HWND))                                                    \
  X(int, ListView_GetNextItem, (HWND, int, int))                               \
  X(WORD, GetAsyncKeyState, (int))                                             \
  X(bool, OpenClipboard, (HWND))                                               \
  X(HANDLE, GetClipboardData, (UINT))                                          \
  X(void, SetClipboardData, (UINT, HANDLE))                                    \
  X(void, EmptyClipboard, ())                                                  \
  X(void, CloseClipboard, ())                                                  \
  X(HANDLE, GlobalAlloc, (int, int))                                           \
  X(UINT, RegisterClipboardFormat, (const char*))                              \
  X(void*, GlobalLock, (HANDLE))                                               \
  X(void, GlobalUnlock, (HANDLE))                                              \
  X(BOOL, CoolSB_GetScrollInfo, (HWND, int, LPSCROLLINFO))                     \
  X(int, CoolSB_SetScrollInfo, (HWND, int, LPSCROLLINFO, BOOL))                \
  X(LRESULT, SendMessage, (HWND, UINT, WPARAM, LPARAM))                        \
  X(void, screenset_registerNew, (char*, screensetNewCallbackFunc, void*))     \
  X(void, screenset_unregister, (char*))                                       \
  X(bool, realloc_cmd_ptr, (char**, int*, int))

#define REAPER_API_MOCK_DECLARE_METHOD(ret, name, args) \
  MOCK_METHOD(ret, name, args);

// gmock stand-in for the REAPER API functions reached by the code under test.
// Install() points the REAPER function pointers at this object and Uninstall()
// clears them again. Use testing::NiceMock to ignore uninteresting calls.
class ReaperApiMock {
 public:
  static void Install(ReaperApiMock& mock);
  static void Uninstall();

  REAPER_API_MOCK_FUNCTIONS(REAPER_API_MOCK_DECLARE_METHOD)
};
