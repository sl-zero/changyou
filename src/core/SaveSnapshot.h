#pragma once

#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/PathUtils.h"
#include "core/Result.h"
#include "core/SaveLocator.h"
#include "core/SaveWatch.h"

namespace cy {

// Directories to scan for save files during a game's first launch. All roots
// are absolute UTF-8 directory paths.
struct SnapshotOptions {
  std::vector<std::string> roots;
  int maxDepth = 5;                    // root is depth 0
  std::vector<std::string> skipNames;  // lowercase dir names to skip
  std::stop_token stop;
  std::string excludedRoot;  // optional private backup tree, including restore staging
};

// Captures a directory baseline before a game runs, then rescans to find
// directories whose contents were created or modified during the session.
// All strings in the API are UTF-8.
class SaveSnapshot {
 public:
  // Records every existing directory under options.roots within maxDepth.
  // Missing roots and permission errors are skipped; the baseline is replaced.
  // Call this before findCandidates so new directories can be recognised.
  VoidResult captureBefore(const SnapshotOptions& options,
                           uint64_t startFileTime);

  // Rescans options.roots and returns ranked save-location candidates whose
  // files were created or modified since startFileTime, or whose name/path
  // looks like a save location. Stops live observation and retains the baseline.
  Result<std::vector<SaveCandidate>> findCandidates(
      const SnapshotOptions& options, uint64_t startFileTime,
      const std::string& gameName) const;

 private:
  std::unique_ptr<SaveWatch> watch_;
  std::unordered_set<std::string> knownDirs_;  // normalized UTF-8
};

}  // namespace cy
