#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cy {
struct SavePath {
  std::string path;    // UTF-8 absolute path
  std::string label;   // "主存档" / "设置" / "其他"
  bool primary = false;
};

struct Game {
  std::string id;               // UUID v4
  std::string name;
  std::string executable;       // UTF-8 absolute path
  std::string arguments;
  std::string workingDirectory; // UTF-8 absolute path
  std::string coverPath;        // relative to data dir, e.g. "covers/ab12.png"
  std::string heroPath;         // relative to data dir
  std::vector<SavePath> savePaths;
  bool favorite = false;
  int64_t playtimeSeconds = 0;
  std::string lastPlayedAt;     // ISO 8601; empty if never
  std::string addedAt;          // ISO 8601
  int launchCount = 0;
  std::string notes;
  std::string launchNote;
  bool missing = false;
};

struct NewGame {
  std::string name;
  std::string executable;
  std::string arguments;
  std::string workingDirectory;
};

struct BackupRecord {
  std::string id;         // zip filename stem
  std::string gameId;
  std::string createdAt;  // ISO 8601
  uint64_t sizeBytes = 0;
  int fileCount = 0;
  std::string zipPath;    // UTF-8 absolute
  std::vector<std::string> sourcePaths;
};
}
