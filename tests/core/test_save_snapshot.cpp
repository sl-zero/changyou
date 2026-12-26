#include <gtest/gtest.h>
#include <thread>
#include "core/SaveSnapshot.h"
#include "core/TimeUtils.h"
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
