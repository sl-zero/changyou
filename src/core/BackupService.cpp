#include "core/BackupService.h"
#include "core/Ids.h"
#include "core/TimeUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "miniz.h"

namespace cy {
namespace {

constexpr int kSchemaVersion = 1;
constexpr char kManifestName[] = "changyou-backup.json";
// Only per-directory metadata belongs in memory. Never trust the archive's
// advertised uncompressed size when listing or restoring a backup.
constexpr std::size_t kMaxManifestBytes = 4 * 1024 * 1024;
constexpr char kSavesDir[] = "saves";
constexpr char kBackupsDir[] = "backups";
constexpr char kAppVersion[] = CHANGYOU_VERSION;
constexpr mz_uint kCompressionLevel = 6;  // deflate level 6 per the plan

using nlohmann::json;

std::string describe(const std::filesystem::path& p) { return path::toUtf8(p); }

uint64_t joined(DWORD high, DWORD low) {
  return (static_cast<uint64_t>(high) << 32) | low;
}

struct SaveFile {
  std::filesystem::path path;
  uint64_t size;
  uint64_t written;
  bool operator==(const SaveFile&) const = default;
};

void sortFiles(std::vector<SaveFile>& files) {
  std::sort(files.begin(), files.end(),
            [](const auto& a, const auto& b) { return a.path < b.path; });
}

// Share with other readers only for the duration of this file's read. A
// writer with FILE_SHARE_READ can otherwise expose a half-written save.
class SaveInput {
 public:
  explicit SaveInput(const SaveFile& file)
      : handle_(CreateFileW(file.path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN,
                            nullptr)) {}
  SaveInput(const SaveInput&) = delete;
  SaveInput& operator=(const SaveInput&) = delete;
  ~SaveInput() {
    if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
  }

  bool matches(const SaveFile& file) const {
    BY_HANDLE_FILE_INFORMATION info{};
    if (handle_ == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle_, &info))
      return false;
    return !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
           joined(info.nFileSizeHigh, info.nFileSizeLow) == file.size &&
           joined(info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime) ==
               file.written;
  }

  bool add(mz_zip_archive* zip, const std::string& name, uint64_t size) {
    return mz_zip_writer_add_read_buf_callback(
        zip, name.c_str(), read, this, size, nullptr, nullptr, 0,
        kCompressionLevel, nullptr, 0, nullptr, 0) && consumed_ == size && !failed_;
  }

  bool equals(mz_zip_archive* zip, const std::string& name, uint64_t size) {
    const int i = mz_zip_reader_locate_file(zip, name.c_str(), nullptr, 0);
    mz_zip_archive_file_stat stat{};
    return i >= 0 && mz_zip_reader_file_stat(zip, i, &stat) &&
           !stat.m_is_directory && stat.m_uncomp_size == size &&
           mz_zip_reader_extract_to_callback(zip, i, compare, this, 0) &&
           consumed_ == size && !failed_;
  }

 private:
  // miniz requests sequential slices and treats zero as EOF. An I/O error
  // must not be accepted as a valid shorter entry.
  static size_t read(void* context, mz_uint64 offset, void* buffer, size_t size) {
    auto& input = *static_cast<SaveInput*>(context);
    DWORD count = 0;
    if (offset != input.consumed_ || size > MAXDWORD ||
        !ReadFile(input.handle_, buffer, static_cast<DWORD>(size), &count, nullptr)) {
      input.failed_ = true;
      return 0;
    }
    input.consumed_ += count;
    return count;
  }

  static size_t compare(void* context, mz_uint64 offset, const void* data, size_t size) {
    std::array<char, MZ_ZIP_MAX_IO_BUF_SIZE> bytes;
    if (size > bytes.size() || read(context, offset, bytes.data(), size) != size ||
        std::memcmp(bytes.data(), data, size) != 0) return 0;
    return size;
  }

  HANDLE handle_;
  uint64_t consumed_ = 0;
  bool failed_ = false;
};

// Recursively collects regular files below dir. Reparse points (symlinks,
// junctions) are never followed, and enumeration errors abort the snapshot.
VoidResult collectFiles(const std::filesystem::path& dir,
                        std::vector<SaveFile>* files, uint64_t* totalSize) {
  std::error_code ec;
  std::filesystem::directory_iterator it(dir, ec);
  const std::filesystem::directory_iterator end;
  while (!ec && it != end) {
    const std::filesystem::path child = it->path();
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(child.c_str(), GetFileExInfoStandard, &attr)) {
      return VoidResult::failure("无法读取存档属性: " + describe(child));
    }
    if ((attr.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
      if ((attr.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        auto nested = collectFiles(child, files, totalSize);
        if (!nested.ok) return nested;
      } else {
        const auto size = joined(attr.nFileSizeHigh, attr.nFileSizeLow);
        const auto& time = attr.ftLastWriteTime;
        files->push_back({child, size, joined(time.dwHighDateTime, time.dwLowDateTime)});
        *totalSize += size;
      }
    }
    it.increment(ec);
  }
  if (ec) return VoidResult::failure("无法完整枚举存档: " + describe(dir) +
                                     ": " + ec.message());
  return VoidResult::success();
}

std::string relativeEntryName(const std::filesystem::path& root,
                              const std::filesystem::path& file) {
  std::string rel = path::toUtf8(file.lexically_relative(root));
  std::replace(rel.begin(), rel.end(), '\\', '/');
  return rel;
}

bool isAsciiDigit(char c) { return c >= '0' && c <= '9'; }

// Windows strips trailing dots/spaces from each path component, so ".. " and
// "..." can resolve to ".." or the current directory. Treat any segment made
// only of dots and spaces (length >= 2) as a traversal attempt.
bool isDotsAndSpacesSegment(std::string_view segment) {
  if (segment.size() < 2) return false;
  for (const char c : segment) {
    if (c != '.' && c != ' ') return false;
  }
  return true;
}

// "2026-12-05T21:30:00+08:00" -> "20261205-213000". Falls back to a sanitized
// form so the file name never contains ':' or path separators.
std::string backupStamp(const std::string& nowIso) {
  if (nowIso.size() >= 19 && nowIso[4] == '-' && nowIso[7] == '-' &&
      (nowIso[10] == 'T' || nowIso[10] == 't') && nowIso[13] == ':' &&
      nowIso[16] == ':') {
    static constexpr int kDateIndexes[] = {0, 1, 2, 3, 5, 6, 8, 9};
    static constexpr int kTimeIndexes[] = {11, 12, 14, 15, 17, 18};
    bool allDigits = true;
    for (const int i : kDateIndexes) {
      allDigits = allDigits && isAsciiDigit(nowIso[i]);
    }
    for (const int i : kTimeIndexes) {
      allDigits = allDigits && isAsciiDigit(nowIso[i]);
    }
    if (allDigits) {
      std::string stamp;
      stamp.reserve(15);
      for (const int i : kDateIndexes) stamp.push_back(nowIso[i]);
      stamp.push_back('-');
      for (const int i : kTimeIndexes) stamp.push_back(nowIso[i]);
      return stamp;
    }
  }

  std::string stamp = nowIso;
  for (char& c : stamp) {
    if (c == ':' || c == '/' || c == '\\' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|') {
      c = '-';
    }
  }
  while (!stamp.empty() && (stamp.back() == '.' || stamp.back() == ' ')) {
    stamp.pop_back();
  }
  if (stamp.empty() || stamp == "." || stamp == "..") stamp = "backup";
  return stamp;
}

// A game id becomes a directory name, so it must be a single safe component.
bool isValidIdComponent(const std::string& id) {
  if (id.empty() || id.back() == '.' || id.back() == ' ') return false;
  for (const char c : id) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (uc < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
        c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
      return false;
    }
  }
  return true;
}

bool hasZipExtension(const std::filesystem::path& p) {
  std::string ext = path::toUtf8(p.extension());
  for (char& c : ext) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return ext == ".zip";
}

struct SourceInfo {
  std::string path;
  std::string label;
  int fileCount = 0;
  uint64_t sizeBytes = 0;
  std::vector<SaveFile> files;
  std::vector<std::string> relativeEntries;
};

// A later file can change after an earlier one was read. Recheck the entire
// membership and metadata before publication, including the deduplication path.
bool sourcesUnchanged(const std::vector<SourceInfo>& sources) {
  for (const auto& source : sources) {
    std::vector<SaveFile> current;
    uint64_t size = 0;
    if (!collectFiles(path::fromUtf8(source.path), &current, &size).ok ||
        size != source.sizeBytes || current.size() != source.files.size()) return false;
    sortFiles(current);
    if (current != source.files) return false;
  }
  return true;
}

struct ManifestSource {
  int index = 0;
  std::string path;
  std::string label;
  int fileCount = 0;
  uint64_t sizeBytes = 0;
};

struct Manifest {
  int schemaVersion = 0;
  std::string gameId;
  std::string gameName;
  std::string createdAt;
  std::string appVersion;
  std::vector<ManifestSource> sources;
};

json sourceToJson(const SourceInfo& source, int index) {
  return json{{"index", index},
              {"path", source.path},
              {"label", source.label},
              {"fileCount", source.fileCount},
              {"sizeBytes", source.sizeBytes}};
}

Result<Manifest> parseManifest(const std::string& text,
                               const std::string& source) {
  using ResultType = Result<Manifest>;
  try {
    const json root = json::parse(text);
    if (!root.is_object()) {
      return ResultType::failure(source + ": manifest root is not an object");
    }

    Manifest manifest;
    manifest.schemaVersion = root.value("schemaVersion", 0);
    if (manifest.schemaVersion != kSchemaVersion) {
      return ResultType::failure(
          source + ": unsupported schemaVersion " +
          std::to_string(manifest.schemaVersion));
    }
    manifest.gameId = root.value("gameId", std::string{});
    manifest.gameName = root.value("gameName", std::string{});
    manifest.createdAt = root.value("createdAt", std::string{});
    manifest.appVersion = root.value("appVersion", std::string{});

    const auto sourcesIt = root.find("sources");
    if (sourcesIt == root.end() || !sourcesIt->is_array() || sourcesIt->empty()) {
      return ResultType::failure(source + ": manifest has no sources");
    }
    int filesLeft = std::numeric_limits<int>::max();
    for (const json& item : *sourcesIt) {
      if (!item.is_object()) {
        return ResultType::failure(source +
                                   ": manifest source is not an object");
      }
      // JSON numeric conversions can silently truncate or wrap. Reject a
      // damaged count before aggregating records for the UI or extraction.
      if (!item.at("index").is_number_unsigned() ||
          item.at("index").get<uint64_t>() != manifest.sources.size() ||
          !item.at("fileCount").is_number_unsigned() ||
          item.at("fileCount").get<uint64_t>() > static_cast<uint64_t>(filesLeft) ||
          !item.at("sizeBytes").is_number_unsigned()) {
        return ResultType::failure(source + ": invalid source index or counters");
      }
      ManifestSource entry;
      entry.index = item.at("index").get<int>();
      entry.path = item.value("path", std::string{});
      entry.label = item.value("label", std::string{});
      entry.fileCount = item.at("fileCount").get<int>();
      filesLeft -= entry.fileCount;
      entry.sizeBytes = item.at("sizeBytes").get<uint64_t>();
      manifest.sources.push_back(std::move(entry));
    }
    return ResultType::success(std::move(manifest));
  } catch (const std::exception& error) {
    // Covers both invalid JSON and type mismatches in value<T>().
    return ResultType::failure(source + ": invalid manifest: " + error.what());
  }
}

// Read the central directory and stream payloads from disk. Only the JSON
// manifest needs to be materialized in memory.
struct ZipReader {
  mz_zip_archive archive{};
  bool initialized = false;

  ~ZipReader() {
    if (initialized) mz_zip_reader_end(&archive);
  }

  bool openFile(const std::filesystem::path& zipPath) {
    const std::string utf8 = path::toUtf8(zipPath);
    initialized = mz_zip_reader_init_file(&archive, utf8.c_str(), 0) != MZ_FALSE;
    return initialized;
  }
};

struct ZipWriter {
  mz_zip_archive archive{};
  std::filesystem::path tempPath;
  HANDLE file = INVALID_HANDLE_VALUE;
  bool initialized = false;
  bool pendingDelete = false;

  ~ZipWriter() {
    if (initialized) mz_zip_writer_end(&archive);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (!pendingDelete && !tempPath.empty()) {
      std::error_code ignored;
      std::filesystem::remove(tempPath, ignored);
    }
  }

  static size_t write(void* context, mz_uint64 offset, const void* data, size_t size) {
    const auto file = static_cast<ZipWriter*>(context)->file;
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    DWORD written = 0;
    if (size > MAXDWORD || !SetFilePointerEx(file, position, nullptr, FILE_BEGIN) ||
        !WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr)) return 0;
    return written;
  }

  bool markForDeletion(bool enabled) {
    FILE_DISPOSITION_INFO info{};
    info.DeleteFile = enabled;
    return SetFileInformationByHandle(file, FileDispositionInfo, &info, sizeof(info)) != 0;
  }

  bool begin(const std::filesystem::path& path) {
    file = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
                       CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    tempPath = path;
    // Let Windows discard partial output even when the process is killed.
    // Filesystems without disposition support still get RAII cleanup.
    pendingDelete = markForDeletion(true);
    archive.m_pWrite = write;
    archive.m_pIO_opaque = this;
    initialized = mz_zip_writer_init(&archive, 0) != MZ_FALSE;
    return initialized;
  }

  bool finalize() {
    if (!mz_zip_writer_finalize_archive(&archive)) return false;
    initialized = false;
    return mz_zip_writer_end(&archive) && FlushFileBuffers(file);
  }

  bool closeForPublish() {
    if (pendingDelete && !markForDeletion(false)) return false;
    pendingDelete = false;
    return CloseHandle(std::exchange(file, INVALID_HANDLE_VALUE)) != 0;
  }
};

bool readManifest(mz_zip_archive* zip, std::string* out) {
  const int index = mz_zip_reader_locate_file(zip, kManifestName, nullptr, 0);
  if (index < 0) return false;
  mz_zip_archive_file_stat stat{};
  if (!mz_zip_reader_file_stat(zip, static_cast<mz_uint>(index), &stat)) {
    return false;
  }
  if (stat.m_is_directory || !stat.m_uncomp_size || stat.m_uncomp_size > kMaxManifestBytes) {
    return false;
  }
  out->resize(static_cast<std::size_t>(stat.m_uncomp_size));
  return mz_zip_reader_extract_to_mem(zip, static_cast<mz_uint>(index),
                                      out->data(), out->size(), 0) != MZ_FALSE;
}

// Two-call form so long entry names are not truncated. Note that miniz returns
// the buffer length *including* the trailing NUL, so strip that terminator:
// otherwise "saves/0/.." becomes "saves/0/..\0" and evades segment checks.
bool zipEntryName(mz_zip_archive* zip, mz_uint index, std::string* name) {
  const mz_uint bufferLength =
      mz_zip_reader_get_filename(zip, index, nullptr, 0);
  if (bufferLength == 0) return false;
  std::vector<char> buffer(static_cast<std::size_t>(bufferLength) + 1, '\0');
  const mz_uint written =
      mz_zip_reader_get_filename(zip, index, buffer.data(),
                                 bufferLength + 1);
  if (written == 0) return false;
  const mz_uint nameLength = written - 1;  // exclude the NUL terminator
  name->assign(buffer.data(), nameLength);
  return true;
}

// Check the central directory before extraction. Counting only extracted
// files loses evidence when a later entry overwrites an earlier one.
VoidResult checkArchiveEntries(mz_zip_archive* zip, const Manifest& manifest) {
  struct Remaining { int files; uint64_t bytes; };
  std::vector<Remaining> remaining;
  for (const auto& source : manifest.sources)
    remaining.push_back({source.fileCount, source.sizeBytes});
  bool seenManifest = false;
  const auto count = mz_zip_reader_get_num_files(zip);
  for (mz_uint i = 0; i < count; ++i) {
    std::string name;
    mz_zip_archive_file_stat stat{};
    if (!zipEntryName(zip, i, &name) || !mz_zip_reader_file_stat(zip, i, &stat))
      return VoidResult::failure("无法读取备份条目信息 #" + std::to_string(i));
    if (!BackupService::isSafeZipEntry(name))
      return VoidResult::failure("备份包含不安全路径: " + name);
    if (stat.m_is_directory) continue;
    if (name == kManifestName) {
      if (seenManifest) return VoidResult::failure("备份清单重复");
      seenManifest = true;
      continue;
    }
    std::replace(name.begin(), name.end(), '\\', '/');
    constexpr std::string_view prefix = "saves/";
    const auto slash = name.find('/', prefix.size());
    if (!name.starts_with(prefix) || slash == std::string::npos || slash + 1 == name.size())
      return VoidResult::failure("备份条目不属于存档目录: " + name);
    std::size_t index = 0;
    const auto end = name.data() + slash;
    auto parsed = std::from_chars(name.data() + prefix.size(), end, index);
    if (parsed.ec != std::errc{} || parsed.ptr != end || index >= remaining.size() ||
        (slash > prefix.size() + 1 && name[prefix.size()] == '0'))
      return VoidResult::failure("备份来源索引无效: " + name);
    auto& source = remaining[index];
    if (source.files == 0 || stat.m_uncomp_size > source.bytes)
      return VoidResult::failure("备份条目超出清单记录: " + name);
    --source.files;
    source.bytes -= stat.m_uncomp_size;
  }
  if (!seenManifest) return VoidResult::failure("备份清单名称不匹配");
  for (std::size_t i = 0; i < remaining.size(); ++i) {
    if (remaining[i].files || remaining[i].bytes)
      return VoidResult::failure("备份清单不匹配: saves/" + std::to_string(i));
  }
  return VoidResult::success();
}

// Joins an already-validated entry name onto root, skipping empty and "."
// segments. Returns false for ".." as a defense in depth.
bool appendSafeEntryPath(const std::filesystem::path& root,
                         const std::string& entryName,
                         std::filesystem::path* out) {
  std::string name = entryName;
  std::replace(name.begin(), name.end(), '\\', '/');
  std::filesystem::path result = root;
  std::size_t start = 0;
  while (start <= name.size()) {
    const std::size_t slash = name.find('/', start);
    const std::string segment =
        name.substr(start, slash == std::string::npos ? std::string::npos
                                                      : slash - start);
    if (segment == ".." || isDotsAndSpacesSegment(segment)) return false;
    if (!segment.empty() && segment != ".") {
      result /= path::fromUtf8(segment);
    }
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  *out = std::move(result);
  return true;
}

// A junction skipped by the safety snapshot must never redirect restore
// writes. Also reject files with another link outside the snapshot.
bool safeDestination(const std::filesystem::path& root,
                     const std::filesystem::path& relative) {
  auto current = root;
  for (const auto& component : relative) {
    current /= component;
    const DWORD attrs = GetFileAttributesW(current.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
      const DWORD error = GetLastError();
      return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) return false;
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
      std::error_code ec;
      if (std::filesystem::hard_link_count(current, ec) != 1 || ec) return false;
    }
  }
  return true;
}

bool overlapsBackups(const std::filesystem::path& root,
                     const std::filesystem::path& backups) {
  auto a = path::normalizeForCompare(describe(root));
  auto b = path::normalizeForCompare(describe(backups));
  if (a.empty() || b.empty()) return true;
  return path::isSameOrChildKey(a, b) || path::isSameOrChildKey(b, a);
}

VoidResult copyTreeContents(const std::filesystem::path& sourceDir,
                            const std::filesystem::path& targetDir,
                            std::vector<std::filesystem::path>& added) {
  std::error_code ec;
  std::filesystem::create_directories(targetDir, ec);
  if (ec) {
    return VoidResult::failure("create " + describe(targetDir) +
                               " failed: " + ec.message());
  }

  std::error_code existsEc;
  if (!std::filesystem::exists(sourceDir, existsEc)) {
    return VoidResult::success();  // source had no files
  }

  std::filesystem::recursive_directory_iterator it(
      sourceDir, std::filesystem::directory_options::none,
      ec);
  const std::filesystem::recursive_directory_iterator end;
  while (!ec && it != end) {
    const std::filesystem::path entryPath = it->path();
    const std::filesystem::path relative =
        entryPath.lexically_relative(sourceDir);
    const std::filesystem::path target = targetDir / relative;
    if (!safeDestination(targetDir, relative)) {
      return VoidResult::failure("还原目标不可安全写入: " + describe(target));
    }

    std::error_code typeEc;
    if (it->is_directory(typeEc)) {
      std::filesystem::create_directories(target, typeEc);
    } else if (it->is_regular_file(typeEc)) {
      std::filesystem::create_directories(target.parent_path(), typeEc);
      if (!typeEc) {
        const bool exists = std::filesystem::exists(target, typeEc);
        if (!typeEc && std::filesystem::copy_file(
                entryPath, target, exists ? std::filesystem::copy_options::overwrite_existing
                                          : std::filesystem::copy_options::none,
                typeEc) && !exists) {
          added.push_back(target);
        }
      }
    }
    if (typeEc) {
      return VoidResult::failure("copy " + describe(entryPath) + " -> " +
                                 describe(target) + " failed: " +
                                 typeEc.message());
    }
    it.increment(ec);
  }
  if (ec) {
    return VoidResult::failure("copy " + describe(sourceDir) +
                               " failed: " + ec.message());
  }
  return VoidResult::success();
}

}  // namespace

BackupService::BackupService(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)) {
  std::error_code ec;
  const std::filesystem::path absolute =
      std::filesystem::absolute(dataDir_, ec);
  if (!ec) dataDir_ = absolute;
}

Result<BackupRecord> BackupService::createBackup(
    const Game& game, const std::string& nowIso, bool skipUnchanged) {
  using ResultType = Result<BackupRecord>;

  if (game.savePaths.empty()) {
    return ResultType::failure("游戏没有配置存档路径");
  }
  if (!isValidIdComponent(game.id)) {
    return ResultType::failure("无效的游戏 ID: " + game.id);
  }

  std::vector<SourceInfo> sources;
  sources.reserve(game.savePaths.size());
  int totalFiles = 0;

  for (const SavePath& savePath : game.savePaths) {
    const std::filesystem::path root = path::fromUtf8(savePath.path);
    std::error_code ec;
    if (root.empty() || !std::filesystem::is_directory(root, ec) || ec) {
      return ResultType::failure("存档路径不存在或不是目录: " + savePath.path);
    }

    if (!root.is_absolute() || overlapsBackups(root, dataDir_ / kBackupsDir) ||
        !safeDestination(root.root_path(), root.relative_path())) {
      return ResultType::failure("存档目录必须为绝对路径，不能包含重解析点或与备份目录重叠: " + savePath.path);
    }
    SourceInfo source;
    source.path = savePath.path;
    source.label = savePath.label;
    auto collected = collectFiles(root, &source.files, &source.sizeBytes);
    if (!collected.ok) return ResultType::failure(collected.error);
    sortFiles(source.files);
    source.fileCount = static_cast<int>(source.files.size());
    source.relativeEntries.reserve(source.files.size());
    for (const auto& file : source.files) {
      source.relativeEntries.push_back(relativeEntryName(root, file.path));
    }
    totalFiles += source.fileCount;
    sources.push_back(std::move(source));
  }

  // Compare bytes with the latest archive; timestamps alone can miss changes.
  if (skipUnchanged) {
    if (!totalFiles) return ResultType::success({});
    auto records = listBackups(game.id);
    if (!records.ok) return ResultType::failure(records.error);
    if (!records.value.empty()) {
      ZipReader reader;
      std::string text;
      if (reader.openFile(path::fromUtf8(records.value.front().zipPath)) &&
          readManifest(&reader.archive, &text)) {
        auto parsed = parseManifest(text, records.value.front().zipPath);
        bool same = parsed.ok && parsed.value.gameId == game.id &&
                    parsed.value.sources.size() == sources.size() &&
                    mz_zip_reader_get_num_files(&reader.archive) == static_cast<mz_uint>(totalFiles + 1);
        for (std::size_t i = 0; same && i < sources.size(); ++i) {
          const auto& src = sources[i];
          const auto& old = parsed.value.sources[i];
          same = old.index == static_cast<int>(i) && old.path == src.path &&
                 old.fileCount == src.fileCount &&
                 old.sizeBytes == src.sizeBytes;
          for (std::size_t j = 0; same && j < src.files.size(); ++j) {
            const auto& file = src.files[j];
            SaveInput input(file);
            if (!input.matches(file))
              return ResultType::failure("存档正被写入、已变化或无法读取，请稍后重试: " +
                                         describe(file.path));
            const auto name = "saves/" + std::to_string(i) + "/" + src.relativeEntries[j];
            same = input.equals(&reader.archive, name, file.size);
          }
        }
        if (same) {
          if (!sourcesUnchanged(sources))
            return ResultType::failure("比较期间存档发生变化，请重试");
          return ResultType::success({});
        }
      }
    }
  }

  json sourcesJson = json::array();
  for (std::size_t i = 0; i < sources.size(); ++i) {
    sourcesJson.push_back(sourceToJson(sources[i], static_cast<int>(i)));
  }
  const json manifest = json{{"schemaVersion", kSchemaVersion},
                             {"gameId", game.id},
                             {"gameName", game.name},
                             {"createdAt", nowIso},
                             {"appVersion", kAppVersion},
                             {"sources", std::move(sourcesJson)}};
  const std::string manifestText = manifest.dump(2);
  if (manifestText.size() > kMaxManifestBytes) {
    return ResultType::failure("备份清单超过 4 MiB，请检查存档路径及标签");
  }

  const std::filesystem::path backupDir =
      dataDir_ / kBackupsDir / path::fromUtf8(game.id);
  std::error_code ec;
  std::filesystem::create_directories(backupDir, ec);
  if (ec) {
    return ResultType::failure("创建备份目录失败: " + describe(backupDir) +
                               ": " + ec.message());
  }

  // Never replace a selected archive with its own pre-restore snapshot.
  // A private staging file also keeps concurrent publishers independent.
  const auto token = newUuid();
  if (token.empty()) return ResultType::failure("无法生成备份临时文件名");
  const auto tempPath = backupDir / path::fromUtf8(token + ".tmp");
  ZipWriter writer;
  if (!writer.begin(tempPath)) {
    return ResultType::failure("无法初始化 zip 写入器");
  }
  if (!mz_zip_writer_add_mem(&writer.archive, kManifestName,
                             manifestText.data(), manifestText.size(),
                             kCompressionLevel)) {
    return ResultType::failure("写入备份清单失败");
  }
  for (std::size_t i = 0; i < sources.size(); ++i) {
    for (std::size_t j = 0; j < sources[i].files.size(); ++j) {
      const auto& file = sources[i].files[j];
      SaveInput input(file);
      if (!input.matches(file)) {
        return ResultType::failure("存档正被写入、已变化或无法读取，请稍后重试: " +
                                   describe(file.path));
      }
      const std::string entryName = std::string(kSavesDir) + "/" +
          std::to_string(i) + "/" + sources[i].relativeEntries[j];
      if (!input.add(&writer.archive, entryName, file.size)) {
        return ResultType::failure("读取或压缩存档失败: " + entryName);
      }
    }
  }
  if (!writer.finalize()) return ResultType::failure("写入备份临时文件失败");
  if (!sourcesUnchanged(sources))
    return ResultType::failure("备份期间存档发生变化，请重试");
  if (!writer.closeForPublish()) return ResultType::failure("关闭备份临时文件失败");
  const auto zipSize = std::filesystem::file_size(tempPath, ec);
  if (ec) return ResultType::failure("读取备份大小失败: " + ec.message());

  const auto stamp = backupStamp(nowIso);
  const auto tick = time::currentFileTime();
  std::string stem;
  std::filesystem::path finalPath;
  for (unsigned attempt = 0;; ++attempt) {
    stem = stamp + "-" + std::to_string(tick + attempt);
    finalPath = backupDir / path::fromUtf8(stem + ".zip");
    if (MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_WRITE_THROUGH)) break;
    const DWORD error = GetLastError();
    if ((error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) ||
        attempt >= 1024) {
      return ResultType::failure("保存备份失败: " + describe(finalPath) +
                                 " (Win32 error " + std::to_string(error) + ")");
    }
  }

  writer.tempPath.clear();

  std::error_code absEc;
  const std::filesystem::path absolute =
      std::filesystem::absolute(finalPath, absEc);

  BackupRecord record;
  record.id = stem;
  record.gameId = game.id;
  record.createdAt = nowIso;
  record.sizeBytes = zipSize;
  record.fileCount = totalFiles;
  record.zipPath = path::toUtf8(absEc ? finalPath : absolute);
  record.sourcePaths.reserve(game.savePaths.size());
  for (const SavePath& savePath : game.savePaths) {
    record.sourcePaths.push_back(savePath.path);
  }
  return ResultType::success(std::move(record));
}

Result<std::vector<BackupRecord>> BackupService::listBackups(
    const std::string& gameId) const {
  using ResultType = Result<std::vector<BackupRecord>>;

  if (!isValidIdComponent(gameId)) {
    return ResultType::failure("无效的游戏 ID: " + gameId);
  }

  const std::filesystem::path backupDir =
      dataDir_ / kBackupsDir / path::fromUtf8(gameId);
  std::error_code ec;
  const auto status = std::filesystem::status(backupDir, ec);
  if (ec == std::errc::no_such_file_or_directory ||
      (!ec && !std::filesystem::exists(status))) {
    return ResultType::success({});
  }
  if (ec || !std::filesystem::is_directory(status)) {
    return ResultType::failure("无法访问备份目录: " + describe(backupDir));
  }

  std::vector<BackupRecord> records;
  std::filesystem::directory_iterator it(backupDir, ec);
  const std::filesystem::directory_iterator end;
  while (!ec && it != end) {
    const std::filesystem::path zipPath = it->path();
    std::error_code typeEc;
    if (it->is_regular_file(typeEc) && !typeEc && hasZipExtension(zipPath)) {
      ZipReader reader;
      std::string manifestText;
      // Listing only needs the manifest; do not read save payloads from disk.
      if (reader.openFile(zipPath) &&
          readManifest(&reader.archive, &manifestText)) {
        auto parsed = parseManifest(manifestText, describe(zipPath));
        if (parsed.ok && parsed.value.gameId == gameId) {
          BackupRecord record;
          record.id = path::toUtf8(zipPath.stem());
          record.gameId = gameId;
          record.createdAt = parsed.value.createdAt;
          record.fileCount = 0;
          for (const ManifestSource& source : parsed.value.sources) {
            record.fileCount += source.fileCount;
            record.sourcePaths.push_back(source.path);
          }
          std::error_code sizeEc;
          const uintmax_t size = std::filesystem::file_size(zipPath, sizeEc);
          record.sizeBytes = sizeEc ? 0 : static_cast<uint64_t>(size);
          std::error_code absEc;
          const std::filesystem::path absolute =
              std::filesystem::absolute(zipPath, absEc);
          record.zipPath = path::toUtf8(absEc ? zipPath : absolute);
          records.push_back(std::move(record));
        }
      }
    }
    it.increment(ec);
  }

  if (ec) {
    return ResultType::failure("无法完整读取备份列表: " + describe(backupDir));
  }
  std::sort(records.begin(), records.end(),
            [](const BackupRecord& a, const BackupRecord& b) {
              if (a.createdAt != b.createdAt) return a.createdAt > b.createdAt;
              return a.id > b.id;
            });
  return ResultType::success(std::move(records));
}

VoidResult BackupService::restoreBackup(
    const BackupRecord& record, const std::vector<SavePath>& targets,
    bool* writeStarted) {
  if (writeStarted) *writeStarted = false;
  ZipReader reader;
  if (!reader.openFile(path::fromUtf8(record.zipPath))) {
    return VoidResult::failure("无法读取备份文件: " + record.zipPath);
  }

  std::string manifestText;
  if (!readManifest(&reader.archive, &manifestText)) {
    return VoidResult::failure("备份清单缺失、损坏或超过 4 MiB");
  }
  auto parsed = parseManifest(manifestText, record.zipPath);
  if (!parsed.ok) return VoidResult::failure(parsed.error);
  const Manifest& manifest = parsed.value;

  if (!record.gameId.empty() && manifest.gameId != record.gameId) {
    return VoidResult::failure("备份游戏不匹配");
  }
  if (targets.size() != manifest.sources.size()) {
    return VoidResult::failure(
        "还原目标数量 (" + std::to_string(targets.size()) + ") 与备份源数量 (" +
        std::to_string(manifest.sources.size()) + ") 不一致");
  }

  auto checked = checkArchiveEntries(&reader.archive, manifest);
  if (!checked.ok) return checked;
  const mz_uint entryCount = mz_zip_reader_get_num_files(&reader.archive);

  // The archive maps saves/<i> onto targets[i]. Since the user may have
  // edited a save path after the backup was taken, verify the actual path
  // strings (case-insensitive, separator-normalized) before any write. A
  // count-only check could silently restore one game's saves into another
  // folder when the path was repointed. This runs after zip-slip validation
  // and still before the extraction directory is created.
  for (std::size_t i = 0; i < targets.size(); ++i) {
    const std::string target = path::normalizeForCompare(targets[i].path);
    const std::string source =
        path::normalizeForCompare(manifest.sources[i].path);
    if (target != source) {
      return VoidResult::failure(
          "还原目标与备份来源不一致：备份为「" + manifest.sources[i].path +
          "」，当前为「" + targets[i].path +
          "」。请先在属性中核对存档路径。");
    }
  }

  const std::filesystem::path backupsDir = dataDir_ / kBackupsDir;
  std::error_code ec;
  std::filesystem::create_directories(backupsDir, ec);
  if (ec) {
    return VoidResult::failure("创建备份临时目录失败: " +
                               describe(backupsDir) + ": " + ec.message());
  }

  static std::atomic<unsigned long> tempCounter{0};
  const std::string tempName =
      ".tmp-" + std::to_string(GetCurrentProcessId()) + "-" +
      std::to_string(GetTickCount64()) + "-" +
      std::to_string(tempCounter.fetch_add(1));
  const std::filesystem::path tempRoot =
      backupsDir / path::fromUtf8(tempName);
  if (!std::filesystem::create_directory(tempRoot, ec)) {
    return VoidResult::failure("创建备份临时目录失败: " +
                               describe(tempRoot) + ": " + ec.message());
  }

  struct TempCleanup {
    std::filesystem::path path;
    ~TempCleanup() {
      std::error_code removeEc;
      std::filesystem::remove_all(path, removeEc);
    }
  } cleanup{tempRoot};

  for (mz_uint i = 0; i < entryCount; ++i) {
    std::string name;
    if (!zipEntryName(&reader.archive, i, &name)) {
      return VoidResult::failure("无法读取备份条目名 #" + std::to_string(i));
    }
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(&reader.archive, i, &stat)) {
      return VoidResult::failure("无法读取备份条目信息: " + name);
    }
    if (stat.m_is_directory || name == kManifestName) continue;

    std::filesystem::path outPath;
    if (!appendSafeEntryPath(tempRoot, name, &outPath)) {
      return VoidResult::failure("备份包含不安全路径: " + name);
    }
    std::error_code dirEc;
    std::filesystem::create_directories(outPath.parent_path(), dirEc);
    if (dirEc) {
      return VoidResult::failure("创建临时目录失败: " +
                                 describe(outPath.parent_path()) + ": " +
                                 dirEc.message());
    }

    if (!mz_zip_reader_extract_to_file(&reader.archive, i, path::toUtf8(outPath).c_str(), 0)) {
      return VoidResult::failure("解压备份条目失败: " + name);
    }
  }

  for (std::size_t i = 0; i < targets.size(); ++i) {
    const std::filesystem::path sourceDir =
        tempRoot / kSavesDir / path::fromUtf8(std::to_string(i));
    const std::filesystem::path targetDir = path::fromUtf8(targets[i].path);
    if (targetDir.empty()) {
      return VoidResult::failure("还原目标路径为空");
    }
    if (!targetDir.is_absolute() || overlapsBackups(targetDir, backupsDir) ||
        !safeDestination(targetDir.root_path(), targetDir.relative_path())) {
      return VoidResult::failure("还原目标目录不安全: " + describe(targetDir));
    }
    const auto& expected = manifest.sources[i];
    std::vector<SaveFile> files;
    uint64_t bytes = 0;
    if (std::filesystem::exists(sourceDir, ec)) {
      auto scanned = collectFiles(sourceDir, &files, &bytes);
      if (!scanned.ok) return scanned;
      for (const auto& file : files) {
        if (!safeDestination(targetDir, file.path.lexically_relative(sourceDir))) {
          return VoidResult::failure("还原目标包含链接或无法访问: " + describe(file.path));
        }
      }
    }
    if (ec || expected.index != static_cast<int>(i) ||
        expected.fileCount != static_cast<int>(files.size()) || expected.sizeBytes != bytes) {
      return VoidResult::failure("备份清单不匹配: saves/" + std::to_string(i));
    }
  }

  // Only write after validating ALL sources. Undo additions before
  // the controller reapplies its snapshot of overwritten files.
  std::vector<std::filesystem::path> added;
  for (std::size_t i = 0; i < targets.size(); ++i) {
    if (manifest.sources[i].fileCount == 0) continue;
    if (writeStarted) *writeStarted = true;
    auto copied = copyTreeContents(tempRoot / kSavesDir / std::to_string(i),
                                   path::fromUtf8(targets[i].path), added);
    if (!copied.ok) {
      for (const auto& file : added) {
        std::filesystem::remove(file, ec);
        if (ec) copied.error += "; 清理新增文件失败: " + describe(file);
      }
      return copied;
    }
  }

  return VoidResult::success();
}

VoidResult BackupService::deleteBackup(const std::string& gameId,
                                       const std::string& backupId) {
  if (!isValidIdComponent(gameId)) {
    return VoidResult::failure("无效的游戏 ID: " + gameId);
  }
  if (!isValidIdComponent(backupId)) {
    return VoidResult::failure("无效的备份 ID: " + backupId);
  }

  const std::filesystem::path backupDir =
      dataDir_ / kBackupsDir / path::fromUtf8(gameId);
  bool removedAny = false;
  for (const char* suffix : {".zip", ".zip.tmp"}) {
    const std::filesystem::path archive =
        backupDir / path::fromUtf8(backupId + suffix);
    std::error_code ec;
    const bool removed = std::filesystem::remove(archive, ec);
    if (ec) {
      return VoidResult::failure("删除备份失败: " + describe(archive) + ": " +
                                 ec.message());
    }
    removedAny = removedAny || removed;
  }

  if (!removedAny) {
    return VoidResult::failure("备份不存在或已被删除: " + backupId);
  }
  return VoidResult::success();
}

bool BackupService::isSafeZipEntry(const std::string& entryName) {
  if (entryName.empty()) return false;

  // Embedded NULs would hide a traversal segment from the checks below and are
  // truncated by Win32 path APIs; reject them outright.
  if (entryName.find('\0') != std::string::npos) return false;

  std::string name = entryName;
  std::replace(name.begin(), name.end(), '\\', '/');

  if (name.find(':') != std::string::npos) return false;
  if (name.front() == '/') return false;  // absolute (incl. UNC after normalize)

  std::size_t start = 0;
  while (start <= name.size()) {
    const std::size_t slash = name.find('/', start);
    const std::string_view segment =
        slash == std::string::npos
            ? std::string_view(name).substr(start)
            : std::string_view(name).substr(start, slash - start);
    if ((!segment.empty() && (segment.back() == '.' || segment.back() == ' ')) ||
        isDotsAndSpacesSegment(segment)) return false;
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  return true;
}

}  // namespace cy
