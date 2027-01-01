#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>

#include "TestUtils.h"
#include "core/PathUtils.h"
#include "core/ProcessLauncher.h"

static std::filesystem::path testGame() {
  const char* path = std::getenv("TEST_GAME_PATH");
  if (!path) return {};
  return std::filesystem::path(path);
}

TEST(ProcessLauncher, LaunchesAndWaitsForExit) {
  auto exe = testGame();
  auto r = cy::launchProcess({cy::path::toUtf8(exe), "--sleep-ms 800",
                              cy::path::toUtf8(exe.parent_path())});
  ASSERT_TRUE(r.ok) << r.error;
  auto start = std::chrono::steady_clock::now();
  auto wait = cy::waitForProcessTree(r.value.job, [] { return false; }, 50);
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
  EXPECT_TRUE(wait.ok) << wait.error;
  EXPECT_GE(ms, 700);
}

TEST(ProcessLauncher, WaitsForSpawnedChild) {
  auto exe = testGame();
  auto r = cy::launchProcess({cy::path::toUtf8(exe), "--spawn-child",
                              cy::path::toUtf8(exe.parent_path())});
  ASSERT_TRUE(r.ok) << r.error;
  auto start = std::chrono::steady_clock::now();
  auto wait = cy::waitForProcessTree(r.value.job, [] { return false; }, 50);
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
  EXPECT_TRUE(wait.ok) << wait.error;
  EXPECT_GE(ms, 1000);
}

TEST(ProcessLauncher, MissingExeFails) {
  TempDir tmp;
  auto r = cy::launchProcess({cy::path::toUtf8(tmp.path() / "nope.exe"), "",
                              cy::path::toUtf8(tmp.path())});
  EXPECT_FALSE(r.ok);
}

TEST(ProcessLauncher, StoppingTrackingLeavesGameAlive) {
  auto exe = testGame();
  auto launched = cy::launchProcess({cy::path::toUtf8(exe), "--sleep-ms 950",
                                     cy::path::toUtf8(exe.parent_path())});
  ASSERT_TRUE(launched.ok) << launched.error;
  const HANDLE child = OpenProcess(SYNCHRONIZE, FALSE, launched.value.pid);
  ASSERT_NE(child, nullptr);
  auto waited = cy::waitForProcessTree(launched.value.job, [] { return true; }, 20);
  EXPECT_FALSE(waited.ok);
  EXPECT_EQ(waited.error, "cancelled");
  launched.value.close();
  EXPECT_EQ(WaitForSingleObject(child, 100), WAIT_TIMEOUT);
  EXPECT_EQ(WaitForSingleObject(child, 5000), WAIT_OBJECT_0);
  CloseHandle(child);
}
