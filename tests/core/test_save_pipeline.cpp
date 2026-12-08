#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>

#include "TestUtils.h"
#include "core/ProcessLauncher.h"
#include "core/SaveSnapshot.h"
#include "core/TimeUtils.h"

// End-to-end check of the save-location pipeline used by the first-run wizard:
// capture a baseline, run TestGame so it writes a save file, wait for the whole
// process tree to exit, then analyse the snapshot.
TEST(SavePipeline, DetectsFileWrittenByLaunchedGame) {
  TempDir tmp;
  auto gameDir = tmp.path() / "game";
  std::filesystem::create_directories(gameDir);

  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(gameDir)};
  opts.maxDepth = 4;
  cy::SaveSnapshot snap;
  const uint64_t start = cy::time::currentFileTime();
  ASSERT_TRUE(snap.captureBefore(opts, start).ok);

  auto exe = std::filesystem::path(std::getenv("TEST_GAME_PATH"));
  auto launched = cy::launchProcess(
      {cy::path::toUtf8(exe),
       "--write-save \"" + cy::path::toUtf8(gameDir) + "\" --sleep-ms 900",
       cy::path::toUtf8(exe.parent_path())});
  ASSERT_TRUE(launched.ok) << launched.error;
  ASSERT_TRUE(
      cy::waitForProcessTree(launched.value.job, [] { return false; }, 50).ok);

  auto r = snap.findCandidates(opts, start, "TestGame");
  ASSERT_TRUE(r.ok) << r.error;
  bool found = false;
  for (const auto& c : r.value) {
    if (c.dirName == "save") found = true;
  }
  EXPECT_TRUE(found);
}
