#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "core/Result.h"

namespace cy {

// Request for launching a game executable. All strings are UTF-8.
struct LaunchRequest {
  std::string executable;
  std::string arguments;
  // Empty means "use the executable's parent directory".
  std::string workingDirectory;
};

// Owns the Job Object that tracks the launched process and all of its
// descendants. The job is created without JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE,
// so closing (or destroying) the handle never terminates the game.
class LaunchHandle {
 public:
  LaunchHandle() = default;
  LaunchHandle(const LaunchHandle&) = delete;
  LaunchHandle& operator=(const LaunchHandle&) = delete;
  LaunchHandle(LaunchHandle&& other) noexcept;
  LaunchHandle& operator=(LaunchHandle&& other) noexcept;
  ~LaunchHandle();

  // Closes the owned job handle. The tracked processes keep running.
  void close();

  void* job = nullptr;  // HANDLE, owned
  uint32_t pid = 0;
};

// Launches request.executable into a new Job Object. On success the returned
// handle owns the job; the caller can wait on the whole process tree with
// waitForProcessTree().
Result<LaunchHandle> launchProcess(const LaunchRequest& request);

// Polls the job's active process count until every process in the tree has
// exited. Returns failure("cancelled") when shouldCancel() becomes true.
VoidResult waitForProcessTree(void* job,
                              const std::function<bool()>& shouldCancel,
                              int pollMs = 500);

// True while the process with pid exists and has not exited.
bool isProcessRunning(uint32_t pid);

}  // namespace cy
