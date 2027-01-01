#include <gtest/gtest.h>
#include <thread>
#include "core/SaveSnapshot.h"
#include "core/TimeUtils.h"
#include "core/SaveWatch.h"
#include "TestUtils.h"

TEST(SaveSnapshot, FindsCreatedDirAndOverwrittenFile) {
  TempDir tmp;
  auto game = tmp.path() / "game";
  writeFile(game / "save" / "slot1.sav", "old");

  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(game)};
  opts.maxDepth = 4;
  opts.skipNames = {"cache", "logs", "temp"};

  cy::SaveSnapshot snap;
  const uint64_t start = cy::time::currentFileTime();
  ASSERT_TRUE(snap.captureBefore(opts, start).ok);
  std::this_thread::sleep_for(std::chrono::milliseconds(30));

  writeFile(game / "save" / "slot1.sav", "new");       // overwrite, dir mtime may not change
  writeFile(game / "newdir" / "profile.dat", "x");      // created dir

  auto r = snap.findCandidates(opts, start, "MyGame");
  ASSERT_TRUE(r.ok) << r.error;
  bool foundSave = false, foundNew = false;
  for (const auto& c : r.value) {
    if (c.dirName == "save") { foundSave = true; EXPECT_TRUE(c.modifiedDuringSession); }
    if (c.dirName == "newdir") { foundNew = true; EXPECT_TRUE(c.createdDuringSession); }
  }
  EXPECT_TRUE(foundSave);
  EXPECT_TRUE(foundNew);
}

TEST(SaveSnapshot, HonorsMaxDepthAndSkipNames) {
  TempDir tmp;
  auto game = tmp.path() / "game";
  writeFile(game / "save" / "slot1.sav", "old");
  writeFile(game / "cache" / "slot2.sav", "old");
  writeFile(game / "deep" / "deeper" / "slot3.sav", "old");

  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(game)};
  opts.maxDepth = 1;  // root is 0, direct children are 1
  opts.skipNames = {"cache"};

  cy::SaveSnapshot snap;
  const uint64_t start = cy::time::currentFileTime();
  ASSERT_TRUE(snap.captureBefore(opts, start).ok);
  std::this_thread::sleep_for(std::chrono::milliseconds(30));

  writeFile(game / "save" / "slot1.sav", "new");  // at the maxDepth boundary
  writeFile(game / "cache" / "slot2.sav", "new");
  writeFile(game / "deep" / "deeper" / "slot3.sav", "new");

  auto r = snap.findCandidates(opts, start, "");
  ASSERT_TRUE(r.ok) << r.error;
  for (const auto& c : r.value) {
    EXPECT_NE(c.dirName, "cache");
    EXPECT_NE(c.dirName, "deeper");
  }
  bool foundSave = false;
  for (const auto& c : r.value) {
    if (c.dirName == "save") {
      foundSave = true;
      EXPECT_TRUE(c.modifiedDuringSession);
    }
  }
  EXPECT_TRUE(foundSave);
}

TEST(SaveSnapshot, ModifiedUnrelatedDirIsNotEmitted) {
  TempDir tmp;
  auto game = tmp.path() / "game";
  writeFile(game / "unrelated" / "note.txt", "old");

  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(game)};
  opts.maxDepth = 3;

  cy::SaveSnapshot snap;
  const uint64_t start = cy::time::currentFileTime();
  ASSERT_TRUE(snap.captureBefore(opts, start).ok);
  std::this_thread::sleep_for(std::chrono::milliseconds(30));

  // Modified this session, but it has no save-like name/extension and the
  // (empty) game name is not in its path, so it must not be admitted.
  writeFile(game / "unrelated" / "note.txt", "new");

  auto r = snap.findCandidates(opts, start, "");
  ASSERT_TRUE(r.ok) << r.error;
  for (const auto& c : r.value) {
    EXPECT_NE(c.dirName, "unrelated");
  }
  EXPECT_TRUE(r.value.empty());
}

TEST(SaveSnapshot, CountsOverlappingRootsOnceAndRanksBeyondSampleCap) {
  TempDir tmp;
  const auto game = tmp.path() / "game";
  const auto dir = game / "001";
  for (int i = 0; i < 14; ++i)
    writeFile(dir / ("asset" + std::to_string(i) + ".txt"), "x");
  writeFile(game / "002" / "preferences.json", "{}");
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(game), cy::path::toUtf8(dir)};
  cy::SaveSnapshot snap;
  ASSERT_TRUE(snap.captureBefore(opts, 0).ok);
  writeFile(dir / "slot.RMMZSAVE", "123");
  auto found = snap.findCandidates(opts, 0, "");
  ASSERT_TRUE(found.ok);
  ASSERT_EQ(found.value.size(), 2u);
  const auto& winner = found.value.front();
  EXPECT_EQ(winner.dirName, "001");
  EXPECT_EQ(winner.fileCount, 15);
  EXPECT_EQ(winner.sizeBytes, 17u);
  EXPECT_EQ(winner.saveLikeCount, 1);
  EXPECT_EQ(winner.sampleFiles.size(), 10u);
  EXPECT_TRUE(winner.changedSave);
  EXPECT_FALSE(found.value.back().changedSave);
  EXPECT_GT(winner.score, found.value.back().score);
}

TEST(SaveSnapshot, DetectsWriteEvenWhenTimestampPredatesCutoff) {
  TempDir tmp;
  const auto dir = tmp.path() / "001";
  writeFile(dir / "slot.sav", "a");
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(dir)};
  cy::SaveSnapshot snap;
  ASSERT_TRUE(snap.captureBefore(opts, 0).ok);
  writeFile(dir / "slot.sav", "abc");
  // Ignore all timestamp evidence to isolate directory notifications.
  auto found = snap.findCandidates(opts, UINT64_MAX, "");
  ASSERT_TRUE(found.ok);
  ASSERT_EQ(found.value.size(), 1u);
  EXPECT_TRUE(found.value.front().changedSave);
  EXPECT_TRUE(found.value.front().modifiedDuringSession);
}

TEST(SaveSnapshot, WatchStopsRepeatedlyAndReleasesHandles) {
  TempDir tmp;
  const auto root = cy::path::toUtf8(tmp.path());
  DWORD before = 0, after = 0;
  ASSERT_TRUE(GetProcessHandleCount(GetCurrentProcess(), &before));
  for (int i = 0; i < 24; ++i) {
    cy::SaveWatch watch({root, root, root + "/missing"});
    if (i % 2) continue;  // Cancel while a read is pending.
    const auto slot = tmp.path() / ("slot" + std::to_string(i) + ".sav");
    writeFile(slot, "abc");
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    const auto events = watch.stop();
    EXPECT_TRUE(events.contains(cy::path::normalizeForCompare(cy::path::toUtf8(slot))));
    EXPECT_EQ(events, watch.stop());
  }
  ASSERT_TRUE(GetProcessHandleCount(GetCurrentProcess(), &after));
  EXPECT_LE(after, before + 2);
}

TEST(SaveSnapshot, TimestampFallbackBeyondWatchLimit) {
  TempDir tmp;
  cy::SnapshotOptions options;
  for (int i = 0; i < MAXIMUM_WAIT_OBJECTS; ++i) {
    const auto dir = tmp.path() / std::to_string(i);
    std::filesystem::create_directories(dir);
    options.roots.push_back(cy::path::toUtf8(dir));
  }
  // One event is reserved for shutdown, so the last root is snapshot-only.
  cy::SaveSnapshot snapshot;
  ASSERT_TRUE(snapshot.captureBefore(options, 0).ok);
  const auto last = cy::path::fromUtf8(options.roots.back());
  for (int i = 0; i < 128; ++i)
    writeFile(last / (std::to_string(i) + ".sav"), "new");
  const auto found = snapshot.findCandidates(options, 0, "");
  ASSERT_TRUE(found.ok);
  ASSERT_EQ(found.value.size(), 1u);
  EXPECT_EQ(found.value.front().fileCount, 128);
  EXPECT_TRUE(found.value.front().changedSave);
}

TEST(SaveSnapshot, PotionCraftSlotsRankAboveUnrelatedJsonAndLogs) {
  TempDir tmp;
  const auto root = tmp.path() / "LocalLow";
  const auto slots = root / "Studio" / "Game" / "SavesSteam";
  writeFile(slots / "old.pcSave", "old");
  writeFile(slots.parent_path() / "Player.log", "log");
  for (int i = 0; i < 8; ++i)
    writeFile(root / ("profile" + std::to_string(i)) / "config.json", "old");
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(root)};
  cy::SaveSnapshot snapshot;
  const auto start = cy::time::currentFileTime();
  ASSERT_TRUE(snapshot.captureBefore(opts, start).ok);
  writeFile(slots / "old.pcSave", "updated");
  writeFile(slots / "global.pcgsave", "global");
  writeFile(slots.parent_path() / "Player.log", "log update");
  for (int i = 0; i < 8; ++i)
    writeFile(root / ("profile" + std::to_string(i)) / "config.json", "new");
  auto result = snapshot.findCandidates(opts, start, "本地化标题");
  ASSERT_TRUE(result.ok);
  ASSERT_FALSE(result.value.empty());
  const auto& best = result.value.front();
  EXPECT_EQ(best.dirName, "SavesSteam");
  EXPECT_EQ(best.saveLikeCount, 2);
  EXPECT_TRUE(best.changedSave);
  EXPECT_TRUE(best.modifiedDuringSession);
  EXPECT_TRUE(cy::isDedicatedSaveExtension("PCSAVE"));
  EXPECT_TRUE(cy::isDedicatedSaveExtension(".pcgsave"));
  EXPECT_FALSE(cy::isDedicatedSaveExtension(".json"));
  EXPECT_FALSE(cy::isDedicatedSaveExtension(".dat"));
}

TEST(SaveSnapshot, CancelledScanReturnsNoPartialResultsAndCanRestart) {
  TempDir tmp;
  auto slot = tmp.path() / "save" / "one.sav";
  writeFile(slot, "initial");
  cy::SaveSnapshot snapshot;
  cy::SnapshotOptions options;
  options.roots = {cy::path::toUtf8(tmp.path())};
  std::stop_source stop;
  options.stop = stop.get_token();
  ASSERT_TRUE(snapshot.captureBefore(options, 0).ok);
  writeFile(slot, "updated");
  stop.request_stop();
  auto cancelled = snapshot.findCandidates(options, 0, "");
  EXPECT_FALSE(cancelled.ok);
  EXPECT_TRUE(cancelled.value.empty());
  EXPECT_FALSE(snapshot.captureBefore(options, 0).ok);
  options.stop = {};
  ASSERT_TRUE(snapshot.captureBefore(options, 0).ok);
  auto next = snapshot.findCandidates(options, 0, "");
  ASSERT_TRUE(next.ok);
  EXPECT_EQ(next.value.size(), 1u);
}

TEST(SaveSnapshot, NestedUnicodeRenameUsesNotificationWithOldFileTime) {
  TempDir tmp;
  const auto nested = tmp.path() / "进度" / "Álbum";
  writeFile(nested / "pending.tmp", "game data");
  cy::SnapshotOptions options;
  options.roots = {cy::path::toUtf8(tmp.path())};
  cy::SaveSnapshot snapshot;
  ASSERT_TRUE(snapshot.captureBefore(options, 0).ok);
  std::filesystem::rename(nested / "pending.tmp", nested / "自动存档.PCSAVE");
  const auto found = snapshot.findCandidates(options, UINT64_MAX, "");
  ASSERT_TRUE(found.ok);
  ASSERT_EQ(found.value.size(), 1u);
  EXPECT_TRUE(found.value.front().changedSave);
  EXPECT_TRUE(found.value.front().modifiedDuringSession);
}

TEST(SaveSnapshot, PreservedTimestampDatNeedsARecognizedSaveDirectory) {
  TempDir tmp;
  const auto save = tmp.path() / "Save_CN";
  const auto noise = tmp.path() / "cache";
  writeFile(save / "incoming.tmp", "old");
  writeFile(noise / "incoming.tmp", "old");
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(tmp.path())};
  cy::SaveSnapshot snapshot;
  ASSERT_TRUE(snapshot.captureBefore(opts, 0).ok);
  std::filesystem::rename(save / "incoming.tmp", save / "slot.DAT");
  std::filesystem::rename(noise / "incoming.tmp", noise / "cache.dat");
  auto result = snapshot.findCandidates(opts, UINT64_MAX, "Example");
  ASSERT_TRUE(result.ok);
  ASSERT_EQ(result.value.size(), 2u);
  EXPECT_EQ(result.value[0].dirName, "Save_CN");
  EXPECT_TRUE(result.value[0].modifiedDuringSession);
  EXPECT_TRUE(result.value[0].changedSave);
  EXPECT_FALSE(result.value[1].modifiedDuringSession);
  EXPECT_FALSE(result.value[1].changedSave);
  EXPECT_FALSE(cy::isDedicatedSaveExtension(".dat"));
}

TEST(SaveSnapshot, DirectWatchRootSupportsSlotsButNotGenericData) {
  TempDir tmp;
  auto slots = tmp.path() / "savedata";
  auto unrelated = tmp.path() / "savedata_cache";
  writeFile(slots / "data.dat", "initial");
  writeFile(unrelated / "data.dat", "initial");
  cy::SaveWatch watch({cy::path::toUtf8(slots) + "/", cy::path::toUtf8(unrelated)});
  writeFile(slots / "data.dat", "updated slot");
  writeFile(unrelated / "data.dat", "unrelated update");
  auto changed = watch.stop();
  EXPECT_EQ(changed.size(), 1u);
  EXPECT_TRUE(changed.contains(cy::path::normalizeForCompare(
      cy::path::toUtf8(slots / "data.dat"))));
}

TEST(SaveSnapshot, IgnoresOnlyOwnBackupTreeIncludingNestedWatchRoots) {
  TempDir tmp;
  const auto data = tmp.path() / "数据";
  const auto staging = data / "backups" / ".tmp-1" / "saves" / "0";
  const auto sibling = data / "backups-other" / "save";
  const auto other = tmp.path() / "game" / "backups";
  for (const auto& dir : {staging, sibling, other})
    writeFile(dir / "slot.sav", "old");

  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(tmp.path()), cy::path::toUtf8(staging)};
  opts.excludedRoot = cy::path::toUtf8(data / "BACKUPS") + "/";
  cy::SaveWatch watch(opts.roots, opts.excludedRoot);
  cy::SaveSnapshot snapshot;
  ASSERT_TRUE(snapshot.captureBefore(opts, 0).ok);
  for (const auto& dir : {staging, sibling, other})
    writeFile(dir / "slot.sav", "new");
  const auto& changed = watch.stop();
  ASSERT_EQ(changed.size(), 2u);
  for (const auto& dir : {sibling, other}) {
    EXPECT_TRUE(changed.contains(cy::path::normalizeForCompare(
        cy::path::toUtf8(dir / "slot.sav"))));
  }
  auto found = snapshot.findCandidates(opts, 0, "");
  ASSERT_TRUE(found.ok);
  ASSERT_EQ(found.value.size(), 2u);
  for (const auto& candidate : found.value) {
    const auto dir = cy::path::fromUtf8(candidate.path);
    EXPECT_TRUE(dir == sibling || dir == other);
    EXPECT_TRUE(candidate.changedSave);
  }
}
