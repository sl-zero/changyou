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
