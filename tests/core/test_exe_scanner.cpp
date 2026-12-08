#include <gtest/gtest.h>
#include "core/ExeScanner.h"
#include "TestUtils.h"

static void bigFile(const std::filesystem::path& p, size_t bytes = 2 * 1024 * 1024) {
  writeFile(p, std::string(bytes, 'x'));
}

TEST(ExeScanner, RanksChinesePatchAndExcludesHelpers) {
  TempDir tmp;
  auto folder = tmp.path() / "MyGame";
  bigFile(folder / "MyGame_cn.exe");
  bigFile(folder / "MyGame.exe");
  writeFile(folder / "config.exe", "x");
  writeFile(folder / "unins000.exe", "x");
  writeFile(folder / "bin" / "extra.exe", "x");

  auto r = cy::scanFolder(cy::path::toUtf8(folder), 3);
  ASSERT_TRUE(r.ok) << r.error;
  ASSERT_GE(r.value.size(), 2u);
  EXPECT_EQ(r.value[0].fileName, "MyGame_cn.exe");
  EXPECT_EQ(r.value[1].fileName, "MyGame.exe");
  for (const auto& c : r.value) {
    EXPECT_NE(c.fileName, "config.exe");
    EXPECT_NE(c.fileName, "unins000.exe");
  }
}

TEST(ExeScanner, ScoreSignals) {
  EXPECT_GT(cy::scoreExeCandidate("MyGame_cn.exe", 2'000'000, "", "MyGame"),
            cy::scoreExeCandidate("MyGame.exe", 2'000'000, "", "MyGame"));
  EXPECT_GT(cy::scoreExeCandidate("MyGame.exe", 2'000'000, "", "MyGame"),
            cy::scoreExeCandidate("MyGame.exe", 100, "", "MyGame"));
  EXPECT_LT(cy::scoreExeCandidate("MyGameLauncher.exe", 2'000'000, "", "MyGame"),
            cy::scoreExeCandidate("MyGame.exe", 2'000'000, "", "MyGame"));
}
