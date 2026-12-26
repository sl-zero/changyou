#include <gtest/gtest.h>
#include <fstream>
#include "core/LibraryStore.h"
#include "TestUtils.h"

static cy::Game sampleGame() {
  cy::Game g;
  g.id = "id-1";
  g.name = "示例游戏";
  g.executable = "D:\\Games\\示例 游戏\\sample.exe";
  g.arguments = "-window";
  g.workingDirectory = "D:\\Games\\示例 游戏";
  g.coverPath = "covers/ab12.png";
  g.heroPath = "covers/ab12_hero.webp";
  g.savePaths = {{"D:\\Games\\示例 游戏\\save", "主存档", true}};
  g.playtimeSeconds = 7320;
  g.lastPlayedAt = "2026-12-05T21:10:00+08:00";
  g.addedAt = "2026-12-01T10:00:00+08:00";
  g.launchCount = 4;
  g.notes = "note";
  g.launchNote = "";
  g.missing = false;
  return g;
}

TEST(LibraryStore, RoundTripKeepsUnicodeAndFields) {
  TempDir tmp;
  cy::LibraryStore store(tmp.path());
  ASSERT_TRUE(store.save({sampleGame()}).ok);
  auto r = store.load();
  ASSERT_TRUE(r.ok) << r.error;
  ASSERT_EQ(r.value.size(), 1u);
  EXPECT_EQ(r.value[0].name, "示例游戏");
  EXPECT_EQ(r.value[0].executable, sampleGame().executable);
  ASSERT_EQ(r.value[0].savePaths.size(), 1u);
  EXPECT_TRUE(r.value[0].savePaths[0].primary);
  EXPECT_EQ(r.value[0].playtimeSeconds, 7320);
}

TEST(LibraryStore, MissingFileReturnsEmpty) {
  TempDir tmp;
  cy::LibraryStore store(tmp.path());
  auto r = store.load();
  ASSERT_TRUE(r.ok);
  EXPECT_TRUE(r.value.empty());
}

TEST(LibraryStore, CorruptFileFallsBackToBak) {
  TempDir tmp;
  cy::LibraryStore store(tmp.path());
  ASSERT_TRUE(store.save({sampleGame()}).ok);
  ASSERT_TRUE(store.save({sampleGame()}).ok);  // creates .bak
  writeFile(store.libraryPath(), "{ not valid json");
  auto r = store.load();
  ASSERT_TRUE(r.ok) << r.error;
  ASSERT_EQ(r.value.size(), 1u);
}

TEST(LibraryStore, RecoveryCopySurvivesSaveAfterCorruptionAndMissingPrimary) {
  TempDir tmp;
  cy::LibraryStore store(tmp.path());
  ASSERT_TRUE(store.save({sampleGame()}).ok);
  ASSERT_TRUE(store.save({sampleGame()}).ok);
  writeFile(store.libraryPath(), "{");
  ASSERT_TRUE(store.load().ok);
  ASSERT_TRUE(store.save({}).ok);
  std::filesystem::remove(store.libraryPath());
  auto recovered = store.load();
  ASSERT_TRUE(recovered.ok) << recovered.error;
  ASSERT_EQ(recovered.value.size(), 1u);
  EXPECT_EQ(recovered.value.front().name, sampleGame().name);
}
