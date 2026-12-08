#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "core/LibraryStore.h"
#include "core/Result.h"
#include "core/Types.h"

namespace cy {

// In-memory game library backed by LibraryStore. Every mutation is persisted
// immediately. addGame/updateGame/removeGame roll back in memory when the save
// fails; markLaunched/recordSession keep the updated counters so a failed save
// does not lose them for the current session. All string fields are UTF-8 and
// are stored unchanged.
class GameLibrary {
 public:
  explicit GameLibrary(std::filesystem::path dataDir);

  // Replaces the in-memory library with the persisted one. On failure the
  // previously loaded games are kept intact and the failure is returned.
  // save() refuses to run until a load succeeds, so a failed reload can never
  // overwrite the on-disk library with an empty or partial in-memory copy.
  VoidResult load();
  VoidResult save();

  const std::vector<Game>& games() const { return games_; }
  const Game* find(const std::string& id) const;

  // Rejects a game whose executable matches an existing one after path
  // normalization. The executable is not checked for existence on disk.
  Result<Game> addGame(const NewGame& request);
  VoidResult updateGame(const Game& game);
  VoidResult removeGame(const std::string& id);

  VoidResult markLaunched(const std::string& id, const std::string& startedAtIso);
  VoidResult recordSession(const std::string& id, int64_t seconds,
                           const std::string& endedAtIso);

 private:
  std::filesystem::path dataDir_;
  LibraryStore store_;
  std::vector<Game> games_;
  // False until a load succeeds. Guards persistence after an access error so
  // the existing library.json is not replaced by partial in-memory state.
  bool loaded_ = false;
};

}  // namespace cy
