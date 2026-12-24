// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Freeze/ActiveTake.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "ReaperApiMock.h"
#include "SharedStubs.h"
#include "sws_util.h"

using testing::_;
using testing::NiceMock;
using testing::Return;

namespace {

// An in-memory project: items own takes, tracks own items. REAPER objects in
// the tests are pointers to these structs.
struct FakeTake {
  GUID guid;
};

struct FakeItem {
  GUID guid;
  std::vector<FakeTake*> takes;
  int curTake = 0;
};

struct FakeTrack {
  GUID guid;
  std::vector<FakeItem*> items;
  int selected = 0;
};

// Owners of every fake object created by a test; cleared in SetUp/TearDown.
std::vector<std::unique_ptr<FakeTake>> g_takes;
std::vector<std::unique_ptr<FakeItem>> g_items;
std::vector<std::unique_ptr<FakeTrack>> g_tracks;
ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x1);

GUID MakeGuid(unsigned int id) {
  GUID g = {};
  g.Data1 = id;
  return g;
}

FakeTake* MakeTake(unsigned int id) {
  g_takes.push_back(std::make_unique<FakeTake>());
  g_takes.back()->guid = MakeGuid(id);
  return g_takes.back().get();
}

FakeItem* MakeItem(unsigned int id, std::vector<FakeTake*> takes = {},
                   int curTake = 0) {
  g_items.push_back(std::make_unique<FakeItem>());
  FakeItem* it = g_items.back().get();
  it->guid = MakeGuid(id);
  it->takes = std::move(takes);
  it->curTake = curTake;
  return it;
}

FakeTrack* MakeTrack(unsigned int id, std::vector<FakeItem*> items = {},
                     int selected = 0) {
  g_tracks.push_back(std::make_unique<FakeTrack>());
  FakeTrack* tr = g_tracks.back().get();
  tr->guid = MakeGuid(id);
  tr->items = std::move(items);
  tr->selected = selected;
  return tr;
}

// GUID text format used by the fakes: "{XXXXXXXX-...}" with Data1 in hex.
void FakeGuidToString(const GUID* g, char* dest) {
  snprintf(dest, 64, "{%08X-0000-0000-0000-000000000000}", g->Data1);
}

void FakeStringToGuid(const char* str, GUID* g) {
  *g = GUID{};
  g->Data1 = static_cast<unsigned int>(strtoul(str + 1, nullptr, 16));
}

void* FakeGetSetMediaItemInfo(MediaItem* mi, const char* param, void* set) {
  auto* it = reinterpret_cast<FakeItem*>(mi);
  if (!strcmp(param, "GUID")) return &it->guid;
  if (!strcmp(param, "I_CURTAKE")) {
    if (set) it->curTake = *static_cast<int*>(set);
    return &it->curTake;
  }
  return nullptr;
}

void* FakeGetSetMediaItemTakeInfo(MediaItem_Take* tk, const char* param,
                                  void*) {
  auto* take = reinterpret_cast<FakeTake*>(tk);
  if (!strcmp(param, "GUID")) return &take->guid;
  return nullptr;
}

int FakeGetMediaItemNumTakes(MediaItem* mi) {
  return static_cast<int>(reinterpret_cast<FakeItem*>(mi)->takes.size());
}

MediaItem_Take* FakeGetMediaItemTake(MediaItem* mi, int idx) {
  auto* it = reinterpret_cast<FakeItem*>(mi);
  if (idx == -1) idx = it->curTake;  // -1 is the active take
  if (idx < 0 || idx >= static_cast<int>(it->takes.size())) return nullptr;
  return reinterpret_cast<MediaItem_Take*>(it->takes[idx]);
}

ReaProject* FakeEnumProjects(int, char*, int) { return kProject; }
ReaProject* FakeGetCurrentProjectInLoadSave() { return kProject; }

}  // namespace

class ActiveTakeTest : public testing::Test {
 protected:
  void SetUp() override {
    ClearFakes();
    g_activeTakeTracks.Empty();

    reaper_.reset(new NiceMock<ReaperApiMock>());
    ReaperApiMock::Install(*reaper_);

    // TrackToGuid() only reads a track's GUID when the pointer is valid.
    ON_CALL(*reaper_, ValidatePtr2(_, _, _)).WillByDefault(Return(true));
    ON_CALL(*reaper_, GetNumTracks()).WillByDefault([] {
      return static_cast<int>(g_tracks.size());
    });
    ON_CALL(*reaper_, CSurf_TrackFromID(_, _))
        .WillByDefault([](int id, bool) -> MediaTrack* {
          if (id < 1 || id > static_cast<int>(g_tracks.size())) return nullptr;
          return reinterpret_cast<MediaTrack*>(g_tracks[id - 1].get());
        });
    ON_CALL(*reaper_, GetTrackNumMediaItems(_))
        .WillByDefault([](MediaTrack* tr) {
          return static_cast<int>(
              reinterpret_cast<FakeTrack*>(tr)->items.size());
        });
    ON_CALL(*reaper_, GetTrackMediaItem(_, _))
        .WillByDefault([](MediaTrack* tr, int i) {
          return reinterpret_cast<MediaItem*>(
              reinterpret_cast<FakeTrack*>(tr)->items[i]);
        });
    ON_CALL(*reaper_, GetSetMediaTrackInfo(_, _, _))
        .WillByDefault([](MediaTrack* tr, const char* param, void*) -> void* {
          auto* track = reinterpret_cast<FakeTrack*>(tr);
          if (!strcmp(param, "GUID")) return &track->guid;
          if (!strcmp(param, "I_SELECTED")) return &track->selected;
          return nullptr;
        });

    guidToString = &FakeGuidToString;
    stringToGuid = &FakeStringToGuid;
    GetSetMediaItemInfo = &FakeGetSetMediaItemInfo;
    GetSetMediaItemTakeInfo = &FakeGetSetMediaItemTakeInfo;
    GetMediaItemNumTakes = &FakeGetMediaItemNumTakes;
    GetMediaItemTake = &FakeGetMediaItemTake;
    EnumProjects = &FakeEnumProjects;
    GetCurrentProjectInLoadSave = &FakeGetCurrentProjectInLoadSave;
  }

  void TearDown() override {
    ReaperApiMock::Uninstall();
    reaper_.reset();
    guidToString = nullptr;
    stringToGuid = nullptr;
    GetSetMediaItemInfo = nullptr;
    GetSetMediaItemTakeInfo = nullptr;
    GetMediaItemNumTakes = nullptr;
    GetMediaItemTake = nullptr;
    EnumProjects = nullptr;
    GetCurrentProjectInLoadSave = nullptr;
    g_activeTakeTracks.Empty();
    ClearFakes();
  }

  static void ClearFakes() {
    g_tracks.clear();
    g_items.clear();
    g_takes.clear();
  }

  std::unique_ptr<NiceMock<ReaperApiMock>> reaper_;
};

// ---------------------------------------------------------------------------
// ActiveTake

TEST_F(ActiveTakeTest, ConstructFromItemCapturesItemAndActiveTakeGuids) {
  FakeTake* t0 = MakeTake(10);
  FakeTake* t1 = MakeTake(11);
  FakeItem* it = MakeItem(1, {t0, t1}, /*curTake=*/1);

  ActiveTake at(reinterpret_cast<MediaItem*>(it));

  EXPECT_TRUE(GuidsEqual(&at.m_item, &it->guid));
  EXPECT_TRUE(GuidsEqual(&at.m_activeTake, &t1->guid));
}

TEST_F(ActiveTakeTest, ConstructFromLineParserReadsBothGuids) {
  LineParser lp;
  lp.parse(
      "ITEM {00000007-0000-0000-0000-000000000000} "
      "{00000009-0000-0000-0000-000000000000}");

  ActiveTake at(&lp);

  const GUID seven = MakeGuid(7);
  const GUID nine = MakeGuid(9);
  EXPECT_TRUE(GuidsEqual(&at.m_item, &seven));
  EXPECT_TRUE(GuidsEqual(&at.m_activeTake, &nine));
}

TEST_F(ActiveTakeTest, RestoreSetsCurrentTakeWhenGuidMatches) {
  FakeTake* t0 = MakeTake(10);
  FakeTake* t1 = MakeTake(11);
  FakeTake* t2 = MakeTake(12);
  FakeItem* saved = MakeItem(1, {t0, t1, t2}, /*curTake=*/2);
  ActiveTake at(reinterpret_cast<MediaItem*>(saved));

  FakeItem* target = MakeItem(1, {MakeTake(20), MakeTake(21), t2}, 0);
  EXPECT_TRUE(at.Restore(reinterpret_cast<MediaItem*>(target)));
  EXPECT_EQ(target->curTake, 2);
}

TEST_F(ActiveTakeTest, RestoreReturnsFalseWhenTakeIsMissing) {
  FakeItem* saved = MakeItem(1, {MakeTake(10)}, 0);
  ActiveTake at(reinterpret_cast<MediaItem*>(saved));

  FakeItem* target = MakeItem(1, {MakeTake(20), MakeTake(21)}, 1);
  EXPECT_FALSE(at.Restore(reinterpret_cast<MediaItem*>(target)));
  EXPECT_EQ(target->curTake, 1) << "current take must not change on failure";
}

TEST_F(ActiveTakeTest, ItemStringFormatsItemAndTakeGuids) {
  FakeItem* it = MakeItem(0x1A, {MakeTake(0x2B)}, 0);
  ActiveTake at(reinterpret_cast<MediaItem*>(it));

  char buf[256];
  EXPECT_EQ(at.ItemString(buf, sizeof(buf)), buf);
  EXPECT_STREQ(buf,
               "ITEM {0000001A-0000-0000-0000-000000000000} "
               "{0000002B-0000-0000-0000-000000000000}");
}

TEST_F(ActiveTakeTest, ItemStringTruncatesToMaxLen) {
  FakeItem* it = MakeItem(1, {MakeTake(2)}, 0);
  ActiveTake at(reinterpret_cast<MediaItem*>(it));

  char buf[16];
  at.ItemString(buf, sizeof(buf));
  EXPECT_EQ(strlen(buf), sizeof(buf) - 1);
  EXPECT_EQ(std::string(buf, 5), "ITEM ");
}

// ---------------------------------------------------------------------------
// ActiveTakeTrack

TEST_F(ActiveTakeTest, TrackConstructorSkipsItemsWithoutTakes) {
  FakeItem* withTake = MakeItem(2, {MakeTake(20)}, 0);
  FakeItem* noTake = MakeItem(3, {}, 0);
  FakeItem* withTake2 = MakeItem(4, {MakeTake(40), MakeTake(41)}, 1);
  FakeTrack* tr = MakeTrack(1, {withTake, noTake, withTake2});

  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(tr));

  EXPECT_TRUE(GuidsEqual(&att.m_guid, &tr->guid));
  ASSERT_EQ(att.m_items.GetSize(), 2);
  EXPECT_TRUE(GuidsEqual(&att.m_items.Get(0)->m_item, &withTake->guid));
  EXPECT_TRUE(GuidsEqual(&att.m_items.Get(1)->m_item, &withTake2->guid));
  EXPECT_TRUE(GuidsEqual(&att.m_items.Get(1)->m_activeTake,
                         &withTake2->takes[1]->guid));
}

TEST_F(ActiveTakeTest, TrackConstructorWithNoItemsIsEmpty) {
  FakeTrack* tr = MakeTrack(1);

  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(tr));

  EXPECT_EQ(att.m_items.GetSize(), 0);
}

TEST_F(ActiveTakeTest, TrackConstructFromLineParserReadsGuid) {
  LineParser lp;
  lp.parse("<ACTIVETAKESTRACK {00000005-0000-0000-0000-000000000000}");

  ActiveTakeTrack att(&lp);

  const GUID five = MakeGuid(5);
  EXPECT_TRUE(GuidsEqual(&att.m_guid, &five));
  EXPECT_EQ(att.m_items.GetSize(), 0);
}

TEST_F(ActiveTakeTest, TrackRestoreAppliesActiveTakesToMatchingItems) {
  FakeTake* a = MakeTake(10);
  FakeTake* b = MakeTake(11);
  FakeItem* savedA = MakeItem(1, {a, b}, /*curTake=*/1);
  FakeItem* savedB = MakeItem(2, {MakeTake(12), MakeTake(13)}, /*curTake=*/0);
  FakeTrack* saved = MakeTrack(100, {savedA, savedB});
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(saved));

  // Same items on a new track, in reverse order, with their takes reset.
  FakeItem* newA = MakeItem(1, {MakeTake(10), MakeTake(11)}, 0);
  FakeItem* newB = MakeItem(2, {MakeTake(12), MakeTake(13)}, 1);
  FakeTrack* target = MakeTrack(200, {newB, newA});

  att.Restore(reinterpret_cast<MediaTrack*>(target));

  EXPECT_EQ(newA->curTake, 1);
  EXPECT_EQ(newB->curTake, 0);
  EXPECT_EQ(att.m_items.GetSize(), 2) << "matched items are kept";
}

TEST_F(ActiveTakeTest, TrackRestoreDropsItemsWhoseTakeIsMissing) {
  FakeItem* saved = MakeItem(1, {MakeTake(10)}, 0);
  FakeTrack* savedTrack = MakeTrack(100, {saved});
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(savedTrack));

  // Item is present but none of its takes match the saved active take.
  FakeItem* target = MakeItem(1, {MakeTake(99)}, 0);
  FakeTrack* track = MakeTrack(200, {target});

  att.Restore(reinterpret_cast<MediaTrack*>(track));

  EXPECT_EQ(att.m_items.GetSize(), 0);
}

TEST_F(ActiveTakeTest, TrackRestoreIgnoresUnmatchedItems) {
  FakeItem* saved = MakeItem(1, {MakeTake(10), MakeTake(11)}, 1);
  FakeTrack* savedTrack = MakeTrack(100, {saved});
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(savedTrack));

  FakeItem* stranger = MakeItem(50, {MakeTake(10), MakeTake(11)}, 0);
  FakeTrack* track = MakeTrack(200, {stranger});

  att.Restore(reinterpret_cast<MediaTrack*>(track));

  EXPECT_EQ(stranger->curTake, 0);
  EXPECT_EQ(att.m_items.GetSize(), 1);
}

TEST_F(ActiveTakeTest, TrackRestoreWithoutSavedItemsIsNoOp) {
  FakeTrack* savedTrack = MakeTrack(100);
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(savedTrack));

  FakeItem* it = MakeItem(1, {MakeTake(10), MakeTake(11)}, 0);
  FakeTrack* track = MakeTrack(200, {it});
  att.Restore(reinterpret_cast<MediaTrack*>(track));

  EXPECT_EQ(it->curTake, 0);
}

TEST_F(ActiveTakeTest, TrackRestoreOnEmptyTrackIsNoOp) {
  FakeItem* saved = MakeItem(1, {MakeTake(10)}, 0);
  FakeTrack* savedTrack = MakeTrack(100, {saved});
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(savedTrack));

  FakeTrack* empty = MakeTrack(200);
  att.Restore(reinterpret_cast<MediaTrack*>(empty));

  EXPECT_EQ(att.m_items.GetSize(), 1);
}

TEST_F(ActiveTakeTest, TrackItemStringFormatsTrackGuid) {
  FakeTrack* tr = MakeTrack(0xABC);
  ActiveTakeTrack att(reinterpret_cast<MediaTrack*>(tr));

  char buf[256];
  EXPECT_EQ(att.ItemString(buf, sizeof(buf)), buf);
  EXPECT_STREQ(buf, "<ACTIVETAKESTRACK {00000ABC-0000-0000-0000-000000000000}");
}

// ---------------------------------------------------------------------------
// SaveActiveTakes / RestoreActiveTakes

TEST_F(ActiveTakeTest, SaveActiveTakesStoresOnlySelectedTracks) {
  FakeTrack* unselected = MakeTrack(1, {MakeItem(10, {MakeTake(11)}, 0)}, 0);
  FakeTrack* selected =
      MakeTrack(2, {MakeItem(20, {MakeTake(21)}, 0)}, /*selected=*/1);
  (void)unselected;

  SaveActiveTakes();

  ASSERT_EQ(g_activeTakeTracks.Get()->GetSize(), 1);
  EXPECT_TRUE(
      GuidsEqual(&g_activeTakeTracks.Get()->Get(0)->m_guid, &selected->guid));
}

TEST_F(ActiveTakeTest, SaveActiveTakesReplacesPreviousEntryForTrack) {
  FakeTrack* tr = MakeTrack(1, {MakeItem(10, {MakeTake(11)}, 0)}, 1);
  SaveActiveTakes();
  ASSERT_EQ(g_activeTakeTracks.Get()->GetSize(), 1);

  tr->items[0]->curTake = 0;
  SaveActiveTakes();

  EXPECT_EQ(g_activeTakeTracks.Get()->GetSize(), 1)
      << "saving again must not duplicate the track entry";
}

TEST_F(ActiveTakeTest, RestoreActiveTakesAppliesSavedStateToSelectedTracks) {
  FakeItem* item = MakeItem(10, {MakeTake(11), MakeTake(12)}, 1);
  FakeTrack* tr = MakeTrack(1, {item}, /*selected=*/1);
  SaveActiveTakes();

  // Change the active take, then restore it.
  item->curTake = 0;
  EXPECT_CALL(*reaper_, UpdateArrange()).Times(1);
  RestoreActiveTakes();

  EXPECT_EQ(item->curTake, 1);
  (void)tr;
}

TEST_F(ActiveTakeTest, RestoreActiveTakesSkipsUnselectedTracks) {
  FakeItem* item = MakeItem(10, {MakeTake(11), MakeTake(12)}, 1);
  FakeTrack* tr = MakeTrack(1, {item}, /*selected=*/1);
  SaveActiveTakes();

  item->curTake = 0;
  tr->selected = 0;
  RestoreActiveTakes();

  EXPECT_EQ(item->curTake, 0);
}
