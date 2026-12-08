#include <gtest/gtest.h>
#include "core/GameLibrary.h"
#include "TestUtils.h"

static cy::NewGame newGame() {
  return {"示例游戏", "D:\\Games\\示例 游戏\\sample.exe", "", "D:\\Games\\示例 游戏"};
}

TEST(GameLibrary, AddUpdateRemove) {
  TempDir tmp;
  cy::GameLibrary lib(tmp.path());
  ASSERT_TRUE(lib.load().ok);
  auto added = lib.addGame(newGame());
  ASSERT_TRUE(added.ok) << added.error;
  EXPECT_EQ(added.value.id.size(), 36u);
  EXPECT_FALSE(added.value.addedAt.empty());
  EXPECT_EQ(added.value.launchCount, 0);
  ASSERT_NE(lib.find(added.value.id), nullptr);

  auto dup = lib.addGame(newGame());
  EXPECT_FALSE(dup.ok);

  auto copy = added.value;
  copy.name = "示例游戏 汉化版";
  ASSERT_TRUE(lib.updateGame(copy).ok);
  EXPECT_EQ(lib.find(copy.id)->name, "示例游戏 汉化版");

  ASSERT_TRUE(lib.removeGame(copy.id).ok);
  EXPECT_EQ(lib.find(copy.id), nullptr);
}

TEST(GameLibrary, FailedReloadKeepsGamesAndRefusesSave) {
  TempDir tmp;
  cy::GameLibrary lib(tmp.path());
  ASSERT_TRUE(lib.load().ok);
  auto added = lib.addGame(newGame());
  ASSERT_TRUE(added.ok) << added.error;

  // Corrupt the primary file. This first save had no previous library, so
  // there is no .bak to fall back to and the next load must fail.
  writeFile(tmp.path() / "library.json", "{ not valid json");

  const auto reloaded = lib.load();
  EXPECT_FALSE(reloaded.ok);

  // The last good in-memory library is kept, not cleared.
  ASSERT_EQ(lib.games().size(), 1u);
  EXPECT_EQ(lib.games()[0].id, added.value.id);

  // A save after the failure must not overwrite the on-disk file with the
  // surviving one-game in-memory copy.
  EXPECT_FALSE(lib.save().ok);
  cy::LibraryStore disk(tmp.path());
  EXPECT_FALSE(disk.load().ok) << "failed load must not persist an empty/partial library";
}

TEST(GameLibrary, SessionRecording) {
  TempDir tmp;
  cy::GameLibrary lib(tmp.path());
  ASSERT_TRUE(lib.load().ok);
  auto added = lib.addGame(newGame());
  ASSERT_TRUE(added.ok);
  ASSERT_TRUE(lib.markLaunched(added.value.id, "2026-12-05T20:00:00+08:00").ok);
  ASSERT_TRUE(lib.recordSession(added.value.id, 120, "2026-12-05T20:02:00+08:00").ok);
  const auto* g = lib.find(added.value.id);
  ASSERT_NE(g, nullptr);
  EXPECT_EQ(g->launchCount, 1);
  EXPECT_EQ(g->playtimeSeconds, 120);
  EXPECT_EQ(g->lastPlayedAt, "2026-12-05T20:02:00+08:00");
}
