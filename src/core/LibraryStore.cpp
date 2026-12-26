#include "core/LibraryStore.h"

#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include "core/PathUtils.h"

namespace cy {
namespace {

constexpr int kSchemaVersion = 1;
using nlohmann::json;

std::string win32Error(const char* action, const std::filesystem::path& path,
                       DWORD code) {
  return std::string(action) + " failed for " + path::toUtf8(path) +
         " (Win32 error " + std::to_string(code) + ")";
}

json savePathToJson(const SavePath& savePath) {
  return json{{"path", savePath.path},
              {"label", savePath.label},
              {"primary", savePath.primary}};
}

SavePath savePathFromJson(const json& value) {
  SavePath savePath;
  savePath.path = value.value("path", std::string{});
  savePath.label = value.value("label", std::string{});
  savePath.primary = value.value("primary", false);
  return savePath;
}

json gameToJson(const Game& game) {
  json savePaths = json::array();
  for (const SavePath& savePath : game.savePaths) {
    savePaths.push_back(savePathToJson(savePath));
  }

  return json{{"id", game.id},
              {"name", game.name},
              {"executable", game.executable},
              {"arguments", game.arguments},
              {"workingDirectory", game.workingDirectory},
              {"coverPath", game.coverPath},
              {"heroPath", game.heroPath},
              {"savePaths", std::move(savePaths)},
              {"favorite", game.favorite},
              {"playtimeSeconds", game.playtimeSeconds},
              {"lastPlayedAt", game.lastPlayedAt},
              {"addedAt", game.addedAt},
              {"launchCount", game.launchCount},
              {"notes", game.notes},
              {"launchNote", game.launchNote},
              {"missing", game.missing}};
}

Game gameFromJson(const json& value) {
  Game game;
  game.id = value.value("id", std::string{});
  game.name = value.value("name", std::string{});
  game.executable = value.value("executable", std::string{});
  game.arguments = value.value("arguments", std::string{});
  game.workingDirectory = value.value("workingDirectory", std::string{});
  game.coverPath = value.value("coverPath", std::string{});
  game.heroPath = value.value("heroPath", std::string{});
  game.favorite = value.value("favorite", false);
  game.playtimeSeconds = value.value("playtimeSeconds", int64_t{0});
  game.lastPlayedAt = value.value("lastPlayedAt", std::string{});
  game.addedAt = value.value("addedAt", std::string{});
  game.launchCount = value.value("launchCount", 0);
  game.notes = value.value("notes", std::string{});
  game.launchNote = value.value("launchNote", std::string{});
  game.missing = value.value("missing", false);

  if (const auto it = value.find("savePaths"); it != value.end()) {
    for (const json& item : *it) {
      game.savePaths.push_back(savePathFromJson(item));
    }
  }
  return game;
}

Result<std::vector<Game>> parseLibrary(const std::string& text,
                                       const std::string& source) {
  using ResultType = Result<std::vector<Game>>;
  try {
    const json root = json::parse(text);
    if (!root.is_object()) {
      return ResultType::failure(source + ": root is not a JSON object");
    }

    const int version = root.value("schemaVersion", 0);
    if (version != kSchemaVersion) {
      return ResultType::failure(source + ": unsupported schemaVersion " +
                                 std::to_string(version));
    }

    std::vector<Game> games;
    if (const auto it = root.find("games"); it != root.end()) {
      if (!it->is_array()) {
        return ResultType::failure(source + ": \"games\" is not an array");
      }
      games.reserve(it->size());
      for (const json& item : *it) {
        games.push_back(gameFromJson(item));
      }
    }
    return ResultType::success(std::move(games));
  } catch (const std::exception& error) {
    return ResultType::failure(source + ": " + error.what());
  }
}

Result<std::vector<Game>> readLibraryFile(const std::filesystem::path& file) {
  using ResultType = Result<std::vector<Game>>;
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    return ResultType::failure("cannot open " + path::toUtf8(file));
  }

  const std::string text{std::istreambuf_iterator<char>(in),
                         std::istreambuf_iterator<char>()};
  if (in.bad()) {
    return ResultType::failure("cannot read " + path::toUtf8(file));
  }
  return parseLibrary(text, path::toUtf8(file));
}

}  // namespace

LibraryStore::LibraryStore(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)) {}

Result<std::vector<Game>> LibraryStore::load() const {
  using ResultType = Result<std::vector<Game>>;

  const std::filesystem::path primaryFile = libraryPath();
  std::error_code ec;
  const bool primaryExists = std::filesystem::exists(primaryFile, ec);
  if (ec) {
    // Access/stat failure is not "no library yet": report it so callers keep
    // the last good in-memory state instead of treating it as an empty library.
    return ResultType::failure("cannot access " + path::toUtf8(primaryFile) +
                               ": " + ec.message());
  }
  ResultType primary = primaryExists ? readLibraryFile(primaryFile)
                                     : ResultType::failure("library.json missing");
  if (primary.ok) {
    return primary;
  }

  const std::filesystem::path backupFile = dataDir_ / "library.json.bak";
  std::error_code backupEc;
  const bool backupExists = std::filesystem::exists(backupFile, backupEc);
  if (backupEc) {
    return ResultType::failure(primary.error + "; cannot access " +
                               path::toUtf8(backupFile) + ": " +
                               backupEc.message());
  }
  if (!backupExists) {
    return primaryExists ? primary : ResultType::success({});
  }

  Result<std::vector<Game>> backup = readLibraryFile(backupFile);
  if (backup.ok) {
    return backup;
  }

  return ResultType::failure(primary.error + "; backup: " + backup.error);
}

VoidResult LibraryStore::save(const std::vector<Game>& games) const {
  std::error_code ec;
  std::filesystem::create_directories(dataDir_, ec);
  if (ec) {
    return VoidResult::failure("cannot create data directory " +
                               path::toUtf8(dataDir_) + ": " + ec.message());
  }

  const std::filesystem::path targetFile = libraryPath();
  const std::filesystem::path tempFile = dataDir_ / "library.json.tmp";
  const std::filesystem::path backupFile = dataDir_ / "library.json.bak";

  json root;
  root["schemaVersion"] = kSchemaVersion;
  json items = json::array();
  for (const Game& game : games) {
    items.push_back(gameToJson(game));
  }
  root["games"] = std::move(items);

  const std::string text = root.dump(2);
  {
    std::ofstream out(tempFile, std::ios::binary | std::ios::trunc);
    if (!out) {
      return VoidResult::failure("cannot open " + path::toUtf8(tempFile));
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    out.close();
    if (!out) {
      std::filesystem::remove(tempFile, ec);
      return VoidResult::failure("cannot write " + path::toUtf8(tempFile));
    }
  }

  const std::wstring targetWide = targetFile.wstring();
  const std::wstring tempWide = tempFile.wstring();
  const std::wstring backupWide = backupFile.wstring();

  if (std::filesystem::exists(targetFile, ec) && readLibraryFile(targetFile).ok) {
    if (!CopyFileW(targetWide.c_str(), backupWide.c_str(), FALSE)) {
      const DWORD code = GetLastError();
      std::filesystem::remove(tempFile, ec);
      return VoidResult::failure(
          win32Error("copying library.json to backup", backupFile, code));
    }
  }

  if (!MoveFileExW(tempWide.c_str(), targetWide.c_str(),
                   MOVEFILE_REPLACE_EXISTING)) {
    const DWORD code = GetLastError();
    std::filesystem::remove(tempFile, ec);
    return VoidResult::failure(
        win32Error("replacing library.json", targetFile, code));
  }

  return VoidResult::success();
}

}  // namespace cy
