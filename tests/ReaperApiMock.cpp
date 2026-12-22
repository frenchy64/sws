#include "ReaperApiMock.h"

namespace {

ReaperApiMock* g_installed = nullptr;

ReaperApiMock& Installed() { return *g_installed; }

int Trampoline_CountTracks(ReaProject* proj) {
  return Installed().CountTracks(proj);
}

MediaTrack* Trampoline_GetMasterTrack(ReaProject* proj) {
  return Installed().GetMasterTrack(proj);
}

MediaTrack* Trampoline_CSurf_TrackFromID(int idx, bool mcpView) {
  return Installed().CSurf_TrackFromID(idx, mcpView);
}

TrackEnvelope* Trampoline_GetTrackEnvelopeByName(MediaTrack* track,
                                                 const char* name) {
  return Installed().GetTrackEnvelopeByName(track, name);
}

int Trampoline_CountTrackEnvelopes(MediaTrack* track) {
  return Installed().CountTrackEnvelopes(track);
}

int Trampoline_CountMediaItems(ReaProject* proj) {
  return Installed().CountMediaItems(proj);
}

int Trampoline_CountTempoTimeSigMarkers(ReaProject* proj) {
  return Installed().CountTempoTimeSigMarkers(proj);
}

bool Trampoline_GetTempoTimeSigMarker(ReaProject* proj, int idx,
                                      double* timepos, int* measurepos,
                                      double* beatpos, double* bpm, int* num,
                                      int* denom, bool* linear) {
  return Installed().GetTempoTimeSigMarker(proj, idx, timepos, measurepos,
                                           beatpos, bpm, num, denom, linear);
}

void Trampoline_TimeMap_GetTimeSigAtTime(ReaProject* proj, double time,
                                         int* num, int* denom, double* bpm) {
  Installed().TimeMap_GetTimeSigAtTime(proj, time, num, denom, bpm);
}

bool Trampoline_SetTempoTimeSigMarker(ReaProject* proj, int idx, double timepos,
                                      int measurepos, double beatpos,
                                      double bpm, int num, int denom,
                                      bool linear) {
  return Installed().SetTempoTimeSigMarker(proj, idx, timepos, measurepos,
                                           beatpos, bpm, num, denom, linear);
}

double Trampoline_TimeMap_timeToQN(double tpos) {
  return Installed().TimeMap_timeToQN(tpos);
}

void Trampoline_GetProjectTimeSignature2(ReaProject* proj, double* bpm,
                                         double* bpi) {
  Installed().GetProjectTimeSignature2(proj, bpm, bpi);
}

int Trampoline_CountEnvelopePoints(TrackEnvelope* env) {
  return Installed().CountEnvelopePoints(env);
}

bool Trampoline_GetEnvelopePoint(TrackEnvelope* env, int idx, double* t,
                                 double* v, int* s, double* b, bool* sel) {
  return Installed().GetEnvelopePoint(env, idx, t, v, s, b, sel);
}

bool Trampoline_SetEnvelopePoint(TrackEnvelope* env, int idx, double* t,
                                 double* v, int* s, double* b, bool* sel,
                                 bool* noSort) {
  return Installed().SetEnvelopePoint(env, idx, t, v, s, b, sel, noSort);
}

bool Trampoline_InsertEnvelopePoint(TrackEnvelope* env, double t, double v,
                                    int s, double b, bool sel, bool* noSort) {
  return Installed().InsertEnvelopePoint(env, t, v, s, b, sel, noSort);
}

bool Trampoline_DeleteEnvelopePointRange(TrackEnvelope* env, double start,
                                         double end) {
  return Installed().DeleteEnvelopePointRange(env, start, end);
}

bool Trampoline_Envelope_SortPoints(TrackEnvelope* env) {
  return Installed().Envelope_SortPoints(env);
}

int Trampoline_GetEnvelopeScalingMode(TrackEnvelope* env) {
  return Installed().GetEnvelopeScalingMode(env);
}

char* Trampoline_GetSetObjectState(void* obj, const char* str) {
  return Installed().GetSetObjectState(obj, str);
}

void Trampoline_FreeHeapPtr(void* ptr) { Installed().FreeHeapPtr(ptr); }

void Trampoline_PreventUIRefresh(int count) {
  Installed().PreventUIRefresh(count);
}

void Trampoline_UpdateArrange() { Installed().UpdateArrange(); }

void Trampoline_UpdateTimeline() { Installed().UpdateTimeline(); }

void* Trampoline_get_config_var(const char* name, int* size) {
  return Installed().get_config_var(name, size);
}

int Trampoline_projectconfig_var_getoffs(const char* name, int* size) {
  return Installed().projectconfig_var_getoffs(name, size);
}

void* Trampoline_projectconfig_var_addr(ReaProject* proj, int idx) {
  return Installed().projectconfig_var_addr(proj, idx);
}

const char* Trampoline_get_ini_file() { return Installed().get_ini_file(); }

MediaTrack* Trampoline_GetTrack(ReaProject* proj, int idx) {
  return Installed().GetTrack(proj, idx);
}

int Trampoline_CSurf_TrackToID(MediaTrack* track, bool mcpView) {
  return Installed().CSurf_TrackToID(track, mcpView);
}

TrackEnvelope* Trampoline_GetTrackEnvelope(MediaTrack* track, int idx) {
  return Installed().GetTrackEnvelope(track, idx);
}

double Trampoline_GetMediaTrackInfo_Value(MediaTrack* track,
                                          const char* parm) {
  return Installed().GetMediaTrackInfo_Value(track, parm);
}

int Trampoline_GetTrackNumSends(MediaTrack* track, int category) {
  return Installed().GetTrackNumSends(track, category);
}

void* Trampoline_GetSetTrackSendInfo(MediaTrack* track, int category, int idx,
                                     const char* parm, void* value) {
  return Installed().GetSetTrackSendInfo(track, category, idx, parm, value);
}

double Trampoline_GetTrackSendInfo_Value(MediaTrack* track, int category,
                                         int idx, const char* parm) {
  return Installed().GetTrackSendInfo_Value(track, category, idx, parm);
}

int Trampoline_GetGlobalAutomationOverride() {
  return Installed().GetGlobalAutomationOverride();
}

double Trampoline_GetEnvelopeInfo_Value(TrackEnvelope* env,
                                        const char* parm) {
  return Installed().GetEnvelopeInfo_Value(env, parm);
}

bool Trampoline_GetEnvelopeName(TrackEnvelope* env, char* buf, int size) {
  return Installed().GetEnvelopeName(env, buf, size);
}

bool Trampoline_GetSetEnvelopeState(TrackEnvelope* env, char* str, int size) {
  return Installed().GetSetEnvelopeState(env, str, size);
}

MediaItem* Trampoline_GetMediaItem(ReaProject* proj, int idx) {
  return Installed().GetMediaItem(proj, idx);
}

int Trampoline_CountTakes(MediaItem* item) {
  return Installed().CountTakes(item);
}

MediaItem_Take* Trampoline_GetTake(MediaItem* item, int idx) {
  return Installed().GetTake(item, idx);
}

int Trampoline_CountTakeEnvelopes(MediaItem_Take* take) {
  return Installed().CountTakeEnvelopes(take);
}

TrackEnvelope* Trampoline_GetTakeEnvelope(MediaItem_Take* take, int idx) {
  return Installed().GetTakeEnvelope(take, idx);
}

TrackEnvelope* Trampoline_GetTakeEnvelopeByName(MediaItem_Take* take,
                                                const char* name) {
  return Installed().GetTakeEnvelopeByName(take, name);
}

int Trampoline_CountSelectedMediaItems(ReaProject* proj) {
  return Installed().CountSelectedMediaItems(proj);
}

MediaItem* Trampoline_GetSelectedMediaItem(ReaProject* proj, int idx) {
  return Installed().GetSelectedMediaItem(proj, idx);
}

double Trampoline_GetMediaItemInfo_Value(MediaItem* item, const char* name) {
  return Installed().GetMediaItemInfo_Value(item, name);
}

bool Trampoline_SetMediaItemInfo_Value(MediaItem* item, const char* name,
                                       double value) {
  return Installed().SetMediaItemInfo_Value(item, name, value);
}

double Trampoline_GetCursorPositionEx(ReaProject* proj) {
  return Installed().GetCursorPositionEx(proj);
}

double Trampoline_GetPlayPositionEx(ReaProject* proj) {
  return Installed().GetPlayPositionEx(proj);
}

double Trampoline_GetHZoomLevel() { return Installed().GetHZoomLevel(); }

void Trampoline_SetEditCurPos2(ReaProject* proj, double time, bool moveView,
                               bool seekPlay) {
  Installed().SetEditCurPos2(proj, time, moveView, seekPlay);
}

void Trampoline_Undo_BeginBlock2(ReaProject* proj) {
  Installed().Undo_BeginBlock2(proj);
}

void Trampoline_Undo_EndBlock2(ReaProject* proj, const char* desc, int flags) {
  Installed().Undo_EndBlock2(proj, desc, flags);
}

void Trampoline_Undo_OnStateChangeEx2(ReaProject* proj, const char* desc,
                                      int whichStates, int trackParm) {
  Installed().Undo_OnStateChangeEx2(proj, desc, whichStates, trackParm);
}

double Trampoline_TimeMap_timeToQN_abs(ReaProject* proj, double time) {
  return Installed().TimeMap_timeToQN_abs(proj, time);
}

double Trampoline_TimeMap_QNToTime_abs(ReaProject* proj, double qn) {
  return Installed().TimeMap_QNToTime_abs(proj, qn);
}

double Trampoline_TimeMap2_timeToBeats(ReaProject* proj, double time,
                                       int* measures, int* cml,
                                       double* fullbeats, int* cdenom) {
  return Installed().TimeMap2_timeToBeats(proj, time, measures, cml, fullbeats,
                                          cdenom);
}

int Trampoline_NamedCommandLookup(const char* name) {
  return Installed().NamedCommandLookup(name);
}

}  // namespace

void ReaperApiMock::Install(ReaperApiMock& mock) {
  g_installed = &mock;

  // Qualified because the mock methods share names with the REAPER function
  // pointers
  ::CountTracks = &Trampoline_CountTracks;
  ::GetMasterTrack = &Trampoline_GetMasterTrack;
  ::CSurf_TrackFromID = &Trampoline_CSurf_TrackFromID;
  ::GetTrackEnvelopeByName = &Trampoline_GetTrackEnvelopeByName;
  ::CountTrackEnvelopes = &Trampoline_CountTrackEnvelopes;
  ::CountMediaItems = &Trampoline_CountMediaItems;
  ::CountTempoTimeSigMarkers = &Trampoline_CountTempoTimeSigMarkers;
  ::GetTempoTimeSigMarker = &Trampoline_GetTempoTimeSigMarker;
  ::TimeMap_GetTimeSigAtTime = &Trampoline_TimeMap_GetTimeSigAtTime;
  ::SetTempoTimeSigMarker = &Trampoline_SetTempoTimeSigMarker;
  ::TimeMap_timeToQN = &Trampoline_TimeMap_timeToQN;
  ::GetProjectTimeSignature2 = &Trampoline_GetProjectTimeSignature2;
  ::CountEnvelopePoints = &Trampoline_CountEnvelopePoints;
  ::GetEnvelopePoint = &Trampoline_GetEnvelopePoint;
  ::SetEnvelopePoint = &Trampoline_SetEnvelopePoint;
  ::InsertEnvelopePoint = &Trampoline_InsertEnvelopePoint;
  ::DeleteEnvelopePointRange = &Trampoline_DeleteEnvelopePointRange;
  ::Envelope_SortPoints = &Trampoline_Envelope_SortPoints;
  ::GetEnvelopeScalingMode = &Trampoline_GetEnvelopeScalingMode;
  ::GetSetObjectState = &Trampoline_GetSetObjectState;
  ::FreeHeapPtr = &Trampoline_FreeHeapPtr;
  ::PreventUIRefresh = &Trampoline_PreventUIRefresh;
  ::UpdateArrange = &Trampoline_UpdateArrange;
  ::UpdateTimeline = &Trampoline_UpdateTimeline;
  ::get_config_var = &Trampoline_get_config_var;
  ::projectconfig_var_getoffs = &Trampoline_projectconfig_var_getoffs;
  ::projectconfig_var_addr = &Trampoline_projectconfig_var_addr;
  ::get_ini_file = &Trampoline_get_ini_file;
  ::GetTrack = &Trampoline_GetTrack;
  ::CSurf_TrackToID = &Trampoline_CSurf_TrackToID;
  ::GetTrackEnvelope = &Trampoline_GetTrackEnvelope;
  ::GetMediaTrackInfo_Value = &Trampoline_GetMediaTrackInfo_Value;
  ::GetTrackNumSends = &Trampoline_GetTrackNumSends;
  ::GetSetTrackSendInfo = &Trampoline_GetSetTrackSendInfo;
  ::GetTrackSendInfo_Value = &Trampoline_GetTrackSendInfo_Value;
  ::GetGlobalAutomationOverride = &Trampoline_GetGlobalAutomationOverride;
  ::GetEnvelopeInfo_Value = &Trampoline_GetEnvelopeInfo_Value;
  ::GetEnvelopeName = &Trampoline_GetEnvelopeName;
  ::GetSetEnvelopeState = &Trampoline_GetSetEnvelopeState;
  ::GetMediaItem = &Trampoline_GetMediaItem;
  ::CountTakes = &Trampoline_CountTakes;
  ::GetTake = &Trampoline_GetTake;
  ::CountTakeEnvelopes = &Trampoline_CountTakeEnvelopes;
  ::GetTakeEnvelope = &Trampoline_GetTakeEnvelope;
  ::GetTakeEnvelopeByName = &Trampoline_GetTakeEnvelopeByName;
  ::CountSelectedMediaItems = &Trampoline_CountSelectedMediaItems;
  ::GetSelectedMediaItem = &Trampoline_GetSelectedMediaItem;
  ::GetMediaItemInfo_Value = &Trampoline_GetMediaItemInfo_Value;
  ::SetMediaItemInfo_Value = &Trampoline_SetMediaItemInfo_Value;
  ::GetCursorPositionEx = &Trampoline_GetCursorPositionEx;
  ::GetPlayPositionEx = &Trampoline_GetPlayPositionEx;
  ::GetHZoomLevel = &Trampoline_GetHZoomLevel;
  ::SetEditCurPos2 = &Trampoline_SetEditCurPos2;
  ::Undo_BeginBlock2 = &Trampoline_Undo_BeginBlock2;
  ::Undo_EndBlock2 = &Trampoline_Undo_EndBlock2;
  ::Undo_OnStateChangeEx2 = &Trampoline_Undo_OnStateChangeEx2;
  ::TimeMap_timeToQN_abs = &Trampoline_TimeMap_timeToQN_abs;
  ::TimeMap_QNToTime_abs = &Trampoline_TimeMap_QNToTime_abs;
  ::TimeMap2_timeToBeats = &Trampoline_TimeMap2_timeToBeats;
  ::NamedCommandLookup = &Trampoline_NamedCommandLookup;
}

void ReaperApiMock::Uninstall() {
  g_installed = nullptr;

  ::CountTracks = nullptr;
  ::GetMasterTrack = nullptr;
  ::CSurf_TrackFromID = nullptr;
  ::GetTrackEnvelopeByName = nullptr;
  ::CountTrackEnvelopes = nullptr;
  ::CountMediaItems = nullptr;
  ::CountTempoTimeSigMarkers = nullptr;
  ::GetTempoTimeSigMarker = nullptr;
  ::TimeMap_GetTimeSigAtTime = nullptr;
  ::SetTempoTimeSigMarker = nullptr;
  ::TimeMap_timeToQN = nullptr;
  ::GetProjectTimeSignature2 = nullptr;
  ::CountEnvelopePoints = nullptr;
  ::GetEnvelopePoint = nullptr;
  ::SetEnvelopePoint = nullptr;
  ::InsertEnvelopePoint = nullptr;
  ::DeleteEnvelopePointRange = nullptr;
  ::Envelope_SortPoints = nullptr;
  ::GetEnvelopeScalingMode = nullptr;
  ::GetSetObjectState = nullptr;
  ::FreeHeapPtr = nullptr;
  ::PreventUIRefresh = nullptr;
  ::UpdateArrange = nullptr;
  ::UpdateTimeline = nullptr;
  ::get_config_var = nullptr;
  ::projectconfig_var_getoffs = nullptr;
  ::projectconfig_var_addr = nullptr;
  ::get_ini_file = nullptr;
  ::GetTrack = nullptr;
  ::CSurf_TrackToID = nullptr;
  ::GetTrackEnvelope = nullptr;
  ::GetMediaTrackInfo_Value = nullptr;
  ::GetTrackNumSends = nullptr;
  ::GetSetTrackSendInfo = nullptr;
  ::GetTrackSendInfo_Value = nullptr;
  ::GetGlobalAutomationOverride = nullptr;
  ::GetEnvelopeInfo_Value = nullptr;
  ::GetEnvelopeName = nullptr;
  ::GetSetEnvelopeState = nullptr;
  ::GetMediaItem = nullptr;
  ::CountTakes = nullptr;
  ::GetTake = nullptr;
  ::CountTakeEnvelopes = nullptr;
  ::GetTakeEnvelope = nullptr;
  ::GetTakeEnvelopeByName = nullptr;
  ::CountSelectedMediaItems = nullptr;
  ::GetSelectedMediaItem = nullptr;
  ::GetMediaItemInfo_Value = nullptr;
  ::SetMediaItemInfo_Value = nullptr;
  ::GetCursorPositionEx = nullptr;
  ::GetPlayPositionEx = nullptr;
  ::GetHZoomLevel = nullptr;
  ::SetEditCurPos2 = nullptr;
  ::Undo_BeginBlock2 = nullptr;
  ::Undo_EndBlock2 = nullptr;
  ::Undo_OnStateChangeEx2 = nullptr;
  ::TimeMap_timeToQN_abs = nullptr;
  ::TimeMap_QNToTime_abs = nullptr;
  ::TimeMap2_timeToBeats = nullptr;
  ::NamedCommandLookup = nullptr;
}
