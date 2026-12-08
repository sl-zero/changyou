#include <gtest/gtest.h>
#include "core/SaveLocator.h"

TEST(SaveLocator, Extensions) {
  EXPECT_TRUE(cy::isSaveLikeExtension(".sav"));
  EXPECT_TRUE(cy::isSaveLikeExtension("sav"));
  EXPECT_TRUE(cy::isSaveLikeExtension(".rpgsave"));
  EXPECT_FALSE(cy::isSaveLikeExtension(".exe"));
}

TEST(SaveLocator, AsdIsNotSaveLike) {
  EXPECT_FALSE(cy::isSaveLikeExtension(".asd"));
  EXPECT_TRUE(cy::isSaveLikeExtension(".sav"));
}

TEST(SaveLocator, NoiseMarkersMatchDirectoryTokensNotSubstrings) {
  cy::SaveCandidate neutral;
  neutral.path = "C:\\Games\\MyGame\\save";
  neutral.dirName = "save";
  neutral.fileCount = 5;
  neutral.sizeBytes = 1000;

  const int neutralScore = cy::scoreSaveCandidate(neutral, "MyGame");

  cy::SaveCandidate logic = neutral;
  logic.path = "C:\\Games\\MyGame\\GameLogic\\save";
  EXPECT_EQ(cy::scoreSaveCandidate(logic, "MyGame"), neutralScore);

  cy::SaveCandidate templates = neutral;
  templates.path = "C:\\Games\\MyGame\\Templates\\save";
  EXPECT_EQ(cy::scoreSaveCandidate(templates, "MyGame"), neutralScore);

  cy::SaveCandidate gpuCache = neutral;
  gpuCache.path = "C:\\Games\\MyGame\\GPUCache\\save";
  EXPECT_LT(cy::scoreSaveCandidate(gpuCache, "MyGame"), neutralScore);
}

TEST(SaveLocator, ScoresSaveHigherThanBundledAndCache) {
  cy::SaveCandidate active;
  active.dirName = "save";
  active.fileCount = 10;
  active.sizeBytes = 1000;
  active.modifiedDuringSession = true;
  active.createdDuringSession = true;

  cy::SaveCandidate bundled = active;
  bundled.dirName = "全CG存档";
  bundled.modifiedDuringSession = false;

  cy::SaveCandidate cache = active;
  cache.dirName = "GPUCache";

  EXPECT_GT(cy::scoreSaveCandidate(active, "示例游戏"),
            cy::scoreSaveCandidate(bundled, "示例游戏"));
  EXPECT_GT(cy::scoreSaveCandidate(active, "示例游戏"),
            cy::scoreSaveCandidate(cache, "示例游戏"));
}
