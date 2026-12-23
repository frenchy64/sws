// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "cfillion/tempomarkerduplicator.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ReaperApiMock.h"

using testing::_;
using testing::NiceMock;

namespace {

// (position, BPM) of each tempo marker
using Points = std::vector<std::pair<double, double>>;

ReaProject* const kSrcProject = reinterpret_cast<ReaProject*>(0x1000);
ReaProject* const kDstProject = reinterpret_cast<ReaProject*>(0x1001);
MediaTrack* const kSrcMaster = reinterpret_cast<MediaTrack*>(0x1002);
MediaTrack* const kDstMaster = reinterpret_cast<MediaTrack*>(0x1003);
MediaTrack* const kNullMaster = reinterpret_cast<MediaTrack*>(0x1004);
TrackEnvelope* const kSrcEnv = reinterpret_cast<TrackEnvelope*>(0x2000);
TrackEnvelope* const kDstEnv = reinterpret_cast<TrackEnvelope*>(0x2001);
TrackEnvelope* const kNullEnv = reinterpret_cast<TrackEnvelope*>(0x2002);

std::string MakeChunk(const Points& points) {
  std::string chunk = "<TEMPOENVEX\n";
  for (const auto& point : points) {
    char line[128];
    std::snprintf(line, sizeof(line), "PT %.12f %g 0\n", point.first,
                  point.second);
    chunk += line;
  }
  return chunk + ">\n";
}

// Sorted, so that assertions don't depend on the order of lines in the chunk
Points ParsePoints(const std::string& chunk) {
  Points points;
  std::istringstream in(chunk);
  std::string line;
  while (std::getline(in, line)) {
    double position, bpm;
    if (2 == std::sscanf(line.c_str(), "PT %lf %lf", &position, &bpm))
      points.emplace_back(position, bpm);
  }
  std::sort(points.begin(), points.end());
  return points;
}

class TempoMarkerDuplicatorTest : public testing::Test {
 protected:
  void SetUp() override {
    ReaperApiMock::Install(reaper);

    ON_CALL(reaper, GetMasterTrack(_)).WillByDefault([](ReaProject* project) {
      if (project == kSrcProject) return kSrcMaster;
      if (project == kDstProject) return kDstMaster;
      return kNullMaster;
    });
    ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
        .WillByDefault([](MediaTrack* track, const char*) {
          if (track == kSrcMaster) return kSrcEnv;
          if (track == kDstMaster) return kDstEnv;
          return kNullEnv;
        });

    ON_CALL(reaper, GetEnvelopeStateChunk(_, _, _, _))
        .WillByDefault([this](TrackEnvelope* env, char* buf, int size, bool) {
          const auto it = chunks.find(env);
          if (it == chunks.end()) return false;
          // like REAPER, leave the buffer unterminated when the chunk doesn't
          // fit so that the caller grows it and tries again
          const size_t len = it->second.size();
          const size_t n = len < size_t(size) ? len + 1 : size_t(size);
          std::memcpy(buf, it->second.c_str(), n);
          return true;
        });
    ON_CALL(reaper, SetEnvelopeStateChunk(_, _, _))
        .WillByDefault([this](TrackEnvelope* env, const char* str, bool) {
          chunks[env] = str;
          if (env == kDstEnv) attachModesAtWrite = attachModes;
          return true;
        });

    ON_CALL(reaper, CountMediaItems(_)).WillByDefault([this](ReaProject*) {
      return static_cast<int>(dstItems.size());
    });
    ON_CALL(reaper, GetMediaItem(_, _))
        .WillByDefault(
            [this](ReaProject*, int index) { return dstItems[index]; });
    ON_CALL(reaper, GetMediaItemInfo_Value(_, _))
        .WillByDefault(
            [this](MediaItem* item, const char*) { return attachModes[item]; });
    ON_CALL(reaper, SetMediaItemInfo_Value(_, _, _))
        .WillByDefault([this](MediaItem* item, const char*, double value) {
          attachModes[item] = value;
          return true;
        });
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  NiceMock<ReaperApiMock> reaper;
  std::map<TrackEnvelope*, std::string> chunks;
  std::vector<MediaItem*> dstItems;
  std::map<MediaItem*, double> attachModes, attachModesAtWrite;
};

TEST_F(TempoMarkerDuplicatorTest, CopyRangeCopiesPointsAndEdgesToTarget) {
  const std::string source =
      MakeChunk({{0, 120}, {2, 100}, {3, 140}, {6, 160}});
  chunks[kSrcEnv] = source;

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(1, 4, 10);
  duplicator.commit(kDstProject);

  // left edge at 11 (tempo before the region), copied points, right edge at
  // 14 (tempo that was in effect at the target position before the paste)
  EXPECT_EQ((Points{{0, 120},
                    {2, 100},
                    {3, 140},
                    {6, 160},
                    {11, 120},
                    {12, 100},
                    {13, 140},
                    {14, 160}}),
            ParsePoints(chunks[kDstEnv]));
  EXPECT_EQ(source, chunks[kSrcEnv]);
}

TEST_F(TempoMarkerDuplicatorTest, ConstructorSortsPointsBeforeCopying) {
  chunks[kSrcEnv] = MakeChunk({{6, 160}, {0, 120}, {3, 140}, {2, 100}});

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(1, 4, 10);
  duplicator.commit(kDstProject);

  // the left edge must come from the marker at 0, not the last line of the
  // chunk
  EXPECT_EQ((Points{{0, 120},
                    {2, 100},
                    {3, 140},
                    {6, 160},
                    {11, 120},
                    {12, 100},
                    {13, 140},
                    {14, 160}}),
            ParsePoints(chunks[kDstEnv]));
}

TEST_F(TempoMarkerDuplicatorTest, CopyRangeStartingOnMarkerSkipsLeftEdge) {
  chunks[kSrcEnv] = MakeChunk({{0, 120}, {2, 100}, {3, 140}, {6, 160}});

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(2, 3, 10);
  duplicator.commit(kDstProject);

  EXPECT_EQ((Points{{0, 120},
                    {2, 100},
                    {3, 140},
                    {6, 160},
                    {12, 100},
                    {13, 140},
                    {13, 160}}),
            ParsePoints(chunks[kDstEnv]));
}

TEST_F(TempoMarkerDuplicatorTest,
       CopyRangeWithinSegmentCopiesSurroundingTempo) {
  chunks[kSrcEnv] = MakeChunk({{0, 120}, {2, 100}, {3, 140}, {6, 160}});

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(4, 5, 10);
  duplicator.commit(kDstProject);

  // no markers inside the region: only the edges are added
  EXPECT_EQ(
      (Points{{0, 120}, {2, 100}, {3, 140}, {6, 160}, {14, 140}, {15, 160}}),
      ParsePoints(chunks[kDstEnv]));
}

TEST_F(TempoMarkerDuplicatorTest, CopyRangeWithoutSourceMarkersAddsNothing) {
  chunks[kSrcEnv] = MakeChunk({});

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(0, 1, 5);
  duplicator.commit(kDstProject);

  EXPECT_TRUE(ParsePoints(chunks[kDstEnv]).empty());
}

TEST_F(TempoMarkerDuplicatorTest, CommitWithoutCopiesWritesSourceChunk) {
  const std::string source = MakeChunk({{0, 120}, {2, 100}});
  chunks[kSrcEnv] = source;

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.commit(kDstProject);

  EXPECT_EQ(source, chunks[kDstEnv]);
}

TEST_F(TempoMarkerDuplicatorTest, DefaultProjectsUseCurrentProject) {
  chunks[kNullEnv] = MakeChunk({{0, 120}, {2, 100}, {3, 140}, {6, 160}});

  TempoMarkerDuplicator duplicator;
  duplicator.copyRange(1, 2, 10);
  duplicator.commit();

  EXPECT_EQ((Points{{0, 120},
                    {2, 100},
                    {3, 140},
                    {6, 160},
                    {11, 120},
                    {12, 100},
                    {12, 160}}),
            ParsePoints(chunks[kNullEnv]));
}

TEST_F(TempoMarkerDuplicatorTest, CommitOverridesItemTimebaseAndRestoresIt) {
  chunks[kSrcEnv] = MakeChunk({{0, 120}, {2, 100}, {3, 140}, {6, 160}});
  MediaItem* const first = reinterpret_cast<MediaItem*>(0x3000);
  MediaItem* const second = reinterpret_cast<MediaItem*>(0x3001);
  dstItems = {first, second};
  attachModes = {{first, 1.0}, {second, 2.0}};

  TempoMarkerDuplicator duplicator(kSrcProject);
  duplicator.copyRange(1, 4, 10);
  duplicator.commit(kDstProject);

  // items are set to time (0) while the tempo map is written, then restored
  EXPECT_EQ(0.0, attachModesAtWrite[first]);
  EXPECT_EQ(0.0, attachModesAtWrite[second]);
  EXPECT_EQ(1.0, attachModes[first]);
  EXPECT_EQ(2.0, attachModes[second]);
}

}  // namespace
