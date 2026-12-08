#pragma once

#include <filesystem>
#include <vector>

#include "core/Result.h"
#include "core/Types.h"

namespace cy {

// Persists the game library as library.json inside a data directory. All
// string fields are UTF-8 and are stored unchanged.
class LibraryStore {
 public:
  explicit LibraryStore(std::filesystem::path dataDir);

  // Loads library.json. A missing file yields an empty library. If the main
  // file is corrupt, library.json.bak is tried before reporting failure.
  Result<std::vector<Game>> load() const;

  // Writes library.json atomically. The previous file is copied to
  // library.json.bak before the new file replaces it.
  VoidResult save(const std::vector<Game>& games) const;

  std::filesystem::path dataDir() const { return dataDir_; }
  std::filesystem::path libraryPath() const {
    return dataDir_ / "library.json";
  }

 private:
  std::filesystem::path dataDir_;
};

}  // namespace cy
