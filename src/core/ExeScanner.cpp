#include "core/ExeScanner.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cwchar>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "core/PathUtils.h"

namespace cy {
namespace {

namespace fs = std::filesystem;

std::string asciiLower(std::string value) {
  for (char& c : value) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return value;
}

bool startsWith(const std::string& value, const std::string& prefix) {
  return value.size() >= prefix.size() &&
         value.compare(0, prefix.size(), prefix) == 0;
}

bool contains(const std::string& value, const std::string& needle) {
  return value.find(needle) != std::string::npos;
}

// Helper executables that should never be offered as the game executable.
// Callers pass a lower-cased .exe file name.
bool isHelperExecutable(const std::string& lowerName) {
  return startsWith(lowerName, "unins") ||
         startsWith(lowerName, "uninst") ||
         startsWith(lowerName, "setup") ||
         contains(lowerName, "crashhandler") ||
         startsWith(lowerName, "config") ||
         contains(lowerName, "check") ||
         contains(lowerName, "inst") ||
         startsWith(lowerName, "vc_redist") ||
         startsWith(lowerName, "dxsetup") || lowerName == "eden-cli.exe";
}

// Case-insensitive ASCII key that ignores separators commonly inserted in
// product and folder names ("MyGame", "My Game", "my_game" all become "mygame").
std::string looseNameKey(const std::string& value) {
  std::string key;
  key.reserve(value.size());
  for (const unsigned char c : value) {
    if (c >= 0x80) {  // Keep multi-byte UTF-8 sequences as-is.
      key.push_back(static_cast<char>(c));
    } else if (c >= 'A' && c <= 'Z') {
      key.push_back(static_cast<char>(c - 'A' + 'a'));
    } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      key.push_back(static_cast<char>(c));
    }
  }
  return key;
}

bool namesSimilar(const std::string& productName,
                  const std::string& folderName) {
  const std::string product = looseNameKey(productName);
  const std::string folder = looseNameKey(folderName);
  if (product.empty() || folder.empty()) return false;
  if (product == folder) return true;

  const std::string& shorter = product.size() <= folder.size() ? product : folder;
  const std::string& longer = product.size() <= folder.size() ? folder : product;
  return shorter.size() >= 4 && longer.find(shorter) != std::string::npos;
}

// Reads the version-info ProductName field. Returns an empty string when the
// file has no version resource or the field is absent.
std::string fileProductName(const fs::path& file) {
  const std::wstring widePath = file.wstring();
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeW(widePath.c_str(), &handle);
  if (size == 0) return {};

  std::vector<unsigned char> buffer(size);
  if (!GetFileVersionInfoW(widePath.c_str(), 0, size, buffer.data())) return {};

  struct Translation {
    WORD language;
    WORD codePage;
  };

  std::vector<std::wstring> queries;
  void* translationBlock = nullptr;
  UINT translationBytes = 0;
  if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation",
                     &translationBlock, &translationBytes) &&
      translationBlock != nullptr &&
      translationBytes >= sizeof(Translation)) {
    const auto* translations =
        static_cast<const Translation*>(translationBlock);
    const std::size_t count = translationBytes / sizeof(Translation);
    for (std::size_t i = 0; i < count; ++i) {
      wchar_t query[64] = {};
      std::swprintf(query, 64,
                    L"\\StringFileInfo\\%04x%04x\\ProductName",
                    static_cast<unsigned>(translations[i].language),
                    static_cast<unsigned>(translations[i].codePage));
      queries.emplace_back(query);
    }
  }
  // Fallbacks for files whose translation table is missing or malformed.
  queries.emplace_back(L"\\StringFileInfo\\040904b0\\ProductName");
  queries.emplace_back(L"\\StringFileInfo\\040904e4\\ProductName");

  for (const std::wstring& query : queries) {
    void* value = nullptr;
    UINT valueBytes = 0;
    if (!VerQueryValueW(buffer.data(), query.c_str(), &value, &valueBytes) ||
        value == nullptr || valueBytes == 0) {
      continue;
    }
    // VerQueryValueW returns the length in bytes; bound the read in case the
    // string is not NUL-terminated as expected.
    std::wstring product(static_cast<const wchar_t*>(value),
                         valueBytes / sizeof(wchar_t));
    while (!product.empty() && product.back() == L'\0') product.pop_back();
    if (!product.empty()) return path::wideToUtf8(product);
  }
  return {};
}

struct ScoreBreakdown {
  int score = 0;
  std::vector<std::string> reasons;
};

ScoreBreakdown evaluateCandidate(const std::string& fileName,
                                 uint64_t sizeBytes,
                                 const std::string& productName,
                                 const std::string& folderName) {
  ScoreBreakdown result;
  const std::string lowerName = asciiLower(fileName);

  // Chinese-localized builds are the most likely target for a Chinese launcher.
  for (const char* marker : {"cn", "chs", "中文", "汉化"}) {
    if (contains(lowerName, marker)) {
      result.score += 40;
      result.reasons.push_back(std::string("filename contains Chinese patch "
                                           "marker '") +
                               marker + "'");
      break;
    }
  }

  if (namesSimilar(productName, folderName)) {
    result.score += 30;
    result.reasons.push_back("product name matches the folder name");
  }

  // Larger executables are usually the game itself rather than a tool.
  if (sizeBytes >= 100ull * 1024 * 1024) {
    result.score += 30;
    result.reasons.push_back("very large executable (at least 100 MB)");
  } else if (sizeBytes >= 20ull * 1024 * 1024) {
    result.score += 26;
    result.reasons.push_back("large executable (at least 20 MB)");
  } else if (sizeBytes >= 5ull * 1024 * 1024) {
    result.score += 22;
    result.reasons.push_back("sizeable executable (at least 5 MB)");
  } else if (sizeBytes >= 1024ull * 1024) {
    result.score += 18;
    result.reasons.push_back("sizeable executable (at least 1 MB)");
  } else if (sizeBytes >= 256ull * 1024) {
    result.score += 12;
    result.reasons.push_back("executable over 256 KB");
  } else if (sizeBytes >= 64ull * 1024) {
    result.score += 6;
    result.reasons.push_back("executable over 64 KB");
  } else if (sizeBytes > 0) {
    result.score += 2;
    result.reasons.push_back("has file content");
  }

  // Launchers are valid candidates but usually not the authored game binary.
  if (contains(lowerName, "launcher")) {
    result.score -= 35;
    result.reasons.push_back("name contains 'launcher' (downgraded)");
  }
  return result;
}

}  // namespace

int scoreExeCandidate(const std::string& fileName, uint64_t sizeBytes,
                      const std::string& productName,
                      const std::string& folderName) {
  return evaluateCandidate(fileName, sizeBytes, productName, folderName).score;
}

Result<std::vector<ExeCandidate>> scanFolder(const std::string& folderUtf8,
                                             int maxDepth) {
  fs::path root = path::fromUtf8(folderUtf8);
  if (root.empty()) {
    return Result<std::vector<ExeCandidate>>::failure(
        "folder path is empty: " + folderUtf8);
  }

  std::error_code ec;
  const fs::path absoluteRoot = fs::absolute(root, ec);
  if (!ec) root = absoluteRoot;
  ec.clear();

  if (!fs::exists(root, ec) || ec) {
    return Result<std::vector<ExeCandidate>>::failure(
        "folder does not exist: " + folderUtf8);
  }
  if (!fs::is_directory(root, ec) || ec) {
    return Result<std::vector<ExeCandidate>>::failure(
        "path is not a directory: " + folderUtf8);
  }

  const int depthLimit = (std::max)(0, maxDepth);
  std::string folderName = path::wideToUtf8(root.filename().wstring());
  if (folderName.empty()) {
    folderName = path::wideToUtf8(root.wstring());  // Drive root.
  }

  std::vector<ExeCandidate> candidates;
  const fs::directory_options options =
      fs::directory_options::skip_permission_denied;
  fs::recursive_directory_iterator it(root, options, ec);
  const fs::recursive_directory_iterator end;
  while (it != end) {
    if (ec) {
      ec.clear();
      it.increment(ec);
      continue;
    }

    const fs::directory_entry& entry = *it;
    std::error_code entryEc;
    if (entry.is_directory(entryEc)) {
      if (it.depth() >= depthLimit) it.disable_recursion_pending();
      it.increment(ec);
      continue;
    }
    if (entryEc || !entry.is_regular_file(entryEc)) {
      it.increment(ec);
      continue;
    }

    const std::string fileName =
        path::wideToUtf8(entry.path().filename().wstring());
    const std::string lowerName = asciiLower(fileName);
    const bool isExe = lowerName.size() > 4 &&
                       lowerName.compare(lowerName.size() - 4, 4, ".exe") == 0;
    if (!isExe || isHelperExecutable(lowerName)) {
      it.increment(ec);
      continue;
    }

    ExeCandidate candidate;
    candidate.path = path::toUtf8(entry.path());
    candidate.fileName = fileName;
    candidate.sizeBytes = entry.file_size(entryEc);
    if (entryEc) {
      candidate.sizeBytes = 0;
      entryEc.clear();
    }
    candidate.productName = fileProductName(entry.path());
    ScoreBreakdown breakdown = evaluateCandidate(
        fileName, candidate.sizeBytes, candidate.productName, folderName);
    candidate.score = breakdown.score;
    candidate.reasons = std::move(breakdown.reasons);

    const int depth = it.depth();
    if (depth == 0) {
      candidate.score += 15;
      candidate.reasons.push_back("located at the folder root");
    } else if (depth == 1) {
      candidate.score += 10;
      candidate.reasons.push_back("one folder below the root");
    } else if (depth == 2) {
      candidate.score += 5;
      candidate.reasons.push_back("shallow path (depth 2)");
    }

    const fs::file_time_type modified = entry.last_write_time(entryEc);
    if (!entryEc) {
      const auto age = fs::file_time_type::clock::now() - modified;
      if (age < std::chrono::hours(24 * 7)) {
        candidate.score += 15;
        candidate.reasons.push_back("recently modified");
      } else if (age < std::chrono::hours(24 * 30)) {
        candidate.score += 10;
        candidate.reasons.push_back("modified in the last 30 days");
      } else if (age < std::chrono::hours(24 * 365)) {
        candidate.score += 4;
        candidate.reasons.push_back("modified in the last year");
      }
    }

    candidates.push_back(std::move(candidate));
    it.increment(ec);
  }

  std::sort(candidates.begin(), candidates.end(),
            [](const ExeCandidate& a, const ExeCandidate& b) {
              if (a.score != b.score) return a.score > b.score;
              if (a.sizeBytes != b.sizeBytes) return a.sizeBytes > b.sizeBytes;
              return asciiLower(a.path) < asciiLower(b.path);
            });

  return Result<std::vector<ExeCandidate>>::success(std::move(candidates));
}

}  // namespace cy
