#include <gtest/gtest.h>
#include <fstream>
#include <future>
#include <set>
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

TEST(BackupService, MissingAndInvalidListingAreDistinct) {
  TempDir tmp;
  cy::BackupService service(tmp.path());
  auto missing = service.listBackups("no-archives");
  ASSERT_TRUE(missing.ok);
  EXPECT_TRUE(missing.value.empty());
  writeFile(tmp.path() / "backups" / "invalid", "preserve");
  const auto invalid = service.listBackups("invalid");
  EXPECT_FALSE(invalid.ok);
  EXPECT_EQ(readAll(tmp.path() / "backups" / "invalid"), "preserve");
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

  // Inspect the actual ZIP rather than the in-memory backup record.
  const auto bytes = readAll(cy::path::fromUtf8(b.value.zipPath));
  mz_zip_archive archive{};
  ASSERT_TRUE(mz_zip_reader_init_mem(&archive, bytes.data(), bytes.size(), 0));
  size_t length = 0;
  void* raw = mz_zip_reader_extract_file_to_heap(
      &archive, "changyou-backup.json", &length, 0);
  mz_zip_reader_end(&archive);
  ASSERT_NE(raw, nullptr);
  const std::string text(static_cast<const char*>(raw), length);
  mz_free(raw);
  const auto metadata = nlohmann::json::parse(text);
  EXPECT_EQ(metadata.at("appVersion").get<std::string>(), CHANGYOU_VERSION);
  EXPECT_EQ(metadata.at("schemaVersion").get<int>(), 1);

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
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("saves/0/slot1.sav."));
  EXPECT_FALSE(cy::BackupService::isSafeZipEntry("saves/0/slot1.sav "));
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

TEST(BackupService, SameSecondPreservesOriginalAndUsesLatestForDedupe) {
  TempDir tmp;
  const auto root = tmp.path() / "save";
  cy::Game game;
  game.id = "g1";
  game.savePaths = {{cy::path::toUtf8(root), "A", true}};
  cy::BackupService service(tmp.path() / "data");
  const auto stamp = "2026-12-05T21:30:00+08:00";
  cy::BackupRecord first, last;
  for (int i = 0; i < 12; ++i) {
    writeFile(root / "slot.sav", std::to_string(i));
    auto b = service.createBackup(game, stamp);
    ASSERT_TRUE(b.ok) << b.error;
    if (!i) first = b.value;
    last = b.value;
  }
  const auto listed = service.listBackups(game.id);
  ASSERT_TRUE(listed.ok);
  ASSERT_EQ(listed.value.size(), 12u);
  EXPECT_EQ(listed.value.front().id, last.id);
  auto duplicate = service.createBackup(game, stamp, true);
  ASSERT_TRUE(duplicate.ok);
  EXPECT_TRUE(duplicate.value.id.empty());
  ASSERT_TRUE(service.restoreBackup(first, game.savePaths).ok);
  EXPECT_EQ(readAll(root / "slot.sav"), "0");
}

TEST(BackupService, ForeignGameArchiveNotListed) {
  TempDir tmp;
  cy::Game game;
  game.id = "a";
  game.savePaths = {{cy::path::toUtf8(tmp.path() / "save"), "A", true}};
  writeFile(tmp.path() / "save/slot.sav", "a");
  cy::BackupService service(tmp.path());
  auto b = service.createBackup(game, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(b.ok);
  std::filesystem::create_directories(tmp.path() / "backups/b");
  std::filesystem::copy_file(cy::path::fromUtf8(b.value.zipPath),
                             tmp.path() / "backups/b/other.zip");
  EXPECT_TRUE(service.listBackups("b").value.empty());
}

TEST(BackupService, BackupTreeCannotBeItsOwnSource) {
  TempDir tmp;
  cy::Game game;
  game.id = "g";
  game.savePaths = {{cy::path::toUtf8(tmp.path()), "A", true}};
  writeFile(tmp.path() / "slot.sav", "a");
  cy::BackupService service(tmp.path() / "data");
  EXPECT_FALSE(service.createBackup(game, "2026-12-05T21:30:00+08:00", true).ok);
}

TEST(BackupService, HardLinkRefusedBeforeWrites) {
  TempDir tmp;
  auto slot = tmp.path() / "save/slot.sav";
  auto other = tmp.path() / "outside.sav";
  writeFile(slot, "old");
  cy::Game game;
  game.id = "g";
  game.savePaths = {{cy::path::toUtf8(slot.parent_path()), "A", true}};
  cy::BackupService service(tmp.path());
  auto b = service.createBackup(game, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(b.ok);
  writeFile(slot, "current");
  std::filesystem::create_hard_link(slot, other);
  bool started = false;
  EXPECT_FALSE(service.restoreBackup(b.value, game.savePaths, &started).ok);
  EXPECT_FALSE(started);
  EXPECT_EQ(readAll(other), "current");
}

TEST(BackupService, ConcurrentPublishersKeepDistinctArchives) {
  TempDir tmp;
  cy::Game game;
  game.id = "shared";
  const auto dir = tmp.path() / "save";
  game.savePaths = {{cy::path::toUtf8(dir), "A", true}};
  writeFile(dir / "slot.sav", "before");
  cy::BackupService service(tmp.path());
  std::vector<std::future<cy::Result<cy::BackupRecord>>> jobs;
  for (int i = 0; i < 8; ++i) {
    jobs.push_back(std::async(std::launch::async, [&] {
      return service.createBackup(game, "2026-12-05T21:30:00+08:00");
    }));
  }
  std::set<std::string> ids;
  for (auto& job : jobs) {
    auto created = job.get();
    ASSERT_TRUE(created.ok) << created.error;
    EXPECT_TRUE(ids.insert(created.value.id).second);
  }
  auto listed = service.listBackups(game.id);
  ASSERT_TRUE(listed.ok);
  ASSERT_EQ(listed.value.size(), jobs.size());
  for (const auto& record : listed.value) {
    writeFile(dir / "slot.sav", "after");
    ASSERT_TRUE(service.restoreBackup(record, game.savePaths).ok);
    EXPECT_EQ(readAll(dir / "slot.sav"), "before");
  }
}

TEST(BackupService, ActiveWriterDoesNotPublishOrDedupePartialSaves) {
  TempDir tmp;
  auto root = tmp.path() / "save";
  writeFile(root / "a.sav", "ok");
  auto slot = root / "b.sav";
  writeFile(slot, "old");
  cy::Game game;
  game.id = "active";
  game.savePaths = {{cy::path::toUtf8(root), "A", true}};
  cy::BackupService service(tmp.path());
  const auto stamp = "2026-12-05T21:30:00+08:00";
  auto initial = service.createBackup(game, stamp);
  ASSERT_TRUE(initial.ok);
  auto writer = CreateFileW(slot.c_str(), GENERIC_WRITE,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
      nullptr, OPEN_EXISTING, 0, nullptr);
  ASSERT_NE(writer, INVALID_HANDLE_VALUE);
  auto dedupe = service.createBackup(game, stamp, true);
  DWORD written = 0;
  EXPECT_TRUE(WriteFile(writer, "new", 3, &written, nullptr));
  EXPECT_EQ(written, 3u);
  auto partial = service.createBackup(game, stamp);
  CloseHandle(writer);
  EXPECT_FALSE(dedupe.ok);
  EXPECT_FALSE(partial.ok);
  auto listed = service.listBackups(game.id);
  ASSERT_TRUE(listed.ok);
  EXPECT_EQ(listed.value.size(), 1u);
  for (auto& entry : std::filesystem::directory_iterator(tmp.path() / "backups/active"))
    EXPECT_EQ(entry.path().extension(), ".zip");
  auto retry = service.createBackup(game, stamp, true);
  ASSERT_TRUE(retry.ok) << retry.error;
  EXPECT_FALSE(retry.value.id.empty());
  EXPECT_EQ(readAll(slot), "new");
}

TEST(BackupService, BinaryChunkBoundariesAndChangedLastByte) {
  TempDir tmp;
  auto root = tmp.path() / "存档";
  std::vector<std::pair<std::filesystem::path, std::string>> files;
  for (int size : {0, 1, 3, 4, 32767, 32768, 65535, 65536, 65537, 262147}) {
    auto slot = root / "进度" / (std::to_string(size) + ".sav");
    std::string bytes(size, '\0');
    for (int i = 0; i < size; ++i) bytes[i] = static_cast<char>((i * 31) % 256);
    writeFile(slot, bytes);
    files.emplace_back(slot, std::move(bytes));
  }
  cy::Game game;
  game.id = "chunks";
  game.savePaths = {{cy::path::toUtf8(root), "A", true}};
  cy::BackupService service(tmp.path());
  const auto stamp = "2026-12-05T21:30:00+08:00";
  auto first = service.createBackup(game, stamp);
  ASSERT_TRUE(first.ok) << first.error;
  auto skipped = service.createBackup(game, stamp, true);
  ASSERT_TRUE(skipped.ok);
  EXPECT_TRUE(skipped.value.id.empty());
  auto changed = files.back().second;
  changed.back() ^= 1;
  writeFile(files.back().first, changed);
  auto second = service.createBackup(game, stamp, true);
  ASSERT_TRUE(second.ok) << second.error;
  ASSERT_FALSE(second.value.id.empty());
  for (const auto& [file, bytes] : files) writeFile(file, "overwritten");
  auto r = service.restoreBackup(first.value, game.savePaths);
  ASSERT_TRUE(r.ok) << r.error;
  for (const auto& [file, bytes] : files) EXPECT_EQ(readAll(file), bytes);
}

TEST(BackupService, LegacyArchiveSurvivesAnInterruptedPublish) {
  TempDir tmp;
  const auto saves = tmp.path() / "save";
  const auto folder = tmp.path() / "backups/g1";
  const auto archive = folder / "20261205-213000.zip";
  writeFile(saves / "slot.sav", "new");
  auto manifest = nlohmann::json::parse(backupManifest(1));
  manifest["sources"][0]["path"] = cy::path::toUtf8(saves);
  ASSERT_TRUE(makeZip(archive, {{"changyou-backup.json", manifest.dump()},
                               {"saves/0/slot.sav", "old"}}));
  // Both generations of staging files are deliberately not ZIP records.
  std::filesystem::copy_file(archive, folder / "20261205-213001.zip.tmp");
  std::filesystem::copy_file(archive, folder / "stage.tmp");
  writeFile(folder / "truncated.zip", readAll(archive).substr(0, 32));
  cy::BackupService service(tmp.path());
  auto listed = service.listBackups("g1");
  ASSERT_TRUE(listed.ok);
  ASSERT_EQ(listed.value.size(), 1u);
  EXPECT_EQ(listed.value.front().id, "20261205-213000");
  auto restored = service.restoreBackup(listed.value.front(),
                                       {{cy::path::toUtf8(saves), "A", true}});
  ASSERT_TRUE(restored.ok) << restored.error;
  EXPECT_EQ(readAll(saves / "slot.sav"), "old");
}

TEST(BackupService, DamagedPayloadCannotSuppressBackupOrOverwriteSaves) {
  TempDir tmp;
  const auto root = tmp.path() / "save";
  const auto file = root / "slot.sav";
  const std::string bytes("\x01\0\xfe", 3);
  writeFile(file, bytes);
  cy::Game game;
  game.id = "crc";
  game.savePaths = {{cy::path::toUtf8(root), "A", true}};
  cy::BackupService service(tmp.path());
  auto original = service.createBackup(game, "2026-12-05T21:30:00+08:00");
  ASSERT_TRUE(original.ok) << original.error;
  const auto zip = cy::path::fromUtf8(original.value.zipPath);
  auto contents = readAll(zip);
  // miniz stores three-byte payloads without compression.
  auto name = contents.find("saves/0/slot.sav");
  ASSERT_NE(name, std::string::npos);
  auto pos = contents.find(bytes, name);
  ASSERT_NE(pos, std::string::npos);
  contents[pos] ^= 1;
  writeFile(zip, contents);
  bool wrote = false;
  auto r = service.restoreBackup(original.value, game.savePaths, &wrote);
  EXPECT_FALSE(r.ok);
  EXPECT_FALSE(wrote);
  EXPECT_EQ(readAll(file), bytes);
  auto replacement = service.createBackup(game, "2026-12-05T21:31:00+08:00", true);
  ASSERT_TRUE(replacement.ok);
  EXPECT_FALSE(replacement.value.id.empty());
  for (auto& entry : std::filesystem::directory_iterator(tmp.path() / "backups"))
    EXPECT_EQ(entry.path().filename(), "crc");
}

TEST(BackupService, BoundsManifestBeforeReadingOrPublishing) {
  TempDir tmp;
  const auto saves = tmp.path() / "save";
  writeFile(saves / "slot.sav", "now");
  const auto zip = tmp.path() / "data/backups/g1/large-metadata.zip";
  const std::string padding(4 * 1024 * 1024, ' ');
  auto manifest = nlohmann::json::parse(backupManifest(1));
  manifest["sources"][0]["path"] = cy::path::toUtf8(saves);
  ASSERT_TRUE(makeZip(zip, {{"changyou-backup.json", manifest.dump() + padding},
                            {"saves/0/slot.sav", "old"}}));

  cy::BackupService service(tmp.path() / "data");
  auto listed = service.listBackups("g1");
  ASSERT_TRUE(listed.ok);
  EXPECT_TRUE(listed.value.empty());
  cy::BackupRecord record;
  record.zipPath = cy::path::toUtf8(zip);
  cy::Game game;
  game.id = "g1";
  game.savePaths = {{cy::path::toUtf8(saves), padding, true}};
  EXPECT_FALSE(service.restoreBackup(record, game.savePaths).ok);
  EXPECT_EQ(readAll(saves / "slot.sav"), "now");
  EXPECT_FALSE(service.createBackup(game, "2026-12-05T21:30:00Z").ok);
  for (const auto& entry : std::filesystem::directory_iterator(zip.parent_path())) {
    EXPECT_EQ(entry.path().filename(), zip.filename());
  }
}

TEST(BackupService, RejectsAmbiguousAndUndeclaredPayloadsBeforeWriting) {
  TempDir tmp;
  auto save = tmp.path() / "save";
  auto archive = tmp.path() / "archive.zip";
  cy::BackupService service(tmp.path() / "data");
  cy::BackupRecord record;
  record.gameId = "g1";
  record.zipPath = cy::path::toUtf8(archive);
  auto manifest = nlohmann::json::parse(backupManifest(1));
  manifest["sources"][0]["path"] = cy::path::toUtf8(save);
  const std::string json = manifest.dump();
  const std::vector<std::pair<std::string, std::string>> extras{
      {"saves/0/slot.sav", "two"}, {"saves/0/SLOT.SAV", "two"},
      {"saves/1/unused.sav", "two"}, {"changyou-backup.json", json}};
  for (const auto& extra : extras) {
    SCOPED_TRACE(extra.first);
    writeFile(save / "slot.sav", "now");
    ASSERT_TRUE(makeZip(archive, {{"changyou-backup.json", json},
                                 {"saves/0/slot.sav", "one"}, extra}));
    bool started = false;
    auto result = service.restoreBackup(record, {{cy::path::toUtf8(save), "A", true}},
                                        &started);
    EXPECT_FALSE(result.ok);
    EXPECT_FALSE(started);
    EXPECT_EQ(readAll(save / "slot.sav"), "now");
  }
}

TEST(BackupService, InvalidManifestCountersAreNotListed) {
  TempDir tmp;
  const auto zip = tmp.path() / "backups/g1/invalid.zip";
  cy::BackupService service(tmp.path());
  for (const auto& [key, value] : std::vector<std::pair<std::string, nlohmann::json>>{
           {"fileCount", -1}, {"fileCount", 1.5}, {"fileCount", 4294967297ULL},
           {"sizeBytes", -1}, {"index", 1}, {"index", false}}) {
    SCOPED_TRACE(key + "=" + value.dump());
    auto manifest = nlohmann::json::parse(backupManifest(1));
    manifest["sources"][0][key] = value;
    ASSERT_TRUE(makeZip(zip, {{"changyou-backup.json", manifest.dump()},
                              {"saves/0/slot.sav", "old"}}));
    const auto records = service.listBackups("g1");
    ASSERT_TRUE(records.ok);
    EXPECT_TRUE(records.value.empty());
  }
}
