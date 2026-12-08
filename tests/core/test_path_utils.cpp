#include <gtest/gtest.h>
#include "core/PathUtils.h"
#include "core/TimeUtils.h"
#include "TestUtils.h"

TEST(PathUtils, Utf8RoundTripUnicode) {
  const std::string utf8 = "D:\\Games\\示例 游戏\\sample.exe";
  EXPECT_EQ(cy::path::toUtf8(cy::path::fromUtf8(utf8)), utf8);
}

TEST(PathUtils, LongPathRoundTripAndNormalize) {
  // >260 UTF-16 characters. This exercises string conversion and comparison
  // normalization without relying on the test process having a longPathAware
  // manifest (the packaged app embeds one).
  std::string path = "D:\\Games\\示例 游戏\\长路径";
  for (int i = 0; i < 20; ++i) {
    path += "\\very_long_segment_" + std::to_string(i);
  }
  path += "\\存档.sav";
  ASSERT_GT(path.size(), 260u);

  EXPECT_EQ(cy::path::toUtf8(cy::path::fromUtf8(path)), path);

  const std::string normalized = cy::path::normalizeForCompare(path);
  EXPECT_GT(normalized.size(), 260u);
  EXPECT_EQ(normalized.find('\\'), std::string::npos);
  EXPECT_NE(normalized.find("/存档.sav"), std::string::npos);
}

TEST(PathUtils, QuoteArgWithSpaces) {
  EXPECT_EQ(cy::path::quoteArg("D:\\Games\\My Games\\a.exe"), "\"D:\\Games\\My Games\\a.exe\"");
  EXPECT_EQ(cy::path::quoteArg("D:\\Games\\a.exe"), "D:\\Games\\a.exe");
}

TEST(PathUtils, KnownDocumentsExists) {
  auto r = cy::path::knownFolderPath(cy::path::KnownFolder::Documents);
  ASSERT_TRUE(r.ok) << r.error;
  EXPECT_TRUE(std::filesystem::exists(r.value));
}

TEST(TimeUtils, IsoFormatLooksValid) {
  const auto s = cy::time::nowIso8601();
  EXPECT_NE(s.find('T'), std::string::npos);
  EXPECT_GE(s.size(), 19u);
  EXPECT_TRUE(s.find('+') != std::string::npos || s.ends_with("Z"));
}

TEST(Ids, UuidLooksValid) {
  const auto id = cy::newUuid();
  EXPECT_EQ(id.size(), 36u);
  EXPECT_EQ(id[8], '-');
}
