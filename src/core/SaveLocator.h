#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cy {

// A directory observed during the first-run save scan, with the signals used to
// rank it as a save location. All string fields are UTF-8; path is absolute.
struct SaveCandidate {
  std::string path;  // UTF-8 absolute dir
  std::string dirName;
  int score = 0;
  int fileCount = 0;
  uint64_t sizeBytes = 0;
  bool createdDuringSession = false;
  bool modifiedDuringSession = false;
  std::vector<std::string> evidence;
  std::vector<std::string> sampleFiles;
  int saveLikeCount = 0;  // Full directory, independent of the UI sample cap.
  bool changedSave = false;  // Save format or a live write to a contextual slot.
};

// True for the save/data file extensions in design 7.3.2: .sav, .save, .dat,
// .rpgsave, .rvdata2, .db, .sqlite, .json, .xml, .bin, .srm and .ksd,
// including dedicated .rmmzsave, .pcsave and .pcgsave files.
// Matching is case-insensitive and accepts the extension with or without a
// leading dot.
bool isSaveLikeExtension(const std::string& extension);

bool isDedicatedSaveExtension(const std::string& extension);

// Generic .dat files count as live save evidence only in a slot directory.
bool isSlotDataFile(const std::string& extension, const std::string& directory);

// Scores a save-location candidate. Save-like directory names, save extensions
// in the directory, a path containing the game name, user-data roots and
// files touched during the session raise the score; cache/log/temp paths,
// bundled-save names and install-root-sized folders lower it. Separators are
// compared as '/'; the candidate itself is not mutated.
int scoreSaveCandidate(const SaveCandidate& candidate,
                       const std::string& gameName);

}  // namespace cy
