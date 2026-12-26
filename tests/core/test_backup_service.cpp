#include <gtest/gtest.h>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "core/BackupService.h"
#include "miniz.h"
#include "TestUtils.h"

static std::string readAll(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

TEST(BackupService, RoundTripRestoresFiles) {
  TempDir tmp;
  auto save = tmp.path() / "游戏" / "存档";
  writeFile(save / "slot1.sav", "old");
  writeFile(save / "slot2.sav", "old2");

  cy::Game g;
  g.id = "g1";
  g.name = "示例游戏";
  g.savePaths = {{cy::path::toUtf8(save), "主存档", true}};

  cy::BackupService svc(tmp.path() / "data");
  auto b = svc.createBackup(g, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(b.ok) << b.error;

  writeFile(save / "slot1.sav", "new");
  std::filesystem::remove(save / "slot2.sav");
  auto r = svc.restoreBackup(b.value, g.savePaths);
  ASSERT_TRUE(r.ok) << r.error;
  EXPECT_EQ(readAll(save / "slot1.sav"), "old");
  EXPECT_EQ(readAll(save / "slot2.sav"), "old2");
}

TEST(BackupService, RejectsUnsafeZipEntries) {
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("../evil.txt"));
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("/abs/evil.txt"));
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("C:\\evil.txt"));
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("a/../../b.txt"));
  EXPECT_TRUE(cy::BackupService::isSafeZipEntry("saves/0/slot1.sav"));
}

TEST(BackupService, EmptySavePathsFails) {
  TempDir tmp;
  cy::Game g;
  g.id = "g1";
  cy::BackupService svc(tmp.path());
  EXPECT_FALSE(svc.createBackup(g, "2026-12-05T21:30:00+08:00").ok);
}

static std::string backupManifest(int fileCount) {
  return std::string(
             R"({"schemaVersion":1,"gameId":"g1","gameName":"G",)"
             R"("createdAt":"2026-12-05T21:30:00+08:00",)"
             R"("appVersion":"0.1.0","sources":[{"index":0,)"
             R"("path":"C:/saves","label":"主存档","fileCount":)") +
         std::to_string(fileCount) + R"(,"sizeBytes":3}]})";
}

static bool makeZip(
    const std::filesystem::path& path,
    const std::vector<std::pair<std::string, std::string>>& entries) {
  mz_zip_archive zip{};
  if (!mz_zip_writer_init_heap(&zip, 0, 0)) return false;
  bool ok = true;
  for (const auto& [name, data] : entries) {
    ok = ok && mz_zip_writer_add_mem(&zip, name.c_str(), data.data(),
                                     data.size(), 6) != MZ_FALSE;
  }
  void* buffer = nullptr;
  size_t size = 0;
  if (ok) {
    ok = mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size) != MZ_FALSE;
  }
  if (ok) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char*>(buffer),
              static_cast<std::streamsize>(size));
    out.flush();
    ok = static_cast<bool>(out);
  }
  mz_zip_writer_end(&zip);
  if (buffer != nullptr) mz_free(buffer);
  return ok;
}

TEST(BackupService, RejectsNulTerminatedTraversalName) {
  std::string name = "saves/0/..";
  name.push_back('\0');
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry(name));
}

TEST(BackupService, RestoreRejectsTraversalZipEntry) {
  TempDir tmp;
  const std::filesystem::path zipPath = tmp.path() / "bad.zip";
  ASSERT_TRUE(makeZip(zipPath, {{"changyou-backup.json", backupManifest(1)},
                                {"saves/0/..", "evil"}}));

  cy::BackupRecord record;
  record.zipPath = cy::path::toUtf8(zipPath);
  record.gameId = "g1";
  cy::SavePath target;
  const std::filesystem::path targetDir = tmp.path() / "target";
  target.path = cy::path::toUtf8(targetDir);

  const auto r =
      cy::BackupService(tmp.path() / "data").restoreBackup(record, {target});
  EXPECT_FALSE(r.ok);
  EXPECT_NE(r.error.find("不安全"), std::string::npos) << r.error;
  EXPECT_FALSE(std::filesystem::exists(targetDir));
}

TEST(BackupService, SkipsTypeConfusedManifest) {
  TempDir tmp;
  const std::string manifest =
      R"({"schemaVersion":1,"gameId":5,"gameName":"G",)"
      R"("createdAt":"2026-12-05T21:30:00+08:00","appVersion":"0.1.0",)"
      R"("sources":[]})";
  const std::filesystem::path zipPath =
      tmp.path() / "data" / "backups" / "g1" / "typed.zip";
  ASSERT_TRUE(makeZip(zipPath, {{"changyou-backup.json", manifest}}));

  cy::BackupService svc(tmp.path() / "data");
  auto listed = svc.listBackups("g1");
  ASSERT_TRUE(listed.ok) << listed.error;
  EXPECT_TRUE(listed.value.empty());

  cy::BackupRecord record;
  record.zipPath = cy::path::toUtf8(zipPath);
  const auto restored = svc.restoreBackup(record, {});
  EXPECT_FALSE(restored.ok);
}

TEST(BackupService, RestoreRequiresDeclaredPayload) {
  TempDir tmp;
  const std::filesystem::path zipPath = tmp.path() / "missing.zip";
  ASSERT_TRUE(makeZip(zipPath, {{"changyou-backup.json", backupManifest(1)}}));

  cy::BackupRecord record;
  record.zipPath = cy::path::toUtf8(zipPath);
  cy::SavePath target;
  target.path = cy::path::toUtf8(tmp.path() / "target");

  const auto r =
      cy::BackupService(tmp.path() / "data").restoreBackup(record, {target});
  EXPECT_FALSE(r.ok);
}

TEST(BackupService, RestoreRejectsPathMismatchBeforeWriting) {
  TempDir tmp;
  const std::filesystem::path saveA = tmp.path() / "save-a";
  writeFile(saveA / "slot1.sav", "old");

  cy::Game game;
  game.id = "g1";
  game.name = "G";
  game.savePaths = {{cy::path::toUtf8(saveA), "主存档", true}};

  cy::BackupService svc(tmp.path() / "data");
  auto backup = svc.createBackup(game, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(backup.ok) << backup.error;

  // The live saves changed after the backup; that is allowed.
  writeFile(saveA / "slot1.sav", "new");

  // A different folder with the same source count must be refused before any
  // write, not restored into the wrong place.
  const std::filesystem::path saveB = tmp.path() / "save-b";
  writeFile(saveB / "keep.txt", "keep");
  cy::SavePath target{cy::path::toUtf8(saveB), "主存档", true};

  const auto restored = svc.restoreBackup(backup.value, {target});
  EXPECT_FALSE(restored.ok);
  EXPECT_NE(restored.error.find("不一致"), std::string::npos)
      << restored.error;
  EXPECT_EQ(readAll(saveB / "keep.txt"), "keep");
  EXPECT_FALSE(std::filesystem::exists(saveB / "slot1.sav"));
  EXPECT_EQ(readAll(saveA / "slot1.sav"), "new");
}

static std::string twoSourceManifest(const std::string& pathA,
                                     const std::string& pathB) {
  nlohmann::json manifest;
  manifest["schemaVersion"] = 1;
  manifest["gameId"] = "g1";
  manifest["gameName"] = "G";
  manifest["createdAt"] = "2026-12-05T21:30:00+08:00";
  manifest["appVersion"] = "0.1.0";
  manifest["sources"] = nlohmann::json::array(
      {{{"index", 0},
        {"path", pathA},
        {"label", "主存档"},
        {"fileCount", 1},
        {"sizeBytes", 7}},
       {{"index", 1},
        {"path", pathB},
        {"label", "其他"},
        {"fileCount", 1},
        {"sizeBytes", 7}}});
  return manifest.dump();
}

TEST(BackupService, MissingSecondPayloadStopsBeforeFirstWrite) {
  TempDir tmp;
  const std::filesystem::path saveA = tmp.path() / "a";
  const std::filesystem::path saveB = tmp.path() / "b";
  writeFile(saveA / "slot.sav", "v1");
  writeFile(saveB / "slot.sav", "v1");

  cy::Game game;
  game.id = "g1";
  game.name = "G";
  game.savePaths = {{cy::path::toUtf8(saveA), "主存档", true},
                    {cy::path::toUtf8(saveB), "其他", false}};

  cy::BackupService svc(tmp.path() / "data");
  writeFile(saveA / "slot.sav", "v2");
  writeFile(saveB / "slot.sav", "v2");
  // Snapshot taken immediately before a restore; this is the rollback source.
  auto preRestore = svc.createBackup(game, "2026-12-05T22:00:00+08:00");
  ASSERT_TRUE(preRestore.ok) << preRestore.error;

  // Crafted restore archive with two declared sources but only the first
  // payload. Neither target should be written.
  const std::filesystem::path zipPath = tmp.path() / "mid.zip";
  ASSERT_TRUE(makeZip(
      zipPath,
      {{"changyou-backup.json",
        twoSourceManifest(cy::path::toUtf8(saveA), cy::path::toUtf8(saveB))},
       {"saves/0/slot.sav", "partial"}}));

  cy::BackupRecord broken;
  broken.zipPath = cy::path::toUtf8(zipPath);
  broken.gameId = "g1";
  const auto failed = svc.restoreBackup(broken, game.savePaths);
  EXPECT_FALSE(failed.ok);
  EXPECT_NE(failed.error.find("saves/1"), std::string::npos) << failed.error;
  EXPECT_EQ(readAll(saveA / "slot.sav"), "v2");
  EXPECT_EQ(readAll(saveB / "slot.sav"), "v2");
}

TEST(BackupService, CopyFailureRemovesNewFilesOnly) {
  TempDir tmp;
  auto a = tmp.path() / "a";
  auto b = tmp.path() / "b";
  writeFile(a / "other.sav", "keep");
  writeFile(b / "blocked", "not a directory");
  auto zip = tmp.path() / "payload.zip";
  ASSERT_TRUE(makeZip(zip, {
      {"changyou-backup.json", twoSourceManifest(cy::path::toUtf8(a), cy::path::toUtf8(b))},
      {"saves/0/new.sav", "partial"}, {"saves/1/blocked/test.sav", "partial"}}));
  cy::BackupRecord record;
  record.zipPath = cy::path::toUtf8(zip);
  cy::BackupService service(tmp.path() / "data");
  auto result = service.restoreBackup(record, {{cy::path::toUtf8(a), "A", true},
                                               {cy::path::toUtf8(b), "B", false}});
  EXPECT_FALSE(result.ok);
  EXPECT_FALSE(std::filesystem::exists(a / "new.sav"));
  EXPECT_EQ(readAll(a / "other.sav"), "keep");
  EXPECT_EQ(readAll(b / "blocked"), "not a directory");
}

TEST(BackupService, AutoBackupDetectsSameSizeChangesAndSkipsDuplicates) {
  TempDir tmp;
  auto root = tmp.path() / "saves";
  auto file = root / "slot.sav";
  cy::Game game;
  game.id = "g1";
  game.savePaths = {{cy::path::toUtf8(root), "A", true}};
  cy::BackupService service(tmp.path() / "data");
  writeFile(file, "old");
  auto first = service.createBackup(game, "2026-12-05T21:30:00+08:00", true);
  ASSERT_TRUE(first.ok) << first.error;
  EXPECT_FALSE(first.value.id.empty());
  auto duplicate = service.createBackup(game, "2026-12-05T21:31:00+08:00", true);
  ASSERT_TRUE(duplicate.ok);
  EXPECT_TRUE(duplicate.value.id.empty());
  writeFile(file, "new");
  auto changed = service.createBackup(game, "2026-12-05T21:32:00+08:00", true);
  ASSERT_TRUE(changed.ok);
  EXPECT_FALSE(changed.value.id.empty());
  EXPECT_EQ(service.listBackups("g1").value.size(), 2u);
}

TEST(BackupService, DeleteBackupRemovesArchiveAndSidecarOnly) {
  TempDir tmp;
  const std::filesystem::path save = tmp.path() / "save";
  writeFile(save / "slot.sav", "keep");

  cy::Game game;
  game.id = "g1";
  game.name = "G";
  game.savePaths = {{cy::path::toUtf8(save), "主存档", true}};

  cy::BackupService svc(tmp.path() / "data");
  auto backup = svc.createBackup(game, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(backup.ok) << backup.error;

  const std::filesystem::path sidecar =
      tmp.path() / "data" / "backups" / "g1" / (backup.value.id + ".zip.tmp");
  writeFile(sidecar, "leftover");

  ASSERT_TRUE(svc.deleteBackup("g1", backup.value.id).ok);
  EXPECT_FALSE(std::filesystem::exists(sidecar));
  auto listed = svc.listBackups("g1");
  ASSERT_TRUE(listed.ok) << listed.error;
  EXPECT_TRUE(listed.value.empty());

  // Save files are never part of the delete path.
  EXPECT_EQ(readAll(save / "slot.sav"), "keep");
  // Deleting twice and traversing ids are refused.
  EXPECT_FALSE(svc.deleteBackup("g1", backup.value.id).ok);
  EXPECT_FALSE(svc.deleteBackup("..", "x").ok);
  EXPECT_FALSE(svc.deleteBackup("g1", "..").ok);
}
