#include "core/SaveSnapshot.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace cy {
namespace {

constexpr std::size_t kMaxSampleFiles = 10;

struct FileMeta {
  uint64_t lastWrite = 0;  // FILETIME, 100 ns ticks since 1601 UTC
  uint64_t size = 0;
  DWORD attributes = 0;
};

// Reads metadata through the wide Win32 API so the session timestamps are the
// same 100 ns FILETIME values returned by time::currentFileTime().
bool queryFileMeta(const std::filesystem::path& path, FileMeta* meta) {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
    return false;
  }
  meta->attributes = data.dwFileAttributes;
  meta->lastWrite =
      (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
      data.ftLastWriteTime.dwLowDateTime;
  meta->size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) |
               data.nFileSizeLow;
  return true;
}

std::string asciiLower(std::string value) {
  for (char& c : value) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return value;
}

// Lower-cases a wide name with the OS rules and returns it as UTF-8, so
// skipNames also works for non-ASCII directory names.
std::string lowerWide(const std::wstring& wide) {
  std::wstring lower = wide;
  if (!lower.empty()) {
    CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
  }
  return path::wideToUtf8(lower);
}

bool contains(const std::string& value, std::string_view needle) {
  return value.find(needle.data(), 0, needle.size()) != std::string::npos;
}

// Directory names that usually hold save data. Kept in sync with the names
// scoreSaveCandidate() rewards.
bool isSaveDirName(const std::string& lowerDirName) {
  static constexpr std::array<std::string_view, 6> kSaveDirNames = {
      "save", "savedata", "存档", "セーブ", "profile", "userdata"};
  for (const std::string_view marker : kSaveDirNames) {
    if (contains(lowerDirName, marker)) return true;
  }
  return false;
}

std::string dirNameOf(const std::filesystem::path& dir) {
  std::string name = path::toUtf8(dir.filename());
  if (name.empty()) name = path::toUtf8(dir);  // drive or trailing-separator root
  return name;
}

// Walks the existing roots with identical depth/skip/symlink rules for both the
// baseline capture and the comparison pass. Directories are reported with the
// root at level 0; files are reported with their parent directory. A false
// directory callback prunes that whole subtree, even for overlapping roots.
template <typename OnDir, typename OnFile>
void walkRoots(const SnapshotOptions& options, OnDir&& onDir, OnFile&& onFile) {
  std::unordered_set<std::string> skipNames;
  skipNames.reserve(options.skipNames.size());
  for (const std::string& name : options.skipNames) {
    skipNames.insert(lowerWide(path::utf8ToWide(name)));
  }

  const int maxDepth = options.maxDepth < 0 ? 0 : options.maxDepth;

  int rootIndex = 0;
  for (const std::string& rootUtf8 : options.roots) {
    if (options.stop.stop_requested()) return;
    ++rootIndex;
    const std::filesystem::path root = path::fromUtf8(rootUtf8);
    FileMeta rootMeta;
    if (!queryFileMeta(root, &rootMeta)) continue;  // missing or unreadable
    if ((rootMeta.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
    // Never follow a symlinked/junction root; the baseline and comparison
    // passes must agree on which physical directory they saw.
    if ((rootMeta.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) continue;

    if (!onDir(root, 0)) continue;

    try {
      std::error_code ec;
      std::filesystem::recursive_directory_iterator it(
          root, std::filesystem::directory_options::skip_permission_denied, ec);
      const std::filesystem::recursive_directory_iterator end;
      while (!ec && it != end) {
        if (options.stop.stop_requested()) return;
        const std::filesystem::directory_entry& entry = *it;

        std::error_code typeEc;
        if (entry.is_symlink(typeEc)) {
          // Symlinks are never followed and never reported as directories.
          it.disable_recursion_pending();
          it.increment(ec);
          continue;
        }
        if (typeEc) {
          it.increment(ec);
          continue;
        }

        const bool isDir = entry.is_directory(typeEc);
        if (typeEc) {
          it.increment(ec);
          continue;
        }

        if (!isDir) {
          onFile(entry.path(), entry.path().parent_path(), rootIndex);
          it.increment(ec);
          continue;
        }

        const int level = it.depth() + 1;  // root is 0, direct children are 1
        bool skip = level > maxDepth;
        if (!skip) {
          skip = skipNames.contains(lowerWide(entry.path().filename().wstring()));
        }
        if (!skip) {
          FileMeta meta;
          if (!queryFileMeta(entry.path(), &meta) ||
              (meta.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            skip = true;  // unreadable or a junction: do not descend
          }
        }
        if (skip) {
          it.disable_recursion_pending();
          it.increment(ec);
          continue;
        }

        if (!onDir(entry.path(), level)) it.disable_recursion_pending();
        // Descend one level further so files directly inside a directory at
        // maxDepth are still counted; its child directories will be skipped.
        it.increment(ec);
      }
    } catch (const std::filesystem::filesystem_error&) {
      // Treat the root as partially enumerable; keep the collected entries.
    }
  }
}

struct DirInfo {
  std::string path;  // UTF-8 absolute
  std::string dirName;
  int fileCount = 0;
  uint64_t sizeBytes = 0;
  int saveLikeCount = 0;
  int countedRoot = 0;
  std::string changedSave;
  bool observedWrite = false;
  bool created = false;
  bool modified = false;
  std::vector<std::string> sampleFiles;
};

}  // namespace

VoidResult SaveSnapshot::captureBefore(const SnapshotOptions& options,
                                       uint64_t /*startFileTime*/) {
  watch_.reset();
  knownDirs_.clear();
  const auto excluded = options.excludedRoot.empty()
      ? std::string{} : path::normalizeForCompare(options.excludedRoot);
  walkRoots(
      options,
      [&](const std::filesystem::path& dir, int /*level*/) {
        auto key = path::normalizeForCompare(path::toUtf8(dir));
        if (path::isSameOrChildKey(key, excluded)) return false;
        knownDirs_.insert(std::move(key));
        return true;
      },
      [](const std::filesystem::path& /*file*/,
         const std::filesystem::path& /*parent*/, int /*root*/) {});
  if (options.stop.stop_requested()) {
    knownDirs_.clear();
    return VoidResult::failure("cancelled");
  }
  watch_ = std::make_unique<SaveWatch>(options.roots, options.excludedRoot);
  return VoidResult::success();
}

Result<std::vector<SaveCandidate>> SaveSnapshot::findCandidates(
    const SnapshotOptions& options, uint64_t startFileTime,
    const std::string& gameName) const {
  const auto excluded = options.excludedRoot.empty()
      ? std::string{} : path::normalizeForCompare(options.excludedRoot);
  std::unordered_map<std::string, DirInfo> dirs;
  const bool haveBaseline = !knownDirs_.empty();
  const auto* observed = watch_ ? &watch_->stop() : nullptr;

  // weakly_canonical + case folding is comparatively expensive. The walker
  // visits many files per directory, so normalize each directory once and
  // reuse the key for the directory callback and all of its files.
  std::unordered_map<std::string, std::string> dirKeys;
  dirKeys.reserve(1024);
  auto keyForDir = [&dirKeys](const std::filesystem::path& dir)
      -> const std::string& {
    const std::string utf8 = path::toUtf8(dir);
    auto it = dirKeys.find(utf8);
    if (it == dirKeys.end()) {
      it = dirKeys.emplace(utf8, path::normalizeForCompare(utf8)).first;
    }
    return it->second;
  };

  auto ensureDir = [&dirs](const std::string& key,
                           const std::filesystem::path& dir) -> DirInfo& {
    DirInfo& info = dirs[key];
    if (info.path.empty()) {
      info.path = path::toUtf8(dir);
      info.dirName = dirNameOf(dir);
    }
    return info;
  };

  walkRoots(
      options,
      [&](const std::filesystem::path& dir, int /*level*/) {
        const std::string& key = keyForDir(dir);
        if (path::isSameOrChildKey(key, excluded)) return false;
        DirInfo& info = ensureDir(key, dir);
        // Without a baseline every directory would look new, so created-dir
        // detection is only meaningful after captureBefore().
        info.created = haveBaseline && !knownDirs_.contains(key);
        return true;
      },
      [&](const std::filesystem::path& file,
          const std::filesystem::path& parent, int rootIndex) {
        FileMeta meta;
        if (!queryFileMeta(file, &meta)) return;  // vanished/unreadable
        if ((meta.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return;

        const std::string& key = keyForDir(parent);
        DirInfo& info = ensureDir(key, parent);

        // Overlapping roots may reach the same directory at different depths.
        // Count its direct files once, without pruning deeper traversal.
        if (!info.countedRoot) info.countedRoot = rootIndex;
        if (info.countedRoot != rootIndex) return;
        ++info.fileCount;
        info.sizeBytes += meta.size;

        const std::string name = path::toUtf8(file.filename());
        if (info.sampleFiles.size() < kMaxSampleFiles) {
          info.sampleFiles.push_back(name);
        }
        const std::size_t dot = name.find_last_of('.');
        if (dot != std::string::npos &&
            isSaveLikeExtension(name.substr(dot))) {
          ++info.saveLikeCount;
          const bool dedicated = isDedicatedSaveExtension(name.substr(dot));
          if (dedicated || isSlotDataFile(name.substr(dot), info.dirName)) {
            const bool event = observed && !observed->empty() &&
                observed->contains(path::childComparisonKey(key, file.filename()));
            if (event || (dedicated && meta.lastWrite >= startFileTime)) {
              info.modified = true;
              if (info.changedSave.empty() || (event && !info.observedWrite) ||
                  (event == info.observedWrite && name < info.changedSave)) {
                info.changedSave = name;
                info.observedWrite = event;
              }
            }
          }
        }
        // Overwriting a file updates its last-write time even when the parent
        // directory's mtime stays unchanged.
        if (meta.lastWrite >= startFileTime) {
          info.modified = true;
        }
      });

  if (options.stop.stop_requested()) {
    return Result<std::vector<SaveCandidate>>::failure("cancelled");
  }
  std::vector<SaveCandidate> candidates;
  const std::string lowerGame = asciiLower(gameName);

  for (auto& [key, info] : dirs) {
    (void)key;
    const bool saveName = isSaveDirName(asciiLower(info.dirName));
    const bool hasSaveFile = info.saveLikeCount > 0;
    const bool pathHasGame =
        !gameName.empty() && contains(asciiLower(info.path), lowerGame);

    // Only emit directories with a save-location signal or created during the
    // session. A file touched in an unrelated directory is not enough: with
    // whole-AppData roots that would return every app that wrote this session.
    if (!info.created && !saveName && !hasSaveFile && !pathHasGame) {
      continue;
    }

    SaveCandidate candidate;
    candidate.path = info.path;
    candidate.dirName = info.dirName;
    candidate.fileCount = info.fileCount;
    candidate.sizeBytes = info.sizeBytes;
    candidate.createdDuringSession = info.created;
    candidate.modifiedDuringSession = info.modified;
    candidate.sampleFiles = std::move(info.sampleFiles);
    candidate.saveLikeCount = info.saveLikeCount;
    candidate.changedSave = !info.changedSave.empty();
    if (candidate.changedSave) {
      candidate.evidence.push_back(
          (info.observedWrite ? "检测到写入 " : "近期修改 ") + info.changedSave);
    }

    if (candidate.createdDuringSession) {
      candidate.evidence.emplace_back("本次新建");
    }
    if (candidate.modifiedDuringSession && !candidate.changedSave) {
      candidate.evidence.emplace_back("本次修改");
    }
    if (info.saveLikeCount > 0) {
      candidate.evidence.push_back("包含 " +
                                   std::to_string(info.saveLikeCount) +
                                   " 个可能的存档文件");
    }
    if (pathHasGame) {
      candidate.evidence.emplace_back("路径含游戏名");
    }

    candidate.score = scoreSaveCandidate(candidate, gameName);
    candidates.push_back(std::move(candidate));
  }

  std::sort(candidates.begin(), candidates.end(),
            [](const SaveCandidate& a, const SaveCandidate& b) {
              if (a.score != b.score) return a.score > b.score;
              return a.path < b.path;
            });

  return Result<std::vector<SaveCandidate>>::success(std::move(candidates));
}

}  // namespace cy
