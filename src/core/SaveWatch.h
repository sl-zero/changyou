#pragma once

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace cy {

// One best-effort local watcher per wizard session. Only save-format paths
// are retained, never contents. Results are hints, not process attribution.
class SaveWatch {
 public:
  explicit SaveWatch(const std::vector<std::string>& roots,
                     const std::string& excludedRoot = {});
  ~SaveWatch();
  const std::unordered_set<std::string>& stop();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace cy
