#include <gtest/gtest.h>
#include <fstream>

#include "core/SettingsStore.h"
#include "TestUtils.h"

TEST(SettingsStore, RoundTripKeepsGeometrySortAndRetention) {
  TempDir tmp;
  cy::SettingsStore store(tmp.path());

  cy::AppSettings settings;
  settings.hasWindowGeometry = true;
  settings.windowX = 120;
  settings.windowY = 80;
  settings.windowWidth = 1400;
  settings.windowHeight = 900;
  settings.sortMode = "name";
  settings.autoBackup = true;
  settings.backupRetention = 20;
  ASSERT_TRUE(store.save(settings).ok);

  const cy::AppSettings loaded = store.load();
  EXPECT_TRUE(loaded.hasWindowGeometry);
  EXPECT_EQ(loaded.windowX, 120);
  EXPECT_EQ(loaded.windowY, 80);
  EXPECT_EQ(loaded.windowWidth, 1400);
  EXPECT_EQ(loaded.windowHeight, 900);
  EXPECT_EQ(loaded.sortMode, "name");
  EXPECT_TRUE(loaded.autoBackup);
  EXPECT_EQ(loaded.backupRetention, 20);
}

TEST(SettingsStore, CorruptOrMissingFileReturnsDefaults) {
  TempDir tmp;
  cy::SettingsStore store(tmp.path());

  cy::AppSettings missing = store.load();
  EXPECT_FALSE(missing.autoBackup);
  EXPECT_FALSE(missing.hasWindowGeometry);
  EXPECT_EQ(missing.sortMode, "added");
  EXPECT_EQ(missing.backupRetention, 10);

  writeFile(store.settingsPath(), "{ not valid json");
  cy::AppSettings corrupt = store.load();
  EXPECT_FALSE(corrupt.hasWindowGeometry);
  EXPECT_EQ(corrupt.sortMode, "added");
  EXPECT_EQ(corrupt.backupRetention, 10);
}

TEST(SettingsStore, InvalidValuesFallBackToDefaults) {
  TempDir tmp;
  cy::SettingsStore store(tmp.path());
  writeFile(store.settingsPath(),
            R"({"schemaVersion":1,"sortMode":"bogus","backupRetention":7,)"
            R"("window":{"x":1,"y":2,"width":0,"height":800}})");

  const cy::AppSettings loaded = store.load();
  EXPECT_FALSE(loaded.hasWindowGeometry);
  EXPECT_EQ(loaded.sortMode, "added");
  EXPECT_EQ(loaded.backupRetention, 10);
}
