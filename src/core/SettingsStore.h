#pragma once

#include <filesystem>
#include <string>

#include "core/Result.h"

namespace cy {

// Minimal, UI-agnostic application settings persisted as settings.json in the
// data directory. Missing files, unreadable files, and corrupt JSON all yield
// the documented defaults so a damaged settings file never blocks startup.
struct AppSettings {
  bool hasWindowGeometry = false;
  int windowX = 0;
  int windowY = 0;
  int windowWidth = 0;
  int windowHeight = 0;
  std::string sortMode = "added";  // "name"|"recent"|"playtime"|"added"
  int backupRetention = 10;        // 0 = unlimited; 5/10/20 otherwise
  bool autoBackup = false;
  bool blueAccent = false;         // false = sakura pink, true = light blue
};

class SettingsStore {
 public:
  explicit SettingsStore(std::filesystem::path dataDir);

  // Returns defaults when settings.json is missing or cannot be parsed.
  AppSettings load() const;

  // Writes settings.json atomically (temp file then MoveFileExW replace).
  VoidResult save(const AppSettings& settings) const;

  std::filesystem::path settingsPath() const {
    return dataDir_ / "settings.json";
  }

 private:
  std::filesystem::path dataDir_;
};

}  // namespace cy
