#include "core/GameLibrary.h"

#include <cstddef>
#include <utility>

#include "core/Ids.h"
#include "core/PathUtils.h"
#include "core/TimeUtils.h"

namespace cy {
namespace {

// Returns the index of the game with the given id, or games.size() if absent.
std::size_t indexOf(const std::vector<Game>& games, const std::string& id) {
  for (std::size_t i = 0; i < games.size(); ++i) {
    if (games[i].id == id) {
      return i;
    }
  }
  return games.size();
}

std::string notFoundError(const std::string& id) {
  return "game not found: " + id;
}

}  // namespace

GameLibrary::GameLibrary(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)), store_(dataDir_) {}

VoidResult GameLibrary::load() {
  Result<std::vector<Game>> loaded = store_.load();
  if (!loaded.ok) {
    // Keep the last good in-memory library. Clearing it here used to leave the
    // UI and model pointing at stale rows while the backing store was empty,
    // and a later save could persist that empty library.
    loaded_ = false;
    return VoidResult::failure(std::move(loaded.error));
  }
  games_ = std::move(loaded.value);
  loaded_ = true;
  return VoidResult::success();
}

VoidResult GameLibrary::save() {
  if (!loaded_) {
    return VoidResult::failure(
        "游戏库未成功加载，已拒绝写入，避免覆盖现有库文件。");
  }
  return store_.save(games_);
}

const Game* GameLibrary::find(const std::string& id) const {
  const std::size_t index = indexOf(games_, id);
  return index < games_.size() ? &games_[index] : nullptr;
}

Result<Game> GameLibrary::addGame(const NewGame& request) {
  using ResultType = Result<Game>;

  const std::string normalizedExecutable =
      path::normalizeForCompare(request.executable);
  for (const Game& existing : games_) {
    if (path::normalizeForCompare(existing.executable) ==
        normalizedExecutable) {
      return ResultType::failure("game already added: " + request.executable);
    }
  }

  Game game;
  game.id = newUuid();
  game.name = request.name;
  game.executable = request.executable;
  game.arguments = request.arguments;
  game.workingDirectory = request.workingDirectory;
  game.coverPath.clear();
  game.heroPath.clear();
  game.savePaths.clear();
  game.favorite = false;
  game.playtimeSeconds = 0;
  game.lastPlayedAt.clear();
  game.addedAt = time::nowIso8601();
  game.launchCount = 0;
  game.notes.clear();
  game.launchNote.clear();
  game.missing = false;

  games_.push_back(game);
  const VoidResult saved = save();
  if (!saved.ok) {
    games_.pop_back();
    return ResultType::failure(saved.error);
  }
  return ResultType::success(std::move(game));
}

VoidResult GameLibrary::updateGame(const Game& game) {
  const std::size_t index = indexOf(games_, game.id);
  if (index >= games_.size()) {
    return VoidResult::failure(notFoundError(game.id));
  }

  Game previous = std::move(games_[index]);
  games_[index] = game;
  const VoidResult saved = save();
  if (!saved.ok) {
    games_[index] = std::move(previous);
    return saved;
  }
  return VoidResult::success();
}

VoidResult GameLibrary::removeGame(const std::string& id) {
  const std::size_t index = indexOf(games_, id);
  if (index >= games_.size()) {
    return VoidResult::failure(notFoundError(id));
  }

  Game previous = std::move(games_[index]);
  games_.erase(games_.begin() + static_cast<std::ptrdiff_t>(index));
  const VoidResult saved = save();
  if (!saved.ok) {
    games_.insert(games_.begin() + static_cast<std::ptrdiff_t>(index),
                  std::move(previous));
    return saved;
  }
  return VoidResult::success();
}

VoidResult GameLibrary::markLaunched(const std::string& id,
                                     const std::string& startedAtIso) {
  const std::size_t index = indexOf(games_, id);
  if (index >= games_.size()) {
    return VoidResult::failure(notFoundError(id));
  }

  ++games_[index].launchCount;
  games_[index].lastPlayedAt = startedAtIso;
  return save();
}

VoidResult GameLibrary::recordSession(const std::string& id, int64_t seconds,
                                      const std::string& endedAtIso) {
  const std::size_t index = indexOf(games_, id);
  if (index >= games_.size()) {
    return VoidResult::failure(notFoundError(id));
  }

  games_[index].playtimeSeconds += seconds;
  games_[index].lastPlayedAt = endedAtIso;
  return save();
}

}  // namespace cy
