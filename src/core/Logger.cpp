#include "core/Logger.h"

#include <fstream>
#include <mutex>

#include "core/TimeUtils.h"

namespace cy {
namespace {

std::mutex g_mutex;
std::filesystem::path g_logFile;

void writeLine(const char* level, const std::string& message) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_logFile.empty()) return;

  // Open per write so the log file is not held open and each record is
  // flushed to disk immediately.
  std::ofstream out(g_logFile, std::ios::out | std::ios::app);
  if (!out.is_open()) return;
  out << '[' << time::nowIso8601() << "] [" << level << "] " << message << '\n';
}

}  // namespace

void Logger::init(const std::filesystem::path& logFile) {
  std::lock_guard<std::mutex> lock(g_mutex);

  if (logFile.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(logFile.parent_path(), ec);
  }
  g_logFile = logFile;
}

void Logger::info(const std::string& message) { writeLine("INFO", message); }

void Logger::warn(const std::string& message) { writeLine("WARN", message); }

void Logger::error(const std::string& message) { writeLine("ERROR", message); }

}  // namespace cy
