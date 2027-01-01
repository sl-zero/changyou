#include "core/SaveLocator.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace cy {
namespace {

// A save folder larger than this is more likely game data than saves.
constexpr uint64_t kMaxSaveRootBytes = 200ull * 1024 * 1024;

std::string asciiLower(std::string value) {
  for (char& c : value) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return value;
}

// Lower-cased copy with Windows separators normalized to '/', so path tests do
// not depend on how the caller assembled the path.
std::string normalizedPath(const std::string& path) {
  std::string result = asciiLower(path);
  for (char& c : result) {
    if (c == '\\') c = '/';
  }
  return result;
}

bool contains(const std::string& value, std::string_view needle) {
  return value.find(needle.data(), 0, needle.size()) != std::string::npos;
}

bool hasSaveLikeSample(const std::vector<std::string>& sampleFiles) {
  for (const std::string& file : sampleFiles) {
    const std::size_t separator = file.find_last_of("/\\");
    const std::string name =
        separator == std::string::npos ? file : file.substr(separator + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 == name.size()) continue;
    if (isSaveLikeExtension(name.substr(dot))) return true;
  }
  return false;
}

// Checks whole path segments so "Documents" matches but "MyDocumentsBackup"
// does not.
bool underUserDataRoot(const std::string& lowerPath) {
  static constexpr std::array<std::string_view, 5> kRoots = {
      "appdata", "roaming", "locallow", "documents", "saved games"};
  std::size_t start = 0;
  while (start <= lowerPath.size()) {
    std::size_t end = lowerPath.find('/', start);
    if (end == std::string::npos) end = lowerPath.size();
    const std::string_view segment(lowerPath.data() + start, end - start);
    for (const std::string_view root : kRoots) {
      if (segment == root) return true;
    }
    if (end == lowerPath.size()) break;
    start = end + 1;
  }
  return false;
}

// Noise markers are matched against whole segments so benign names such as
// "GameLogic", "Dialog", "Catalog", "logo" or "Templates" are ignored. A
// segment ending in "cache" (GPUCache, ShaderCache, MyCache) also counts.
bool isNoiseSegment(std::string_view segment) {
  static constexpr std::array<std::string_view, 13> kNoiseSegments = {
      "cache",      "caches", "log",     "logs",    "temp",
      "tmp",        "crash",  "crashdumps", "dump", "dumps",
      "gpucache",   "shadercache", "webcache"};
  for (const std::string_view marker : kNoiseSegments) {
    if (segment == marker) return true;
  }
  constexpr std::string_view kCacheSuffix = "cache";
  return segment.size() >= kCacheSuffix.size() &&
         segment.compare(segment.size() - kCacheSuffix.size(),
                         kCacheSuffix.size(), kCacheSuffix) == 0;
}

bool hasNoiseSegment(const std::string& lowerPath) {
  std::size_t start = 0;
  while (start <= lowerPath.size()) {
    std::size_t end = lowerPath.find('/', start);
    if (end == std::string::npos) end = lowerPath.size();
    const std::string_view segment(lowerPath.data() + start, end - start);
    if (isNoiseSegment(segment)) return true;
    if (end == lowerPath.size()) break;
    start = end + 1;
  }
  return false;
}

}  // namespace

bool isDedicatedSaveExtension(const std::string& extension) {
  std::string ext = asciiLower(extension);
  if (!ext.empty() && ext.front() == '.') ext.erase(0, 1);
  return ext == "sav" || ext == "save" || ext == "srm" ||
         ext == "ksd" || ext == "rpgsave" || ext == "rmmzsave" ||
         ext == "pcsave" || ext == "pcgsave";
}

bool isSlotDataFile(const std::string& extension, const std::string& directory) {
  if (asciiLower(extension) != ".dat") return false;
  const auto dir = asciiLower(directory);
  return dir == "save" || dir == "saves" || dir == "savedata" ||
         dir.starts_with("save_") || dir == "存档" || dir == "セーブ";
}

bool isSaveLikeExtension(const std::string& extension) {
  std::string ext = asciiLower(extension);
  if (!ext.empty() && ext.front() == '.') ext.erase(0, 1);
  if (ext.empty()) return false;

  if (isDedicatedSaveExtension(ext)) return true;
  static constexpr std::array<std::string_view, 10> kExtensions = {
      "dat", "rvdata2", "db", "sqlite", "json", "xml", "bin", "state",
      "rvdata", "rxdata"};
  for (const std::string_view candidate : kExtensions) {
    if (std::string_view(ext) == candidate) return true;
  }
  return false;
}

int scoreSaveCandidate(const SaveCandidate& candidate,
                       const std::string& gameName) {
  const std::string path = normalizedPath(candidate.path);
  const std::string dir = normalizedPath(candidate.dirName);
  int score = 0;

  static constexpr std::array<std::string_view, 6> kSaveDirNames = {
      "save", "savedata", "存档", "セーブ", "profile", "userdata"};
  for (const std::string_view marker : kSaveDirNames) {
    if (contains(dir, marker)) {
      score += 4;
      break;
    }
  }

  if (candidate.saveLikeCount > 0 || hasSaveLikeSample(candidate.sampleFiles)) score += 3;
  if (candidate.changedSave) score += 4;

  // Very short names would match almost any path by accident.
  if (gameName.size() >= 2 && contains(path, asciiLower(gameName))) {
    score += 3;
  }

  if (underUserDataRoot(path)) score += 2;

  if (candidate.fileCount >= 1 && candidate.fileCount <= 200 &&
      candidate.sizeBytes < kMaxSaveRootBytes) {
    score += 2;
  }

  if (candidate.modifiedDuringSession) score += 2;
  if (candidate.createdDuringSession) score += 2;

  if (hasNoiseSegment(path) || hasNoiseSegment(dir)) score -= 5;

  static constexpr std::array<std::string_view, 3> kBundledMarkers = {
      "全cg", "全存档", "backup"};
  for (const std::string_view marker : kBundledMarkers) {
    if (contains(dir, marker)) {
      score -= 3;
      break;
    }
  }

  // The candidate carries no install-root flag; a very large folder is the
  // closest available approximation.
  if (candidate.fileCount > 500) score -= 3;

  return score;
}

}  // namespace cy
