#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "core/PathUtils.h"
#include "core/Result.h"
#include "core/Types.h"

namespace cy {

// Creates, lists, and restores zip archives of a game's save directories.
// Archives are stored under <dataDir>/backups/<gameId>/. All public paths are
// UTF-8; disk I/O goes through std::filesystem so non-ASCII paths work.
class BackupService {
 public:
  explicit BackupService(std::filesystem::path dataDir);

  // Automatic mode returns an empty record for unchanged or empty saves.
  // Packs every file under game.savePaths into a timestamped zip and returns
  // its record. nowIso is an ISO 8601 timestamp; ':' is never used in the
  // resulting file name. Fails when no save paths are configured or any source
  // path is missing/not a directory.
  Result<BackupRecord> createBackup(const Game& game,
                                    const std::string& nowIso,
                                    bool skipUnchanged = false);

  // Reads every *.zip under <dataDir>/backups/<gameId>/, newest first. Corrupt
  // archives (or archives without a valid manifest) are skipped.
  Result<std::vector<BackupRecord>> listBackups(
      const std::string& gameId) const;

  // Extracts the archive, then copies saves/<i>/ into targets[i].path.
  // Requires targets.size() == manifest.sources.size() and every
  // targets[i].path to match the archived manifest source path after
  // case-insensitive/separator normalization. Both checks run before anything
  // is written, so a changed save layout can never receive the wrong payload.
  // Every zip entry is validated with isSafeZipEntry() before extraction. On
  // failure the temporary extraction directory is removed.
  VoidResult restoreBackup(const BackupRecord& record,
                           const std::vector<SavePath>& targets,
                           bool* writeStarted = nullptr);

  // Deletes <dataDir>/backups/<gameId>/<backupId>.zip and a leftover
  // <backupId>.zip.tmp sidecar. Only those two direct children of the game's
  // backup directory are ever removed; save folders are never touched.
  VoidResult deleteBackup(const std::string& gameId,
                          const std::string& backupId);

  // True only for relative zip entry names that cannot escape the extraction
  // root: rejects empty names, absolute paths, drive letters, ':' and any
  // ".." path segment. Backslashes are treated as separators.
  static bool isSafeZipEntry(const std::string& entryName);

 private:
  std::filesystem::path dataDir_;
};

}  // namespace cy
