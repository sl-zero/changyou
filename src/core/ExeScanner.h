#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/PathUtils.h"
#include "core/Result.h"

namespace cy {

// A launchable .exe discovered under a game folder, with the signals used to
// rank it. All string fields are UTF-8; path is absolute.
struct ExeCandidate {
  std::string path;
  std::string fileName;
  uint64_t sizeBytes = 0;
  std::string productName;  // Version info ProductName; empty when unavailable.
  int score = 0;
  std::vector<std::string> reasons;
};

// Scores a candidate from its name, size, embedded product name and the name of
// the game folder. Chinese-patch markers, a product name similar to the folder
// name and larger files raise the score; a "launcher" name lowers it.
int scoreExeCandidate(const std::string& fileName, uint64_t sizeBytes,
                      const std::string& productName,
                      const std::string& folderName);

// Recursively scans folderUtf8 for .exe files (case-insensitive) down to
// maxDepth, where the scanned folder itself is depth 0. Helper executables such
// as uninstallers, setups and redistributables are skipped, as are entries that
// cannot be read. On top of scoreExeCandidate, shallower paths and recently
// modified files score higher. Results are sorted by score descending, then by
// size descending. Returns failure when the folder does not exist or is not a
// directory.
Result<std::vector<ExeCandidate>> scanFolder(const std::string& folderUtf8,
                                             int maxDepth = 3);

}  // namespace cy
