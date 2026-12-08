#pragma once

#include <filesystem>
#include <string>

namespace cy {

// Minimal append-only file logger shared by the core layer and the UI layer.
// init() creates the parent directory and opens the file in append mode.
// All methods are thread-safe; logging before init() is a no-op.
class Logger {
 public:
  static void init(const std::filesystem::path& logFile);
  static void info(const std::string& message);
  static void warn(const std::string& message);
  static void error(const std::string& message);
};

}  // namespace cy
