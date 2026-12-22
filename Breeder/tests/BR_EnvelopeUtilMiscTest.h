#pragma once

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "ReaperApiMock.h"

// Shared fixture for the Miscellaneous section of BR_EnvelopeUtil.h. Track and
// envelope state lives in `chunks`: GetSetObjectState/GetSetEnvelopeState with
// an empty string is a read, a non-empty one is a write.
class MiscEnvelopeTest : public testing::Test {
 protected:
  void SetUp() override {
    using testing::_;

    ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
      std::free(ptr);
    });

    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault([this](void* obj, const char* str) -> char* {
          if (str && *str != '\0') {
            chunks[obj] = str;
            return nullptr;
          }
          return Copy(chunks[obj]);
        });

    ON_CALL(reaper, GetSetEnvelopeState(_, _, _))
        .WillByDefault([this](TrackEnvelope* env, char* buf, int size) {
          std::strncpy(buf, chunks[env].c_str(), size - 1);
          buf[size - 1] = '\0';
          return true;
        });

    ON_CALL(reaper, GetEnvelopeName(_, _, _))
        .WillByDefault([this](TrackEnvelope* env, char* buf, int size) {
          std::strncpy(buf, envNames[env].c_str(), size - 1);
          buf[size - 1] = '\0';
          return true;
        });

    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          auto it = configVars.find(name);
          if (it == configVars.end()) {
            *size = 0;
            return nullptr;
          }
          *size = sizeof(int);
          return &it->second;
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  static char* Copy(const std::string& str) {
    char* copy = static_cast<char*>(std::malloc(str.size() + 1));
    std::memcpy(copy, str.c_str(), str.size() + 1);
    return copy;
  }

 public:
  testing::NiceMock<ReaperApiMock> reaper;
  std::map<std::string, int> configVars;
  std::map<const void*, std::string> chunks;
  std::map<const void*, std::string> envNames;
};

// Project with a master track (envelope kMasterEnv) and two tracks, the second
// of which owns kTrack1EnvA and kTrack1EnvB.
static MediaTrack* const kMaster = reinterpret_cast<MediaTrack*>(0x100);
static MediaTrack* const kTrack0 = reinterpret_cast<MediaTrack*>(0x101);
static MediaTrack* const kTrack1 = reinterpret_cast<MediaTrack*>(0x102);
static TrackEnvelope* const kMasterEnv =
    reinterpret_cast<TrackEnvelope*>(0x200);
static TrackEnvelope* const kTrack1EnvA =
    reinterpret_cast<TrackEnvelope*>(0x201);
static TrackEnvelope* const kTrack1EnvB =
    reinterpret_cast<TrackEnvelope*>(0x202);

class TrackLayoutTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    using testing::_;
    using testing::Return;

    MiscEnvelopeTest::SetUp();

    ON_CALL(reaper, CountTracks(_)).WillByDefault(Return(2));
    ON_CALL(reaper, GetMasterTrack(_)).WillByDefault(Return(kMaster));
    ON_CALL(reaper, GetTrack(_, 0)).WillByDefault(Return(kTrack0));
    ON_CALL(reaper, GetTrack(_, 1)).WillByDefault(Return(kTrack1));
    ON_CALL(reaper, CountTrackEnvelopes(kMaster)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTrackEnvelope(kMaster, 0))
        .WillByDefault(Return(kMasterEnv));
    ON_CALL(reaper, CountTrackEnvelopes(kTrack1)).WillByDefault(Return(2));
    ON_CALL(reaper, GetTrackEnvelope(kTrack1, 0))
        .WillByDefault(Return(kTrack1EnvA));
    ON_CALL(reaper, GetTrackEnvelope(kTrack1, 1))
        .WillByDefault(Return(kTrack1EnvB));
  }
};

static MediaTrack* const kSource = reinterpret_cast<MediaTrack*>(0x400);
static MediaTrack* const kReceive = reinterpret_cast<MediaTrack*>(0x401);

// kSource (track 1) sends to kReceive (track 2) through one aux send, the
// receive track has the matching AUXRECV line and no send envelopes.
class AuxSendTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    using testing::_;
    using testing::Return;
    using testing::StrEq;

    MiscEnvelopeTest::SetUp();

    ON_CALL(reaper, CSurf_TrackToID(kSource, _)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTrackNumSends(kSource, 0)).WillByDefault(Return(1));
    ON_CALL(reaper, GetSetTrackSendInfo(kSource, 0, 0, StrEq("P_DESTTRACK"), _))
        .WillByDefault(Return(kReceive));
    chunks[kReceive] = "<TRACK\nAUXRECV 0 0 1 0 0 0 0 0\n>\n";
  }
};
